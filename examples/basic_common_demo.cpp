#include <coral/coral.h>
#include <iostream>

int main(int argc, char* argv[]) {
    coral::cli_parser cli("coral_basic_demo", "Coral v2.0 Common Utilities Showcase");
    cli.add_option("n", "name", "User name", "coral_developer");
    cli.parse(argc, argv);
    if (cli.help_requested()) {
        std::cout << cli.help_text();
        return 0;
    }

    const std::string user = cli.get("name");
    coral::json payload = coral::json::object();
    payload["library"] = coral::version_string();
    payload["user"] = user;
    payload["uuid"] = coral::uuid_v4();
    payload["sha256"] = coral::sha256_hex(user);
    payload["timestamp_utc"] = coral::datetime_iso8601_utc();
    payload["cpu_cores"] = static_cast<int>(coral::cpu_core_count());

    std::cout << payload.dump(2) << "\n";
    return 0;
}
