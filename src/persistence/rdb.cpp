#include "persistence/rdb.hpp"

#include "config/config.hpp"
#include "json.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"
#include "utils/time_utils.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace persistence
{

    namespace
    {

        constexpr int kRdbVersion = 1;

        std::mutex scheduler_mutex;
        std::condition_variable scheduler_cv;
        std::thread scheduler_thread;
        bool scheduler_running = false;
        bool scheduler_stop = false;

        std::mutex write_mutex;
        std::atomic<unsigned long long> temp_counter{0};

        bool is_valid_utf8(std::string_view text)
        {
            const auto* data = reinterpret_cast<const unsigned char*>(text.data());
            const std::size_t len = text.size();
            std::size_t i = 0;

            while (i < len)
            {
                const unsigned char c = data[i];

                if (c <= 0x7F)
                {
                    i++;
                    continue;
                }

                std::size_t extra = 0;
                uint32_t codepoint = 0;
                uint32_t minimum = 0;

                if ((c & 0xE0) == 0xC0)
                {
                    extra = 1;
                    codepoint = c & 0x1F;
                    minimum = 0x80;
                }
                else if ((c & 0xF0) == 0xE0)
                {
                    extra = 2;
                    codepoint = c & 0x0F;
                    minimum = 0x800;
                }
                else if ((c & 0xF8) == 0xF0)
                {
                    extra = 3;
                    codepoint = c & 0x07;
                    minimum = 0x10000;
                }
                else
                {
                    return false;
                }

                if (i + extra >= len)
                {
                    return false;
                }

                for (std::size_t j = 1; j <= extra; ++j)
                {
                    const unsigned char next = data[i + j];

                    if ((next & 0xC0) != 0x80)
                    {
                        return false;
                    }

                    codepoint = (codepoint << 6) | (next & 0x3F);
                }

                if (codepoint < minimum || codepoint > 0x10FFFF ||
                    (codepoint >= 0xD800 && codepoint <= 0xDFFF))
                {
                    return false;
                }

                i += extra + 1;
            }

            return true;
        }

        std::string hex_encode(std::string_view bytes)
        {
            static const char* digits = "0123456789abcdef";

            std::string out;
            out.reserve(bytes.size() * 2);

            for (unsigned char c : bytes)
            {
                out += digits[(c >> 4) & 0x0F];
                out += digits[c & 0x0F];
            }

            return out;
        }

        int hex_value(char c)
        {
            if (c >= '0' && c <= '9')
            {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f')
            {
                return c - 'a' + 10;
            }
            if (c >= 'A' && c <= 'F')
            {
                return c - 'A' + 10;
            }

            return -1;
        }

        bool hex_decode(std::string_view text, std::string& out)
        {
            if (text.size() % 2 != 0)
            {
                return false;
            }

            out.clear();
            out.reserve(text.size() / 2);

            for (std::size_t i = 0; i < text.size(); i += 2)
            {
                const int hi = hex_value(text[i]);
                const int lo = hex_value(text[i + 1]);

                if (hi < 0 || lo < 0)
                {
                    return false;
                }

                out.push_back(static_cast<char>((hi << 4) | lo));
            }

            return true;
        }

        nlohmann::json encode_field(const std::string& bytes, bool& used_hex)
        {
            if (is_valid_utf8(bytes))
            {
                used_hex = false;
                return bytes;
            }

            used_hex = true;
            return hex_encode(bytes);
        }

        bool decode_field(const nlohmann::json& entry,
                          const char* name,
                          const char* encoding_name,
                          std::string& out,
                          std::string& err)
        {
            auto value_it = entry.find(name);

            if (value_it == entry.end() || !value_it->is_string())
            {
                err = std::string("missing or invalid '") + name + "' field";
                return false;
            }

            const std::string encoded = value_it->get<std::string>();
            const std::string encoding = [&] {
                auto it = entry.find(encoding_name);
                if (it != entry.end() && it->is_string())
                {
                    return it->get<std::string>();
                }
                return std::string("utf8");
            }();

            if (encoding == "utf8")
            {
                if (!is_valid_utf8(encoded))
                {
                    err = std::string("invalid utf8 in '") + name + "'";
                    return false;
                }

                out = encoded;
                return true;
            }

            if (encoding == "hex")
            {
                if (!hex_decode(encoded, out))
                {
                    err = std::string("invalid hex in '") + name + "'";
                    return false;
                }

                return true;
            }

            err = std::string("unknown encoding '") + encoding + "' for '" + name + "'";
            return false;
        }

        bool write_all(int fd, const std::string& data)
        {
            std::size_t written = 0;

            while (written < data.size())
            {
                const ssize_t n = write(fd, data.data() + written, data.size() - written);

                if (n < 0)
                {
                    if (errno == EINTR)
                    {
                        continue;
                    }

                    return false;
                }

                written += static_cast<std::size_t>(n);
            }

            return true;
        }

        // Write `data` to a unique sibling temp file, fsync it, then rename it
        // atomically over `path`. Leaves the previous file untouched on failure.
        bool atomic_write_file(const std::string& path, const std::string& data)
        {
            if (path.empty())
            {
                return false;
            }

            const std::filesystem::path target(path);
            const std::filesystem::path parent =
                target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");

            if (!parent.empty())
            {
                std::error_code ec;
                std::filesystem::create_directories(parent, ec);

                if (ec)
                {
                    utils::Logger::error("RDB: could not create directory " + parent.string() +
                                         ": " + ec.message());
                    return false;
                }
            }

            std::lock_guard<std::mutex> lock(write_mutex);

            const unsigned long long seq =
                temp_counter.fetch_add(1, std::memory_order_relaxed);
            const std::string temp_path = path + ".tmp." + std::to_string(static_cast<long long>(getpid())) +
                                          "." + std::to_string(seq);

            int fd = open(temp_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);

            if (fd < 0)
            {
                utils::Logger::error("RDB: could not open temp file " + temp_path + ": " +
                                     std::strerror(errno));
                return false;
            }

            bool ok = write_all(fd, data);

            if (ok && fsync(fd) != 0)
            {
                ok = false;
            }

            if (close(fd) != 0)
            {
                ok = false;
            }

            if (!ok)
            {
                utils::Logger::error("RDB: failed writing temp file " + temp_path);
                unlink(temp_path.c_str());
                return false;
            }

            if (rename(temp_path.c_str(), path.c_str()) != 0)
            {
                utils::Logger::error("RDB: could not rename " + temp_path + " to " + path + ": " +
                                     std::strerror(errno));
                unlink(temp_path.c_str());
                return false;
            }

            // Best effort: persist the directory entry for the rename.
            const int dir_fd = open(parent.c_str(), O_RDONLY);
            if (dir_fd >= 0)
            {
                fsync(dir_fd);
                close(dir_fd);
            }

            return true;
        }

        bool read_file(const std::string& path, std::string& out)
        {
            FILE* f = std::fopen(path.c_str(), "rb");

            if (!f)
            {
                return false;
            }

            char buffer[8192];
            std::size_t n = 0;

            while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0)
            {
                out.append(buffer, n);
            }

            std::fclose(f);
            return true;
        }

        void scheduler_loop(store* s, std::string path, int interval_seconds)
        {
            std::unique_lock<std::mutex> lock(scheduler_mutex);

            while (!scheduler_stop)
            {
                if (scheduler_cv.wait_for(lock, std::chrono::seconds(interval_seconds),
                                          [] { return scheduler_stop; }))
                {
                    break;
                }

                lock.unlock();
                rdb_save(s, path);
                lock.lock();
            }
        }

    } // namespace

    bool rdb_save(store* s, const std::string& path)
    {
        if (s == nullptr)
        {
            return false;
        }

        struct entry_copy
        {
            std::string key;
            std::string value;
            long long expiry_at = 0;
        };

        std::vector<entry_copy> entries;
        const long long now = utils::currentTimestampMs();

        // Hold routing stable and lock all shards together so the snapshot is
        // a consistent keyspace point-in-time rather than a mix of states from
        // different shards or a concurrent reshard.
        {
            std::shared_lock<std::shared_mutex> routing(s->routing_mutex);
            std::vector<std::unique_lock<std::mutex>> locks;
            locks.reserve(s->shards.size());

            for (auto& sh : s->shards)
            {
                locks.emplace_back(sh.mutex);
            }

            for (const auto& sh : s->shards)
            {
                for (const auto& [key, value] : sh.data)
                {
                    if (value.expiry_at != 0 && value.expiry_at <= now)
                    {
                        continue;
                    }

                    entry_copy copy;
                    copy.key = key;
                    copy.value.resize(value.value.size());

                    for (std::size_t i = 0; i < value.value.size(); ++i)
                    {
                        copy.value[i] = static_cast<char>(value.value[i]);
                    }

                    copy.expiry_at = value.expiry_at;
                    entries.push_back(std::move(copy));
                }
            }
        }

        nlohmann::json doc;
        doc["version"] = kRdbVersion;
        doc["saved_at_ms"] = now;
        doc["entries"] = nlohmann::json::array();

        for (const entry_copy& entry : entries)
        {
            nlohmann::json encoded;
            bool key_hex = false;
            bool value_hex = false;

            encoded["key"] = encode_field(entry.key, key_hex);

            if (key_hex)
            {
                encoded["key_encoding"] = "hex";
            }

            encoded["value"] = encode_field(entry.value, value_hex);

            if (value_hex)
            {
                encoded["value_encoding"] = "hex";
            }

            encoded["expiry_at"] = entry.expiry_at;
            doc["entries"].push_back(std::move(encoded));
        }

        const std::string payload = doc.dump(2) + "\n";

        if (!atomic_write_file(path, payload))
        {
            return false;
        }

        utils::Logger::info("RDB: saved " + std::to_string(entries.size()) + " keys to " + path);
        return true;
    }

    bool rdb_save(store* s, const config::Config& cfg)
    {
        return rdb_save(s, cfg.rdb_path);
    }

    bool rdb_load(store* s, const std::string& path)
    {
        if (s == nullptr)
        {
            return false;
        }

        std::string content;

        if (!read_file(path, content))
        {
            utils::Logger::info("RDB: no snapshot to load (" + path + ")");
            return false;
        }

        nlohmann::json doc = nlohmann::json::parse(content, nullptr, false);

        if (doc.is_discarded() || !doc.is_object())
        {
            utils::Logger::warning("RDB: ignoring malformed snapshot " + path);
            return false;
        }

        auto version_it = doc.find("version");

        if (version_it == doc.end() || !version_it->is_number_integer() ||
            version_it->get<long long>() != kRdbVersion)
        {
            utils::Logger::warning("RDB: unsupported snapshot version in " + path);
            return false;
        }

        auto entries_it = doc.find("entries");

        if (entries_it == doc.end() || !entries_it->is_array())
        {
            utils::Logger::warning("RDB: snapshot missing entries array in " + path);
            return false;
        }

        std::vector<std::pair<std::string, item>> loaded;
        loaded.reserve(entries_it->size());
        const long long now = utils::currentTimestampMs();

        for (const auto& entry : *entries_it)
        {
            if (!entry.is_object())
            {
                utils::Logger::warning("RDB: ignoring malformed entry in " + path);
                return false;
            }

            std::string key;
            std::string value;
            std::string err;

            if (!decode_field(entry, "key", "key_encoding", key, err) ||
                !decode_field(entry, "value", "value_encoding", value, err))
            {
                utils::Logger::warning("RDB: invalid entry in " + path + ": " + err);
                return false;
            }

            long long expiry_at = 0;
            auto expiry_it = entry.find("expiry_at");

            if (expiry_it != entry.end())
            {
                if (!expiry_it->is_number_integer())
                {
                    utils::Logger::warning("RDB: invalid expiry_at in " + path);
                    return false;
                }

                try
                {
                    expiry_at = expiry_it->get<long long>();
                }
                catch (const std::exception&)
                {
                    utils::Logger::warning("RDB: out-of-range expiry_at in " + path);
                    return false;
                }

                if (expiry_at < 0)
                {
                    utils::Logger::warning("RDB: negative expiry_at in " + path);
                    return false;
                }
            }

            if (expiry_at != 0 && expiry_at <= now)
            {
                continue;
            }

            item val;
            val.value.reserve(value.size());

            for (char c : value)
            {
                val.value.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
            }

            val.expiry_at = expiry_at;
            loaded.emplace_back(std::move(key), std::move(val));
        }

        // Only replace the existing keyspace once the whole snapshot parsed.
        {
            std::shared_lock<std::shared_mutex> routing(s->routing_mutex);
            std::vector<std::unique_lock<std::mutex>> locks;
            locks.reserve(s->shards.size());

            for (auto& sh : s->shards)
            {
                locks.emplace_back(sh.mutex);
            }

            for (auto& sh : s->shards)
            {
                sh.data.clear();
                sh.data.reserve(loaded.size());
                sh.scan_bucket = 0;
            }

            for (auto& [key, value] : loaded)
            {
                const std::size_t slot =
                    static_cast<std::size_t>(hash_slot(key));
                const std::size_t idx =
                    s->slot_owners[static_cast<std::size_t>(slot)];
                s->shards[idx].data.emplace(std::move(key), std::move(value));
            }
        }

        utils::Logger::info("RDB: loaded " + std::to_string(loaded.size()) + " keys from " + path);
        return true;
    }

    bool rdb_load(store* s, const config::Config& cfg)
    {
        return rdb_load(s, cfg.rdb_path);
    }

    void rdb_start(store* s, const config::Config& cfg)
    {
        if (s == nullptr)
        {
            return;
        }

        rdb_stop();

        {
            std::lock_guard<std::mutex> lock(scheduler_mutex);
            scheduler_stop = false;

            try
            {
                scheduler_thread = std::thread(scheduler_loop, s, cfg.rdb_path, cfg.rdb_interval);
                scheduler_running = true;
            }
            catch (const std::system_error& e)
            {
                scheduler_running = false;
                utils::Logger::error("RDB: could not start snapshot thread: " + std::string(e.what()));
                return;
            }
        }

        utils::Logger::info("RDB: snapshot thread started (" + cfg.rdb_path + " every " +
                            std::to_string(cfg.rdb_interval) + "s)");
    }

    void rdb_init(store* s, const config::Config& cfg)
    {
        rdb_start(s, cfg);
    }

    void rdb_stop()
    {
        std::thread to_join;

        {
            std::lock_guard<std::mutex> lock(scheduler_mutex);

            if (scheduler_thread.joinable())
            {
                scheduler_stop = true;
                scheduler_cv.notify_all();
                to_join = std::move(scheduler_thread);
            }

            scheduler_running = false;
        }

        if (to_join.joinable())
        {
            to_join.join();
        }
    }

    void rdb_close()
    {
        rdb_stop();
    }

    bool rdb_is_running()
    {
        std::lock_guard<std::mutex> lock(scheduler_mutex);
        return scheduler_running;
    }

} // namespace persistence
