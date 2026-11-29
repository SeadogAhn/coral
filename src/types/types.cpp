/*!
    \file       types.cpp
    \brief      Implementation of net_msg_t and db_data_set_t
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "types.h"

#include <sstream>

namespace coral {

namespace {
constexpr uint32_t max_net_msg_frame_bytes = 64u * 1024u * 1024u; // 64 MiB safety cap
} // namespace

void net_msg_t::data_container(const key_type& key, const value_type& value) {
    data_container_[key] = value;
}

const net_msg_t::value_type& net_msg_t::data_container(const key_type& key) const {
    auto it = data_container_.find(key);
    if (it == data_container_.end()) {
        throw coral::domain_error("There is no '" + key + "' in net_msg_t::data_container.");
    }
    return it->second;
}

byte_buffer net_msg_t::serialize() const {
    byte_buffer payload(256, byte_order::big_endian);
    payload.write_i32(static_cast<int32_t>(cmd));
    payload.write_u32(static_cast<uint32_t>(data_container_.size()));

    for (const auto& [key, val] : data_container_) {
        payload.write_string(key);
        const std::type_info& ti = val.type();

        if (ti == typeid(bool)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_bool]));
            payload.write_bool(std::any_cast<bool>(val));
        } else if (ti == typeid(char)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_char]));
            payload.write_i8(static_cast<int8_t>(std::any_cast<char>(val)));
        } else if (ti == typeid(int)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_int]));
            payload.write_i32(static_cast<int32_t>(std::any_cast<int>(val)));
        } else if (ti == typeid(long)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_long]));
            payload.write_i64(static_cast<int64_t>(std::any_cast<long>(val)));
        } else if (ti == typeid(long long)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_longlong]));
            payload.write_i64(static_cast<int64_t>(std::any_cast<long long>(val)));
        } else if (ti == typeid(unsigned char)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_uchar]));
            payload.write_u8(std::any_cast<unsigned char>(val));
        } else if (ti == typeid(unsigned int)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_uint]));
            payload.write_u32(static_cast<uint32_t>(std::any_cast<unsigned int>(val)));
        } else if (ti == typeid(unsigned long)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_ulong]));
            payload.write_u64(static_cast<uint64_t>(std::any_cast<unsigned long>(val)));
        } else if (ti == typeid(unsigned long long)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_ulonglong]));
            payload.write_u64(static_cast<uint64_t>(std::any_cast<unsigned long long>(val)));
        } else if (ti == typeid(float)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_float]));
            payload.write_f32(std::any_cast<float>(val));
        } else if (ti == typeid(double)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_double]));
            payload.write_f64(std::any_cast<double>(val));
        } else if (ti == typeid(char*)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_string]));
            const char* cstr = std::any_cast<char*>(val);
            payload.write_string(cstr ? std::string_view(cstr) : std::string_view());
        } else if (ti == typeid(const char*)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_string]));
            const char* cstr = std::any_cast<const char*>(val);
            payload.write_string(cstr ? std::string_view(cstr) : std::string_view());
        } else if (ti == typeid(std::string)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_string]));
            payload.write_string(std::any_cast<const std::string&>(val));
        } else if (ti == typeid(std::vector<uint8_t>)) {
            payload.write_u8(static_cast<uint8_t>(net_msg_type_code[net_msg_type_bytes]));
            const auto& raw = std::any_cast<const std::vector<uint8_t>&>(val);
            payload.write_u32(static_cast<uint32_t>(raw.size()));
            payload.write_bytes(raw.data(), raw.size());
        } else {
            throw domain_error("Unsupported std::any value type in net_msg_t for key: " + key);
        }
    }

    return payload;
}

void net_msg_t::deserialize(byte_buffer& buf) {
    data_container_.clear();
    cmd = static_cast<int>(buf.read_i32());
    const uint32_t entry_count = buf.read_u32();
    data_container_.reserve(entry_count);

    for (uint32_t i = 0; i < entry_count; ++i) {
        std::string key = buf.read_string();
        const char type_code = static_cast<char>(buf.read_u8());

        switch (type_code) {
        case net_msg_type_code[net_msg_type_bool]:
            data_container_[std::move(key)] = buf.read_bool();
            break;
        case net_msg_type_code[net_msg_type_char]:
            data_container_[std::move(key)] = static_cast<char>(buf.read_i8());
            break;
        case net_msg_type_code[net_msg_type_int]:
            data_container_[std::move(key)] = static_cast<int>(buf.read_i32());
            break;
        case net_msg_type_code[net_msg_type_long]:
            data_container_[std::move(key)] = static_cast<long>(buf.read_i64());
            break;
        case net_msg_type_code[net_msg_type_longlong]:
            data_container_[std::move(key)] = static_cast<long long>(buf.read_i64());
            break;
        case net_msg_type_code[net_msg_type_uchar]:
            data_container_[std::move(key)] = static_cast<unsigned char>(buf.read_u8());
            break;
        case net_msg_type_code[net_msg_type_uint]:
            data_container_[std::move(key)] = static_cast<unsigned int>(buf.read_u32());
            break;
        case net_msg_type_code[net_msg_type_ulong]:
            data_container_[std::move(key)] = static_cast<unsigned long>(buf.read_u64());
            break;
        case net_msg_type_code[net_msg_type_ulonglong]:
            data_container_[std::move(key)] = static_cast<unsigned long long>(buf.read_u64());
            break;
        case net_msg_type_code[net_msg_type_float]:
            data_container_[std::move(key)] = buf.read_f32();
            break;
        case net_msg_type_code[net_msg_type_double]:
            data_container_[std::move(key)] = buf.read_f64();
            break;
        case net_msg_type_code[net_msg_type_string]:
            data_container_[std::move(key)] = buf.read_string();
            break;
        case net_msg_type_code[net_msg_type_bytes]: {
            const uint32_t raw_len = buf.read_u32();
            if (raw_len > max_net_msg_frame_bytes) {
                throw stream_error("net_msg_t raw bytes exceed frame limit");
            }
            std::vector<uint8_t> raw(raw_len);
            if (raw_len > 0) {
                buf.read_bytes(raw.data(), raw_len);
            }
            data_container_[std::move(key)] = std::move(raw);
            break;
        }
        default:
            throw stream_error(std::string("Unknown net_msg_t type code: ") + type_code);
        }
    }
}

int net_msg_t::write_to_network(socket_t fd) const {
    byte_buffer payload = serialize();
    if (payload.size() > max_net_msg_frame_bytes) {
        throw network_error("net_msg_t frame exceeds 64 MiB maximum size");
    }

    byte_buffer wire_frame(payload.size() + sizeof(uint32_t), byte_order::big_endian);
    wire_frame.write_u32(static_cast<uint32_t>(payload.size()));
    wire_frame.write_bytes(payload.data(), payload.size());

    const ptrdiff_t sent = send_all(fd, wire_frame.data(), wire_frame.size());
    if (sent < 0) {
        throw network_error("Failed to send net_msg_t over socket");
    }
    return static_cast<int>(sent);
}

int net_msg_t::read_from_network(socket_t fd) {
    clear_data_container();
    uint32_t net_len = 0;
    const ptrdiff_t hdr_rc = recv_all(fd, &net_len, sizeof(net_len));
    if (hdr_rc == 0) {
        cmd = -1;
        return 0;
    }
    if (hdr_rc < 0) {
        throw network_error("Failed to read net_msg_t frame header from socket");
    }

    const uint32_t payload_len = net_to_host32(net_len);
    if (payload_len == 0 || payload_len > max_net_msg_frame_bytes) {
        throw network_error("Invalid net_msg_t frame payload size");
    }

    std::vector<uint8_t> raw_payload(payload_len);
    const ptrdiff_t body_rc = recv_all(fd, raw_payload.data(), payload_len);
    if (body_rc <= 0) {
        throw network_error("Failed to read net_msg_t frame body from socket");
    }

    byte_buffer buf(std::move(raw_payload), byte_order::big_endian);
    deserialize(buf);
    return static_cast<int>(sizeof(net_len) + payload_len);
}

void net_msg_t::clear() noexcept {
    cmd = -1;
    clear_data_container();
}

void net_msg_t::clear_data_container() noexcept {
    data_container_.clear();
}

std::string net_msg_t::to_string() const {
    std::ostringstream oss;
    oss << "CMD:" << cmd << ",SIZE:" << size() << ",DATA:";
    for (const auto& [key, val] : data_container_) {
        oss << key << '=';
        const std::type_info& ti = val.type();
        if      (ti == typeid(bool))               oss << (std::any_cast<bool>(val) ? "true" : "false");
        else if (ti == typeid(char))               oss << std::any_cast<char>(val);
        else if (ti == typeid(int))                oss << std::any_cast<int>(val);
        else if (ti == typeid(long))               oss << std::any_cast<long>(val);
        else if (ti == typeid(long long))          oss << std::any_cast<long long>(val);
        else if (ti == typeid(unsigned char))      oss << static_cast<unsigned>(std::any_cast<unsigned char>(val));
        else if (ti == typeid(unsigned int))       oss << std::any_cast<unsigned int>(val);
        else if (ti == typeid(unsigned long))      oss << std::any_cast<unsigned long>(val);
        else if (ti == typeid(unsigned long long)) oss << std::any_cast<unsigned long long>(val);
        else if (ti == typeid(float))              oss << std::any_cast<float>(val);
        else if (ti == typeid(double))             oss << std::any_cast<double>(val);
        else if (ti == typeid(char*))              oss << (std::any_cast<char*>(val) ? std::any_cast<char*>(val) : "");
        else if (ti == typeid(const char*))        oss << (std::any_cast<const char*>(val) ? std::any_cast<const char*>(val) : "");
        else if (ti == typeid(std::string))        oss << std::any_cast<const std::string&>(val);
        else if (ti == typeid(std::vector<uint8_t>)) oss << "<bytes:" << std::any_cast<const std::vector<uint8_t>&>(val).size() << ">";
        oss << ',';
    }
    return oss.str();
}

int db_data_set_t::col_name_pos(const std::string& col_name) const {
    auto it = std::find(col_names.begin(), col_names.end(), col_name);
    if (it == col_names.end()) {
        throw coral::data_find_error("Column not found in db_data_set_t: " + col_name);
    }
    return static_cast<int>(std::distance(col_names.begin(), it));
}

void db_data_set_t::clear() noexcept {
    col_names.clear();
    data_container.clear();
}

} // namespace coral

std::ostream& operator<<(std::ostream& os, const coral::net_msg_t& msg) {
    os << msg.to_string();
    return os;
}

std::ostream& operator<<(std::ostream& os, const coral::db_data_set_t& db_data_set) {
    for (size_t i = 0; i < db_data_set.col_names.size(); ++i) {
        if (i > 0) os << ',';
        os << db_data_set.col_names[i];
    }
    os << '\n';
    for (const auto& rec : db_data_set.data_container) {
        for (size_t i = 0; i < rec.size(); ++i) {
            if (i > 0) os << ',';
            os << rec[i];
        }
        os << '\n';
    }
    return os;
}
