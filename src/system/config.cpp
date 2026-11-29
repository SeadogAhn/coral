/*!
    \file       config.cpp
    \brief      Thread-safe INI / KEY=VALUE configuration manager implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "config.h"
#include "utility.h"

#include <filesystem>
#include <iostream>
#include <map>

namespace coral {

namespace fs = std::filesystem;

config* config::instance() {
    static config inst;
    return &inst;
}

std::string config::expand_env_vars(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t start = raw.find("${", pos);
        if (start == std::string::npos) {
            out.append(raw, pos, std::string::npos);
            break;
        }
        out.append(raw, pos, start - pos);
        const size_t end = raw.find('}', start + 2);
        if (end == std::string::npos) {
            out.append(raw, start, std::string::npos);
            break;
        }
        const std::string var_name = raw.substr(start + 2, end - (start + 2));
        out.append(safe_getenv(var_name.c_str(), ""));
        pos = end + 1;
    }
    return out;
}

bool config::init(const std::string& file_name) {
    std::string resolved;
    if (file_name.empty()) {
        resolved = dir_config() + "config_coral.txt";
    } else if (fs::path(file_name).is_absolute() || fs::exists(file_name)) {
        resolved = file_name;
    } else {
        resolved = dir_config() + file_name;
    }

    std::ifstream ifs(resolved);
    if (!ifs.is_open()) {
        std::cerr << "Can't open config file: " << resolved << '\n';
        return false;
    }

    std::unique_lock<std::shared_mutex> lock(mtx_);
    file_name_ = std::move(resolved);
    container_.clear();
    return parse_stream(ifs);
}

bool config::reload() {
    std::string path_copy;
    {
        std::shared_lock<std::shared_mutex> lock(mtx_);
        path_copy = file_name_;
    }
    if (path_copy.empty()) {
        return false;
    }
    return init(path_copy);
}

bool config::parse_stream(std::istream& is) {
    std::string line;
    std::string current_section;

    while (getline_after_remove_cr(is, line)) {
        std::string_view sv = trim_view(line);
        if (sv.empty() || sv.front() == '#' || sv.front() == ';') {
            continue;
        }

        if (sv.front() == '[' && sv.back() == ']') {
            current_section = std::string(trim_view(sv.substr(1, sv.size() - 2)));
            continue;
        }

        const size_t eq = sv.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }

        std::string key(trim_view(sv.substr(0, eq)));
        std::string_view val_sv = trim_view(sv.substr(eq + 1));

        // Strip unquoted inline comment (# or ;)
        if (!val_sv.empty() && val_sv.front() == '"' && val_sv.size() >= 2 && val_sv.back() == '"') {
            val_sv = val_sv.substr(1, val_sv.size() - 2);
        } else {
            const size_t comment_pos = val_sv.find(" #");
            if (comment_pos != std::string_view::npos) {
                val_sv = trim_view(val_sv.substr(0, comment_pos));
            }
        }

        std::string expanded = expand_env_vars(std::string(val_sv));
        if (!current_section.empty()) {
            container_[current_section + "." + key] = expanded;
            // Also populate flat key if not already present for legacy compatibility
            if (container_.find(key) == container_.end()) {
                container_[key] = expanded;
            }
        } else {
            container_[key] = std::move(expanded);
        }
    }
    return true;
}

bool config::save(const std::string& file_path) const {
    std::map<std::string, std::string> sorted_entries;
    std::string target;
    {
        std::shared_lock<std::shared_mutex> lock(mtx_);
        target = file_path.empty() ? file_name_ : file_path;
        for (const auto& [k, v] : container_) {
            sorted_entries.emplace(k, v);
        }
    }
    if (target.empty()) {
        return false;
    }
    std::ofstream ofs(target, std::ios::trunc);
    if (!ofs) {
        return false;
    }
    for (const auto& [k, v] : sorted_entries) {
        ofs << k << " = " << v << '\n';
    }
    return ofs.good();
}

bool config::has_key(const std::string& key) const {
    std::shared_lock<std::shared_mutex> lock(mtx_);
    return container_.find(key) != container_.end();
}

std::string config::get_value(const std::string& key, const std::string& default_val) const {
    std::shared_lock<std::shared_mutex> lock(mtx_);
    auto it = container_.find(key);
    return (it != container_.end()) ? it->second : default_val;
}

int config::get_int(const std::string& key, int default_val) const {
    const std::string val = get_value(key);
    if (auto parsed = try_parse_number<int>(val)) {
        return *parsed;
    }
    return default_val;
}

int64_t config::get_int64(const std::string& key, int64_t default_val) const {
    const std::string val = get_value(key);
    if (auto parsed = try_parse_number<int64_t>(val)) {
        return *parsed;
    }
    return default_val;
}

double config::get_double(const std::string& key, double default_val) const {
    const std::string val = get_value(key);
    if (auto parsed = try_parse_number<double>(val)) {
        return *parsed;
    }
    return default_val;
}

bool config::get_bool(const std::string& key, bool default_val) const {
    const std::string val = get_value(key);
    if (val.empty()) {
        return default_val;
    }
    return string_to_bool(val);
}

void config::set_value(const std::string& key, const std::string& val) {
    std::unique_lock<std::shared_mutex> lock(mtx_);
    container_[key] = val;
}

void config::clear() {
    std::unique_lock<std::shared_mutex> lock(mtx_);
    container_.clear();
}

void init_config(const std::string& file_name) {
    if (!config::instance()->init(file_name)) {
        throw instance_init_error("Failed to initialize config file: " + file_name);
    }
}

} // namespace coral
