#include "cli.h"
#include "core/config.h"
#include <iostream>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    try {
        auto& settings = industrial_agent::get_settings();
        std::cout << "Industrial Agent C++ Starting...\n";
        std::cout << "Config loaded.\n";
    } catch (const std::exception& e) {
        std::cerr << "配置加载失败: " << e.what() << "\n";
        return 1;
    }

    industrial_agent::run_cli();

    return 0;
}
