/*!
    \file       json.h
    \brief      Zero-dependency RFC 8259 JSON value, parser, and serializer
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_DATA_JSON_H
#define CORAL_DATA_JSON_H

#include "exception.h"
#include "platform.h"
#include "result.h"

#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace coral {

class CORAL_API json {
public:
    using array_t  = std::vector<json>;
    using object_t = std::map<std::string, json>;

    enum class kind {
        null_value,
        boolean,
        integer,
        floating,
        string,
        array,
        object
    };

    json() noexcept : storage_(std::monostate{}) {}
    json(std::nullptr_t) noexcept : storage_(std::monostate{}) {}
    json(bool b) noexcept : storage_(b) {}
    json(int v) noexcept : storage_(static_cast<int64_t>(v)) {}
    json(int64_t v) noexcept : storage_(v) {}
    json(uint32_t v) noexcept : storage_(static_cast<int64_t>(v)) {}
    json(double d) noexcept : storage_(d) {}
    json(const char* s) : storage_(std::string(s ? s : "")) {}
    json(std::string s) : storage_(std::move(s)) {}
    json(std::string_view sv) : storage_(std::string(sv)) {}
    json(array_t arr) : storage_(std::move(arr)) {}
    json(object_t obj) : storage_(std::move(obj)) {}

    static json object() { return json(object_t{}); }
    static json array()  { return json(array_t{}); }

    //! Parse JSON text; throws coral::parse_error on invalid input
    static json parse(std::string_view input);
    //! Exception-free JSON parser returning coral::result<json>
    static result<json> try_parse(std::string_view input);

    //! Serialize JSON to string (indent < 0 produces compact single-line JSON)
    std::string dump(int indent = -1) const;

    kind type() const noexcept;
    bool is_null() const noexcept    { return type() == kind::null_value; }
    bool is_bool() const noexcept    { return type() == kind::boolean; }
    bool is_int() const noexcept     { return type() == kind::integer; }
    bool is_number() const noexcept  { return is_int() || type() == kind::floating; }
    bool is_string() const noexcept  { return type() == kind::string; }
    bool is_array() const noexcept   { return type() == kind::array; }
    bool is_object() const noexcept  { return type() == kind::object; }

    size_t size() const noexcept;
    bool empty() const noexcept;

    // Safe typed getters with defaults
    bool as_bool(bool fallback = false) const noexcept;
    int64_t as_int(int64_t fallback = 0) const noexcept;
    double as_double(double fallback = 0.0) const noexcept;
    std::string as_string(const std::string& fallback = "") const;

    const array_t& as_array() const;
    array_t& as_array();
    const object_t& as_object() const;
    object_t& as_object();

    // Array & Object mutation / lookup
    void push_back(json val);
    bool contains(const std::string& key) const noexcept;

    json& operator[](const std::string& key);
    const json& operator[](const std::string& key) const noexcept;
    const json& at(const std::string& key) const;

    json& operator[](size_t index);
    const json& operator[](size_t index) const;

    bool operator==(const json& rhs) const noexcept { return storage_ == rhs.storage_; }
    bool operator!=(const json& rhs) const noexcept { return storage_ != rhs.storage_; }

private:
    void dump_impl(std::string& out, int indent, int depth) const;

    std::variant<
        std::monostate,
        bool,
        int64_t,
        double,
        std::string,
        array_t,
        object_t
    > storage_;
};

} // namespace coral

#endif // CORAL_DATA_JSON_H
