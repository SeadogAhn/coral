/*!
    \file       net_client.h
    \brief      Cross-platform TCP socket client base class
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_NETCLIENT_H__
#define __CORAL_NETCLIENT_H__

#include "net_interface.h"
#include "utility.h"

#include <string>

namespace coral {

class CORAL_API net_client {
public:
    net_client();
    virtual ~net_client();

    net_client(const net_client&) = delete;
    net_client& operator=(const net_client&) = delete;

    //! Connect to `ip_address` (IPv4 or hostname) and `port_no`
    virtual socket_t init_socket(const std::string& ip_address, const std::string& port_no);
    virtual void run(net_msg_t& msg);

    void set_options(const net_options_t& opts) noexcept { options_ = opts; }
    bool is_connected() const noexcept { return client_socket_ != invalid_socket; }
    void disconnect() noexcept { close_socket(); }

    void send_message(const net_msg_t& msg);
    bool receive_message(net_msg_t& msg);

protected:
    socket_t get_socket() const noexcept { return client_socket_; }
    void close_socket() noexcept {
        if (client_socket_ != invalid_socket) {
            close_native_socket(client_socket_);
            client_socket_ = invalid_socket;
        }
    }

private:
    socket_t client_socket_ = invalid_socket;
    struct sockaddr_in server_address_{};
    net_options_t options_{};
};

} // namespace coral

#endif // __CORAL_NETCLIENT_H__
