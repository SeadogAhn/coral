/*!
    \file       json.cpp
    \brief      RFC 8259 JSON parser and serializer implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace coral {

namespace {

void append_utf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

void escape_json_string(std::string_view sv, std::string& out) {
    out.push_back('"');
    for (char raw : sv) {
        const auto ch = static_cast<unsigned char>(raw);
        switch (ch) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b";  break;
        case '\f': out += "\\f";  break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (ch < 0x20u) {
                char buf[8] = {0};
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
                out += buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

class json_parser {
public:
    explicit json_parser(std::string_view src) : src_(src) {}

    json parse_root() {
        skip_ws();
        json val = parse_value(0);
        skip_ws();
        if (pos_ != src_.size()) {
            fail("Unexpected trailing characters after JSON value");
        }
        return val;
    }

private:
    static constexpr int max_depth = 256;

    [[noreturn]] void fail(const std::string& msg) const {
        throw parse_error("JSON parse error at offset " + std::to_string(pos_) + ": " + msg);
    }

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= src_.size()) fail("Unexpected end of JSON input");
        return src_[pos_];
    }

    char get() {
        if (pos_ >= src_.size()) fail("Unexpected end of JSON input");
        return src_[pos_++];
    }

    void consume_literal(std::string_view lit) {
        if (src_.substr(pos_, lit.size()) != lit) {
            fail("Invalid literal, expected '" + std::string(lit) + "'");
        }
        pos_ += lit.size();
    }

    uint16_t parse_hex4() {
        if (pos_ + 4 > src_.size()) {
            fail("Incomplete \\uXXXX escape sequence");
        }
        uint16_t code = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            code <<= 4;
            if (c >= '0' && c <= '9')      code |= static_cast<uint16_t>(c - '0');
            else if (c >= 'a' && c <= 'f') code |= static_cast<uint16_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') code |= static_cast<uint16_t>(c - 'A' + 10);
            else fail("Invalid hex digit in \\uXXXX escape");
        }
        return code;
    }

    std::string parse_string() {
        if (get() != '"') fail("Expected '\"'");
        std::string out;
        while (true) {
            if (pos_ >= src_.size()) {
                fail("Unterminated string literal");
            }
            const char c = src_[pos_++];
            if (c == '"') {
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                fail("Unescaped control character in string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char esc = get();
            switch (esc) {
            case '"':  out.push_back('"');  break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/');  break;
            case 'b':  out.push_back('\b'); break;
            case 'f':  out.push_back('\f'); break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            case 'u': {
                uint32_t cp = parse_hex4();
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        const uint32_t low = parse_hex4();
                        if (low >= 0xDC00u && low <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        } else {
                            fail("Invalid UTF-16 low surrogate");
                        }
                    } else {
                        fail("Missing UTF-16 low surrogate");
                    }
                }
                append_utf8(out, cp);
                break;
            }
            default:
                fail(std::string("Invalid escape character '\\") + esc + "'");
            }
        }
    }

    json parse_number() {
        const size_t start = pos_;
        bool is_float = false;

        if (src_[pos_] == '-') ++pos_;
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            fail("Invalid number literal");
        }
        if (src_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }

        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                fail("Invalid fractional part in number");
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }

        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                fail("Invalid exponent in number");
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }

        const std::string token(src_.substr(start, pos_ - start));
        if (!is_float) {
            try {
                size_t idx = 0;
                const long long iv = std::stoll(token, &idx, 10);
                if (idx == token.size()) {
                    return json(static_cast<int64_t>(iv));
                }
            } catch (...) {
                // Overflowed int64 -> fall through to double
            }
        }
        std::istringstream iss(token);
        iss.imbue(std::locale::classic());
        double dv = 0.0;
        iss >> dv;
        if (iss.fail()) {
            fail("Numeric value out of range");
        }
        return json(dv);
    }

    json parse_array(int depth) {
        get(); // '['
        json::array_t arr;
        skip_ws();
        if (peek() == ']') {
            get();
            return json(std::move(arr));
        }
        while (true) {
            skip_ws();
            arr.push_back(parse_value(depth + 1));
            skip_ws();
            const char c = get();
            if (c == ']') break;
            if (c != ',') fail("Expected ',' or ']' in array");
        }
        return json(std::move(arr));
    }

    json parse_object(int depth) {
        get(); // '{'
        json::object_t obj;
        skip_ws();
        if (peek() == '}') {
            get();
            return json(std::move(obj));
        }
        while (true) {
            skip_ws();
            if (peek() != '"') fail("Expected string key in object");
            std::string key = parse_string();
            skip_ws();
            if (get() != ':') fail("Expected ':' after object key");
            skip_ws();
            obj[std::move(key)] = parse_value(depth + 1);
            skip_ws();
            const char c = get();
            if (c == '}') break;
            if (c != ',') fail("Expected ',' or '}' in object");
        }
        return json(std::move(obj));
    }

    json parse_value(int depth) {
        if (depth > max_depth) {
            fail("Maximum JSON nesting depth exceeded");
        }
        skip_ws();
        const char c = peek();
        switch (c) {
        case 'n': consume_literal("null");  return json(nullptr);
        case 't': consume_literal("true");  return json(true);
        case 'f': consume_literal("false"); return json(false);
        case '"': return json(parse_string());
        case '[': return parse_array(depth);
        case '{': return parse_object(depth);
        default:
            if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
                return parse_number();
            }
            fail(std::string("Unexpected character '") + c + "'");
        }
    }

    std::string_view src_;
    size_t pos_ = 0;
};

} // namespace

json json::parse(std::string_view input) {
    return json_parser(input).parse_root();
}

result<json> json::try_parse(std::string_view input) {
    try {
        return json::parse(input);
    } catch (const coral::exception& e) {
        return make_error(e.what(), e.code());
    } catch (const std::exception& e) {
        return make_error(e.what(), -1);
    }
}

json::kind json::type() const noexcept {
    switch (storage_.index()) {
    case 0: return kind::null_value;
    case 1: return kind::boolean;
    case 2: return kind::integer;
    case 3: return kind::floating;
    case 4: return kind::string;
    case 5: return kind::array;
    case 6: return kind::object;
    default: return kind::null_value;
    }
}

size_t json::size() const noexcept {
    if (is_array())  return std::get<array_t>(storage_).size();
    if (is_object()) return std::get<object_t>(storage_).size();
    if (is_string()) return std::get<std::string>(storage_).size();
    return is_null() ? 0 : 1;
}

bool json::empty() const noexcept {
    if (is_null())   return true;
    if (is_array())  return std::get<array_t>(storage_).empty();
    if (is_object()) return std::get<object_t>(storage_).empty();
    if (is_string()) return std::get<std::string>(storage_).empty();
    return false;
}

bool json::as_bool(bool fallback) const noexcept {
    if (is_bool()) return std::get<bool>(storage_);
    if (is_int())  return std::get<int64_t>(storage_) != 0;
    return fallback;
}

int64_t json::as_int(int64_t fallback) const noexcept {
    if (is_int())                   return std::get<int64_t>(storage_);
    if (type() == kind::floating)   return static_cast<int64_t>(std::get<double>(storage_));
    if (is_bool())                  return std::get<bool>(storage_) ? 1 : 0;
    return fallback;
}

double json::as_double(double fallback) const noexcept {
    if (type() == kind::floating) return std::get<double>(storage_);
    if (is_int())                 return static_cast<double>(std::get<int64_t>(storage_));
    return fallback;
}

std::string json::as_string(const std::string& fallback) const {
    if (is_string()) return std::get<std::string>(storage_);
    return fallback;
}

const json::array_t& json::as_array() const {
    if (!is_array()) throw domain_error("JSON value is not an array");
    return std::get<array_t>(storage_);
}

json::array_t& json::as_array() {
    if (!is_array()) throw domain_error("JSON value is not an array");
    return std::get<array_t>(storage_);
}

const json::object_t& json::as_object() const {
    if (!is_object()) throw domain_error("JSON value is not an object");
    return std::get<object_t>(storage_);
}

json::object_t& json::as_object() {
    if (!is_object()) throw domain_error("JSON value is not an object");
    return std::get<object_t>(storage_);
}

void json::push_back(json val) {
    if (is_null()) {
        storage_ = array_t{};
    }
    as_array().push_back(std::move(val));
}

bool json::contains(const std::string& key) const noexcept {
    if (!is_object()) return false;
    const auto& obj = std::get<object_t>(storage_);
    return obj.find(key) != obj.end();
}

json& json::operator[](const std::string& key) {
    if (is_null()) {
        storage_ = object_t{};
    }
    return as_object()[key];
}

const json& json::operator[](const std::string& key) const noexcept {
    static const json null_json{};
    if (!is_object()) {
        return null_json;
    }
    const auto& obj = std::get<object_t>(storage_);
    const auto it = obj.find(key);
    return (it != obj.end()) ? it->second : null_json;
}

const json& json::at(const std::string& key) const {
    const auto& obj = as_object();
    auto it = obj.find(key);
    if (it == obj.end()) {
        throw data_find_error("JSON key not found: " + key);
    }
    return it->second;
}

json& json::operator[](size_t index) {
    auto& arr = as_array();
    if (index >= arr.size()) throw domain_error("JSON array index out of bounds");
    return arr[index];
}

const json& json::operator[](size_t index) const {
    const auto& arr = as_array();
    if (index >= arr.size()) throw domain_error("JSON array index out of bounds");
    return arr[index];
}

std::string json::dump(int indent) const {
    std::string out;
    out.reserve(128);
    dump_impl(out, indent, 0);
    return out;
}

void json::dump_impl(std::string& out, int indent, int depth) const {
    const auto write_indent = [&](int d) {
        if (indent >= 0) {
            out.append(static_cast<size_t>(d * indent), ' ');
        }
    };

    switch (type()) {
    case kind::null_value:
        out += "null";
        break;
    case kind::boolean:
        out += std::get<bool>(storage_) ? "true" : "false";
        break;
    case kind::integer:
        out += std::to_string(std::get<int64_t>(storage_));
        break;
    case kind::floating: {
        const double d = std::get<double>(storage_);
        if (!std::isfinite(d)) {
            out += "null";
        } else {
            std::ostringstream oss;
            oss.imbue(std::locale::classic());
            oss.precision(15);
            oss << d;
            out += oss.str();
        }
        break;
    }
    case kind::string:
        escape_json_string(std::get<std::string>(storage_), out);
        break;
    case kind::array: {
        const auto& arr = std::get<array_t>(storage_);
        if (arr.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        if (indent >= 0) out.push_back('\n');
        for (size_t i = 0; i < arr.size(); ++i) {
            write_indent(depth + 1);
            arr[i].dump_impl(out, indent, depth + 1);
            if (i + 1 < arr.size()) out.push_back(',');
            if (indent >= 0) out.push_back('\n');
        }
        write_indent(depth);
        out.push_back(']');
        break;
    }
    case kind::object: {
        const auto& obj = std::get<object_t>(storage_);
        if (obj.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        if (indent >= 0) out.push_back('\n');
        size_t idx = 0;
        for (const auto& [k, v] : obj) {
            write_indent(depth + 1);
            escape_json_string(k, out);
            out += (indent >= 0) ? ": " : ":";
            v.dump_impl(out, indent, depth + 1);
            if (++idx < obj.size()) out.push_back(',');
            if (indent >= 0) out.push_back('\n');
        }
        write_indent(depth);
        out.push_back('}');
        break;
    }
    }
}

} // namespace coral
