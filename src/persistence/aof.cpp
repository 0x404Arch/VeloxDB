#include "persistence/aof.hpp"

#include "protocol/parser.hpp"
#include "utils/logger.hpp"
#include "utils/time_utils.hpp"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace persistence
{

    namespace
    {

        // AOF file descriptor (kept open for the lifetime of the process)
        int aof_fd = -1;

        // fsync policy read from AOF_SYNC: "always", "everysec", or "no"
        std::string sync_mode = "everysec";

        // Last fsync time (ms) — used by the everysec policy
        long long last_fsync_ms = 0;

        // Suppresses aof_append while the AOF is being replayed into the store
        bool replaying = false;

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
                while (pos < buffer.size() &&
                       std::isspace(static_cast<unsigned char>(buffer[pos])))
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

    } // namespace

    void aof_init()
    {
        // Read configuration from the environment
        const char* path_env = std::getenv("AOF_PATH");
        const char* mode_env = std::getenv("AOF_SYNC");

        std::string path = path_env ? path_env : "data/appendonly.aof";
        sync_mode = mode_env ? mode_env : "everysec";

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
        aof_fd = open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);

        if (aof_fd < 0)
        {
            utils::Logger::error("AOF: could not open " + path);

            return;
        }

        // Start new files with a short header that explains the format.
        if (is_new)
        {
            write_all(aof_fd, kAofHeader);
            fsync(aof_fd);
        }

        utils::Logger::info("AOF: opened " + path + " (sync=" + sync_mode + ")");
    }

    void aof_append(command* cmd)
    {
        if (aof_fd < 0 || replaying || cmd == nullptr)
        {
            return;
        }

        // Write one readable line per command to the AOF file
        std::string line = text_encode(cmd);
        write_all(aof_fd, line);

        // always mode: fsync before the write is acknowledged to the client
        if (sync_mode == "always")
        {
            fsync(aof_fd);
        }
        else if (sync_mode == "everysec")
        {
            // Fsync at most once per second
            long long now = utils::currentTimestampMs();

            if (now - last_fsync_ms >= 1000)
            {
                fsync(aof_fd);
                last_fsync_ms = now;
            }
        }
    }

    void aof_flush()
    {
        if (aof_fd < 0)
        {
            return;
        }

        fsync(aof_fd);
    }

    void aof_close()
    {
        if (aof_fd < 0)
        {
            return;
        }

        fsync(aof_fd);
        close(aof_fd);

        aof_fd = -1;
    }

    void aof_set_replaying(bool replaying_)
    {
        replaying = replaying_;
    }

} // namespace persistence
