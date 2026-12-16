#include "persistence/aof.hpp"

#include "config/config.hpp"
#include "protocol/parser.hpp"
#include "utils/logger.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

namespace persistence
{

    namespace
    {

        enum class EntryType
        {
            Write,
            Flush
        };

        struct AofEntry
        {
            EntryType type;
            std::string data;
            uint64_t seq;
        };

        // AOF file descriptor (kept open for the lifetime of the process)
        int aof_fd = -1;

        // fsync policy read from AOF_SYNC: "always", "everysec", or "no"
        std::string sync_mode = "everysec";

        // Suppresses aof_append while the AOF is being replayed into the store
        std::atomic<bool> replaying{false};

        // Queue shared between the event-loop thread and the AOF writer thread.
        // All fields below are guarded by queue_mutex.
        std::mutex queue_mutex;
        std::condition_variable queue_cv;
        std::deque<AofEntry> queue;
        std::thread writer_thread;

        bool writer_running = false;
        bool stop_requested = false;
        bool writer_failed = false;

        uint64_t next_seq = 0;
        uint64_t written_seq = 0;
        uint64_t synced_seq = 0;

        // Last fsync time, used by everysec timed flushes in the writer thread.
        std::chrono::steady_clock::time_point last_fsync_time = std::chrono::steady_clock::now();

        // Header written at the top of every newly created AOF file.
        // It also makes the readable format easy to identify.
        constexpr const char* kAofHeader = "# VeloxDB AOF v2\n";

        bool is_plain_char(unsigned char c)
        {
            return c >= 0x20 && c <= 0x7E;
        }

        // Arguments are only quoted when leaving them bare would be ambiguous
        // or unreadable (empty strings, spaces, quotes, escapes, control chars).
        bool needs_quotes(const std::string& value)
        {
            if (value.empty() || value.front() == '#')
            {
                return true;
            }

            for (unsigned char c : value)
            {
                if (!is_plain_char(c) || c == '"' || c == '\\' || std::isspace(c))
                {
                    return true;
                }
            }

            return false;
        }

        std::string escape_arg(const std::string& value)
        {
            static const char* hex = "0123456789ABCDEF";

            std::string out;
            out.reserve(value.size() + 8);

            for (unsigned char c : value)
            {
                switch (c)
                {
                case '\\':
                    out += "\\\\";
                    break;
                case '"':
                    out += "\\\"";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    if (is_plain_char(c))
                    {
                        out += static_cast<char>(c);
                    }
                    else
                    {
                        out += "\\x";
                        out += hex[(c >> 4) & 0x0F];
                        out += hex[c & 0x0F];
                    }
                    break;
                }
            }

            return out;
        }

        // Encode a command in the readable, one-command-per-line format:
        //     SET user:1 alice
        //     DEL temp
        //     EXPIRE user:1 1000
        std::string text_encode(command* cmd)
        {
            std::string out;
            out.reserve(64);

            out += cmd->name;

            for (const auto& arg : cmd->args)
            {
                out += ' ';

                if (needs_quotes(arg))
                {
                    out += '"';
                    out += escape_arg(arg);
                    out += '"';
                }
                else
                {
                    out += arg;
                }
            }

            out += '\n';

            return out;
        }

        bool is_legacy_resp(const std::string& buffer)
        {
            for (char c : buffer)
            {
                if (std::isspace(static_cast<unsigned char>(c)))
                {
                    continue;
                }

                return c == '*';
            }

            return false;
        }

        bool write_all(int fd, const std::string& data)
        {
            size_t written = 0;

            while (written < data.size())
            {
                ssize_t n = write(fd, data.data() + written, data.size() - written);

                if (n < 0)
                {
                    if (errno == EINTR)
                    {
                        continue;
                    }

                    return false;
                }

                written += static_cast<size_t>(n);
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

            char temp[4096];
            size_t n = 0;

            while ((n = std::fread(temp, 1, sizeof(temp), f)) > 0)
            {
                out.append(temp, n);
            }

            std::fclose(f);

            return true;
        }

        // Convert an old RESP-encoded AOF into the readable text format.
        // Returns true when a conversion actually happened.
        bool migrate_legacy_aof(const std::string& path)
        {
            std::string buffer;

            if (!read_file(path, buffer) || buffer.empty() || !is_legacy_resp(buffer))
            {
                return false;
            }

            std::string converted = kAofHeader;
            size_t pos = 0;
            long long count = 0;

            while (pos < buffer.size())
            {
                while (pos < buffer.size() && std::isspace(static_cast<unsigned char>(buffer[pos])))
                {
                    pos++;
                }

                if (pos >= buffer.size())
                {
                    break;
                }

                auto [cmd, err] = parser(buffer, pos);

                if (cmd == nullptr)
                {
                    utils::Logger::warning("AOF: could not convert legacy file: " + err);
                    return false;
                }

                converted += text_encode(cmd);
                delete cmd;
                count++;
            }

            std::string temp_path = path + ".tmp";
            int fd = open(temp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);

            if (fd < 0)
            {
                utils::Logger::error("AOF: could not write " + temp_path);
                return false;
            }

            bool ok = write_all(fd, converted);
            fsync(fd);
            close(fd);

            if (!ok || std::rename(temp_path.c_str(), path.c_str()) != 0)
            {
                utils::Logger::error("AOF: could not replace legacy file " + path);
                unlink(temp_path.c_str());

                return false;
            }

            utils::Logger::info("AOF: converted " + std::to_string(count) +
                                " legacy commands to the readable format");

            return true;
        }

        void fail_writer_locked()
        {
            writer_failed = true;
            writer_running = false;
            stop_requested = true;
            queue.clear();
            queue_cv.notify_all();
        }

        // Dedicated writer thread: drains queued commands, writes them to the
        // AOF file, and applies the configured fsync policy.
        void writer_loop()
        {
            std::unique_lock<std::mutex> lock(queue_mutex);

            while (true)
            {
                if (stop_requested && queue.empty())
                {
                    lock.unlock();

                    bool ok = true;

                    if (aof_fd >= 0)
                    {
                        ok = fsync(aof_fd) == 0;
                    }

                    lock.lock();

                    if (!ok)
                    {
                        utils::Logger::error("AOF: fsync failed during shutdown");
                        fail_writer_locked();
                        return;
                    }

                    synced_seq = std::max(synced_seq, written_seq);
                    writer_running = false;
                    queue_cv.notify_all();
                    return;
                }

                if (queue.empty())
                {
                    if (!stop_requested && sync_mode == "everysec" &&
                        written_seq > synced_seq)
                    {
                        const auto deadline = last_fsync_time + std::chrono::seconds(1);

                        if (std::chrono::steady_clock::now() < deadline)
                        {
                            queue_cv.wait_until(lock, deadline, [] {
                                return stop_requested || !queue.empty();
                            });
                            continue;
                        }

                        // Deadline elapsed with no new writes: fsync what is buffered.
                        lock.unlock();
                        bool ok = (aof_fd >= 0) ? (fsync(aof_fd) == 0) : true;
                        lock.lock();

                        if (!ok)
                        {
                            utils::Logger::error("AOF: fsync failed");
                            fail_writer_locked();
                            return;
                        }

                        last_fsync_time = std::chrono::steady_clock::now();
                        synced_seq = std::max(synced_seq, written_seq);
                        queue_cv.notify_all();
                        continue;
                    }

                    queue_cv.wait(lock, [] {
                        return stop_requested || !queue.empty();
                    });
                    continue;
                }

                // Move the whole pending batch out of the queue so the lock is
                // held only briefly while encoding/writing is in progress.
                std::vector<AofEntry> batch;
                batch.reserve(queue.size());

                while (!queue.empty())
                {
                    batch.push_back(std::move(queue.front()));
                    queue.pop_front();
                }

                const uint64_t batch_max_seq = batch.back().seq;
                std::string combined;
                bool has_writes = false;
                bool has_flush = false;

                for (const AofEntry& entry : batch)
                {
                    if (entry.type == EntryType::Write)
                    {
                        combined += entry.data;
                        has_writes = true;
                    }
                    else
                    {
                        has_flush = true;
                    }
                }

                lock.unlock();

                bool ok = combined.empty() || write_all(aof_fd, combined);
                bool did_sync = false;

                if (ok)
                {
                    if (has_flush || (sync_mode == "always" && has_writes))
                    {
                        did_sync = true;
                    }
                    else if (sync_mode == "everysec" && has_writes &&
                             std::chrono::steady_clock::now() - last_fsync_time >=
                                 std::chrono::seconds(1))
                    {
                        did_sync = true;
                    }

                    if (did_sync)
                    {
                        if (fsync(aof_fd) != 0)
                        {
                            ok = false;
                        }
                        else
                        {
                            last_fsync_time = std::chrono::steady_clock::now();
                        }
                    }
                }

                lock.lock();

                if (!ok)
                {
                    utils::Logger::error("AOF: write failed");
                    fail_writer_locked();
                    return;
                }

                written_seq = std::max(written_seq, batch_max_seq);

                if (did_sync)
                {
                    synced_seq = std::max(synced_seq, written_seq);
                }

                queue_cv.notify_all();
            }
        }

    } // namespace

    void aof_init(const config::Config& cfg)
    {
        // Make sure a previous writer is stopped and flushed before reopening.
        aof_close();

        const std::string& path = cfg.aof_path;

        // Make sure the parent directory exists
        size_t slash = path.find_last_of('/');

        if (slash != std::string::npos)
        {
            std::string dir = path.substr(0, slash);
            mkdir(dir.c_str(), 0755); // ignore if it already exists
        }

        // Upgrade an old RESP-encoded file in place so all future appends
        // use the readable format.
        migrate_legacy_aof(path);

        struct stat st{};
        bool is_new = (stat(path.c_str(), &st) != 0 || st.st_size == 0);

        // Open (or create) the AOF file for appending — never truncate existing data
        int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);

        if (fd < 0)
        {
            utils::Logger::error("AOF: could not open " + path);

            return;
        }

        // Start new files with a short header that explains the format.
        if (is_new)
        {
            write_all(fd, kAofHeader);
            fsync(fd);
        }

        {
            std::lock_guard<std::mutex> lock(queue_mutex);

            aof_fd = fd;
            sync_mode = cfg.aof_sync;
            queue.clear();
            next_seq = 0;
            written_seq = 0;
            synced_seq = 0;
            writer_running = true;
            stop_requested = false;
            writer_failed = false;
            last_fsync_time = std::chrono::steady_clock::now();

            try
            {
                writer_thread = std::thread(writer_loop);
            }
            catch (const std::system_error& e)
            {
                writer_running = false;
                writer_failed = true;
                aof_fd = -1;
                close(fd);
                utils::Logger::error("AOF: could not start writer thread: " +
                                     std::string(e.what()));
                return;
            }
        }

        utils::Logger::info("AOF: opened " + path + " (sync=" + sync_mode + ")");
    }

    bool aof_append(command* cmd)
    {
        if (replaying.load() || cmd == nullptr)
        {
            return false;
        }

        // Encode on the caller thread so the writer only has to copy bytes.
        std::string line = text_encode(cmd);

        std::unique_lock<std::mutex> lock(queue_mutex);

        if (!writer_running || stop_requested || writer_failed)
        {
            return false;
        }

        const uint64_t seq = ++next_seq;
        queue.push_back(AofEntry{EntryType::Write, std::move(line), seq});
        queue_cv.notify_all();

        // always mode: wait for the writer thread to fsync before acknowledging
        // the write to the client.
        if (sync_mode != "always")
        {
            return true;
        }

        queue_cv.wait(lock, [seq] {
            return synced_seq >= seq || writer_failed || !writer_running;
        });

        return !writer_failed && synced_seq >= seq;
    }

    void aof_flush()
    {
        std::unique_lock<std::mutex> lock(queue_mutex);

        if (!writer_running || stop_requested || aof_fd < 0)
        {
            return;
        }

        // Enqueue a barrier behind all pending writes and wait until it has
        // been written and fsynced.
        const uint64_t seq = ++next_seq;
        queue.push_back(AofEntry{EntryType::Flush, std::string(), seq});
        queue_cv.notify_all();

        queue_cv.wait(lock, [seq] {
            return synced_seq >= seq || writer_failed || !writer_running;
        });
    }

    void aof_close()
    {
        std::thread to_join;

        {
            std::lock_guard<std::mutex> lock(queue_mutex);

            if (writer_thread.joinable())
            {
                stop_requested = true;
                queue_cv.notify_all();
                to_join = std::move(writer_thread);
            }
        }

        if (to_join.joinable())
        {
            to_join.join();
        }

        {
            std::lock_guard<std::mutex> lock(queue_mutex);

            if (aof_fd >= 0)
            {
                fsync(aof_fd);
                close(aof_fd);
                aof_fd = -1;
            }

            writer_running = false;
            stop_requested = false;
            queue.clear();
            queue_cv.notify_all();
        }
    }

    void aof_set_replaying(bool replaying_)
    {
        replaying.store(replaying_);
    }

    bool aof_is_replaying()
    {
        return replaying.load();
    }

} // namespace persistence
