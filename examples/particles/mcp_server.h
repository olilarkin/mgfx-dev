#pragma once

#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <functional>
#include <map>
#include <iostream>
#include <sstream>
#include <cstdio>
#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif

// Thin portability layer over POSIX fds/sockets and their Windows equivalents
namespace mcp_compat {
#ifdef _WIN32
using Socket = SOCKET;
using SockLen = int;
inline const Socket kInvalidSocket = INVALID_SOCKET;
constexpr int kShutdownBoth = SD_BOTH;
inline bool initSockets() { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }
inline void cleanupSockets() { WSACleanup(); }
inline void closeSocket(Socket s) { closesocket(s); }
inline long sockRead(Socket s, char* buf, size_t n) { return recv(s, buf, static_cast<int>(n), 0); }
inline long sockWrite(Socket s, const char* buf, size_t n) { return send(s, buf, static_cast<int>(n), 0); }
inline int stdoutFd() { return _fileno(stdout); }
inline int stderrFd() { return _fileno(stderr); }
inline int dupFd(int fd) { return _dup(fd); }
inline void dup2Fd(int from, int to) { _dup2(from, to); }
inline void closeFd(int fd) { _close(fd); }
inline long writeFd(int fd, const char* buf, size_t n) { return _write(fd, buf, static_cast<unsigned>(n)); }
// Content-Length framing counts raw bytes, so disable CRLF translation
inline void setBinaryStdio(int outFd) { _setmode(_fileno(stdin), _O_BINARY); _setmode(outFd, _O_BINARY); }
#else
using Socket = int;
using SockLen = socklen_t;
constexpr Socket kInvalidSocket = -1;
constexpr int kShutdownBoth = SHUT_RDWR;
inline bool initSockets() { return true; }
inline void cleanupSockets() {}
inline void closeSocket(Socket s) { close(s); }
inline long sockRead(Socket s, char* buf, size_t n) { return read(s, buf, n); }
inline long sockWrite(Socket s, const char* buf, size_t n) { return write(s, buf, n); }
inline int stdoutFd() { return STDOUT_FILENO; }
inline int stderrFd() { return STDERR_FILENO; }
inline int dupFd(int fd) { return dup(fd); }
inline void dup2Fd(int from, int to) { dup2(from, to); }
inline void closeFd(int fd) { close(fd); }
inline long writeFd(int fd, const char* buf, size_t n) { return write(fd, buf, n); }
inline void setBinaryStdio(int) {}
#endif
} // namespace mcp_compat

// Minimal MCP server supporting stdio and HTTP transports
class McpServer {
public:
    struct Tool {
        std::string name;
        std::string description;
        std::string inputSchema;
        std::function<std::string(const std::string& argsJson)> handler;
    };

    enum class Transport { Stdio, Http };

    explicit McpServer(Transport transport = Transport::Stdio, int port = 0)
        : transport_(transport), port_(port)
    {
        if (transport_ == Transport::Stdio) {
            mcpOutFd_ = mcp_compat::dupFd(mcp_compat::stdoutFd());
            mcp_compat::dup2Fd(mcp_compat::stderrFd(), mcp_compat::stdoutFd());
            mcp_compat::setBinaryStdio(mcpOutFd_);
        }
    }

    ~McpServer() {
        stop();
        if (mcpOutFd_ >= 0) mcp_compat::closeFd(mcpOutFd_);
        if (listenFd_ != mcp_compat::kInvalidSocket) mcp_compat::closeSocket(listenFd_);
        if (socketsInitialized_) mcp_compat::cleanupSockets();
    }

    void addTool(const std::string& name, const std::string& description,
                 const std::string& inputSchema,
                 std::function<std::string(const std::string&)> handler) {
        tools_[name] = {name, description, inputSchema, std::move(handler)};
    }

    void start() {
        running_ = true;
        if (transport_ == Transport::Stdio) {
            thread_ = std::thread([this]() { stdioLoop(); });
        } else {
            if (!startHttpListener()) {
                std::cerr << "Failed to start HTTP server on port " << port_ << "\n";
                return;
            }
            thread_ = std::thread([this]() { httpLoop(); });
        }
    }

    void stop() {
        running_ = false;
        if (listenFd_ != mcp_compat::kInvalidSocket) {
            shutdown(listenFd_, mcp_compat::kShutdownBoth);
            mcp_compat::closeSocket(listenFd_);
            listenFd_ = mcp_compat::kInvalidSocket;
        }
        if (thread_.joinable()) thread_.detach();
    }

    int port() const { return port_; }
    Transport transport() const { return transport_; }

private:
    Transport transport_;
    int port_ = 0;
    int mcpOutFd_ = -1;
    mcp_compat::Socket listenFd_ = mcp_compat::kInvalidSocket;
    bool socketsInitialized_ = false;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::mutex writeMutex_;
    std::map<std::string, Tool> tools_;

    // =========================================================================
    // Stdio transport
    // =========================================================================

    void stdioLoop() {
        while (running_) {
            std::string line;
            int contentLength = 0;
            while (std::getline(std::cin, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) break;
                if (line.rfind("Content-Length: ", 0) == 0)
                    contentLength = std::stoi(line.substr(16));
            }
            if (contentLength <= 0 || !running_ || std::cin.eof()) break;
            std::string body(static_cast<size_t>(contentLength), '\0');
            std::cin.read(body.data(), contentLength);
            if (std::cin.gcount() != contentLength) break;

            auto [response, isNotification] = processMessage(body);
            if (!isNotification) {
                std::lock_guard<std::mutex> lock(writeMutex_);
                std::string header = "Content-Length: " + std::to_string(response.size()) + "\r\n\r\n";
                auto w = mcp_compat::writeFd(mcpOutFd_, header.data(), header.size());
                w += mcp_compat::writeFd(mcpOutFd_, response.data(), response.size());
                (void)w;
            }
        }
    }

    // =========================================================================
    // HTTP transport
    // =========================================================================

    bool startHttpListener() {
        if (!socketsInitialized_) {
            if (!mcp_compat::initSockets()) return false;
            socketsInitialized_ = true;
        }
        listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd_ == mcp_compat::kInvalidSocket) return false;

        int opt = 1;
        setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(static_cast<uint16_t>(port_));

        if (bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) return false;

        // Get actual port if 0 was requested
        mcp_compat::SockLen len = sizeof(addr);
        getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len);
        port_ = ntohs(addr.sin_port);

        if (listen(listenFd_, 8) < 0) return false;
        return true;
    }

    void httpLoop() {
        while (running_) {
            mcp_compat::Socket clientFd = accept(listenFd_, nullptr, nullptr);
            if (clientFd == mcp_compat::kInvalidSocket) break;

            // Handle each connection in a detached thread
            std::thread([this, clientFd]() {
                handleHttpConnection(clientFd);
                mcp_compat::closeSocket(clientFd);
            }).detach();
        }
    }

    void handleHttpConnection(mcp_compat::Socket fd) {
        // Read full HTTP request
        std::string raw;
        char buf[4096];
        while (true) {
            auto n = mcp_compat::sockRead(fd, buf, sizeof(buf));
            if (n <= 0) return;
            raw.append(buf, static_cast<size_t>(n));
            // Check if we have the full request
            auto headerEnd = raw.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                // Find Content-Length
                int cl = 0;
                auto clPos = raw.find("Content-Length: ");
                if (clPos == std::string::npos) clPos = raw.find("content-length: ");
                if (clPos != std::string::npos) {
                    cl = std::stoi(raw.substr(clPos + 16));
                }
                size_t bodyStart = headerEnd + 4;
                // Read remaining body if needed
                while (raw.size() - bodyStart < static_cast<size_t>(cl)) {
                    n = mcp_compat::sockRead(fd, buf, sizeof(buf));
                    if (n <= 0) return;
                    raw.append(buf, static_cast<size_t>(n));
                }
                break;
            }
        }

        // Parse method and path
        auto firstLine = raw.substr(0, raw.find("\r\n"));
        bool isPost = firstLine.rfind("POST", 0) == 0;
        bool isGet = firstLine.rfind("GET", 0) == 0;
        bool isOptions = firstLine.rfind("OPTIONS", 0) == 0;

        // CORS preflight
        if (isOptions) {
            sendHttp(fd, 204, "", "");
            return;
        }

        // Health check
        if (isGet) {
            sendHttp(fd, 200, "application/json",
                     R"({"status":"ok","server":"particle-shapes"})");
            return;
        }

        if (!isPost) {
            sendHttp(fd, 405, "text/plain", "Method not allowed");
            return;
        }

        // Extract JSON body
        auto headerEnd = raw.find("\r\n\r\n");
        std::string body = raw.substr(headerEnd + 4);

        auto [response, isNotification] = processMessage(body);

        if (isNotification) {
            sendHttp(fd, 204, "", "");
        } else {
            sendHttp(fd, 200, "application/json", response);
        }
    }

    void sendHttp(mcp_compat::Socket fd, int status, const std::string& contentType, const std::string& body) {
        std::string statusText;
        switch (status) {
            case 200: statusText = "OK"; break;
            case 204: statusText = "No Content"; break;
            case 405: statusText = "Method Not Allowed"; break;
            default: statusText = "Error"; break;
        }

        std::ostringstream resp;
        resp << "HTTP/1.1 " << status << " " << statusText << "\r\n";
        resp << "Access-Control-Allow-Origin: *\r\n";
        resp << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
        resp << "Access-Control-Allow-Headers: Content-Type\r\n";
        if (!body.empty()) {
            resp << "Content-Type: " << contentType << "\r\n";
            resp << "Content-Length: " << body.size() << "\r\n";
        }
        resp << "\r\n" << body;

        std::string out = resp.str();
        auto w = mcp_compat::sockWrite(fd, out.data(), out.size());
        (void)w;
    }

    // =========================================================================
    // MCP protocol (shared by both transports)
    // =========================================================================

    struct MessageResult {
        std::string response;
        bool isNotification;
    };

    MessageResult processMessage(const std::string& json) {
        auto method = extractString(json, "method");
        auto id = extractRaw(json, "id");

        if (method == "initialize") {
            return {makeResponse(id, R"({
                "protocolVersion": "2024-11-05",
                "capabilities": { "tools": {} },
                "serverInfo": { "name": "particle-shapes", "version": "1.0.0" }
            })"), false};
        }
        if (method.rfind("notifications/", 0) == 0) {
            return {"", true};
        }
        if (method == "tools/list") {
            std::string toolsJson = "[";
            bool first = true;
            for (const auto& [name, tool] : tools_) {
                if (!first) toolsJson += ",";
                first = false;
                toolsJson += "{\"name\":" + quote(tool.name)
                          + ",\"description\":" + quote(tool.description)
                          + ",\"inputSchema\":" + tool.inputSchema + "}";
            }
            toolsJson += "]";
            return {makeResponse(id, "{\"tools\":" + toolsJson + "}"), false};
        }
        if (method == "tools/call") {
            auto params = extractObject(json, "params");
            auto toolName = extractString(params, "name");
            auto arguments = extractObject(params, "arguments");

            auto it = tools_.find(toolName);
            if (it == tools_.end()) {
                return {makeError(id, -32602, "Unknown tool: " + toolName), false};
            }
            std::string result = it->second.handler(arguments);
            return {makeResponse(id, "{\"content\":[{\"type\":\"text\",\"text\":" + quote(result) + "}]}"), false};
        }
        if (method == "ping") {
            return {makeResponse(id, "{}"), false};
        }
        return {makeError(id, -32601, "Method not found: " + method), false};
    }

    std::string makeResponse(const std::string& id, const std::string& result) {
        return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":" + result + "}";
    }

    std::string makeError(const std::string& id, int code, const std::string& message) {
        return "{\"jsonrpc\":\"2.0\",\"id\":" + id
             + ",\"error\":{\"code\":" + std::to_string(code)
             + ",\"message\":" + quote(message) + "}}";
    }

    // =========================================================================
    // JSON helpers (public for tool handlers)
    // =========================================================================
public:
    static std::string quote(const std::string& s) {
        std::string out = "\"";
        for (char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default: out += c;
            }
        }
        out += '"';
        return out;
    }

    static std::string extractString(const std::string& json, const std::string& key) {
        std::string needle = "\"" + key + "\"";
        auto pos = json.find(needle);
        if (pos == std::string::npos) return "";
        pos += needle.size();
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == ':')) pos++;
        if (pos >= json.size() || json[pos] != '"') return "";
        pos++;
        std::string result;
        for (; pos < json.size() && json[pos] != '"'; pos++) {
            if (json[pos] == '\\' && pos + 1 < json.size()) {
                pos++;
                switch (json[pos]) {
                    case 'n': result += '\n'; break;
                    case 'r': result += '\r'; break;
                    case 't': result += '\t'; break;
                    default: result += json[pos];
                }
            } else {
                result += json[pos];
            }
        }
        return result;
    }

    static std::string extractRaw(const std::string& json, const std::string& key) {
        std::string needle = "\"" + key + "\"";
        auto pos = json.find(needle);
        if (pos == std::string::npos) return "null";
        pos += needle.size();
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == ':')) pos++;
        if (pos >= json.size()) return "null";
        if (json[pos] == '"') {
            auto end = pos + 1;
            while (end < json.size()) {
                if (json[end] == '\\') { end += 2; continue; }
                if (json[end] == '"') break;
                end++;
            }
            return json.substr(pos, end - pos + 1);
        }
        if (json[pos] == '{' || json[pos] == '[') return extractBraced(json, pos);
        auto end = pos;
        while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ']') end++;
        auto val = json.substr(pos, end - pos);
        while (!val.empty() && (val.back() == ' ' || val.back() == '\r' || val.back() == '\n')) val.pop_back();
        return val;
    }

    static std::string extractObject(const std::string& json, const std::string& key) {
        std::string needle = "\"" + key + "\"";
        auto pos = json.find(needle);
        if (pos == std::string::npos) return "{}";
        pos += needle.size();
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == ':')) pos++;
        if (pos >= json.size() || (json[pos] != '{' && json[pos] != '[')) return "{}";
        return extractBraced(json, pos);
    }

    static std::string extractBraced(const std::string& json, size_t pos) {
        char open = json[pos];
        char close = (open == '{') ? '}' : ']';
        int depth = 1;
        bool inStr = false;
        size_t end = pos + 1;
        while (end < json.size() && depth > 0) {
            if (json[end] == '\\' && inStr) { end += 2; continue; }
            if (json[end] == '"') inStr = !inStr;
            if (!inStr) {
                if (json[end] == open) depth++;
                if (json[end] == close) depth--;
            }
            end++;
        }
        return json.substr(pos, end - pos);
    }
};
