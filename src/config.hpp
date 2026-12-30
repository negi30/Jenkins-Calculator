#pragma once

#include <cstddef>
#include <string>

namespace calc {

struct Config {
    int port = 8080;
    std::size_t cache_bytes = 8 * 1024 * 1024;
    std::string version = "dev";
};

// Reads PORT, CACHE_BYTES and APP_VERSION. Throws std::invalid_argument on a
// bad value, so a mistake stops startup instead of being silently ignored.
[[nodiscard]] Config load_config();

}  // namespace calc
