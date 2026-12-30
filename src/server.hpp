#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include <httplib.h>

#include "config.hpp"
#include "result_cache.hpp"

namespace calc {

// Connects the calculator and its cache to HTTP routes. The routes point back
// to this object, so it must outlive the server it is attached to.
class App {
public:
    explicit App(const Config& config)
        : version_(config.version), cache_(config.cache_bytes) {}
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void attach(httplib::Server& server);

private:
    void calculate(const std::string& expression, httplib::Response& response);
    [[nodiscard]] std::string stats_json() const;

    const std::string version_;
    ResultCache cache_;
    std::atomic<std::uint64_t> calculations_{0};
    std::atomic<std::uint64_t> errors_{0};
};

}  // namespace calc
