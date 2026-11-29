/*!
    \file       csv.cpp
    \brief      RFC 4180 CSV parser and writer implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "csv.h"
#include "utility.h"

#include <fstream>
#include <sstream>

namespace coral {

namespace {
std::string escape_csv_field(std::string_view field, char delimiter, char quote) {
    bool needs_quotes = false;
    for (char c : field) {
        if (c == delimiter || c == quote || c == '\n' || c == '\r') {
            needs_quotes = true;
            break;
        }
    }
    if (!needs_quotes) {
        return std::string(field);
    }
    std::string out;
    out.reserve(field.size() + 4);
    out.push_back(quote);
    for (char c : field) {
        if (c == quote) {
            out.push_back(quote);
        }
        out.push_back(c);
    }
    out.push_back(quote);
    return out;
}
} // namespace

csv_document csv_document::parse(std::string_view csv_text, const csv_options& opts) {
    csv_document doc;
    std::vector<row_t> all_rows;

    row_t current_row;
    std::string field;
    bool in_quotes = false;
    bool was_quoted = false;

    auto finish_field = [&]() {
        if (!was_quoted && opts.trim_unquoted) {
            current_row.emplace_back(trim_view(field));
        } else {
            current_row.push_back(std::move(field));
        }
        field.clear();
        was_quoted = false;
    };

    auto finish_row = [&]() {
        if (!current_row.empty() || !field.empty() || was_quoted) {
            finish_field();
            all_rows.push_back(std::move(current_row));
            current_row.clear();
        }
    };

    for (size_t i = 0; i < csv_text.size(); ++i) {
        const char c = csv_text[i];
        if (in_quotes) {
            if (c == opts.quote) {
                if (i + 1 < csv_text.size() && csv_text[i + 1] == opts.quote) {
                    field.push_back(opts.quote);
                    ++i;
                } else {
                    in_quotes = false;
                }
            } else {
                field.push_back(c);
            }
        } else {
            if (c == opts.quote && field.empty()) {
                in_quotes = true;
                was_quoted = true;
            } else if (c == opts.delimiter) {
                finish_field();
            } else if (c == '\r') {
                if (i + 1 < csv_text.size() && csv_text[i + 1] == '\n') {
                    ++i;
                }
                finish_row();
            } else if (c == '\n') {
                finish_row();
            } else {
                field.push_back(c);
            }
        }
    }
    if (in_quotes) {
        throw parse_error("Unterminated quoted field in CSV");
    }
    finish_row();

    if (!all_rows.empty()) {
        if (opts.has_header) {
            doc.set_headers(std::move(all_rows.front()));
            doc.rows_.assign(std::make_move_iterator(all_rows.begin() + 1),
                             std::make_move_iterator(all_rows.end()));
        } else {
            doc.rows_ = std::move(all_rows);
        }
    }
    return doc;
}

csv_document csv_document::load_file(const std::string& file_path, const csv_options& opts) {
    std::ifstream ifs(file_path, std::ios::binary);
    if (!ifs) {
        throw stream_error("Cannot open CSV file for reading: " + file_path);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parse(oss.str(), opts);
}

csv_document csv_document::from_dataset(const db_data_set_t& ds) {
    csv_document doc;
    doc.set_headers(ds.col_names);
    doc.rows_ = ds.data_container;
    return doc;
}

std::string csv_document::to_string(const csv_options& opts) const {
    std::ostringstream oss;
    auto write_row = [&](const row_t& r) {
        for (size_t i = 0; i < r.size(); ++i) {
            if (i > 0) oss << opts.delimiter;
            oss << escape_csv_field(r[i], opts.delimiter, opts.quote);
        }
        oss << '\n';
    };

    if (opts.has_header && !headers_.empty()) {
        write_row(headers_);
    }
    for (const auto& r : rows_) {
        write_row(r);
    }
    return oss.str();
}

void csv_document::save_file(const std::string& file_path, const csv_options& opts) const {
    std::ofstream ofs(file_path, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        throw stream_error("Cannot open CSV file for writing: " + file_path);
    }
    const std::string out = to_string(opts);
    ofs.write(out.data(), static_cast<std::streamsize>(out.size()));
}

db_data_set_t csv_document::to_dataset() const {
    db_data_set_t ds;
    ds.col_names = headers_;
    ds.data_container = rows_;
    return ds;
}

void csv_document::set_headers(row_t headers) {
    headers_ = std::move(headers);
    rebuild_header_index();
}

void csv_document::add_row(row_t row) {
    rows_.push_back(std::move(row));
}

void csv_document::rebuild_header_index() {
    header_index_.clear();
    for (size_t i = 0; i < headers_.size(); ++i) {
        header_index_[headers_[i]] = i;
    }
}

const std::string& csv_document::cell(size_t row_idx, size_t col_idx) const {
    if (row_idx >= rows_.size() || col_idx >= rows_[row_idx].size()) {
        throw domain_error("CSV cell index out of range");
    }
    return rows_[row_idx][col_idx];
}

const std::string& csv_document::cell(size_t row_idx, const std::string& col_name) const {
    auto it = header_index_.find(col_name);
    if (it == header_index_.end()) {
        throw data_find_error("CSV header column not found: " + col_name);
    }
    return cell(row_idx, it->second);
}

} // namespace coral
