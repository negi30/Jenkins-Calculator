#include "config.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace calc {
namespace {

std::uint64_t read_number(const char* name, std::uint64_t fallback,
                          std::uint64_t min, std::uint64_t max) {
    const char* const raw = std::getenv(name);
    if (raw == nullptr) {
        return fallback;
    }
    const std::string_view text(raw);
    std::uint64_t value = 0;
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() ||
        value < min || value > max) {
        throw std::invalid_argument(std::string(name) + " must be a whole number from " +
                                    std::to_string(min) + " to " + std::to_string(max));
    }
    return value;
}

bool is_version_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_';
}

}  // namespace

Config load_config() {
    constexpr std::uint64_t kMaxCacheBytes = 64 * 1024 * 1024;
    Config config;
    config.port = static_cast<int>(
        read_number("PORT", static_cast<std::uint64_t>(config.port), 1, 65535));
    config.cache_bytes = static_cast<std::size_t>(
        read_number("CACHE_BYTES", config.cache_bytes, 0, kMaxCacheBytes));
    if (const char* const version = std::getenv("APP_VERSION"); version != nullptr) {
        config.version = version;
    }
    // The version goes straight into JSON, so only allow characters safe there.
    if (config.version.empty() || config.version.size() > 64 ||
        !std::all_of(config.version.begin(), config.version.end(), is_version_char)) {
        throw std::invalid_argument(
            "APP_VERSION must be 1 to 64 letters, digits, dots, dashes or underscores");
    }
    return config;
}

}  // namespace calc
