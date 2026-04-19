/*
 * simulator.cpp
 * Smart Energy Monitor - Appliance Simulator
 *
 * Simulates 3 appliances: AC (1500W), Fan (70W), TV (120W)
 * Randomly turns each ON/OFF every few seconds
 * Sends power readings to backend via HTTP POST every 1 second
 *
 * Compile: g++ simulator.cpp -o simulator -lws2_32
 * Run:     ./simulator
 */

#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <chrono>
#include <thread>
#include <sstream>
#include <algorithm>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")
using socklen_t = int;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

struct Appliance {
    std::string name;
    double wattage;
    bool isOn;
};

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

static void closeSocket(int socketFd) {
#ifdef _WIN32
    closesocket(static_cast<SOCKET>(socketFd));
#else
    close(socketFd);
#endif
}

static std::string escapeJsonString(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
            case '\\': escaped += "\\\\"; break;
            case '"': escaped += "\\\""; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped += ch; break;
        }
    }
    return escaped;
}

static bool sendHttpPost(const std::string& host, int port, const std::string& path, const std::string& body) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &result) != 0 || result == nullptr) {
        std::cerr << "[SIM ERROR] Failed to resolve host: " << host << std::endl;
        return false;
    }

    int sock = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (sock < 0) {
        std::cerr << "[SIM ERROR] Failed to create socket." << std::endl;
        freeaddrinfo(result);
        return false;
    }

    bool connected = connect(sock, result->ai_addr, static_cast<int>(result->ai_addrlen)) >= 0;
    freeaddrinfo(result);
    if (!connected) {
        std::cerr << "[SIM ERROR] Could not connect to " << host << ":" << port << std::endl;
        closeSocket(sock);
        return false;
    }

    std::ostringstream request;
    request << "POST " << path << " HTTP/1.1\r\n";
    request << "Host: " << host << ":" << port << "\r\n";
    request << "Content-Type: application/json\r\n";
    request << "Content-Length: " << body.size() << "\r\n";
    request << "Connection: close\r\n";
    request << "\r\n";
    request << body;

    std::string requestStr = request.str();
    if (send(sock, requestStr.c_str(), static_cast<int>(requestStr.size()), 0) < 0) {
        std::cerr << "[SIM ERROR] Failed to send HTTP request." << std::endl;
        closeSocket(sock);
        return false;
    }

    char buffer[4096];
    int received = recv(sock, buffer, sizeof(buffer) - 1, 0);
    closeSocket(sock);
    if (received <= 0) {
        std::cerr << "[SIM ERROR] No response from backend." << std::endl;
        return false;
    }

    buffer[received] = '\0';
    std::string response(buffer);
    if (response.find("HTTP/1.1 200") == 0 || response.find("HTTP/1.1 204") == 0) {
        return true;
    }

    std::cerr << "[SIM ERROR] Backend returned unexpected status: " << response.substr(0, response.find('\n')) << std::endl;
    return false;
}

int main() {
    srand(static_cast<unsigned>(time(nullptr)));

    if (!initSockets()) {
        std::cerr << "[SIM ERROR] Failed to initialize socket support." << std::endl;
        return 1;
    }

    std::vector<Appliance> appliances = {
        {"AC",  1500.0, true},
        {"Fan",   70.0, true},
        {"TV",   120.0, true}
    };

    std::cout << "==================================" << std::endl;
    std::cout << "  Smart Energy Monitor Simulator  " << std::endl;
    std::cout << "  Sending data to localhost:8080  " << std::endl;
    std::cout << "==================================" << std::endl;

    int tick = 0;
    while (true) {
        tick++;
        if (tick % 5 == 0) {
            for (auto& ap : appliances) {
                int r = rand() % 10;
                if (r < 3) {
                    ap.isOn = !ap.isOn;
                    std::cout << "[TOGGLE] " << ap.name
                              << " is now " << (ap.isOn ? "ON" : "OFF") << std::endl;
                }
            }
        }

        for (const auto& ap : appliances) {
            if (!ap.isOn) continue;
            std::cout << "[SEND] " << ap.name
                      << " | " << ap.wattage << "W"
                      << " | tick=" << tick << std::endl;

            std::ostringstream body;
            body << "{\"appliance\":\"" << escapeJsonString(ap.name) << "\",";
            body << "\"power\":" << ap.wattage << "}";

            if (!sendHttpPost("127.0.0.1", 8080, "/add-data", body.str())) {
                std::cerr << "[WARN] Failed to send data for " << ap.name << ". Is the backend running?" << std::endl;
            }
        }

        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    cleanupSockets();
    return 0;
}
