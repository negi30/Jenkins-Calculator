#include "server.hpp"

#include <exception>
#include <iostream>
#include <string_view>

#include "calculator.hpp"
#include "page.hpp"

namespace calc {
namespace {

constexpr const char* kJson = "application/json";
constexpr std::size_t kMaxBodyBytes = 1024;

// Messages are fixed text from our own code, never user input, so they need no
// JSON escaping.
std::string error_json(std::string_view message) {
    return "{\"error\":\"" + std::string(message) + "\"}";
}

// Request paths are untrusted: control characters could forge log lines.
std::string log_safe(std::string_view text) {
    std::string safe(text.substr(0, 200));
    for (char& c : safe) {
        if (c < 0x20 || c > 0x7e) {
            c = '?';
        }
    }
    return safe;
}

}  // namespace

void App::attach(httplib::Server& server) {
    server.set_payload_max_length(kMaxBodyBytes);
    server.set_tcp_nodelay(true);  // send small replies at once, not after ~40 ms
    server.set_read_timeout(5);
    server.set_write_timeout(5);
    server.set_keep_alive_timeout(2);  // short, so shutdown is quick
    server.set_default_headers({{"X-Content-Type-Options", "nosniff"}});

    server.Get("/", [](const httplib::Request&, httplib::Response& response) {
        response.set_content(kPage, "text/html; charset=utf-8");
    });
    server.Get("/health", [](const httplib::Request&, httplib::Response& response) {
        response.set_content("ok", "text/plain");
    });
    server.Get("/version", [this](const httplib::Request&, httplib::Response& response) {
        response.set_content("{\"version\":\"" + version_ + "\"}", kJson);
    });
    server.Get("/stats", [this](const httplib::Request&, httplib::Response& response) {
        response.set_content(stats_json(), kJson);
    });
    server.Post("/calculate", [this](const httplib::Request& request,
                                     httplib::Response& response) {
        calculate(request.body, response);
    });
    // In a URL, "+" means a space, so callers must encode it as %2B.
    server.Get("/calculate", [this](const httplib::Request& request,
                                    httplib::Response& response) {
        if (!request.has_param("expr")) {
            ++errors_;
            response.status = 400;
            response.set_content(error_json("missing expr parameter"), kJson);
            return;
        }
        calculate(request.get_param_value("expr"), response);
    });

    // An unexpected bug becomes a 500 and a log line, not a crash. Details stay
    // in the log so that internals are not shown to callers.
    server.set_exception_handler([](const httplib::Request&, httplib::Response& response,
                                    std::exception_ptr error) {
        try {
            std::rethrow_exception(error);
        } catch (const std::exception& e) {
            std::cerr << "error: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "error: unknown exception" << std::endl;
        }
        response.status = 500;
        response.set_content(error_json("internal error"), kJson);
    });
    server.set_logger([](const httplib::Request& request,
                         const httplib::Response& response) {
        if (request.path == "/health") {
            return;  // Kubernetes calls this every few seconds
        }
        // One string per write keeps lines from different threads apart.
        std::cout << log_safe(request.method) + " " + log_safe(request.path) + " " +
                         std::to_string(response.status) + "\n"
                  << std::flush;
    });
}

void App::calculate(const std::string& expression, httplib::Response& response) {
    ++calculations_;
    try {
        std::optional<double> result = cache_.get(expression);
        if (!result) {
            result = evaluate(expression);
            cache_.put(expression, *result);
        }
        response.set_content("{\"result\":" + format_number(*result) + "}", kJson);
    } catch (const CalcError& error) {
        ++errors_;
        response.status = 400;
        response.set_content("{\"error\":\"" + std::string(error.what()) +
                                 "\",\"position\":" + std::to_string(error.position()) + "}",
                             kJson);
    }
}

std::string App::stats_json() const {
    const ResultCache::Stats cache = cache_.stats();
    return "{\"calculations\":" + std::to_string(calculations_.load()) +
           ",\"errors\":" + std::to_string(errors_.load()) +
           ",\"cache\":{\"bytes\":" + std::to_string(cache.bytes) +
           ",\"limit_bytes\":" + std::to_string(cache.limit_bytes) +
           ",\"items\":" + std::to_string(cache.items) +
           ",\"hits\":" + std::to_string(cache.hits) +
           ",\"misses\":" + std::to_string(cache.misses) +
           ",\"evictions\":" + std::to_string(cache.evictions) + "}}";
}

}  // namespace calc
