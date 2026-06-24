#include "api/server.h"
#include "core/config.h"
#include <iostream>
#include <thread>
#include <csignal>

static bool g_running = true;

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    try {
        auto& settings = industrial_agent::get_settings();
        std::cout << "Industrial Agent API Server Starting...\n";
        std::cout << "Listening on http://0.0.0.0:8080\n";

        industrial_agent::ApiServer server("0.0.0.0", 8080);
        server.start();

        std::cout << "Server started. Press Ctrl+C to stop.\n";

        while (g_running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

    } catch (const std::exception& e) {
        std::cerr << "Server error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
