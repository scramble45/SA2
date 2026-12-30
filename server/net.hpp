#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <stdexcept>
#include <string>

namespace net {
#ifdef _WIN32
using Socket = SOCKET;
constexpr auto invalid = INVALID_SOCKET;
inline void close(Socket s) {
    closesocket(s);
}
inline bool blocked() {
    return WSAGetLastError() == WSAEWOULDBLOCK;
}
inline void init() {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w))
        throw std::runtime_error("Winsock failed");
}
#else
using Socket = int;
constexpr int invalid = -1;
inline void close(Socket s) {
    ::close(s);
}
inline bool blocked() {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}
inline void init() {
    std::signal(SIGPIPE, SIG_IGN);
}
#endif
inline void configure(Socket s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one);
#ifdef _WIN32
    u_long mode = 1;
    if (ioctlsocket(s, FIONBIO, &mode))
#else
    if (fcntl(s, F_SETFL, O_NONBLOCK))
#endif
        throw std::runtime_error("Cannot set nonblocking socket");
}
inline Socket dial(std::string host, std::string port) {
    addrinfo hints{}, *result = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &result))
        throw std::runtime_error("Cannot resolve " + host);
    Socket s = invalid;
    for (auto *a = result; a; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == invalid)
            continue;
        if (!connect(s, a->ai_addr, a->ai_addrlen))
            break;
        close(s);
        s = invalid;
    }
    freeaddrinfo(result);
    if (s == invalid)
        throw std::runtime_error("Cannot reach " + host + ":" + port);
    configure(s);
    return s;
}
struct Stream {
    Socket fd;
    std::string input, output;
    explicit Stream(Socket fd) : fd(fd) {}
    bool flush() {
        if (output.size() > 131072)
            return false;
        if (output.empty())
            return true;
        int n = send(fd, output.data(), int(output.size()), 0);
        if (n < 0)
            return blocked();
        output.erase(0, n);
        return n > 0;
    }
    template <class Callback> bool receive(size_t maxLine, Callback parse) {
        char buffer[16384];
        int n = recv(fd, buffer, sizeof buffer, 0);
        if (n < 0)
            return blocked();
        if (!n)
            return false;
        input.append(buffer, n);
        size_t start = 0, end;
        while ((end = input.find('\n', start)) != std::string::npos) {
            if (end - start > maxLine || !parse(input.substr(start, end - start)))
                return false;
            start = end + 1;
        }
        input.erase(0, start);
        return input.size() <= maxLine;
    }
};
} // namespace net
