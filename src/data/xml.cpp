/*!
    \file       xml.cpp
    \brief      Zero-dependency XML 1.0 DOM, parser, XPath-lite query, serializer, and JSON converter
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "xml.h"
#include "file_object.h"
#include "utility.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace coral {

namespace {

bool is_xml_space(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool is_all_xml_space(std::string_view sv) noexcept {
    for (char ch : sv) {
        if (!is_xml_space(ch)) {
            return false;
        }
    }
    return true;
}

bool is_name_start_char(unsigned char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') ||
           ch == '_' || ch == ':' || ch >= 0x80;
}

bool is_name_char(unsigned char ch) noexcept {
    return is_name_start_char(ch) ||
           (ch >= '0' && ch <= '9') ||
           ch == '-' || ch == '.';
}

bool append_utf8_codepoint(uint32_t cp, std::string& out) {
    if (cp == 0 || (cp >= 0xD800u && cp <= 0xDFFFu) || cp > 0x10FFFFu) {
        return false;
    }
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    return true;
}

std::string normalize_xml_newlines(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (size_t i = 0; i < sv.size(); ++i) {
        if (sv[i] == '\r') {
            if (i + 1 < sv.size() && sv[i + 1] == '\n') {
                ++i;
            }
            out.push_back('\n');
        } else {
            out.push_back(sv[i]);
        }
    }
    return out;
}

bool decode_xml_entities(std::string_view input,
                         bool normalize_crlf,
                         std::string& out,
                         std::string& err_reason) {
    out.clear();
    out.reserve(input.size());

    for (size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (normalize_crlf && ch == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                ++i;
            }
            out.push_back('\n');
            continue;
        }
        if (ch != '&') {
            out.push_back(ch);
            continue;
        }

        const size_t semi = input.find(';', i + 1);
        if (semi == std::string_view::npos || semi == i + 1) {
            err_reason = "Unterminated or empty XML entity reference";
            return false;
        }

        const std::string_view token = input.substr(i + 1, semi - (i + 1));
        if (token == "lt") {
            out.push_back('<');
        } else if (token == "gt") {
            out.push_back('>');
        } else if (token == "amp") {
            out.push_back('&');
        } else if (token == "quot") {
            out.push_back('"');
        } else if (token == "apos") {
            out.push_back('\'');
        } else if (token.front() == '#') {
            std::string_view digits = token.substr(1);
            int base = 10;
            if (!digits.empty() && (digits.front() == 'x' || digits.front() == 'X')) {
                base = 16;
                digits.remove_prefix(1);
            }
            if (digits.empty()) {
                err_reason = "Empty numeric character reference";
                return false;
            }
            uint32_t cp = 0;
            const auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), cp, base);
            if (ec != std::errc{} || ptr != digits.data() + digits.size() ||
                !append_utf8_codepoint(cp, out)) {
                err_reason = "Invalid Unicode codepoint in character reference: &" + std::string(token) + ";";
                return false;
            }
        } else {
            err_reason = "Unknown XML entity reference: &" + std::string(token) + ";";
            return false;
        }
        i = semi;
    }
    return true;
}

bool parse_bool_text(std::string_view sv, bool fallback) noexcept {
    const std::string_view trimmed = trim_view(sv);
    if (trimmed.empty()) {
        return fallback;
    }
    if (equals_ignore_case(trimmed, "true") || equals_ignore_case(trimmed, "yes") ||
        equals_ignore_case(trimmed, "on") || trimmed == "1") {
        return true;
    }
    if (equals_ignore_case(trimmed, "false") || equals_ignore_case(trimmed, "no") ||
        equals_ignore_case(trimmed, "off") || trimmed == "0") {
        return false;
    }
    return fallback;
}

double parse_double_text(std::string_view sv, double fallback) noexcept {
    const std::string_view trimmed = trim_view(sv);
    if (trimmed.empty()) {
        return fallback;
    }
    const std::string tmp(trimmed);
    char* end_ptr = nullptr;
    const double val = std::strtod(tmp.c_str(), &end_ptr);
    if (end_ptr == tmp.c_str() || *end_ptr != '\0') {
        return fallback;
    }
    return val;
}

void finalize_element_children(xml_node& elem, bool keep_ws) {
    auto& kids = elem.children();
    if (kids.empty()) {
        return;
    }

    // Merge consecutive text nodes
    std::vector<xml_node> merged;
    merged.reserve(kids.size());
    for (auto& k : kids) {
        if (k.is_text() && !merged.empty() && merged.back().is_text()) {
            merged.back().set_raw_value(merged.back().raw_value() + k.raw_value());
        } else {
            merged.push_back(std::move(k));
        }
    }

    if (!keep_ws && elem.attr("xml:space") != "preserve") {
        bool has_non_text = false;
        for (const auto& k : merged) {
            if (!k.is_text()) {
                has_non_text = true;
                break;
            }
        }
        if (has_non_text) {
            merged.erase(
                std::remove_if(merged.begin(), merged.end(), [](const xml_node& n) {
                    return n.is_text() && is_all_xml_space(n.raw_value());
                }),
                merged.end());
        }
    }

    kids = std::move(merged);
}

// =============================================================================
// Iterative Depth-Bounded W3C XML 1.0 Parser
// =============================================================================
class xml_parser_engine {
public:
    xml_parser_engine(std::string_view src, const xml_parse_options& opts)
        : src_(src), opts_(opts) {
        // Strip optional UTF-8 BOM
        if (src_.size() >= 3 &&
            static_cast<unsigned char>(src_[0]) == 0xEFu &&
            static_cast<unsigned char>(src_[1]) == 0xBBu &&
            static_cast<unsigned char>(src_[2]) == 0xBFu) {
            pos_ = 3;
        }
    }

    xml_document parse_document() {
        xml_document doc;
        bool seen_xml_decl = false;
        bool seen_any_token = false;

        // 1. Prolog before root element
        while (!eof()) {
            const bool had_ws = skip_spaces();
            if (eof()) {
                break;
            }
            if (peek() != '<') {
                fail("Unexpected character outside root element");
            }
            if (starts_at("<?xml") &&
                (pos_ + 5 < src_.size()) &&
                (is_xml_space(src_[pos_ + 5]) || src_[pos_ + 5] == '?')) {
                if (seen_any_token || seen_xml_decl || had_ws) {
                    if (seen_xml_decl || seen_any_token) {
                        fail("XML declaration must appear at the beginning of the document");
                    }
                }
                seen_xml_decl = true;
                seen_any_token = true;
                parse_xml_declaration(doc);
            } else if (starts_at("<?")) {
                seen_any_token = true;
                doc.add_prolog_node(parse_pi());
            } else if (starts_at("<!--")) {
                seen_any_token = true;
                xml_node cm = parse_comment();
                if (opts_.preserve_comments) {
                    doc.add_prolog_node(std::move(cm));
                }
            } else if (starts_at("<!DOCTYPE") || starts_at("<!doctype")) {
                seen_any_token = true;
                skip_doctype();
            } else if (starts_at("</") || starts_at("<!")) {
                fail("Unexpected markup construct in document prolog");
            } else {
                // Root element starts here!
                doc.set_root(parse_element_tree());
                break;
            }
        }

        if (!doc.has_root()) {
            fail("XML document does not contain a root element");
        }

        // 2. Trailing epilog (comments, PIs, whitespace only — no second root!)
        while (!eof()) {
            skip_spaces();
            if (eof()) {
                break;
            }
            if (starts_at("<!--")) {
                (void)parse_comment();
            } else if (starts_at("<?")) {
                if (starts_at("<?xml") &&
                    (pos_ + 5 < src_.size()) &&
                    (is_xml_space(src_[pos_ + 5]) || src_[pos_ + 5] == '?')) {
                    fail("Misplaced XML declaration after root element");
                }
                (void)parse_pi();
            } else {
                fail("Trailing content or multiple root elements are not allowed in XML");
            }
        }

        return doc;
    }

private:
    bool eof() const noexcept { return pos_ >= src_.size(); }
    char peek() const noexcept { return src_[pos_]; }

    bool starts_at(std::string_view prefix) const noexcept {
        return src_.substr(pos_).size() >= prefix.size() &&
               src_.substr(pos_, prefix.size()) == prefix;
    }

    void advance(size_t count = 1) noexcept {
        for (size_t i = 0; i < count && pos_ < src_.size(); ++i) {
            if (src_[pos_] == '\n') {
                ++line_;
                col_ = 1;
            } else {
                ++col_;
            }
            ++pos_;
        }
    }

    [[noreturn]] void fail(const std::string& reason) const {
        throw parse_error("XML parse error at line " + std::to_string(line_) +
                          ", col " + std::to_string(col_) + ": " + reason);
    }

    bool skip_spaces() noexcept {
        const size_t before = pos_;
        while (!eof() && is_xml_space(peek())) {
            advance();
        }
        return pos_ != before;
    }

    std::string_view parse_name() {
        if (eof() || !is_name_start_char(static_cast<unsigned char>(peek()))) {
            fail("Expected valid XML identifier name");
        }
        const size_t start = pos_;
        advance();
        while (!eof() && is_name_char(static_cast<unsigned char>(peek()))) {
            advance();
        }
        return src_.substr(start, pos_ - start);
    }

    std::string parse_quoted_attr_value() {
        if (eof() || (peek() != '"' && peek() != '\'')) {
            fail("Expected quoted attribute value ('\"' or '\\'')");
        }
        const char quote = peek();
        advance();
        const size_t start = pos_;
        while (!eof() && peek() != quote) {
            if (peek() == '<') {
                fail("Unescaped '<' is not allowed inside XML attribute value");
            }
            advance();
        }
        if (eof()) {
            fail("Unterminated XML attribute string literal");
        }
        const std::string_view raw_slice = src_.substr(start, pos_ - start);
        advance(); // consume closing quote

        std::string decoded;
        std::string err;
        if (!decode_xml_entities(raw_slice, true, decoded, err)) {
            fail(err);
        }
        // Per XML 1.0 §3.3.3 attribute-value normalization: raw tabs/newlines normalize to spaces
        std::string raw_norm;
        raw_norm.reserve(raw_slice.size());
        for (size_t i = 0; i < raw_slice.size(); ++i) {
            char c = raw_slice[i];
            if (c == '\r') {
                if (i + 1 < raw_slice.size() && raw_slice[i + 1] == '\n') ++i;
                raw_norm.push_back(' ');
            } else if (c == '\n' || c == '\t') {
                raw_norm.push_back(' ');
            } else {
                raw_norm.push_back(c);
            }
        }
        if (!decode_xml_entities(raw_norm, false, decoded, err)) {
            fail(err);
        }
        return decoded;
    }

    void parse_xml_declaration(xml_document& doc) {
        advance(5); // "<?xml"
        while (!eof()) {
            skip_spaces();
            if (starts_at("?>")) {
                advance(2);
                return;
            }
            const std::string_view attr_name = parse_name();
            skip_spaces();
            if (eof() || peek() != '=') {
                fail("Expected '=' in XML declaration");
            }
            advance();
            skip_spaces();
            std::string attr_val = parse_quoted_attr_value();
            if (attr_name == "version") {
                doc.set_version(std::move(attr_val));
            } else if (attr_name == "encoding") {
                doc.set_encoding(std::move(attr_val));
            }
        }
        fail("Unterminated XML declaration (missing '?>')");
    }

    xml_node parse_pi() {
        advance(2); // "<?"
        const std::string target(parse_name());
        if (equals_ignore_case(target, "xml")) {
            fail("'<?xml' target is reserved for the XML declaration at document start");
        }
        skip_spaces();
        const size_t data_start = pos_;
        while (!eof() && !starts_at("?>")) {
            advance();
        }
        if (eof()) {
            fail("Unterminated processing instruction (missing '?>')");
        }
        const std::string data(src_.substr(data_start, pos_ - data_start));
        advance(2);
        return xml_node::make_pi(target, data);
    }

    xml_node parse_comment() {
        advance(4); // "<!--"
        const size_t start = pos_;
        while (!eof()) {
            if (starts_at("-->")) {
                const std::string content = normalize_xml_newlines(src_.substr(start, pos_ - start));
                advance(3);
                return xml_node::make_comment(content);
            }
            if (starts_at("--")) {
                fail("'--' is not permitted inside an XML comment");
            }
            advance();
        }
        fail("Unterminated XML comment (missing '-->')");
    }

    xml_node parse_cdata() {
        advance(9); // "<![CDATA["
        const size_t start = pos_;
        while (!eof()) {
            if (starts_at("]]>")) {
                const std::string content = normalize_xml_newlines(src_.substr(start, pos_ - start));
                advance(3);
                return xml_node::make_cdata(content);
            }
            advance();
        }
        fail("Unterminated CDATA section (missing ']]>')");
    }

    void skip_doctype() {
        advance(9); // "<!DOCTYPE"
        int bracket_depth = 0;
        char active_quote = '\0';
        while (!eof()) {
            const char ch = peek();
            if (active_quote != '\0') {
                if (ch == active_quote) {
                    active_quote = '\0';
                }
                advance();
                continue;
            }
            if (ch == '"' || ch == '\'') {
                active_quote = ch;
                advance();
            } else if (ch == '[') {
                ++bracket_depth;
                advance();
            } else if (ch == ']') {
                if (bracket_depth > 0) {
                    --bracket_depth;
                }
                advance();
            } else if (ch == '>' && bracket_depth == 0) {
                advance();
                return;
            } else {
                advance();
            }
        }
        fail("Unterminated <!DOCTYPE ...> declaration");
    }

    xml_node parse_element_tree() {
        const size_t depth_cap = std::max<size_t>(1, opts_.max_depth);
        std::vector<xml_node> stack;
        stack.reserve(16);

        while (true) {
            if (eof()) {
                fail("Unexpected end of input; unclosed element <" + stack.back().name() + ">");
            }

            if (peek() != '<') {
                // Character data inside current open element
                const size_t text_start = pos_;
                while (!eof() && peek() != '<') {
                    if (starts_at("]]>")) {
                        fail("Unescaped ']]>' is not allowed in element text");
                    }
                    advance();
                }
                const std::string_view raw_text = src_.substr(text_start, pos_ - text_start);
                std::string decoded;
                std::string err;
                if (!decode_xml_entities(raw_text, true, decoded, err)) {
                    fail(err);
                }
                if (!decoded.empty()) {
                    stack.back().add_child(xml_node::make_text(std::move(decoded)));
                }
                continue;
            }

            // Starts with '<'
            if (starts_at("<!--")) {
                xml_node cm = parse_comment();
                if (opts_.preserve_comments) {
                    stack.back().add_child(std::move(cm));
                }
                continue;
            }
            if (starts_at("<![CDATA[")) {
                xml_node cd = parse_cdata();
                if (opts_.preserve_cdata_nodes) {
                    stack.back().add_child(std::move(cd));
                } else {
                    stack.back().add_child(xml_node::make_text(cd.raw_value()));
                }
                continue;
            }
            if (starts_at("<?")) {
                stack.back().add_child(parse_pi());
                continue;
            }
            if (starts_at("</")) {
                if (stack.empty()) {
                    fail("Unexpected closing tag");
                }
                advance(2);
                const std::string_view close_name = parse_name();
                skip_spaces();
                if (eof() || peek() != '>') {
                    fail("Expected '>' after closing tag </" + std::string(close_name) + ">");
                }
                advance();

                if (close_name != stack.back().name()) {
                    fail("Mismatched closing tag: expected </" + stack.back().name() +
                         ">, got </" + std::string(close_name) + ">");
                }

                xml_node finished = std::move(stack.back());
                stack.pop_back();
                finalize_element_children(finished, opts_.preserve_whitespace_text);

                if (stack.empty()) {
                    return finished;
                }
                stack.back().add_child(std::move(finished));
                continue;
            }
            if (starts_at("<!")) {
                fail("Unexpected declaration inside XML element");
            }

            // Opening element tag `<tag ...>` or `<tag .../>`
            if (stack.size() >= depth_cap) {
                fail("Maximum XML nesting depth exceeded (" + std::to_string(depth_cap) + ")");
            }

            advance(); // '<'
            xml_node elem(std::string(parse_name()), xml_node_kind::element);
            bool self_closing = false;

            while (!eof()) {
                const bool had_sep = skip_spaces();
                if (eof()) {
                    fail("Unterminated opening tag <" + elem.name() + ">");
                }
                if (starts_at("/>")) {
                    self_closing = true;
                    advance(2);
                    break;
                }
                if (peek() == '>') {
                    advance();
                    break;
                }
                if (!had_sep) {
                    fail("Expected whitespace between attributes in <" + elem.name() + ">");
                }

                const std::string attr_name(parse_name());
                if (elem.has_attr(attr_name)) {
                    fail("Duplicate XML attribute '" + attr_name + "' on <" + elem.name() + ">");
                }
                skip_spaces();
                if (eof() || peek() != '=') {
                    fail("Expected '=' after attribute '" + attr_name + "'");
                }
                advance();
                skip_spaces();
                std::string attr_val = parse_quoted_attr_value();
                elem.set_attr(attr_name, std::move(attr_val));
            }

            if (self_closing) {
                if (stack.empty()) {
                    return elem;
                }
                stack.back().add_child(std::move(elem));
            } else {
                stack.push_back(std::move(elem));
            }
        }
    }

    std::string_view src_;
    xml_parse_options opts_;
    size_t pos_ = 0;
    size_t line_ = 1;
    size_t col_ = 1;
};

// =============================================================================
// XPath-lite Step Parser & Evaluator
// =============================================================================
struct xpath_step_t {
    bool descendant_axis = false;      // `//` before this step
    std::string tag_name;              // `*` or element name
    bool has_index = false;
    size_t index = 0;                  // `[0]` 0-based index
    std::string attr_filter_name;      // `[@id]` or `[@id='42']`
    bool has_attr_value = false;
    std::string attr_filter_value;
};

bool parse_xpath_steps(std::string_view raw_path,
                       bool& out_anchored_root,
                       std::vector<xpath_step_t>& out_steps) {
    out_steps.clear();
    out_anchored_root = false;

    std::string_view path = trim_view(raw_path);
    if (path.empty()) {
        return false;
    }

    bool next_descendant = false;
    if (starts_with(path, "//")) {
        next_descendant = true;
        path.remove_prefix(2);
    } else if (path.front() == '/') {
        out_anchored_root = true;
        path.remove_prefix(1);
    }

    while (!path.empty()) {
        // Find next '/' outside [...] quotes
        size_t slash_pos = std::string_view::npos;
        bool in_brackets = false;
        char quote_ch = '\0';
        for (size_t i = 0; i < path.size(); ++i) {
            const char c = path[i];
            if (quote_ch != '\0') {
                if (c == quote_ch) quote_ch = '\0';
            } else if (in_brackets) {
                if (c == '\'' || c == '"') quote_ch = c;
                else if (c == ']') in_brackets = false;
            } else {
                if (c == '[') in_brackets = true;
                else if (c == '/') {
                    slash_pos = i;
                    break;
                }
            }
        }

        const std::string_view token = (slash_pos == std::string_view::npos)
                                           ? path
                                           : path.substr(0, slash_pos);

        if (!token.empty() && token != ".") {
            xpath_step_t step;
            step.descendant_axis = next_descendant;
            next_descendant = false;

            const size_t brk_open = token.find('[');
            if (brk_open == std::string_view::npos) {
                step.tag_name = std::string(token);
            } else {
                if (token.back() != ']') {
                    return false;
                }
                step.tag_name = std::string(token.substr(0, brk_open));
                std::string_view pred = trim_view(token.substr(brk_open + 1, token.size() - brk_open - 2));
                if (pred.empty()) {
                    return false;
                }
                if (pred.front() == '@') {
                    pred.remove_prefix(1);
                    const size_t eq_pos = pred.find('=');
                    if (eq_pos == std::string_view::npos) {
                        step.attr_filter_name = std::string(trim_view(pred));
                    } else {
                        step.attr_filter_name = std::string(trim_view(pred.substr(0, eq_pos)));
                        std::string_view rhs = trim_view(pred.substr(eq_pos + 1));
                        if (rhs.size() >= 2 &&
                            ((rhs.front() == '\'' && rhs.back() == '\'') ||
                             (rhs.front() == '"' && rhs.back() == '"'))) {
                            rhs = rhs.substr(1, rhs.size() - 2);
                        }
                        step.has_attr_value = true;
                        step.attr_filter_value = std::string(rhs);
                    }
                } else {
                    size_t idx_val = 0;
                    const auto [p, ec] = std::from_chars(pred.data(), pred.data() + pred.size(), idx_val);
                    if (ec != std::errc{} || p != pred.data() + pred.size()) {
                        return false;
                    }
                    step.has_index = true;
                    step.index = idx_val;
                }
            }

            if (step.tag_name.empty()) {
                return false;
            }
            out_steps.push_back(std::move(step));
        }

        if (slash_pos == std::string_view::npos) {
            break;
        }
        if (slash_pos + 1 < path.size() && path[slash_pos + 1] == '/') {
            next_descendant = true;
            path.remove_prefix(slash_pos + 2);
        } else {
            path.remove_prefix(slash_pos + 1);
        }
    }

    return !out_steps.empty();
}

bool node_matches_step_filter(const xml_node& node, const xpath_step_t& step) {
    if (!node.is_element()) {
        return false;
    }
    if (step.tag_name != "*" && node.name() != step.tag_name) {
        return false;
    }
    if (!step.attr_filter_name.empty()) {
        if (!node.has_attr(step.attr_filter_name)) {
            return false;
        }
        if (step.has_attr_value && node.attr(step.attr_filter_name) != step.attr_filter_value) {
            return false;
        }
    }
    return true;
}

void collect_descendants(const xml_node& current,
                         const xpath_step_t& step,
                         bool include_self,
                         std::vector<const xml_node*>& matches) {
    if (include_self && node_matches_step_filter(current, step)) {
        matches.push_back(&current);
    }
    for (const auto& child : current.children()) {
        if (child.is_element()) {
            collect_descendants(child, step, true, matches);
        }
    }
}

std::vector<const xml_node*> evaluate_steps_from(std::vector<const xml_node*> current_set,
                                                 const std::vector<xpath_step_t>& steps,
                                                 size_t start_step_idx,
                                                 bool include_self_on_first_descendant) {
    for (size_t s = start_step_idx; s < steps.size() && !current_set.empty(); ++s) {
        const auto& step = steps[s];
        std::vector<const xml_node*> next_set;

        for (const xml_node* ctx : current_set) {
            std::vector<const xml_node*> local_matches;
            if (step.descendant_axis) {
                const bool inc_self = (s == start_step_idx) && include_self_on_first_descendant;
                collect_descendants(*ctx, step, inc_self, local_matches);
            } else {
                for (const auto& ch : ctx->children()) {
                    if (node_matches_step_filter(ch, step)) {
                        local_matches.push_back(&ch);
                    }
                }
            }

            if (step.has_index) {
                if (step.index < local_matches.size()) {
                    next_set.push_back(local_matches[step.index]);
                }
            } else {
                for (const xml_node* m : local_matches) {
                    if (std::find(next_set.begin(), next_set.end(), m) == next_set.end()) {
                        next_set.push_back(m);
                    }
                }
            }
        }
        current_set = std::move(next_set);
    }
    return current_set;
}

} // namespace

// =============================================================================
// Public Escape / Unescape Helpers
// =============================================================================
std::string xml_escape(std::string_view raw, bool is_attribute) {
    std::string out;
    out.reserve(raw.size() + raw.size() / 8);
    for (char ch : raw) {
        switch (ch) {
        case '&':  out.append("&amp;"); break;
        case '<':  out.append("&lt;"); break;
        case '>':  out.append("&gt;"); break;
        case '"':
            if (is_attribute) out.append("&quot;");
            else out.push_back('"');
            break;
        case '\'':
            if (is_attribute) out.append("&apos;");
            else out.push_back('\'');
            break;
        default:
            out.push_back(ch);
            break;
        }
    }
    return out;
}

std::string xml_unescape(std::string_view escaped) {
    std::string out;
    std::string err;
    if (!decode_xml_entities(escaped, false, out, err)) {
        throw parse_error(err);
    }
    return out;
}

// =============================================================================
// xml_node Implementation
// =============================================================================
xml_node::xml_node(std::string name, xml_node_kind node_kind)
    : kind_(node_kind), name_(std::move(name)) {}

xml_node xml_node::make_element(std::string name, std::string text_content) {
    xml_node n(std::move(name), xml_node_kind::element);
    if (!text_content.empty()) {
        n.add_child(make_text(std::move(text_content)));
    }
    return n;
}

xml_node xml_node::make_text(std::string content) {
    xml_node n;
    n.kind_ = xml_node_kind::text;
    n.value_ = std::move(content);
    return n;
}

xml_node xml_node::make_cdata(std::string content) {
    xml_node n;
    n.kind_ = xml_node_kind::cdata;
    n.value_ = std::move(content);
    return n;
}

xml_node xml_node::make_comment(std::string content) {
    xml_node n;
    n.kind_ = xml_node_kind::comment;
    n.value_ = std::move(content);
    return n;
}

xml_node xml_node::make_pi(std::string target, std::string instruction_data) {
    xml_node n(std::move(target), xml_node_kind::processing_instruction);
    n.value_ = std::move(instruction_data);
    return n;
}

std::string_view xml_node::prefix() const noexcept {
    const size_t colon = name_.find(':');
    if (colon == std::string::npos) {
        return {};
    }
    return std::string_view(name_).substr(0, colon);
}

std::string_view xml_node::local_name() const noexcept {
    const size_t colon = name_.find(':');
    if (colon == std::string::npos) {
        return name_;
    }
    return std::string_view(name_).substr(colon + 1);
}

bool xml_node::has_attr(std::string_view attr_name) const noexcept {
    for (const auto& a : attributes_) {
        if (a.name == attr_name) {
            return true;
        }
    }
    return false;
}

std::string xml_node::attr(std::string_view attr_name, const std::string& fallback) const {
    for (const auto& a : attributes_) {
        if (a.name == attr_name) {
            return a.value;
        }
    }
    return fallback;
}

int64_t xml_node::attr_int(std::string_view attr_name, int64_t fallback) const noexcept {
    for (const auto& a : attributes_) {
        if (a.name == attr_name) {
            return try_parse_number<int64_t>(a.value).value_or(fallback);
        }
    }
    return fallback;
}

double xml_node::attr_double(std::string_view attr_name, double fallback) const noexcept {
    for (const auto& a : attributes_) {
        if (a.name == attr_name) {
            return parse_double_text(a.value, fallback);
        }
    }
    return fallback;
}

bool xml_node::attr_bool(std::string_view attr_name, bool fallback) const noexcept {
    for (const auto& a : attributes_) {
        if (a.name == attr_name) {
            return parse_bool_text(a.value, fallback);
        }
    }
    return fallback;
}

xml_node& xml_node::set_attr(std::string attr_name, std::string attr_val) {
    for (auto& a : attributes_) {
        if (a.name == attr_name) {
            a.value = std::move(attr_val);
            return *this;
        }
    }
    attributes_.push_back(xml_attribute{std::move(attr_name), std::move(attr_val)});
    return *this;
}

xml_node& xml_node::set_attr(std::string attr_name, const char* attr_val) {
    return set_attr(std::move(attr_name), std::string(attr_val ? attr_val : ""));
}

xml_node& xml_node::set_attr(std::string attr_name, int64_t attr_val) {
    return set_attr(std::move(attr_name), std::to_string(attr_val));
}

xml_node& xml_node::set_attr(std::string attr_name, int attr_val) {
    return set_attr(std::move(attr_name), std::to_string(attr_val));
}

xml_node& xml_node::set_attr(std::string attr_name, double attr_val) {
    std::ostringstream oss;
    oss << attr_val;
    return set_attr(std::move(attr_name), oss.str());
}

xml_node& xml_node::set_attr(std::string attr_name, bool attr_val) {
    return set_attr(std::move(attr_name), std::string(attr_val ? "true" : "false"));
}

bool xml_node::remove_attr(std::string_view attr_name) {
    const auto old_sz = attributes_.size();
    attributes_.erase(
        std::remove_if(attributes_.begin(), attributes_.end(),
                       [attr_name](const xml_attribute& a) { return a.name == attr_name; }),
        attributes_.end());
    return attributes_.size() != old_sz;
}

std::string xml_node::text() const {
    if (!is_element()) {
        return value_;
    }
    std::string out;
    for (const auto& ch : children_) {
        if (ch.is_text() || ch.is_cdata()) {
            out.append(ch.value_);
        }
    }
    return out;
}

std::string xml_node::inner_text() const {
    if (is_text() || is_cdata()) {
        return value_;
    }
    if (!is_element()) {
        return {};
    }
    std::string out;
    for (const auto& ch : children_) {
        out.append(ch.inner_text());
    }
    return out;
}

int64_t xml_node::text_int(int64_t fallback) const noexcept {
    try {
        return try_parse_number<int64_t>(text()).value_or(fallback);
    } catch (...) {
        return fallback;
    }
}

double xml_node::text_double(double fallback) const noexcept {
    try {
        return parse_double_text(text(), fallback);
    } catch (...) {
        return fallback;
    }
}

bool xml_node::text_bool(bool fallback) const noexcept {
    try {
        return parse_bool_text(text(), fallback);
    } catch (...) {
        return fallback;
    }
}

xml_node& xml_node::set_text(std::string content) {
    if (!is_element()) {
        value_ = std::move(content);
        return *this;
    }
    children_.erase(
        std::remove_if(children_.begin(), children_.end(), [](const xml_node& n) {
            return n.is_text() || n.is_cdata();
        }),
        children_.end());
    if (!content.empty()) {
        children_.insert(children_.begin(), make_text(std::move(content)));
    }
    return *this;
}

xml_node& xml_node::add_child(xml_node child) {
    children_.push_back(std::move(child));
    return children_.back();
}

xml_node& xml_node::add_element(std::string child_name, std::string child_text) {
    return add_child(make_element(std::move(child_name), std::move(child_text)));
}

xml_node& xml_node::add_cdata(std::string content) {
    return add_child(make_cdata(std::move(content)));
}

xml_node& xml_node::add_comment(std::string content) {
    return add_child(make_comment(std::move(content)));
}

bool xml_node::remove_children(std::string_view child_name) {
    const auto old_sz = children_.size();
    children_.erase(
        std::remove_if(children_.begin(), children_.end(), [child_name](const xml_node& n) {
            return n.is_element() && n.name() == child_name;
        }),
        children_.end());
    return children_.size() != old_sz;
}

const xml_node* xml_node::child(std::string_view child_name) const noexcept {
    for (const auto& ch : children_) {
        if (ch.is_element() && ch.name() == child_name) {
            return &ch;
        }
    }
    return nullptr;
}

xml_node* xml_node::child(std::string_view child_name) noexcept {
    for (auto& ch : children_) {
        if (ch.is_element() && ch.name() == child_name) {
            return &ch;
        }
    }
    return nullptr;
}

std::vector<const xml_node*> xml_node::children_named(std::string_view child_name) const {
    std::vector<const xml_node*> out;
    for (const auto& ch : children_) {
        if (ch.is_element() && ch.name() == child_name) {
            out.push_back(&ch);
        }
    }
    return out;
}

std::string xml_node::child_text(std::string_view child_name, const std::string& fallback) const {
    const xml_node* c = child(child_name);
    return c ? c->text() : fallback;
}

std::vector<const xml_node*> xml_node::find_all(std::string_view path) const {
    bool anchored = false;
    std::vector<xpath_step_t> steps;
    if (!parse_xpath_steps(path, anchored, steps)) {
        return {};
    }
    if (anchored) {
        if (!node_matches_step_filter(*this, steps[0])) {
            return {};
        }
        return evaluate_steps_from({this}, steps, 1, false);
    }
    return evaluate_steps_from({this}, steps, 0, false);
}

const xml_node* xml_node::find_first(std::string_view path) const {
    const auto all = find_all(path);
    return all.empty() ? nullptr : all.front();
}

std::string xml_node::path_text(std::string_view path, const std::string& fallback) const {
    const xml_node* found = find_first(path);
    return found ? found->text() : fallback;
}

void xml_node::dump_impl(std::string& out, const xml_write_options& opts, int depth) const {
    const bool pretty = (opts.indent >= 0);
    auto append_indent = [&](int d) {
        if (pretty && d > 0 && opts.indent > 0) {
            out.append(static_cast<size_t>(d * opts.indent), ' ');
        }
    };

    switch (kind_) {
    case xml_node_kind::text:
        out.append(xml_escape(value_, false));
        return;

    case xml_node_kind::cdata: {
        // Safely split embedded `]]>` if present per XML 1.0 specification
        std::string_view sv = value_;
        while (true) {
            const size_t close_pos = sv.find("]]>");
            if (close_pos == std::string_view::npos) {
                out.append("<![CDATA[");
                out.append(sv);
                out.append("]]>");
                break;
            }
            out.append("<![CDATA[");
            out.append(sv.substr(0, close_pos + 2));
            out.append("]]>");
            sv.remove_prefix(close_pos + 2);
        }
        return;
    }

    case xml_node_kind::comment:
        append_indent(depth);
        out.append("<!--");
        out.append(value_);
        out.append("-->");
        return;

    case xml_node_kind::processing_instruction:
        append_indent(depth);
        out.append("<?");
        out.append(name_);
        if (!value_.empty()) {
            out.push_back(' ');
            out.append(value_);
        }
        out.append("?>");
        return;

    case xml_node_kind::element:
        break;
    }

    append_indent(depth);
    out.push_back('<');
    out.append(name_);
    for (const auto& a : attributes_) {
        out.push_back(' ');
        out.append(a.name);
        out.append("=\"");
        out.append(xml_escape(a.value, true));
        out.push_back('"');
    }

    if (children_.empty()) {
        if (opts.self_close_empty) {
            out.append("/>");
        } else {
            out.append("></");
            out.append(name_);
            out.push_back('>');
        }
        return;
    }

    bool only_inline_text = true;
    for (const auto& ch : children_) {
        if (!ch.is_text() && !ch.is_cdata()) {
            only_inline_text = false;
            break;
        }
    }

    out.push_back('>');
    if (only_inline_text) {
        for (const auto& ch : children_) {
            ch.dump_impl(out, opts, 0);
        }
        out.append("</");
        out.append(name_);
        out.push_back('>');
    } else {
        if (pretty) out.push_back('\n');
        for (const auto& ch : children_) {
            if (ch.is_text()) {
                append_indent(depth + 1);
                ch.dump_impl(out, opts, 0);
            } else {
                ch.dump_impl(out, opts, depth + 1);
            }
            if (pretty) out.push_back('\n');
        }
        append_indent(depth);
        out.append("</");
        out.append(name_);
        out.push_back('>');
    }
}

std::string xml_node::to_string(const xml_write_options& opts) const {
    std::string out;
    dump_impl(out, opts, 0);
    return out;
}

std::string xml_node::dump(int indent) const {
    xml_write_options opts;
    opts.indent = indent;
    opts.include_declaration = false;
    return to_string(opts);
}

json xml_node::to_json() const {
    if (!is_element()) {
        return json(value_);
    }

    bool has_elem_children = false;
    for (const auto& ch : children_) {
        if (ch.is_element()) {
            has_elem_children = true;
            break;
        }
    }

    const std::string direct_txt = text();
    if (attributes_.empty() && !has_elem_children) {
        return json(direct_txt);
    }

    json obj = json::object();
    if (!attributes_.empty()) {
        json attr_obj = json::object();
        for (const auto& a : attributes_) {
            attr_obj[a.name] = a.value;
        }
        obj["@attributes"] = std::move(attr_obj);
    }
    if (!direct_txt.empty() && (!has_elem_children || !is_all_xml_space(direct_txt))) {
        obj["#text"] = direct_txt;
    }

    for (const auto& ch : children_) {
        if (!ch.is_element()) {
            continue;
        }
        json child_json = ch.to_json();
        if (!obj.contains(ch.name())) {
            obj[ch.name()] = std::move(child_json);
        } else if (obj[ch.name()].is_array()) {
            obj[ch.name()].push_back(std::move(child_json));
        } else {
            json arr = json::array();
            arr.push_back(std::move(obj[ch.name()]));
            arr.push_back(std::move(child_json));
            obj[ch.name()] = std::move(arr);
        }
    }
    return obj;
}

bool xml_node::operator==(const xml_node& rhs) const noexcept {
    return kind_ == rhs.kind_ &&
           name_ == rhs.name_ &&
           value_ == rhs.value_ &&
           attributes_ == rhs.attributes_ &&
           children_ == rhs.children_;
}

// =============================================================================
// xml_document Implementation
// =============================================================================
xml_document::xml_document(xml_node root_node) : root_(std::move(root_node)) {}

xml_document xml_document::parse(std::string_view xml_text, const xml_parse_options& opts) {
    xml_parser_engine parser(xml_text, opts);
    return parser.parse_document();
}

result<xml_document> xml_document::try_parse(std::string_view xml_text, const xml_parse_options& opts) {
    try {
        return result<xml_document>::ok(parse(xml_text, opts));
    } catch (const exception& e) {
        return make_error(e.message(), e.code());
    } catch (const std::exception& e) {
        return make_error(e.what(), -1);
    }
}

xml_document xml_document::load_file(const std::string& file_path, const xml_parse_options& opts) {
    return parse(file_object::read_all_text(file_path), opts);
}

std::string xml_document::to_string(const xml_write_options& opts) const {
    std::string out;
    const bool pretty = (opts.indent >= 0);

    if (opts.include_declaration) {
        out.append("<?xml version=\"");
        out.append(opts.version.empty() ? version_ : opts.version);
        out.append("\" encoding=\"");
        out.append(opts.encoding.empty() ? encoding_ : opts.encoding);
        out.append("\"?>");
        if (pretty) out.push_back('\n');
    }

    for (const auto& pn : prolog_nodes_) {
        pn.dump_impl(out, opts, 0);
        if (pretty) out.push_back('\n');
    }

    if (has_root()) {
        root_.dump_impl(out, opts, 0);
        if (pretty) out.push_back('\n');
    }

    return out;
}

std::string xml_document::dump(int indent, bool include_declaration) const {
    xml_write_options opts;
    opts.indent = indent;
    opts.include_declaration = include_declaration;
    opts.version = version_;
    opts.encoding = encoding_;
    return to_string(opts);
}

void xml_document::save_file(const std::string& file_path, const xml_write_options& opts) const {
    file_object(file_path).write_atomic(to_string(opts));
}

std::vector<const xml_node*> xml_document::find_all(std::string_view path) const {
    if (!has_root()) {
        return {};
    }
    bool anchored = false;
    std::vector<xpath_step_t> steps;
    if (!parse_xpath_steps(path, anchored, steps)) {
        return {};
    }
    if (anchored) {
        if (!node_matches_step_filter(root_, steps[0])) {
            return {};
        }
        return evaluate_steps_from({&root_}, steps, 1, false);
    }
    if (steps[0].descendant_axis) {
        return evaluate_steps_from({&root_}, steps, 0, true);
    }
    return evaluate_steps_from({&root_}, steps, 0, false);
}

const xml_node* xml_document::find_first(std::string_view path) const {
    const auto all = find_all(path);
    return all.empty() ? nullptr : all.front();
}

std::string xml_document::path_text(std::string_view path, const std::string& fallback) const {
    const xml_node* found = find_first(path);
    return found ? found->text() : fallback;
}

json xml_document::to_json() const {
    if (!has_root()) {
        return json{};
    }
    json obj = json::object();
    obj[root_.name()] = root_.to_json();
    return obj;
}

} // namespace coral
