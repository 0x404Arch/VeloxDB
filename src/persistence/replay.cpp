#include "persistence/replay.hpp"

#include "commands/registry.hpp"
#include "persistence/aof.hpp"
#include "protocol/parser.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"
#include "utils/string_utils.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace persistence
{

    namespace
    {

        // AOF file location (defaults to data/appendonly.aof)
        const char* aof_path()
        {
            const char* env = std::getenv("AOF_PATH");
            return env ? env : "data/appendonly.aof";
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

        // Decode one backslash escape. `pos` points just past the backslash.
        bool parse_escape(const std::string& line, size_t& pos, std::string& out)
        {
            if (pos >= line.size())
            {
                return false;
            }

            char c = line[pos++];

            switch (c)
            {
            case '\\':
                out += '\\';
                return true;
            case '"':
                out += '"';
                return true;
            case 'n':
                out += '\n';
                return true;
            case 'r':
                out += '\r';
                return true;
            case 't':
                out += '\t';
                return true;
            case 'x':
            {
                if (pos + 1 >= line.size())
                {
                    return false;
                }

                int hi = hex_value(line[pos]);
                int lo = hex_value(line[pos + 1]);

                if (hi < 0 || lo < 0)
                {
                    return false;
                }

                out += static_cast<char>((hi << 4) | lo);
                pos += 2;

                return true;
            }
            default:
                // Unknown escape: keep the escaped character literally.
                out += c;
                return true;
            }
        }

        // Split one readable AOF line into command + arguments.
        // Arguments may be bare (SET key value) or double-quoted when they
        // contain spaces, quotes, backslashes, or control characters.
        bool tokenize_line(const std::string& line,
                           std::vector<std::string>& tokens,
                           std::string& err)
        {
            size_t pos = 0;

            while (pos < line.size())
            {
                while (pos < line.size() &&
                       std::isspace(static_cast<unsigned char>(line[pos])))
                {
                    pos++;
                }

                if (pos >= line.size())
                {
                    break;
                }

                std::string token;

                if (line[pos] == '"')
                {
                    pos++;
                    bool closed = false;

                    while (pos < line.size())
                    {
                        char c = line[pos++];

                        if (c == '"')
                        {
                            closed = true;
                            break;
                        }

                        if (c == '\\')
                        {
                            if (!parse_escape(line, pos, token))
                            {
                                err = "invalid escape sequence";
                                return false;
                            }
                        }
                        else
                        {
                            token += c;
                        }
                    }

                    if (!closed)
                    {
                        err = "unterminated quoted argument";
                        return false;
                    }
                }
                else
                {
                    while (pos < line.size() &&
                           !std::isspace(static_cast<unsigned char>(line[pos])))
                    {
                        char c = line[pos++];

                        if (c == '\\')
                        {
                            if (!parse_escape(line, pos, token))
                            {
                                err = "invalid escape sequence";
                                return false;
                            }
                        }
                        else
                        {
                            token += c;
                        }
                    }
                }

                tokens.push_back(std::move(token));
            }

            return true;
        }

        void apply_command(store* s, command* cmd, long long& count)
        {
            handle_command(s, std::pair<command*, std::string>{cmd, cmd->name});
            delete cmd;
            count++;
        }

    } // namespace

    void aof_replay(store* s)
    {
        const char* path = aof_path();

        // Open the AOF file for reading
        FILE* f = std::fopen(path, "rb");

        if (!f)
        {
            // No AOF file yet — nothing to recover on first run
            utils::Logger::info("AOF: no file to replay (" + std::string(path) + ")");
            return;
        }

        // Read the entire AOF file into memory
        std::string buffer;
        char temp[4096];
        size_t n = 0;

        while ((n = std::fread(temp, 1, sizeof(temp), f)) > 0)
        {
            buffer.append(temp, n);
        }

        std::fclose(f);

        if (buffer.empty())
        {
            utils::Logger::info("AOF: empty file, nothing to replay");
            return;
        }

        // Mark replay mode so aof_append does not re-log recovered commands
        aof_set_replaying(true);

        size_t pos = 0;
        long long count = 0;
        long long line_no = 1;

        // Replay either the readable text format or a legacy RESP file.
        // Supporting both also makes an in-progress migration safe.
        while (pos < buffer.size())
        {
            // Skip blank lines and whitespace between commands
            while (pos < buffer.size())
            {
                char c = buffer[pos];

                if (c != '\n' && c != '\r' && c != ' ' && c != '\t')
                {
                    break;
                }

                if (c == '\n')
                {
                    line_no++;
                }

                pos++;
            }

            if (pos >= buffer.size())
            {
                break;
            }

            // Legacy RESP command: *<n>\r\n$<len>\r\n...
            if (buffer[pos] == '*')
            {
                auto [cmd, err] = parser(buffer, pos);

                if (cmd == nullptr)
                {
                    if (!err.empty())
                    {
                        utils::Logger::warning("AOF: replay error at byte " +
                                               std::to_string(pos) + ": " + err);
                    }
                    break;
                }

                apply_command(s, cmd, count);
                continue;
            }

            // Readable format: one command per line
            size_t end = buffer.find('\n', pos);

            if (end == std::string::npos)
            {
                end = buffer.size();
            }

            std::string line = buffer.substr(pos, end - pos);
            pos = (end < buffer.size()) ? end + 1 : buffer.size();

            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }

            size_t first = line.find_first_not_of(" \t");

            if (first == std::string::npos || line[first] == '#')
            {
                line_no++;
                continue;
            }

            std::vector<std::string> tokens;
            std::string err;

            if (!tokenize_line(line, tokens, err))
            {
                utils::Logger::warning("AOF: replay error on line " +
                                       std::to_string(line_no) + ": " + err);
                break;
            }

            if (tokens.empty())
            {
                line_no++;
                continue;
            }

            std::string name = utils::toUpper(tokens.front());
            std::vector<std::string> args(tokens.begin() + 1, tokens.end());

            command* cmd = new command{name, std::move(args)};
            apply_command(s, cmd, count);

            line_no++;
        }

        aof_set_replaying(false);

        utils::Logger::info("AOF: replayed " + std::to_string(count) + " commands from " +
                            std::string(path));
    }

} // namespace persistence
