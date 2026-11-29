/*!
    \file       cli_parser.cpp
    \brief      Command-line argument parser implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "cli_parser.h"

#include <iomanip>
#include <sstream>

namespace coral {

cli_parser::cli_parser(std::string program_name, std::string description)
    : program_name_(std::move(program_name)), description_(std::move(description)) {
    add_flag("h", "help", "Display this help message");
}

std::string cli_parser::normalize_key(const std::string& key) {
    size_t pos = 0;
    while (pos < key.size() && key[pos] == '-') {
        ++pos;
    }
    return key.substr(pos);
}

cli_parser& cli_parser::add_flag(const std::string& short_name,
                                 const std::string& long_name,
                                 const std::string& description) {
    spec_t sp;
    sp.short_name = normalize_key(short_name);
    sp.long_name = normalize_key(long_name);
    sp.description = description;
    sp.is_flag = true;
    const size_t idx = specs_.size();
    specs_.push_back(std::move(sp));
    if (!specs_[idx].short_name.empty()) name_to_idx_[specs_[idx].short_name] = idx;
    if (!specs_[idx].long_name.empty())  name_to_idx_[specs_[idx].long_name]  = idx;
    return *this;
}

cli_parser& cli_parser::add_option(const std::string& short_name,
                                   const std::string& long_name,
                                   const std::string& description,
                                   const std::string& default_value,
                                   bool required) {
    spec_t sp;
    sp.short_name = normalize_key(short_name);
    sp.long_name = normalize_key(long_name);
    sp.description = description;
    sp.default_value = default_value;
    sp.is_flag = false;
    sp.required = required;
    const size_t idx = specs_.size();
    specs_.push_back(std::move(sp));
    if (!specs_[idx].short_name.empty()) name_to_idx_[specs_[idx].short_name] = idx;
    if (!specs_[idx].long_name.empty())  name_to_idx_[specs_[idx].long_name]  = idx;
    return *this;
}

void cli_parser::parse(int argc, const char* const argv[]) {
    if (argc > 0 && argv[0] && program_name_ == "app") {
        program_name_ = argv[0];
    }
    std::vector<std::string> tokens;
    for (int i = 1; i < argc; ++i) {
        if (argv[i]) {
            tokens.emplace_back(argv[i]);
        }
    }
    parse(tokens);
}

void cli_parser::parse(const std::vector<std::string>& args) {
    parsed_values_.clear();
    positional_.clear();
    help_requested_ = false;

    bool positional_only = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& tok = args[i];
        if (positional_only || tok.empty() || tok[0] != '-' || tok == "-") {
            positional_.push_back(tok);
            continue;
        }
        if (tok == "--") {
            positional_only = true;
            continue;
        }

        std::string key;
        std::string inline_val;
        bool has_inline_val = false;

        if (tok.rfind("--", 0) == 0) {
            const size_t eq = tok.find('=', 2);
            if (eq != std::string::npos) {
                key = tok.substr(2, eq - 2);
                inline_val = tok.substr(eq + 1);
                has_inline_val = true;
            } else {
                key = tok.substr(2);
            }
        } else {
            const size_t eq = tok.find('=', 1);
            if (eq != std::string::npos) {
                key = tok.substr(1, eq - 1);
                inline_val = tok.substr(eq + 1);
                has_inline_val = true;
            } else {
                key = tok.substr(1);
            }
        }

        auto it = name_to_idx_.find(key);
        if (it == name_to_idx_.end()) {
            throw parse_error("Unknown command-line option: " + tok);
        }
        const size_t idx = it->second;
        const spec_t& sp = specs_[idx];

        if (sp.long_name == "help" || sp.short_name == "h") {
            help_requested_ = true;
            parsed_values_[idx] = "true";
            continue;
        }

        if (sp.is_flag) {
            parsed_values_[idx] = has_inline_val ? inline_val : "true";
        } else {
            if (has_inline_val) {
                parsed_values_[idx] = inline_val;
            } else {
                if (i + 1 >= args.size()) {
                    throw parse_error("Option requires a value: " + tok);
                }
                parsed_values_[idx] = args[++i];
            }
        }
    }

    if (!help_requested_) {
        for (size_t idx = 0; idx < specs_.size(); ++idx) {
            if (specs_[idx].required && parsed_values_.find(idx) == parsed_values_.end()) {
                const std::string& label = !specs_[idx].long_name.empty()
                                               ? ("--" + specs_[idx].long_name)
                                               : ("-" + specs_[idx].short_name);
                throw parse_error("Missing required option: " + label);
            }
        }
    }
}

bool cli_parser::has(const std::string& name) const {
    auto it = name_to_idx_.find(normalize_key(name));
    if (it == name_to_idx_.end()) {
        return false;
    }
    return parsed_values_.find(it->second) != parsed_values_.end();
}

std::string cli_parser::get(const std::string& name, const std::string& fallback) const {
    auto it = name_to_idx_.find(normalize_key(name));
    if (it == name_to_idx_.end()) {
        return fallback;
    }
    const size_t idx = it->second;
    auto val_it = parsed_values_.find(idx);
    if (val_it != parsed_values_.end()) {
        return val_it->second;
    }
    if (!specs_[idx].default_value.empty()) {
        return specs_[idx].default_value;
    }
    return fallback;
}

int cli_parser::get_int(const std::string& name, int fallback) const {
    const std::string raw = get(name);
    if (raw.empty()) {
        return fallback;
    }
    try {
        size_t pos = 0;
        int v = std::stoi(raw, &pos);
        if (pos != raw.size()) {
            throw parse_error("Invalid integer for option '" + name + "': " + raw);
        }
        return v;
    } catch (const coral::exception&) {
        throw;
    } catch (...) {
        throw parse_error("Invalid integer for option '" + name + "': " + raw);
    }
}

double cli_parser::get_double(const std::string& name, double fallback) const {
    const std::string raw = get(name);
    if (raw.empty()) {
        return fallback;
    }
    try {
        size_t pos = 0;
        double v = std::stod(raw, &pos);
        if (pos != raw.size()) {
            throw parse_error("Invalid floating-point value for option '" + name + "': " + raw);
        }
        return v;
    } catch (const coral::exception&) {
        throw;
    } catch (...) {
        throw parse_error("Invalid floating-point value for option '" + name + "': " + raw);
    }
}

bool cli_parser::get_bool(const std::string& name) const {
    const std::string raw = get(name, "false");
    return raw == "true" || raw == "1" || raw == "TRUE" || raw == "yes";
}

std::string cli_parser::help_text() const {
    std::ostringstream oss;
    oss << "Usage: " << program_name_ << " [OPTIONS] [ARGS...]\n";
    if (!description_.empty()) {
        oss << "\n" << description_ << "\n";
    }
    oss << "\nOptions:\n";
    for (const auto& sp : specs_) {
        std::ostringstream flag_col;
        flag_col << "  ";
        if (!sp.short_name.empty()) {
            flag_col << "-" << sp.short_name;
            if (!sp.long_name.empty()) flag_col << ", ";
        } else {
            flag_col << "    ";
        }
        if (!sp.long_name.empty()) {
            flag_col << "--" << sp.long_name;
        }
        if (!sp.is_flag) {
            flag_col << " <val>";
        }

        oss << std::left << std::setw(28) << flag_col.str() << sp.description;
        if (sp.required) {
            oss << " (required)";
        } else if (!sp.default_value.empty()) {
            oss << " [default: " << sp.default_value << "]";
        }
        oss << '\n';
    }
    return oss.str();
}

} // namespace coral
