/*!
    \file       net_client.cpp
    \brief      Cross-platform TCP socket client implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "net_client.h"
#include "log_manager.h"

#include <cstring>

namespace coral {

net_client::net_client() {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    ensure_socket_subsystem();
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

net_client::~net_client() {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    close_socket();
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

socket_t net_client::init_socket(const std::string& ip_address, const std::string& port_no) {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    ensure_socket_subsystem();
    close_socket();

    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* result = nullptr;
    const int gai_rc = ::getaddrinfo(ip_address.c_str(), port_no.c_str(), &hints, &result);
    if (gai_rc != 0 || !result) {
        throw network_error("getaddrinfo() failed for " + ip_address + ":" + port_no);
    }
    CORAL_DEFER(::freeaddrinfo(result));

    for (struct addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
        socket_t s = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s == invalid_socket) {
            continue;
        }
        set_socket_nodelay(s, options_.tcp_nodelay);
        set_socket_timeout(s, options_.recv_timeout_ms, options_.send_timeout_ms);

        if (::connect(s, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0) {
            client_socket_ = s;
            if (rp->ai_addrlen <= sizeof(server_address_)) {
                std::memcpy(&server_address_, rp->ai_addr, rp->ai_addrlen);
            }
            break;
        }
        close_native_socket(s);
    }

    if (client_socket_ == invalid_socket) {
        throw network_error("connect() failed for " + ip_address + ":" + port_no);
    }

    CORAL_D_CLASS_MEMBER_FUNC_END;
    return client_socket_;
}

void net_client::send_message(const net_msg_t& msg) {
    if (!is_connected()) {
        throw network_error("net_client is not connected");
    }
    msg.write_to_network(client_socket_);
}

bool net_client::receive_message(net_msg_t& msg) {
    if (!is_connected()) {
        throw network_error("net_client is not connected");
    }
    return msg.read_from_network(client_socket_) > 0;
}

void net_client::run(net_msg_t& msg) {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    send_message(msg);
    receive_message(msg);
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

} // namespace coral
