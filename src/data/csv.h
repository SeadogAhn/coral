/*!
    \file       csv.h
    \brief      RFC 4180 CSV parser/writer with header lookup and db_data_set_t interop
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_DATA_CSV_H
#define CORAL_DATA_CSV_H

#include "types.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace coral {

struct csv_options {
    char delimiter = ',';
    char quote = '"';
    bool has_header = true;
    bool trim_unquoted = false;
};

class CORAL_API csv_document {
public:
    using row_t = std::vector<std::string>;

    csv_document() = default;

    static csv_document parse(std::string_view csv_text, const csv_options& opts = {});
    static csv_document load_file(const std::string& file_path, const csv_options& opts = {});
    static csv_document from_dataset(const db_data_set_t& ds);

    std::string to_string(const csv_options& opts = {}) const;
    void save_file(const std::string& file_path, const csv_options& opts = {}) const;
    db_data_set_t to_dataset() const;

    void set_headers(row_t headers);
    void add_row(row_t row);

    const row_t& headers() const noexcept { return headers_; }
    const std::vector<row_t>& rows() const noexcept { return rows_; }
    size_t row_count() const noexcept { return rows_.size(); }
    size_t col_count() const noexcept { return headers_.empty() ? (rows_.empty() ? 0 : rows_[0].size()) : headers_.size(); }

    const std::string& cell(size_t row_idx, size_t col_idx) const;
    const std::string& cell(size_t row_idx, const std::string& col_name) const;

private:
    void rebuild_header_index();

    row_t headers_;
    std::unordered_map<std::string, size_t> header_index_;
    std::vector<row_t> rows_;
};

} // namespace coral

#endif // CORAL_DATA_CSV_H
