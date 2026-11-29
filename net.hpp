
#pragma once

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "Ws2_32.lib")

using socket_t = SOCKET;
using sock_len = int;

constexpr socket_t INVALID_SOCK = INVALID_SOCKET;

#define SHUT_WR SD_SEND

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#else

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>

using socket_t = int;
using sock_len = socklen_t;

constexpr socket_t INVALID_SOCK = -1;

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#endif

namespace net {

inline int last_error() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

inline std::string error_text(int code) {
#ifdef _WIN32
    char* buf = nullptr;

    FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER |
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        static_cast<DWORD>(code),
        0,
        reinterpret_cast<LPSTR>(&buf),
        0,
        nullptr
    );

    std::string s = buf ? buf : "unknown error";

    if (buf) {
        LocalFree(buf);
    }

    while (!s.empty() &&
           (s.back() == '\r' ||
            s.back() == '\n' ||
            s.back() == ' ')) {
        s.pop_back();
    }

    return s;
#else
    return std::strerror(code);
#endif
}

inline std::string gai_error_text(int code) {
#ifdef _WIN32
    return "getaddrinfo failed with code " +
           std::to_string(code);
#else
    return gai_strerror(code);
#endif
}

[[noreturn]]
inline void fail_with(const std::string& what, int code) {
    throw std::runtime_error(
        what + ": " + error_text(code)
    );
}

[[noreturn]]
inline void fail(const std::string& what) {
    fail_with(what, last_error());
}

class Runtime {
public:
    Runtime() {
#ifdef _WIN32
        WSADATA data;

        int rc = WSAStartup(MAKEWORD(2, 2), &data);

        if (rc != 0) {
            throw std::runtime_error(
                "WSAStartup failed with code " +
                std::to_string(rc)
            );
        }
#else
        std::signal(SIGPIPE, SIG_IGN);
#endif
    }

    ~Runtime() {
#ifdef _WIN32
        WSACleanup();
#endif
    }

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
};

inline void close_socket(socket_t s) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

class Socket {
public:
    Socket() = default;

    explicit Socket(socket_t s)
        : s_(s) {}

    ~Socket() {
        reset();
    }

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    Socket(Socket&& o) noexcept
        : s_(o.s_) {
        o.s_ = INVALID_SOCK;
    }

    Socket& operator=(Socket&& o) noexcept {
        if (this != &o) {
            reset();
            s_ = o.s_;
            o.s_ = INVALID_SOCK;
        }

        return *this;
    }

    socket_t get() const {
        return s_;
    }

    bool valid() const {
        return s_ != INVALID_SOCK;
    }

    void reset() {
        if (valid()) {
            close_socket(s_);
            s_ = INVALID_SOCK;
        }
    }

private:
    socket_t s_ = INVALID_SOCK;
};

inline long long recv_some(
    socket_t s,
    char* buf,
    std::size_t n
) {
    if (n == 0) {
        return 0;
    }

    int chunk = static_cast<int>(
        std::min(n, static_cast<std::size_t>(INT_MAX))
    );

    return recv(s, buf, chunk, 0);
}

inline bool send_all(
    socket_t s,
    const char* data,
    std::size_t n
) {
    std::size_t sent = 0;

    while (sent < n) {
        int chunk = static_cast<int>(
            std::min(
                n - sent,
                static_cast<std::size_t>(INT_MAX)
            )
        );

        long long r = send(
            s,
            data + sent,
            chunk,
            MSG_NOSIGNAL
        );

        if (r <= 0) {
            return false;
        }

        sent += static_cast<std::size_t>(r);
    }

    return true;
}

inline bool recv_all(
    socket_t s,
    char* buf,
    std::size_t n
) {
    std::size_t got = 0;

    while (got < n) {
        long long r = recv_some(
            s,
            buf + got,
            n - got
        );

        if (r <= 0) {
            return false;
        }

        got += static_cast<std::size_t>(r);
    }

    return true;
}

inline void shutdown_send(socket_t s) {
    shutdown(s, SHUT_WR);
}

inline std::string peer_name(
    const sockaddr* sa,
    sock_len len
) {
    char host[NI_MAXHOST];
    char serv[NI_MAXSERV];

    int rc = getnameinfo(
        sa,
        len,
        host,
        sizeof(host),
        serv,
        sizeof(serv),
        NI_NUMERICHOST | NI_NUMERICSERV
    );

    if (rc != 0) {
        return "unknown";
    }

    return std::string(host) + ":" + serv;
}

inline Socket tcp_listen(
    const char* port,
    int backlog = 16
) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    addrinfo* res = nullptr;

    int rc = getaddrinfo(
        nullptr,
        port,
        &hints,
        &res
    );

    if (rc != 0) {
        throw std::runtime_error(
            gai_error_text(rc)
        );
    }

    Socket s(
        socket(
            res->ai_family,
            res->ai_socktype,
            res->ai_protocol
        )
    );

    if (!s.valid()) {
        int e = last_error();
        freeaddrinfo(res);
        fail_with("socket", e);
    }

    int on = 1;

#ifdef _WIN32
    rc = setsockopt(
        s.get(),
        SOL_SOCKET,
        SO_EXCLUSIVEADDRUSE,
        reinterpret_cast<const char*>(&on),
        sizeof(on)
    );
#else
    rc = setsockopt(
        s.get(),
        SOL_SOCKET,
        SO_REUSEADDR,
        &on,
        sizeof(on)
    );
#endif

    if (rc != 0) {
        int e = last_error();
        freeaddrinfo(res);
        fail_with("setsockopt", e);
    }

    if (bind(
        s.get(),
        res->ai_addr,
        static_cast<sock_len>(res->ai_addrlen)
    ) != 0) {
        int e = last_error();
        freeaddrinfo(res);
        fail_with("bind", e);
    }

    freeaddrinfo(res);

    if (listen(s.get(), backlog) != 0) {
        fail("listen");
    }

    return s;
}

inline Socket tcp_connect(
    const char* host,
    const char* port
) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* res = nullptr;

    int rc = getaddrinfo(
        host,
        port,
        &hints,
        &res
    );

    if (rc != 0) {
        throw std::runtime_error(
            gai_error_text(rc)
        );
    }

    int last = 0;

    for (addrinfo* p = res;
         p != nullptr;
         p = p->ai_next) {

        Socket s(
            socket(
                p->ai_family,
                p->ai_socktype,
                p->ai_protocol
            )
        );

        if (!s.valid()) {
            last = last_error();
            continue;
        }

        if (connect(
            s.get(),
            p->ai_addr,
            static_cast<sock_len>(p->ai_addrlen)
        ) == 0) {
            freeaddrinfo(res);
            return s;
        }

        last = last_error();
    }

    freeaddrinfo(res);

    fail_with("connect", last);
}

}
