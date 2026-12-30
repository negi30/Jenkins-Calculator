#include <atomic>
#include <csignal>
#include <exception>
#include <iostream>
#include <thread>

#include <pthread.h>
#include <unistd.h>

#include "server.hpp"

namespace {

int run() {
    const calc::Config config = calc::load_config();

    // Block the stop signals before any thread starts, so that only the watcher
    // below receives them. Stopping the server isn't safe in a signal handler.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);  // sent by Kubernetes and docker stop
    sigaddset(&signals, SIGINT);   // Ctrl+C
    if (pthread_sigmask(SIG_BLOCK, &signals, nullptr) != 0) {
        std::cerr << "could not set up signal handling" << std::endl;
        return 1;
    }

    // Declared before the server so that it is destroyed after it.
    calc::App app(config);
    httplib::Server server;
    app.attach(server);

    if (!server.bind_to_port("0.0.0.0", config.port)) {
        std::cerr << "could not listen on port " << config.port << std::endl;
        return 1;
    }
    std::cout << "version " << config.version << " listening on port " << config.port
              << std::endl;

    std::atomic<bool> finished{false};
    std::jthread watcher([&] {
        int signal = 0;
        sigwait(&signals, &signal);
        if (!finished) {
            server.wait_until_ready();
            server.stop();  // refuse new connections; open requests finish
        }
    });

    const bool clean = server.listen_after_bind();
    finished = true;
    kill(getpid(), SIGTERM);  // wakes the watcher if the server stopped by itself
    watcher.join();
    std::cout << "stopped" << std::endl;
    return clean ? 0 : 1;
}

}  // namespace

int main() {
    try {
        return run();
    } catch (const std::exception& error) {
        std::cerr << "startup failed: " << error.what() << std::endl;
        return 2;
    }
}
