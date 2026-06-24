#include "cli.h"
#include "agent/runner.h"
#include "schemas/session_context.h"
#include <iostream>
#include <sstream>
#include <iomanip>

namespace industrial_agent {

static String generate_request_id() {
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    ss << "req_" << timestamp;
    return ss.str();
}

static String get_current_session_id() {
    return "cli_session";
}

static void print_response(const ChatResponse& resp) {
    std::cout << "\n========================================\n";
    std::cout << "请求ID: " << resp.request_id << "\n";
    std::cout << "会话ID: " << resp.session_id << "\n";
    std::cout << "----------------------------------------\n";

    if (resp.execution_steps.size() > 0) {
        std::cout << "执行步骤:\n";
        for (const auto& step : resp.execution_steps) {
            std::cout << "  [" << step.step << "] " << step.phase << ": " << step.description << "\n";
        }
        std::cout << "----------------------------------------\n";
    }

    if (resp.error.has_value()) {
        std::cout << "错误: " << *resp.error << "\n";
        std::cout << "----------------------------------------\n";
    }

    std::cout << "回答:\n" << resp.answer << "\n";
    std::cout << "========================================\n";
}

void run_cli() {
    std::cout << "=== Industrial Agent CLI ===\n";
    std::cout << "输入消息进行对话，输入 'quit' 或 'exit' 退出\n\n";

    String session_id = get_current_session_id();
    String line;

    while (true) {
        std::cout << "User> ";
        if (!std::getline(std::cin, line)) {
            break;
        }

        line.erase(line.find_last_not_of(" \t\r\n") + 1);
        line.erase(0, line.find_first_not_of(" \t\r\n"));

        if (line.empty()) {
            continue;
        }

        if (line == "quit" || line == "exit" || line == "q") {
            std::cout << "再见!\n";
            break;
        }

        if (line == "clear") {
            session_id = generate_request_id();
            std::cout << "会话已重置\n\n";
            continue;
        }

        try {
            String request_id = generate_request_id();
            Optional<SessionContext> context;

            ChatResponse resp = run_agent_turn(line, session_id, context, request_id);
            print_response(resp);
            std::cout << "\n";

        } catch (const std::exception& e) {
            std::cerr << "执行出错: " << e.what() << "\n\n";
        }
    }
}

}
