#include "api/server.h"
#include "agent/runner.h"
#include "schemas/session_context.h"
#include <thread>
#include <atomic>
#include <cstring>
#include <WinSock2.h>
#include <WS2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

namespace industrial_agent {

struct HttpRequest {
    String method;
    String path;
    String body;
    Map<String, String> headers;
};

struct HttpResponse {
    int status_code = 200;
    String status_message = "OK";
    Map<String, String> headers;
    String body;

    String to_raw() const;
};

static HttpRequest parse_http_request(const String& raw);

static HttpResponse handle_chat(const HttpRequest& req);
static HttpResponse handle_healthz(const HttpRequest& req);
static HttpResponse handle_not_found();

static String generate_request_id() {
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    ss << "req_" << timestamp << "_" << std::hash<std::thread::id>{}(std::this_thread::get_id()) % 10000;
    return ss.str();
}

String HttpResponse::to_raw() const {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status_code << " " << status_message << "\r\n";
    for (const auto& [k, v] : headers) {
        oss << k << ": " << v << "\r\n";
    }
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "\r\n";
    oss << body;
    return oss.str();
}

HttpRequest parse_http_request(const String& raw) {
    HttpRequest req;
    std::istringstream iss(raw);
    String line;

    if (std::getline(iss, line)) {
        std::istringstream line_ss(line);
        line_ss >> req.method >> req.path;
    }

    while (std::getline(iss, line) && line != "\r") {
        size_t colon = line.find(':');
        if (colon != String::npos) {
            String key = line.substr(0, colon);
            String value = line.substr(colon + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            value.erase(value.find_last_of(" \t\r\n") + 1);
            req.headers[key] = value;
        }
    }

    if (req.method == "POST" && req.headers.count("Content-Length")) {
        int content_length = std::stoi(req.headers["Content-Length"]);
        req.body.resize(content_length);
        iss.read(&req.body[0], content_length);
    }

    return req;
}

static HttpResponse handle_chat(const HttpRequest& req) {
    HttpResponse resp;
    resp.headers["Content-Type"] = "application/json";

    if (req.method != "POST") {
        resp.status_code = 405;
        resp.status_message = "Method Not Allowed";
        resp.body = "{\"error\":\"method_not_allowed\",\"message\":\"Only POST is supported\"}";
        return resp;
    }

    try {
        auto json = nlohmann::json::parse(req.body);

        String message = json.contains("message") ? json["message"].get<std::string>() : "";
        String session_id = json.contains("session_id") ? json["session_id"].get<std::string>() : "default";

        Optional<SessionContext> context;
        if (json.contains("context") && !json["context"].is_null()) {
            context = SessionContext::from_json(json["context"]);
        }

        String request_id = generate_request_id();

        ChatResponse chat_resp = run_agent_turn(message, session_id, context, request_id);

        resp.body = chat_resp.to_json().dump();

    } catch (const std::exception& e) {
        resp.status_code = 500;
        resp.status_message = "Internal Server Error";
        resp.body = "{\"error\":\"internal_error\",\"message\":\"" + String(e.what()) + "\"}";
    }

    return resp;
}

static HttpResponse handle_healthz(const HttpRequest& req) {
    (void)req;
    HttpResponse resp;
    resp.status_code = 200;
    resp.status_message = "OK";
    resp.headers["Content-Type"] = "application/json";
    resp.body = "{\"status\":\"healthy\"}";
    return resp;
}

static HttpResponse handle_not_found() {
    HttpResponse resp;
    resp.status_code = 404;
    resp.status_message = "Not Found";
    resp.headers["Content-Type"] = "application/json";
    resp.body = "{\"error\":\"not_found\",\"message\":\"Endpoint not found\"}";
    return resp;
}

struct ApiServer::Impl {
    SOCKET server_socket = INVALID_SOCKET;
    int port;
    std::atomic<bool> running{false};
    std::thread accept_thread;

    Impl(int p) : port(p) {}

    ~Impl() {
        stop();
    }

    void stop() {
        running = false;
        if (server_socket != INVALID_SOCKET) {
            closesocket(server_socket);
            server_socket = INVALID_SOCKET;
        }
        if (accept_thread.joinable()) {
            accept_thread.join();
        }
    }

    void handle_client(SOCKET client_socket) {
        char buffer[8192];
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received <= 0) {
            closesocket(client_socket);
            return;
        }

        buffer[bytes_received] = '\0';
        String request_raw(buffer);

        HttpRequest req = parse_http_request(request_raw);

        HttpResponse resp;
        if (req.path == "/chat" || req.path == "/api/chat") {
            resp = handle_chat(req);
        } else if (req.path == "/healthz" || req.path == "/health") {
            resp = handle_healthz(req);
        } else {
            resp = handle_not_found();
        }

        String response_raw = resp.to_raw();
        send(client_socket, response_raw.c_str(), static_cast<int>(response_raw.size()), 0);

        closesocket(client_socket);
    }

    void run() {
        WSADATA wsa_data;
        WSAStartup(MAKEWORD(2, 2), &wsa_data);

        server_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (server_socket == INVALID_SOCKET) {
            throw std::runtime_error("Failed to create socket");
        }

        sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(static_cast<u_short>(port));

        if (bind(server_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
            closesocket(server_socket);
            throw std::runtime_error("Failed to bind socket");
        }

        if (listen(server_socket, 10) == SOCKET_ERROR) {
            closesocket(server_socket);
            throw std::runtime_error("Failed to listen");
        }

        running = true;

        while (running) {
            SOCKET client_socket = accept(server_socket, nullptr, nullptr);
            if (client_socket == INVALID_SOCKET) {
                if (running) {
                    continue;
                }
                break;
            }

            std::thread([this, client_socket]() {
                handle_client(client_socket);
            }).detach();
        }

        WSACleanup();
    }
};

ApiServer::ApiServer(const String& host, int port) : pImpl_(new Impl(port)) {
    (void)host;
}

ApiServer::~ApiServer() = default;

void ApiServer::start() {
    pImpl_->accept_thread = std::thread([this]() {
        pImpl_->run();
    });
}

void ApiServer::stop() {
    pImpl_->stop();
}

}
