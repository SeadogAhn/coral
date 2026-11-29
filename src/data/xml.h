/*!
    \file       xml.h
    \brief      Zero-dependency XML 1.0 DOM node, parser, XPath-lite query, serializer, and JSON converter
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_DATA_XML_H
#define CORAL_DATA_XML_H

#include "exception.h"
#include "json.h"
#include "platform.h"
#include "result.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace coral {

enum class xml_node_kind {
    element,
    text,
    cdata,
    comment,
    processing_instruction
};

struct xml_attribute {
    std::string name;
    std::string value;

    bool operator==(const xml_attribute& rhs) const noexcept {
        return name == rhs.name && value == rhs.value;
    }
    bool operator!=(const xml_attribute& rhs) const noexcept {
        return !(*this == rhs);
    }
};

struct xml_parse_options {
    bool preserve_comments = false;          //!< Retain `<!-- ... -->` comment nodes in DOM
    bool preserve_cdata_nodes = false;       //!< Retain distinct CDATA nodes (false merges into text)
    bool preserve_whitespace_text = false;   //!< Keep indentation-only text nodes between elements
    size_t max_depth = 256;                  //!< Maximum element nesting depth (DoS / stack guard)
};

struct xml_write_options {
    int indent = 2;                          //!< Spaces per level (< 0 emits compact single-line XML)
    bool include_declaration = true;         //!< Prepend `<?xml version="..." encoding="..."?>`
    bool self_close_empty = true;            //!< Emit `<tag/>` for childless elements
    std::string version = "1.0";
    std::string encoding = "UTF-8";
};

//! Escape special XML characters (`&`, `<`, `>`, and `"`/`'` when `is_attribute == true`)
CORAL_API std::string xml_escape(std::string_view raw, bool is_attribute = true);

//! Unescape XML predefined entities (`&amp;`, `&lt;`, etc.) and numeric refs (`&#...;`, `&#x...;`)
CORAL_API std::string xml_unescape(std::string_view escaped);

class CORAL_API xml_node {
public:
    xml_node() = default;
    explicit xml_node(std::string name, xml_node_kind node_kind = xml_node_kind::element);

    static xml_node make_element(std::string name, std::string text_content = "");
    static xml_node make_text(std::string content);
    static xml_node make_cdata(std::string content);
    static xml_node make_comment(std::string content);
    static xml_node make_pi(std::string target, std::string instruction_data);

    // Node classification & qualified name helpers
    xml_node_kind kind() const noexcept { return kind_; }
    bool is_element() const noexcept { return kind_ == xml_node_kind::element; }
    bool is_text() const noexcept    { return kind_ == xml_node_kind::text; }
    bool is_cdata() const noexcept   { return kind_ == xml_node_kind::cdata; }
    bool is_comment() const noexcept { return kind_ == xml_node_kind::comment; }
    bool is_pi() const noexcept      { return kind_ == xml_node_kind::processing_instruction; }

    const std::string& name() const noexcept { return name_; }
    void set_name(std::string new_name) { name_ = std::move(new_name); }

    std::string_view prefix() const noexcept;
    std::string_view local_name() const noexcept;

    // Attributes (preserves insertion order)
    const std::vector<xml_attribute>& attributes() const noexcept { return attributes_; }
    bool has_attr(std::string_view attr_name) const noexcept;
    std::string attr(std::string_view attr_name, const std::string& fallback = "") const;
    int64_t attr_int(std::string_view attr_name, int64_t fallback = 0) const noexcept;
    double attr_double(std::string_view attr_name, double fallback = 0.0) const noexcept;
    bool attr_bool(std::string_view attr_name, bool fallback = false) const noexcept;

    xml_node& set_attr(std::string attr_name, std::string attr_val);
    xml_node& set_attr(std::string attr_name, const char* attr_val);
    xml_node& set_attr(std::string attr_name, int64_t attr_val);
    xml_node& set_attr(std::string attr_name, int attr_val);
    xml_node& set_attr(std::string attr_name, double attr_val);
    xml_node& set_attr(std::string attr_name, bool attr_val);
    bool remove_attr(std::string_view attr_name);
    void clear_attrs() noexcept { attributes_.clear(); }

    // Text & value accessors
    const std::string& raw_value() const noexcept { return value_; }
    void set_raw_value(std::string val) { value_ = std::move(val); }

    //! Direct text content of this element (concatenates direct text/CDATA children)
    std::string text() const;
    //! Recursive text content across all descendant elements
    std::string inner_text() const;

    int64_t text_int(int64_t fallback = 0) const noexcept;
    double text_double(double fallback = 0.0) const noexcept;
    bool text_bool(bool fallback = false) const noexcept;

    //! Replace direct text/CDATA children with a single text value
    xml_node& set_text(std::string content);

    // Child management & traversal
    const std::vector<xml_node>& children() const noexcept { return children_; }
    std::vector<xml_node>& children() noexcept { return children_; }
    size_t child_count() const noexcept { return children_.size(); }
    bool empty() const noexcept { return children_.empty() && value_.empty(); }

    xml_node& add_child(xml_node child);
    xml_node& add_element(std::string child_name, std::string child_text = "");
    xml_node& add_cdata(std::string content);
    xml_node& add_comment(std::string content);

    bool remove_children(std::string_view child_name);
    void clear_children() noexcept { children_.clear(); }

    const xml_node* child(std::string_view child_name) const noexcept;
    xml_node* child(std::string_view child_name) noexcept;
    std::vector<const xml_node*> children_named(std::string_view child_name) const;
    std::string child_text(std::string_view child_name, const std::string& fallback = "") const;

    //! XPath-lite query relative to this node (supports `a/b/c`, `item[0]`, `user[@id='42']`, `//tag`)
    const xml_node* find_first(std::string_view path) const;
    std::vector<const xml_node*> find_all(std::string_view path) const;
    std::string path_text(std::string_view path, const std::string& fallback = "") const;

    //! Serialize this node subtree to XML text (`indent < 0` produces compact single-line XML)
    std::string dump(int indent = -1) const;
    std::string to_string(const xml_write_options& opts = {}) const;

    //! Convert XML subtree into `coral::json` (`@attributes`, `#text`, repeated tags -> JSON array)
    json to_json() const;

    bool operator==(const xml_node& rhs) const noexcept;
    bool operator!=(const xml_node& rhs) const noexcept { return !(*this == rhs); }

private:
    void dump_impl(std::string& out, const xml_write_options& opts, int depth) const;

    xml_node_kind kind_ = xml_node_kind::element;
    std::string name_;
    std::string value_;
    std::vector<xml_attribute> attributes_;
    std::vector<xml_node> children_;

    friend class xml_document;
};

class CORAL_API xml_document {
public:
    xml_document() = default;
    explicit xml_document(xml_node root_node);

    //! Parse XML document; throws `coral::parse_error` with `line:col` on malformed XML
    static xml_document parse(std::string_view xml_text, const xml_parse_options& opts = {});
    //! Exception-free XML parser returning `coral::result<xml_document>`
    static result<xml_document> try_parse(std::string_view xml_text, const xml_parse_options& opts = {});
    //! Load and parse an XML file from disk
    static xml_document load_file(const std::string& file_path, const xml_parse_options& opts = {});

    //! Serialize full XML document (`indent < 0` produces compact XML)
    std::string dump(int indent = 2, bool include_declaration = true) const;
    std::string to_string(const xml_write_options& opts = {}) const;
    //! Atomically write XML document to disk
    void save_file(const std::string& file_path, const xml_write_options& opts = {}) const;

    bool has_root() const noexcept { return !root_.name().empty(); }
    const xml_node& root() const noexcept { return root_; }
    xml_node& root() noexcept { return root_; }
    void set_root(xml_node root_node) { root_ = std::move(root_node); }

    const std::string& version() const noexcept { return version_; }
    void set_version(std::string ver) { version_ = std::move(ver); }

    const std::string& encoding() const noexcept { return encoding_; }
    void set_encoding(std::string enc) { encoding_ = std::move(enc); }

    const std::vector<xml_node>& prolog_nodes() const noexcept { return prolog_nodes_; }
    void add_prolog_node(xml_node node) { prolog_nodes_.push_back(std::move(node)); }

    //! Query document via root-aware or relative XPath-lite path (`/root/a/b`, `a/b`, `//item[@id='1']`)
    const xml_node* find_first(std::string_view path) const;
    std::vector<const xml_node*> find_all(std::string_view path) const;
    std::string path_text(std::string_view path, const std::string& fallback = "") const;

    //! Convert root element into `coral::json` object (`{ "<root_tag>": ... }`)
    json to_json() const;

private:
    std::string version_ = "1.0";
    std::string encoding_ = "UTF-8";
    std::vector<xml_node> prolog_nodes_;
    xml_node root_;
};

} // namespace coral

#endif // CORAL_DATA_XML_H
