#include <coral/coral.h>
#include <iostream>
#include <thread>

int main() {
    coral::net_server server;
    if (server.init_socket("127.0.0.1", "0") == coral::invalid_socket) {
        std::cerr << "Failed to bind local server\n";
        return 1;
    }

    std::thread server_thread([&]() { server.run(); });
    while (!server.is_running()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    coral::net_client client;
    client.init_socket("127.0.0.1", std::to_string(server.bound_port()));

    coral::net_msg_t msg;
    msg.cmd = 1;
    msg.set("greeting", std::string("Hello over framed TCP!"));
    msg.set("pi", 3.141592653589793);
    client.run(msg);

    std::cout << "Echo response -> " << msg.to_string() << "\n";

    client.disconnect();
    server.stop();
    server_thread.join();
    return 0;
}
