/*!
    \file       net_server.cpp
    \brief      Cross-platform concurrent TCP socket server implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "net_server.h"
#include "config.h"
#include "log_manager.h"
#include "thread_pool.h"

#include <cstring>
#include <thread>

namespace coral {

net_server::net_server() {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    ensure_socket_subsystem();
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

net_server::~net_server() {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    stop();
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

socket_t net_server::init_socket(const std::string& ip_address, const std::string& port_no) {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    ensure_socket_subsystem();
    const socket_t prev_sock = server_socket_.exchange(invalid_socket, std::memory_order_acq_rel);
    if (prev_sock != invalid_socket) {
        close_native_socket(prev_sock);
    }

    const socket_t new_sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (new_sock == invalid_socket) {
        return invalid_socket;
    }

    set_socket_reuseaddr(new_sock, true);

    std::memset(&server_address_, 0, sizeof(server_address_));
    server_address_.sin_family = AF_INET;
    const uint16_t port_num = static_cast<uint16_t>(try_parse_number<int>(port_no).value_or(0));
    server_address_.sin_port = htons(port_num);

    if (ip_address.empty() || ip_address == "0.0.0.0" || ip_address == "*") {
        server_address_.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, ip_address.c_str(), &server_address_.sin_addr) != 1) {
        struct addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        struct addrinfo* res = nullptr;
        if (::getaddrinfo(ip_address.c_str(), nullptr, &hints, &res) == 0 && res) {
            const auto* sin = reinterpret_cast<const struct sockaddr_in*>(res->ai_addr);
            server_address_.sin_addr = sin->sin_addr;
            ::freeaddrinfo(res);
        } else {
            close_native_socket(new_sock);
            return invalid_socket;
        }
    }

    if (::bind(new_sock,
               reinterpret_cast<struct sockaddr*>(&server_address_),
               sizeof(server_address_)) != 0) {
        close_native_socket(new_sock);
        return invalid_socket;
    }

    struct sockaddr_in actual_addr{};
    socklen_t actual_len = sizeof(actual_addr);
    if (::getsockname(new_sock,
                      reinterpret_cast<struct sockaddr*>(&actual_addr),
                      &actual_len) == 0) {
        bound_port_.store(ntohs(actual_addr.sin_port), std::memory_order_release);
    } else {
        bound_port_.store(port_num, std::memory_order_release);
    }

    const int backlog = config::instance()->get_int("NET_SERVER_LISTENER", 64);
    if (::listen(new_sock, backlog > 0 ? backlog : 64) != 0) {
        close_native_socket(new_sock);
        return invalid_socket;
    }

    server_socket_.store(new_sock, std::memory_order_release);
    stop_requested_.store(false, std::memory_order_release);
    CORAL_D_CLASS_MEMBER_FUNC_END;
    return new_sock;
}

void net_server::stop() noexcept {
    stop_requested_.store(true, std::memory_order_release);
    const socket_t sock = server_socket_.exchange(invalid_socket, std::memory_order_acq_rel);
    if (sock != invalid_socket) {
        close_native_socket(sock);
    }
    std::unique_lock<std::mutex> lk(active_mtx_);
    active_cv_.wait_for(lk, std::chrono::seconds(5), [this]() {
        return client_count_.load(std::memory_order_acquire) == 0 &&
               !running_.load(std::memory_order_acquire);
    });
}

void net_server::run() {
    CORAL_D_CLASS_MEMBER_FUNC_START;
    if (server_socket_.load(std::memory_order_acquire) == invalid_socket) {
        throw network_error("net_server::run() called before init_socket()");
    }

    const int pool_size = config::instance()->get_int("NET_SERVER_THREAD_POOL", 8);
    const bool use_pool = config::instance()->get_bool("NET_SERVER_USING_THREAD_POOL", true);

    thread_pool tp(static_cast<size_t>(pool_size > 0 ? pool_size : 8));
    {
        std::lock_guard<std::mutex> lk(active_mtx_);
        running_.store(true, std::memory_order_release);
    }
    CORAL_DEFER({
        std::lock_guard<std::mutex> lk(active_mtx_);
        running_.store(false, std::memory_order_release);
        active_cv_.notify_all();
    });

    while (!stop_requested_.load(std::memory_order_acquire)) {
        const socket_t listen_fd = server_socket_.load(std::memory_order_acquire);
        if (listen_fd == invalid_socket) {
            break;
        }
        const int ready = poll_socket_read(listen_fd, 50);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            if (stop_requested_.load(std::memory_order_acquire)) {
                break;
            }
            continue;
        }

        client_info_t client_info{};
        socklen_t addr_len = sizeof(client_info.address);
        client_info.socket = ::accept(
            listen_fd,
            reinterpret_cast<struct sockaddr*>(&client_info.address),
            &addr_len);

        if (client_info.socket == invalid_socket) {
            if (stop_requested_.load(std::memory_order_acquire)) {
                break;
            }
            continue;
        }

        set_socket_nodelay(client_info.socket, true);
        client_count_.fetch_add(1, std::memory_order_acq_rel);

        if (use_pool) {
            tp.enqueue_job([this, client_info]() {
                this->thread_method(client_info);
            });
        } else {
            std::thread([this, client_info]() {
                this->thread_method(client_info);
            }).detach();
        }
    }

    tp.wait_idle();
    CORAL_D_CLASS_MEMBER_FUNC_END;
}

void net_server::thread_method(const client_info_t& client_info) {
    CORAL_DEFER({
        close_native_socket(client_info.socket);
        if (client_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            active_cv_.notify_all();
        }
    });

    try {
        net_msg_t net_msg;
        while (!stop_requested_.load(std::memory_order_acquire)) {
            const int bytes = net_msg.read_from_network(client_info.socket);
            if (bytes <= 0 || net_msg.cmd == -1) {
                break;
            }
            net_msg.write_to_network(client_info.socket);
        }
    } catch (...) {
        // Session ended or errored; RAII defer cleans up client socket & counter
    }
}

} // namespace coral
