#include "config/config.hpp"

#include "utils/logger.hpp"
#include "utils/string_utils.hpp"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <string>

namespace config
{

    namespace
    {

        std::string env_string(const char* name, const std::string& fallback)
        {
            const char* value = std::getenv(name);

            if (value == nullptr || value[0] == '\0')
            {
                return fallback;
            }

            return std::string(value);
        }

        // Parse an integer environment variable, validating it against
        // [min, max]. Invalid values warn and fall back to the default.
        int env_int(const char* name, int fallback, int min, int max)
        {
            const char* raw = std::getenv(name);

            if (raw == nullptr)
            {
                return fallback;
            }

            const std::string value = utils::trim(raw);

            if (value.empty())
            {
                return fallback;
            }

            errno = 0;
            char* end = nullptr;
            const long parsed = std::strtol(value.c_str(), &end, 10);

            if (errno != 0 || end == value.c_str() || *end != '\0' || parsed < min || parsed > max)
            {
                utils::Logger::warning(std::string("Config: invalid ") + name + "='" + value +
                                       "', using " + std::to_string(fallback));
                return fallback;
            }

            return static_cast<int>(parsed);
        }

    } // namespace

    Config load()
    {
        Config cfg;

        cfg.port = env_int("PORT", cfg.port, 1, 65535);
        cfg.shards = env_int("SHARDS", cfg.shards, 1, 1024);
        cfg.ttl_scan_interval_ms =
            env_int("TTL_SCAN_INTERVAL_MS", cfg.ttl_scan_interval_ms, 1, 86400000);
        cfg.rdb_path = env_string("RDB_PATH", cfg.rdb_path);
        cfg.rdb_interval = env_int("RDB_INTERVAL", cfg.rdb_interval, 1, INT_MAX);
        cfg.aof_path = env_string("AOF_PATH", cfg.aof_path);

        cfg.aof_sync = utils::toLower(utils::trim(env_string("AOF_SYNC", cfg.aof_sync)));

        if (cfg.aof_sync != "always" && cfg.aof_sync != "everysec" && cfg.aof_sync != "no")
        {
            utils::Logger::warning("Config: invalid AOF_SYNC='" + cfg.aof_sync +
                                   "', using everysec");
            cfg.aof_sync = "everysec";
        }

        return cfg;
    }

} // namespace config
