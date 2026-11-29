/*!
    \file       net_server.h
    \brief      Cross-platform concurrent TCP socket server base class
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_NETSERVER_H__
#define __CORAL_NETSERVER_H__

#include "net_interface.h"
#include "utility.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>

namespace coral {

class CORAL_API net_server {
public:
    net_server();
    virtual ~net_server();

    net_server(const net_server&) = delete;
    net_server& operator=(const net_server&) = delete;

    //! Bind and listen on `ip_address` ("0.0.0.0" or "" for any) and `port_no` ("0" for ephemeral port)
    socket_t init_socket(const std::string& ip_address, const std::string& port_no);

    //! Accept loop; runs until stop() is invoked
    virtual void run();

    //! Gracefully stop accepting new connections and wait for active client handlers
    void stop() noexcept;

    bool is_running() const noexcept { return running_.load(std::memory_order_acquire); }
    uint16_t bound_port() const noexcept { return bound_port_.load(std::memory_order_acquire); }
    int active_client_count() const noexcept { return client_count_.load(std::memory_order_acquire); }

protected:
    //! Override in derived classes to customize per-client session logic
    virtual void thread_method(const client_info_t& client_info);

    std::atomic<socket_t> server_socket_{invalid_socket};
    struct sockaddr_in server_address_{};
    std::atomic<int> client_count_{0};

private:
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<uint16_t> bound_port_{0};
    std::mutex active_mtx_;
    std::condition_variable active_cv_;
};

} // namespace coral

#endif // __CORAL_NETSERVER_H__
