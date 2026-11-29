/*!
    \file       cli_parser.h
    \brief      Lightweight command-line argument parser with automatic --help generation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_UTILITY_CLI_PARSER_H
#define CORAL_UTILITY_CLI_PARSER_H

#include "exception.h"
#include "platform.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace coral {

class CORAL_API cli_parser {
public:
    explicit cli_parser(std::string program_name = "app",
                        std::string description = "");

    //! Register a boolean switch (e.g. "-v", "--verbose")
    cli_parser& add_flag(const std::string& short_name,
                         const std::string& long_name,
                         const std::string& description);

    //! Register a key-value option (e.g. "-p", "--port")
    cli_parser& add_option(const std::string& short_name,
                           const std::string& long_name,
                           const std::string& description,
                           const std::string& default_value = "",
                           bool required = false);

    //! Parse argc / argv. Throws coral::parse_error on invalid/missing required args.
    void parse(int argc, const char* const argv[]);
    void parse(const std::vector<std::string>& args);

    bool help_requested() const noexcept { return help_requested_; }
    bool has(const std::string& name) const;
    std::string get(const std::string& name, const std::string& fallback = "") const;
    int get_int(const std::string& name, int fallback = 0) const;
    double get_double(const std::string& name, double fallback = 0.0) const;
    bool get_bool(const std::string& name) const;

    const std::vector<std::string>& positional_args() const noexcept { return positional_; }
    std::string help_text() const;

private:
    struct spec_t {
        std::string short_name; // without leading '-'
        std::string long_name;  // without leading '--'
        std::string description;
        std::string default_value;
        bool is_flag = false;
        bool required = false;
    };

    const spec_t* find_spec(const std::string& token_name) const;
    static std::string normalize_key(const std::string& key);

    std::string program_name_;
    std::string description_;
    std::vector<spec_t> specs_;
    std::unordered_map<std::string, size_t> name_to_idx_;
    std::unordered_map<size_t, std::string> parsed_values_;
    std::vector<std::string> positional_;
    bool help_requested_ = false;
};

} // namespace coral

#endif // CORAL_UTILITY_CLI_PARSER_H
