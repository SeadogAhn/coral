/*!
    \file       config.h
    \brief      Thread-safe INI / KEY=VALUE configuration manager with env interpolation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_CONFIG_H__
#define __CORAL_CONFIG_H__

#include "exception.h"
#include "platform.h"
#include "variables.h"

#include <cstdint>
#include <fstream>
#include <shared_mutex>
#include <string>
#include <unordered_map>

namespace coral {

class CORAL_API config {
public:
    using container_t = std::unordered_map<std::string, std::string>;

    static config* instance();

    //! Load configuration file (if relative or empty, resolves against coral::dir_config() if needed)
    bool init(const std::string& file_name = "");
    bool reload();
    bool save(const std::string& file_path = "") const;

    bool has_key(const std::string& key) const;
    std::string get_value(const std::string& key, const std::string& default_val = "") const;
    int get_int(const std::string& key, int default_val = 0) const;
    int64_t get_int64(const std::string& key, int64_t default_val = 0) const;
    double get_double(const std::string& key, double default_val = 0.0) const;
    bool get_bool(const std::string& key, bool default_val = false) const;

    void set_value(const std::string& key, const std::string& val);
    void clear();

private:
    config() = default;
    ~config() = default;
    config(const config&) = delete;
    config& operator=(const config&) = delete;

    bool parse_stream(std::istream& is);
    static std::string expand_env_vars(const std::string& raw);

    mutable std::shared_mutex mtx_;
    std::string file_name_;
    container_t container_;
};

CORAL_API void init_config(const std::string& file_name = "");

} // namespace coral

#endif // __CORAL_CONFIG_H__
