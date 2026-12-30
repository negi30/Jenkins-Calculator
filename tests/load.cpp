// Sends many different expressions to a running server, to fill its cache.
// Usage: calc_load PORT REQUESTS_PER_THREAD
#include <atomic>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <httplib.h>

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::cerr << "usage: calc_load PORT REQUESTS_PER_THREAD\n";
            return 2;
        }
        const int port = std::stoi(argv[1]);
        const int requests = std::stoi(argv[2]);
        std::atomic<int> failures{0};
        {
            std::vector<std::jthread> threads;
            for (int t = 0; t < 4; ++t) {
                threads.emplace_back([&failures, port, requests, t] {
                    httplib::Client http("127.0.0.1", port);
                    http.set_keep_alive(true);
                    http.set_tcp_nodelay(true);
                    for (int i = 0; i < requests; ++i) {
                        const std::string body = std::to_string(t) + "+" + std::to_string(i);
                        const auto reply = http.Post("/calculate", body, "text/plain");
                        const std::string expected =
                            "{\"result\":" + std::to_string(t + i) + "}";
                        if (!reply || reply->status != 200 || reply->body != expected) {
                            ++failures;
                        }
                    }
                });
            }
        }
        std::cout << 4 * requests << " requests, " << failures << " failed\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
