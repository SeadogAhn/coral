#include "test_framework.h"
#include <coral/coral.h>

namespace {
class math_echo_server : public coral::net_server {
protected:
    void thread_method(const coral::client_info_t& client_info) override {
        CORAL_DEFER({
            coral::close_native_socket(client_info.socket);
            client_count_.fetch_sub(1);
        });
        coral::net_msg_t msg;
        while (true) {
            const int n = msg.read_from_network(client_info.socket);
            if (n <= 0 || msg.cmd == -1) break;
            const int x = msg.get<int>("x");
            msg.set("squared", x * x);
            msg.set("echo", msg.get<std::string>("name") + "_ack");
            msg.write_to_network(client_info.socket);
        }
    }
};
} // namespace

CORAL_TEST(network_db, concurrent_tcp_loopback_server_and_clients) {
    coral::config::instance()->set_value("NET_SERVER_USING_THREAD_POOL", "TRUE");
    coral::config::instance()->set_value("NET_SERVER_THREAD_POOL", "4");

    math_echo_server server;
    const auto listen_sock = server.init_socket("127.0.0.1", "0");
    CORAL_EXPECT_TRUE(listen_sock != coral::invalid_socket);
    const uint16_t port = server.bound_port();
    CORAL_EXPECT_TRUE(port > 0);

    std::thread srv_thread([&]() { server.run(); });
    while (!server.is_running()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    const std::string port_str = std::to_string(port);
    coral::thread_pool client_pool(4);
    client_pool.parallel_for(1, 9, [&](int idx) {
        coral::net_client cli;
        cli.init_socket("127.0.0.1", port_str);
        coral::net_msg_t req;
        req.cmd = 100;
        req.set("x", idx);
        req.set("name", std::string("client") + std::to_string(idx));
        cli.run(req);
        CORAL_EXPECT_EQ(req.get<int>("squared"), idx * idx);
        CORAL_EXPECT_EQ(req.get<std::string>("echo"), "client" + std::to_string(idx) + "_ack");
    });

    server.stop();
    srv_thread.join();
}

CORAL_TEST(network_db, generic_connection_pool_validation_and_timeout) {
    struct mock_conn {
        int id = 0;
        bool healthy = true;
    };

    std::atomic<int> seq{0};
    coral::connection_pool<mock_conn> pool(
        1, 2,
        [&]() {
            auto c = std::make_unique<mock_conn>();
            c->id = ++seq;
            return c;
        },
        [](mock_conn& c) { return c.healthy; });

    CORAL_EXPECT_EQ(pool.available_count(), 1u);
    auto c1 = pool.acquire();
    auto c2 = pool.acquire();
    CORAL_EXPECT_EQ(pool.in_use_count(), 2u);

    CORAL_EXPECT_THROWS(pool.acquire(std::chrono::milliseconds(30)), coral::timeout_error);

    const int old_id = c1->id;
    c1->healthy = false;
    c1.reset();
    c2.reset();

    auto c3 = pool.acquire();
    CORAL_EXPECT_TRUE(c3->healthy);
    CORAL_EXPECT_TRUE(c3->id != old_id);
}
