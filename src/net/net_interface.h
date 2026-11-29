/*!
    \file       net_interface.h
    \brief      Common TCP/IP socket options, endpoint types, and RAII socket guard
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef CORAL_NET_INTERFACE_H
#define CORAL_NET_INTERFACE_H

#include "platform.h"

#include <cstdint>
#include <string>

namespace coral {

struct net_endpoint_t {
    std::string host = "127.0.0.1";
    uint16_t port = 0;
};

struct net_options_t {
    int recv_timeout_ms = 30000;
    int send_timeout_ms = 30000;
    bool tcp_nodelay = true;
    bool reuse_address = true;
};

//! RAII wrapper ensuring native socket closure on scope exit
class scoped_socket {
public:
    scoped_socket() noexcept = default;
    explicit scoped_socket(socket_t s) noexcept : sock_(s) {}

    scoped_socket(scoped_socket&& other) noexcept : sock_(other.sock_) {
        other.sock_ = invalid_socket;
    }

    scoped_socket& operator=(scoped_socket&& other) noexcept {
        if (this != &other) {
            reset();
            sock_ = other.sock_;
            other.sock_ = invalid_socket;
        }
        return *this;
    }

    scoped_socket(const scoped_socket&) = delete;
    scoped_socket& operator=(const scoped_socket&) = delete;

    ~scoped_socket() noexcept { reset(); }

    socket_t get() const noexcept { return sock_; }
    bool valid() const noexcept { return sock_ != invalid_socket; }

    socket_t release() noexcept {
        socket_t tmp = sock_;
        sock_ = invalid_socket;
        return tmp;
    }

    void reset(socket_t new_sock = invalid_socket) noexcept {
        if (sock_ != invalid_socket) {
            close_native_socket(sock_);
        }
        sock_ = new_sock;
    }

private:
    socket_t sock_ = invalid_socket;
};

} // namespace coral

#endif // CORAL_NET_INTERFACE_H
