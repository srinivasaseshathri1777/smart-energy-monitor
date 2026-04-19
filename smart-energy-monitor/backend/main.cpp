/*
 * Smart Energy Monitoring System - Backend Server
 * Minimal HTTP server using standard sockets and a file-based database.
 */

#include "database.h"
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <iomanip>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")
using socklen_t = int;
using SocketHandle = SOCKET;
static const SocketHandle InvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
static const SocketHandle InvalidSocket = -1;
#endif

static bool initSockets() {
#ifdef _WIN32
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
    return true;
#endif
}

static void cleanupSockets() {
#ifdef _WIN32
    WSACleanup();
#endif
}

static void closeSocket(SocketHandle sock) {
    if (sock == InvalidSocket) {
        return;
    }
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
}

static std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

static std::string escapeJsonString(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += ch; break;
        }
    }
    return result;
}

struct HttpRequest {
    std::string method;
    std::string path;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

static bool parseHeaders(const std::string& rawHeaders, std::unordered_map<std::string, std::string>& out) {
    std::istringstream stream(rawHeaders);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        auto pos = line.find(':');
        if (pos == std::string::npos) {
            continue;
        }
        std::string name = toLower(line.substr(0, pos));
        std::string value = line.substr(pos + 1);
        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) {
            value.erase(value.begin());
        }
        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
            value.pop_back();
        }
        out[name] = value;
    }
    return true;
}

static bool parseHttpRequest(const std::string& raw, HttpRequest& request) {
    size_t headerEnd = raw.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        return false;
    }

    std::string requestLine;
    std::istringstream requestStream(raw.substr(0, headerEnd));
    if (!std::getline(requestStream, requestLine)) {
        return false;
    }
    if (!requestLine.empty() && requestLine.back() == '\r') {
        requestLine.pop_back();
    }

    std::istringstream lineStream(requestLine);
    lineStream >> request.method >> request.path;
    if (request.method.empty() || request.path.empty()) {
        return false;
    }

    std::string headerBlock;
    std::string line;
    while (std::getline(requestStream, line)) {
        headerBlock += line + "\n";
    }
    parseHeaders(headerBlock, request.headers);

    request.body = raw.substr(headerEnd + 4);
    return true;
}

static bool readRequest(SocketHandle clientSocket, std::string& raw) {
    raw.clear();
    const int bufferSize = 4096;
    char buffer[bufferSize];
    while (true) {
        int bytes = recv(clientSocket, buffer, bufferSize, 0);
        if (bytes <= 0) {
            return false;
        }
        raw.append(buffer, bytes);
        if (raw.find("\r\n\r\n") != std::string::npos) {
            break;
        }
    }

    HttpRequest temp;
    if (!parseHttpRequest(raw, temp)) {
        return false;
    }

    auto it = temp.headers.find("content-length");
    if (it != temp.headers.end()) {
        size_t expected = std::stoul(it->second);
        size_t current = raw.size() - (raw.find("\r\n\r\n") + 4);
        while (current < expected) {
            int bytes = recv(clientSocket, buffer, bufferSize, 0);
            if (bytes <= 0) {
                return false;
            }
            raw.append(buffer, bytes);
            current = raw.size() - (raw.find("\r\n\r\n") + 4);
        }
    }
    return true;
}

static bool extractJsonString(const std::string& json, const std::string& key, std::string& outValue) {
    std::string needle = '"' + key + '"';
    size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.length());
    if (pos == std::string::npos) {
        return false;
    }
    pos++;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        pos++;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return false;
    }
    pos++;
    size_t end = json.find('"', pos);
    if (end == std::string::npos) {
        return false;
    }
    outValue = json.substr(pos, end - pos);
    return true;
}

static bool extractJsonNumber(const std::string& json, const std::string& key, double& outValue) {
    std::string needle = '"' + key + '"';
    size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.length());
    if (pos == std::string::npos) {
        return false;
    }
    pos++;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        pos++;
    }
    size_t end = pos;
    while (end < json.size() && (std::isdigit(static_cast<unsigned char>(json[end])) || json[end] == '.' || json[end] == '-' || json[end] == '+')) {
        end++;
    }
    if (end == pos) {
        return false;
    }
    try {
        outValue = std::stod(json.substr(pos, end - pos));
        return true;
    } catch (...) {
        return false;
    }
}

static std::string buildHttpResponse(int statusCode, const std::string& statusText, const std::string& body, const std::string& contentType = "application/json") {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n";
    oss << "Content-Type: " << contentType << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Access-Control-Allow-Origin: *\r\n";
    oss << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    oss << "Access-Control-Allow-Headers: Content-Type\r\n";
    oss << "Connection: close\r\n";
    oss << "\r\n";
    oss << body;
    return oss.str();
}

static void handleClient(SocketHandle clientSocket, Database* db) {
    std::string requestText;
    if (!readRequest(clientSocket, requestText)) {
        closeSocket(clientSocket);
        return;
    }

    HttpRequest request;
    if (!parseHttpRequest(requestText, request)) {
        std::string body = R"({"error":"Invalid HTTP request."})";
        std::string response = buildHttpResponse(400, "Bad Request", body);
        send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
        closeSocket(clientSocket);
        return;
    }

    std::string method = toLower(request.method);
    std::string path = request.path;

    if (method == "options" && path == "/add-data") {
        std::string response = buildHttpResponse(204, "No Content", "");
        send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
        closeSocket(clientSocket);
        return;
    }

    if (method == "post" && path == "/add-data") {
        std::string appliance;
        double power = 0.0;
        if (!extractJsonString(request.body, "appliance", appliance) || !extractJsonNumber(request.body, "power", power)) {
            std::string body = R"({"error":"Invalid JSON. Needs 'appliance' and 'power'."})";
            std::string response = buildHttpResponse(400, "Bad Request", body);
            send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
            closeSocket(clientSocket);
            return;
        }

        if (power < 0.0) {
            std::string body = R"({"error":"Power cannot be negative."})";
            std::string response = buildHttpResponse(400, "Bad Request", body);
            send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
            closeSocket(clientSocket);
            return;
        }

        if (!db->insertRecord(appliance, power)) {
            std::string body = R"({"error":"Database insert failed."})";
            std::string response = buildHttpResponse(500, "Internal Server Error", body);
            send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
            closeSocket(clientSocket);
            return;
        }

        std::cout << "[ADD] " << appliance << " | " << power << "W" << std::endl;
        std::string body = R"({"status":"ok","message":"Record added."})";
        std::string response = buildHttpResponse(200, "OK", body);
        send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
        closeSocket(clientSocket);
        return;
    }

    if (method == "get" && path == "/get-data") {
        auto records = db->getAllRecords();
        std::ostringstream body;
        body << '[';
        for (size_t i = 0; i < records.size(); ++i) {
            const auto& r = records[i];
            body << "{";
            body << "\"id\":" << r.id << ",";
            body << "\"appliance\":\"" << escapeJsonString(r.appliance) << "\",";
            body << "\"power\":" << r.power << ",";
            body << "\"timestamp\":\"" << escapeJsonString(r.timestamp) << "\"";
            body << '}';
            if (i + 1 < records.size()) {
                body << ',';
            }
        }
        body << ']';

        std::string response = buildHttpResponse(200, "OK", body.str());
        send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
        closeSocket(clientSocket);
        return;
    }

    if (method == "get" && path == "/summary") {
        auto records = db->getAllRecords();
        double totalEnergy = 0.0;
        for (const auto& r : records) {
            totalEnergy += (r.power / 3600000.0);
        }
        double totalCost = totalEnergy * 8.0;

        std::ostringstream body;
        body << '{';
        body << "\"total_records\":" << records.size() << ',';
        body << "\"total_energy_kwh\":" << totalEnergy << ',';
        body << "\"total_cost_inr\":" << totalCost;
        body << '}';

        std::string response = buildHttpResponse(200, "OK", body.str());
        send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
        closeSocket(clientSocket);
        return;
    }

    std::string body = R"({"error":"Not found."})";
    std::string response = buildHttpResponse(404, "Not Found", body);
    send(clientSocket, response.c_str(), static_cast<int>(response.size()), 0);
    closeSocket(clientSocket);
}

int main() {
    if (!initSockets()) {
        std::cerr << "[ERROR] Failed to initialize socket support." << std::endl;
        return 1;
    }

    Database db("energy.db");
    if (!db.initialize()) {
        std::cerr << "[ERROR] Failed to initialize database!" << std::endl;
        cleanupSockets();
        return 1;
    }
    std::cout << "[INFO] Database initialized successfully." << std::endl;

    SocketHandle serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == InvalidSocket) {
        std::cerr << "[ERROR] Cannot create server socket." << std::endl;
        cleanupSockets();
        return 1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    serverAddr.sin_port = htons(8080);

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        std::cerr << "[ERROR] Failed to bind server socket to port 8080." << std::endl;
        closeSocket(serverSocket);
        cleanupSockets();
        return 1;
    }

    if (listen(serverSocket, SOMAXCONN) < 0) {
        std::cerr << "[ERROR] Failed to listen on port 8080." << std::endl;
        closeSocket(serverSocket);
        cleanupSockets();
        return 1;
    }

    std::cout << "[INFO] Starting Smart Energy Server on port 8080..." << std::endl;
    while (true) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        SocketHandle clientSocket = accept(serverSocket, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSocket == InvalidSocket) {
            continue;
        }
        std::thread(handleClient, clientSocket, &db).detach();
    }

    closeSocket(serverSocket);
    cleanupSockets();
    return 0;
}
