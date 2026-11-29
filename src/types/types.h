/*!
    \file       types.h
    \brief      Core container aliases, geometry, contiguous matrices, dataset, and network message types
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_TYPES_H__
#define __CORAL_TYPES_H__

#include "byte_buffer.h"
#include "defines.h"
#include "exception.h"
#include "variables.h"

#include <algorithm>
#include <any>
#include <cmath>
#include <complex>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace coral {

// Primitive aliases (snake_case)
using uchr_t   = unsigned char;
using uint_t   = unsigned int;
using ulong_t  = unsigned long;
using udlong_t = unsigned long long;
using bool_t   = bool;
using chr_t    = char;
using int_t    = int;
using long_t   = long;
using dlong_t  = long long;
using flt_t    = float;
using dbl_t    = double;

// Pair aliases
using pair_int_int = std::pair<int, int>;
using pair_str_str = std::pair<std::string, std::string>;

// Vector aliases
using vec_i_chr  = const std::vector<chr_t>;
using vec_chr    = std::vector<chr_t>;
using vec_o_chr  = vec_chr;
using vec_io_chr = vec_chr;

using vec_i_uchr  = const std::vector<uchr_t>;
using vec_uchr    = std::vector<uchr_t>;
using vec_o_uchr  = vec_uchr;
using vec_io_uchr = vec_uchr;

using vec_i_int  = const std::vector<int_t>;
using vec_int    = std::vector<int_t>;
using vec_o_int  = vec_int;
using vec_io_int = vec_int;

using vec_i_uint  = const std::vector<uint_t>;
using vec_uint    = std::vector<uint_t>;
using vec_o_uint  = vec_uint;
using vec_io_uint = vec_uint;

using vec_i_dbl  = const std::vector<dbl_t>;
using vec_dbl    = std::vector<dbl_t>;
using vec_o_dbl  = vec_dbl;
using vec_io_dbl = vec_dbl;

using vec_i_str  = const std::vector<std::string>;
using vec_str    = std::vector<std::string>;
using vec_o_str  = vec_str;
using vec_io_str = vec_str;

// Set aliases
using set_i_str  = const std::set<std::string>;
using set_str    = std::set<std::string>;
using set_io_str = set_str;
using set_o_str  = set_str;

using set_i_int  = const std::set<int_t>;
using set_int    = std::set<int_t>;
using set_io_int = set_int;
using set_o_int  = set_int;

using mset_i_str = const std::multiset<std::string>;
using mset_str   = std::multiset<std::string>;

// Unordered set aliases
using uset_i_str  = const std::unordered_set<std::string>;
using uset_str    = std::unordered_set<std::string>;
using uset_io_str = uset_str;
using uset_o_str  = uset_str;

using uset_i_int  = const std::unordered_set<int_t>;
using uset_int    = std::unordered_set<int_t>;
using uset_io_int = uset_int;
using uset_o_int  = uset_int;

using umset_i_str = const std::unordered_multiset<std::string>;
using umset_str   = std::unordered_multiset<std::string>;

// Map aliases
using map_i_str_str  = const std::map<std::string, std::string>;
using map_str_str    = std::map<std::string, std::string>;
using map_io_str_str = map_str_str;
using map_o_str_str  = map_str_str;

using map_i_int_int  = const std::map<int_t, int_t>;
using map_int_int    = std::map<int_t, int_t>;
using map_io_int_int = map_int_int;
using map_o_int_int  = map_int_int;

using mmap_i_str_vec_str = const std::multimap<std::string, vec_str>;
using mmap_str_vec_str   = std::multimap<std::string, vec_str>;

// Unordered map aliases
using umap_i_str_str  = const std::unordered_map<std::string, std::string>;
using umap_str_str    = std::unordered_map<std::string, std::string>;
using umap_io_str_str = umap_str_str;
using umap_o_str_str  = umap_str_str;

using umap_i_int_int  = const std::unordered_map<int_t, int_t>;
using umap_int_int    = std::unordered_map<int_t, int_t>;
using umap_io_int_int = umap_int_int;
using umap_o_int_int  = umap_int_int;

using ummap_i_str_vec_str = const std::unordered_multimap<std::string, vec_str>;
using ummap_str_vec_str   = std::unordered_multimap<std::string, vec_str>;

//--------------------------------------------------------------------------------
// Enumerations (snake_case)
//--------------------------------------------------------------------------------
enum class time_string_format {
    number_date_1, // 19991231235959       yyyymmddhhmiss
    number_date_2, // 31121999235959       ddmmyyyyhhmiss
    number_date_3, // 1999-12-31 23:59:59  yyyy-mm-dd hh:mi:ss
    number_date_4, // 1999/12/31 23:59:59  yyyy/mm/dd hh:mi:ss
    string_date_1, // 31Dec1999235959      ddmbyyyyhhmiss
    string_date_2, // 31 Dec 1999 23:59:59 dd mb yyyy hh:mi:ss
    iso8601,       // 1999-12-31T23:59:59  ISO-8601 local
    date_only      // 1999-12-31
};

inline const std::unordered_map<time_string_format, std::string> time_format {
    {time_string_format::number_date_1, "%Y%m%d%H%M%S"},
    {time_string_format::number_date_2, "%d%m%Y%H%M%S"},
    {time_string_format::number_date_3, "%Y-%m-%d %H:%M:%S"},
    {time_string_format::number_date_4, "%Y/%m/%d %H:%M:%S"},
    {time_string_format::string_date_1, "%d%b%Y%H%M%S"},
    {time_string_format::string_date_2, "%d %b %Y %H:%M:%S"},
    {time_string_format::iso8601,       "%Y-%m-%dT%H:%M:%S"},
    {time_string_format::date_only,     "%Y-%m-%d"}
};

enum class file_type {
    binary,
    ascii
};

enum class rotate_angle {
    half,            ///< 180 degrees
    cw_90,           ///< Clockwise 90 degrees
    ccw_90,          ///< Counterclockwise 90 degrees
    flip_horizontal, ///< Flip horizontal
    flip_vertical    ///< Flip vertical
};

enum class file_status {
    created,
    modified,
    erased
};

//--------------------------------------------------------------------------------
// Network & Host Data Structures
//--------------------------------------------------------------------------------
struct host_info_t {
    std::string host;
    std::string user;
    std::string password;
};

struct ftp_info_t : public host_info_t {
    std::string remote_path;
    std::string remote_file;
    std::string local_path;
    std::string local_file;
    file_type transfer_type = file_type::binary;
};

struct client_info_t {
    struct sockaddr_in address{};
    socket_t socket = invalid_socket;
};

enum net_msg_type {
    net_msg_type_bool = 0,
    net_msg_type_char,
    net_msg_type_int,
    net_msg_type_long,
    net_msg_type_longlong,
    net_msg_type_uchar,
    net_msg_type_uint,
    net_msg_type_ulong,
    net_msg_type_ulonglong,
    net_msg_type_float,
    net_msg_type_double,
    net_msg_type_string,
    net_msg_type_bytes
};

constexpr char net_msg_type_code[] = {
    'b', // bool
    'c', // char
    'i', // int32
    'l', // long (serialized as 64-bit wire int)
    'x', // long long
    'h', // unsigned char
    'j', // uint32
    'm', // unsigned long (serialized as 64-bit wire uint)
    'y', // unsigned long long
    'f', // float (IEEE-754 32-bit)
    'd', // double (IEEE-754 64-bit)
    's', // std::string
    'r'  // raw std::vector<uint8_t>
};

//! Framed binary TCP/IP key-value message container
class CORAL_API net_msg_t {
public:
    using key_type = std::string;
    using value_type = std::any;
    using data_container_t = std::unordered_map<key_type, value_type>;

    int cmd = -1;

    int size() const noexcept { return static_cast<int>(data_container_.size()); }
    bool empty() const noexcept { return data_container_.empty(); }
    bool contains(const key_type& key) const { return data_container_.find(key) != data_container_.end(); }

    const data_container_t& data_container() const noexcept { return data_container_; }
    void data_container(const data_container_t& container) { data_container_ = container; }
    void data_container(const key_type& key, const value_type& value);
    const value_type& data_container(const key_type& key) const;

    template <typename elem_t>
    void set(const key_type& key, elem_t&& value) {
        data_container_[key] = std::forward<elem_t>(value);
    }

    template <typename elem_t>
    elem_t get(const key_type& key) const {
        const auto& any_val = data_container(key);
        try {
            return std::any_cast<elem_t>(any_val);
        } catch (const std::bad_any_cast&) {
            throw domain_error("Type mismatch for key: " + key);
        }
    }

    template <typename elem_t>
    elem_t get_or(const key_type& key, elem_t fallback) const noexcept {
        auto it = data_container_.find(key);
        if (it == data_container_.end()) {
            return fallback;
        }
        try {
            return std::any_cast<elem_t>(it->second);
        } catch (...) {
            return fallback;
        }
    }

    //! Serialize entire message into a framed binary buffer (single-syscall ready)
    byte_buffer serialize() const;
    //! Deserialize message from an in-memory binary buffer
    void deserialize(byte_buffer& buf);

    //! Write framed message to a socket in a single send_all call. Returns bytes sent or -1.
    int write_to_network(socket_t fd) const;
    //! Read framed message from a socket. Returns bytes read, 0 on clean EOF (sets cmd=-1), or throws on error.
    int read_from_network(socket_t fd);

    void clear() noexcept;
    void clear_data_container() noexcept;
    std::string to_string() const;

private:
    data_container_t data_container_;
};

//--------------------------------------------------------------------------------
// Tabular Database Result Container (decoupled from proprietary DB headers)
//--------------------------------------------------------------------------------
struct CORAL_API db_data_set_t {
    using value_type       = std::string;
    using col_field_t      = std::vector<value_type>;
    using row_record_t     = std::vector<value_type>;
    using data_container_t = std::vector<row_record_t>;

    col_field_t      col_names;
    data_container_t data_container;

    int col_name_pos(const value_type& col_name) const;
    size_t col_size() const noexcept { return col_names.size(); }
    size_t row_size() const noexcept { return data_container.size(); }
    void clear() noexcept;
    bool empty() const noexcept { return col_names.empty() || data_container.empty(); }
};

//--------------------------------------------------------------------------------
// Geometry Types (point, rect)
//--------------------------------------------------------------------------------
template <typename elem_t>
struct point {
    using value_type = elem_t;

    elem_t x{};
    elem_t y{};

    constexpr point() noexcept = default;
    constexpr point(const elem_t& v1, const elem_t& v2) noexcept : x(v1), y(v2) {}
    constexpr point(const point<elem_t>&) noexcept = default;
    constexpr point<elem_t>& operator=(const point<elem_t>&) noexcept = default;

    elem_t distance() const noexcept {
        return static_cast<elem_t>(std::hypot(static_cast<double>(x), static_cast<double>(y)));
    }

    elem_t distance_to(const point<elem_t>& other) const noexcept {
        return static_cast<elem_t>(std::hypot(static_cast<double>(x - other.x),
                                              static_cast<double>(y - other.y)));
    }
};

template <typename elem_t>
constexpr bool operator==(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return p1.x == p2.x && p1.y == p2.y;
}

template <typename elem_t>
constexpr bool operator!=(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return !(p1 == p2);
}

template <typename elem_t>
constexpr bool operator<(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return p1.x < p2.x || (!(p2.x < p1.x) && p1.y < p2.y);
}

template <typename elem_t>
constexpr bool operator>(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return p2 < p1;
}

template <typename elem_t>
constexpr bool operator<=(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return !(p1 > p2);
}

template <typename elem_t>
constexpr bool operator>=(const point<elem_t>& p1, const point<elem_t>& p2) noexcept {
    return !(p1 < p2);
}

template <typename elem_t>
struct rect : public point<elem_t> {
    elem_t width{};
    elem_t height{};

    constexpr rect() noexcept : point<elem_t>(), width(elem_t{}), height(elem_t{}) {}
    constexpr rect(point<elem_t> ul_pt, elem_t w, elem_t h) noexcept
        : point<elem_t>(ul_pt), width(w), height(h) {}
    constexpr rect(point<elem_t> ul_pt, point<elem_t> lr_pt) noexcept
        : point<elem_t>(ul_pt), width(lr_pt.x - ul_pt.x), height(lr_pt.y - ul_pt.y) {}
    constexpr rect(elem_t x_val, elem_t y_val, elem_t w, elem_t h) noexcept
        : point<elem_t>(x_val, y_val), width(w), height(h) {}

    //! Upper-left coordinate (returned by value)
    constexpr point<elem_t> ul() const noexcept { return point<elem_t>(this->x, this->y); }
    //! Lower-right coordinate
    constexpr point<elem_t> lr() const noexcept { return point<elem_t>(this->x + width, this->y - height); }
    constexpr elem_t area() const noexcept { return width * height; }
    constexpr elem_t perimeter() const noexcept { return static_cast<elem_t>(2) * (width + height); }
    constexpr bool is_null() const noexcept { return width == elem_t{} && height == elem_t{}; }

    constexpr bool contains(const point<elem_t>& pt) const noexcept {
        return pt.x >= this->x && pt.x <= (this->x + width) &&
               pt.y >= this->y && pt.y <= (this->y + height);
    }

    constexpr bool operator==(const rect<elem_t>& r) const noexcept {
        return this->x == r.x && this->y == r.y && width == r.width && height == r.height;
    }

    constexpr bool operator!=(const rect<elem_t>& r) const noexcept {
        return !(*this == r);
    }
};

//--------------------------------------------------------------------------------
// Contiguous Cache-Friendly 2D Matrix (mat_2d<elem_t>)
//--------------------------------------------------------------------------------
template <class elem_t>
class mat_2d {
public:
    using size_type       = size_t;
    using value_type      = elem_t;
    using reference       = elem_t&;
    using const_reference = const elem_t&;
    using iterator        = elem_t*;
    using const_iterator  = const elem_t*;

    mat_2d() noexcept = default;
    ~mat_2d() = default;

    mat_2d(size_type r, size_type c)
        : row_size_(r), col_size_(c),
          data_((r * c > 0) ? std::make_unique<elem_t[]>(r * c) : nullptr) {
        fill(elem_t{});
    }

    mat_2d(const elem_t& init_val, size_type r, size_type c)
        : row_size_(r), col_size_(c),
          data_((r * c > 0) ? std::make_unique<elem_t[]>(r * c) : nullptr) {
        fill(init_val);
    }

    mat_2d(const elem_t* raw_array, size_type r, size_type c)
        : row_size_(r), col_size_(c),
          data_((r * c > 0) ? std::make_unique<elem_t[]>(r * c) : nullptr) {
        if (raw_array && r * c > 0) {
            std::copy_n(raw_array, r * c, data_.get());
        } else {
            fill(elem_t{});
        }
    }

    mat_2d(const mat_2d& rhs)
        : row_size_(rhs.row_size_), col_size_(rhs.col_size_),
          data_((rhs.size() > 0) ? std::make_unique<elem_t[]>(rhs.size()) : nullptr) {
        if (rhs.size() > 0) {
            std::copy_n(rhs.data_.get(), rhs.size(), data_.get());
        }
    }

    mat_2d(mat_2d&& rhs) noexcept
        : row_size_(rhs.row_size_), col_size_(rhs.col_size_), data_(std::move(rhs.data_)) {
        rhs.row_size_ = 0;
        rhs.col_size_ = 0;
    }

    mat_2d& operator=(const mat_2d& rhs) {
        if (this != &rhs) {
            mat_2d tmp(rhs);
            swap(tmp);
        }
        return *this;
    }

    mat_2d& operator=(mat_2d&& rhs) noexcept {
        if (this != &rhs) {
            row_size_ = rhs.row_size_;
            col_size_ = rhs.col_size_;
            data_ = std::move(rhs.data_);
            rhs.row_size_ = 0;
            rhs.col_size_ = 0;
        }
        return *this;
    }

    mat_2d& operator=(const elem_t& val) {
        fill(val);
        return *this;
    }

    void fill(const elem_t& val) {
        if (data_ && size() > 0) {
            std::fill_n(data_.get(), size(), val);
        }
    }

    iterator operator[](size_type r) noexcept { return data_.get() + r * col_size_; }
    const_iterator operator[](size_type r) const noexcept { return data_.get() + r * col_size_; }

    reference operator()(size_type r, size_type c) noexcept { return data_[r * col_size_ + c]; }
    const_reference operator()(size_type r, size_type c) const noexcept { return data_[r * col_size_ + c]; }

    reference at(size_type r, size_type c) {
        if (r >= row_size_ || c >= col_size_) {
            throw domain_error("mat_2d index out of range");
        }
        return data_[r * col_size_ + c];
    }

    const_reference at(size_type r, size_type c) const {
        if (r >= row_size_ || c >= col_size_) {
            throw domain_error("mat_2d index out of range");
        }
        return data_[r * col_size_ + c];
    }

    size_type row_size() const noexcept { return row_size_; }
    size_type col_size() const noexcept { return col_size_; }
    size_type size() const noexcept { return row_size_ * col_size_; }
    bool empty() const noexcept { return size() == 0; }

    elem_t* data() noexcept { return data_.get(); }
    const elem_t* data() const noexcept { return data_.get(); }
    iterator begin() noexcept { return data_.get(); }
    iterator end() noexcept { return data_.get() + size(); }
    const_iterator begin() const noexcept { return data_.get(); }
    const_iterator end() const noexcept { return data_.get(); }

    mat_2d operator*(const elem_t& scalar) const {
        mat_2d res(row_size_, col_size_);
        const size_type total = size();
        for (size_type i = 0; i < total; ++i) {
            res.data_[i] = data_[i] * scalar;
        }
        return res;
    }

    //! Cache-friendly (i -> k -> j) matrix multiplication
    mat_2d operator*(const mat_2d& rhs) const {
        if (col_size_ != rhs.row_size()) {
            throw domain_error("mat_2d::operator*: col_size != rhs.row_size");
        }
        const size_type rows_m  = row_size_;
        const size_type inner_k = col_size_;
        const size_type cols_n  = rhs.col_size_;

        mat_2d res(rows_m, cols_n);
        for (size_type i = 0; i < rows_m; ++i) {
            elem_t* res_row = res[i];
            const elem_t* lhs_row = (*this)[i];
            for (size_type k = 0; k < inner_k; ++k) {
                const elem_t aik = lhs_row[k];
                const elem_t* rhs_row = rhs[k];
                for (size_type j = 0; j < cols_n; ++j) {
                    res_row[j] += aik * rhs_row[j];
                }
            }
        }
        return res;
    }

    mat_2d operator+(const mat_2d& rhs) const {
        if (row_size_ != rhs.row_size() || col_size_ != rhs.col_size()) {
            throw domain_error("mat_2d::operator+: dimension mismatch");
        }
        mat_2d res(row_size_, col_size_);
        const size_type total = size();
        for (size_type i = 0; i < total; ++i) {
            res.data_[i] = data_[i] + rhs.data_[i];
        }
        return res;
    }

    mat_2d operator-(const mat_2d& rhs) const {
        if (row_size_ != rhs.row_size() || col_size_ != rhs.col_size()) {
            throw domain_error("mat_2d::operator-: dimension mismatch");
        }
        mat_2d res(row_size_, col_size_);
        const size_type total = size();
        for (size_type i = 0; i < total; ++i) {
            res.data_[i] = data_[i] - rhs.data_[i];
        }
        return res;
    }

    mat_2d transpose() const {
        mat_2d res(col_size_, row_size_);
        for (size_type r = 0; r < row_size_; ++r) {
            for (size_type c = 0; c < col_size_; ++c) {
                res[c][r] = (*this)[r][c];
            }
        }
        return res;
    }

    void rotate(rotate_angle direction) {
        if (empty()) {
            return;
        }
        switch (direction) {
        case rotate_angle::half: {
            mat_2d tmp(row_size_, col_size_);
            for (size_type r = 0; r < row_size_; ++r) {
                for (size_type c = 0; c < col_size_; ++c) {
                    tmp[r][c] = (*this)[row_size_ - 1 - r][col_size_ - 1 - c];
                }
            }
            swap(tmp);
            break;
        }
        case rotate_angle::cw_90: {
            mat_2d tmp(col_size_, row_size_);
            for (size_type r = 0; r < tmp.row_size_; ++r) {
                for (size_type c = 0; c < tmp.col_size_; ++c) {
                    tmp[r][c] = (*this)[row_size_ - 1 - c][r];
                }
            }
            swap(tmp);
            break;
        }
        case rotate_angle::ccw_90: {
            mat_2d tmp(col_size_, row_size_);
            for (size_type r = 0; r < tmp.row_size_; ++r) {
                for (size_type c = 0; c < tmp.col_size_; ++c) {
                    tmp[r][c] = (*this)[c][col_size_ - 1 - r];
                }
            }
            swap(tmp);
            break;
        }
        case rotate_angle::flip_horizontal: {
            mat_2d tmp(row_size_, col_size_);
            for (size_type r = 0; r < row_size_; ++r) {
                for (size_type c = 0; c < col_size_; ++c) {
                    tmp[r][c] = (*this)[r][col_size_ - 1 - c];
                }
            }
            swap(tmp);
            break;
        }
        case rotate_angle::flip_vertical: {
            mat_2d tmp(row_size_, col_size_);
            for (size_type r = 0; r < row_size_; ++r) {
                for (size_type c = 0; c < col_size_; ++c) {
                    tmp[r][c] = (*this)[row_size_ - 1 - r][c];
                }
            }
            swap(tmp);
            break;
        }
        }
    }

    void swap(mat_2d& rhs) noexcept {
        std::swap(row_size_, rhs.row_size_);
        std::swap(col_size_, rhs.col_size_);
        std::swap(data_, rhs.data_);
    }

private:
    size_type row_size_ = 0;
    size_type col_size_ = 0;
    std::unique_ptr<elem_t[]> data_;
};

//--------------------------------------------------------------------------------
// Contiguous 3D Tensor / Matrix (mat_3d<elem_t>) — Single Heap Allocation
//--------------------------------------------------------------------------------
template <class elem_t>
class mat_3d {
public:
    using size_type  = size_t;
    using value_type = elem_t;

    class plane_view {
    public:
        plane_view(elem_t* base, size_type stride) noexcept : base_(base), stride_(stride) {}
        elem_t* operator[](size_type y) noexcept { return base_ + y * stride_; }
    private:
        elem_t* base_;
        size_type stride_;
    };

    class const_plane_view {
    public:
        const_plane_view(const elem_t* base, size_type stride) noexcept : base_(base), stride_(stride) {}
        const elem_t* operator[](size_type y) const noexcept { return base_ + y * stride_; }
    private:
        const elem_t* base_;
        size_type stride_;
    };

    mat_3d() noexcept = default;
    ~mat_3d() = default;

    explicit mat_3d(size_type n, size_type m, size_type k)
        : nn_(n), mm_(m), kk_(k),
          data_((n * m * k > 0) ? std::make_unique<elem_t[]>(n * m * k) : nullptr) {
        fill(elem_t{});
    }

    mat_3d(const mat_3d& rhs)
        : nn_(rhs.nn_), mm_(rhs.mm_), kk_(rhs.kk_),
          data_((rhs.size() > 0) ? std::make_unique<elem_t[]>(rhs.size()) : nullptr) {
        if (rhs.size() > 0) {
            std::copy_n(rhs.data_.get(), rhs.size(), data_.get());
        }
    }

    mat_3d(mat_3d&& rhs) noexcept
        : nn_(rhs.nn_), mm_(rhs.mm_), kk_(rhs.kk_), data_(std::move(rhs.data_)) {
        rhs.nn_ = rhs.mm_ = rhs.kk_ = 0;
    }

    mat_3d& operator=(const mat_3d& rhs) {
        if (this != &rhs) {
            mat_3d tmp(rhs);
            std::swap(nn_, tmp.nn_);
            std::swap(mm_, tmp.mm_);
            std::swap(kk_, tmp.kk_);
            std::swap(data_, tmp.data_);
        }
        return *this;
    }

    mat_3d& operator=(mat_3d&& rhs) noexcept {
        if (this != &rhs) {
            nn_ = rhs.nn_;
            mm_ = rhs.mm_;
            kk_ = rhs.kk_;
            data_ = std::move(rhs.data_);
            rhs.nn_ = rhs.mm_ = rhs.kk_ = 0;
        }
        return *this;
    }

    void fill(const elem_t& val) {
        if (data_ && size() > 0) {
            std::fill_n(data_.get(), size(), val);
        }
    }

    plane_view operator[](size_type z) noexcept {
        return plane_view(data_.get() + z * (mm_ * kk_), kk_);
    }

    const_plane_view operator[](size_type z) const noexcept {
        return const_plane_view(data_.get() + z * (mm_ * kk_), kk_);
    }

    elem_t& operator()(size_type z, size_type y, size_type x) noexcept {
        return data_[(z * mm_ + y) * kk_ + x];
    }

    const elem_t& operator()(size_type z, size_type y, size_type x) const noexcept {
        return data_[(z * mm_ + y) * kk_ + x];
    }

    elem_t& at(size_type z, size_type y, size_type x) {
        if (z >= nn_ || y >= mm_ || x >= kk_) {
            throw domain_error("mat_3d index out of range");
        }
        return (*this)(z, y, x);
    }

    size_type dim1() const noexcept { return nn_; }
    size_type dim2() const noexcept { return mm_; }
    size_type dim3() const noexcept { return kk_; }
    size_type size() const noexcept { return nn_ * mm_ * kk_; }
    elem_t* data() noexcept { return data_.get(); }
    const elem_t* data() const noexcept { return data_.get(); }

private:
    size_type nn_ = 0;
    size_type mm_ = 0;
    size_type kk_ = 0;
    std::unique_ptr<elem_t[]> data_;
};

// Matrix type aliases (snake_case)
using mat_i_bool  = const mat_2d<bool>;
using mat_bool    = mat_2d<bool>;
using mat_o_bool  = mat_bool;
using mat_io_bool = mat_bool;

using mat_i_chr  = const mat_2d<chr_t>;
using mat_chr    = mat_2d<chr_t>;
using mat_o_chr  = mat_chr;
using mat_io_chr = mat_chr;

using mat_i_uchr  = const mat_2d<uchr_t>;
using mat_uchr    = mat_2d<uchr_t>;
using mat_o_uchr  = mat_uchr;
using mat_io_uchr = mat_uchr;

using mat_i_int  = const mat_2d<int>;
using mat_int    = mat_2d<int>;
using mat_o_int  = mat_int;
using mat_io_int = mat_int;

using mat_i_uint  = const mat_2d<unsigned int>;
using mat_uint    = mat_2d<unsigned int>;
using mat_o_uint  = mat_uint;
using mat_io_uint = mat_uint;

using mat_i_lng  = const mat_2d<long>;
using mat_lng    = mat_2d<long>;
using mat_o_lng  = mat_lng;
using mat_io_lng = mat_lng;

using mat_i_ulng  = const mat_2d<unsigned long>;
using mat_ulng    = mat_2d<unsigned long>;
using mat_o_ulng  = mat_ulng;
using mat_io_ulng = mat_ulng;

using mat_i_flt  = const mat_2d<float>;
using mat_flt    = mat_2d<float>;
using mat_o_flt  = mat_flt;
using mat_io_flt = mat_flt;

using mat_i_dbl  = const mat_2d<dbl_t>;
using mat_dbl    = mat_2d<dbl_t>;
using mat_o_dbl  = mat_dbl;
using mat_io_dbl = mat_dbl;

using mat_i_cplx_flt  = const mat_2d<std::complex<float>>;
using mat_cplx_flt    = mat_2d<std::complex<float>>;
using mat_o_cplx_flt  = mat_cplx_flt;
using mat_io_cplx_flt = mat_cplx_flt;

using mat_i_cplx_dbl  = const mat_2d<std::complex<dbl_t>>;
using mat_cplx_dbl    = mat_2d<std::complex<dbl_t>>;
using mat_o_cplx_dbl  = mat_cplx_dbl;
using mat_io_cplx_dbl = mat_cplx_dbl;

using mat_3d_i_dbl  = const mat_3d<dbl_t>;
using mat_3d_dbl    = mat_3d<dbl_t>;
using mat_3d_o_dbl  = mat_3d_dbl;
using mat_3d_io_dbl = mat_3d_dbl;

} // namespace coral

// Stream operators
CORAL_API std::ostream& operator<<(std::ostream& os, const coral::net_msg_t& msg);
CORAL_API std::ostream& operator<<(std::ostream& os, const coral::db_data_set_t& db_data_set);

template <typename elem_t>
std::istream& operator>>(std::istream& is, coral::point<elem_t>& p) {
    is >> p.x >> p.y;
    return is;
}

template <typename elem_t>
std::ostream& operator<<(std::ostream& os, const coral::point<elem_t>& p) {
    os << p.x << ',' << p.y;
    return os;
}

template <typename elem_t>
std::istream& operator>>(std::istream& is, coral::rect<elem_t>& r) {
    is >> r.x >> r.y >> r.width >> r.height;
    return is;
}

template <typename elem_t>
std::ostream& operator<<(std::ostream& os, const coral::rect<elem_t>& r) {
    os << r.x << ',' << r.y << ',' << r.width << ',' << r.height;
    return os;
}

template <typename elem_t>
std::ostream& operator<<(std::ostream& os, const coral::mat_2d<elem_t>& mat) {
    for (size_t r = 0; r < mat.row_size(); ++r) {
        for (size_t c = 0; c < mat.col_size(); ++c) {
            os << mat[r][c] << ',';
        }
        os << '\n';
    }
    return os;
}

#endif // __CORAL_TYPES_H__
