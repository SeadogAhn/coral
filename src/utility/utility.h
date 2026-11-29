/*!
    \file       utility.h
    \brief      Comprehensive string, numeric, filesystem, compression, random, and statistical utilities
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_UTILITY_H__
#define __CORAL_UTILITY_H__

#include "cli_parser.h"
#include "datetime.h"
#include "encoding.h"
#include "exception.h"
#include "file_watcher.h"
#include "id_generator.h"
#include "scope_guard.h"
#include "types.h"

#include <algorithm>
#include <any>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <istream>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace coral {

//-------------------------------------------------------------------------------------------------
// Character Predicates & Converters (UTF-8 / signed-char safe)
//-------------------------------------------------------------------------------------------------
CORAL_API bool is_comma(char c) noexcept;
CORAL_API bool is_not_comma(char c) noexcept;
CORAL_API bool is_whitespace(char c) noexcept;
CORAL_API bool is_not_whitespace(char c) noexcept;
CORAL_API bool compare_char(char c1, char c2) noexcept;
CORAL_API char to_upper(char c) noexcept;
CORAL_API char to_lower(char c) noexcept;

//-------------------------------------------------------------------------------------------------
// String Inspection, Formatting & Transformation
//-------------------------------------------------------------------------------------------------
//! True if `str` is non-empty and every character is ASCII '0'-'9'
CORAL_API bool is_string_number(std::string_view str) noexcept;
//! True if `str` contains any character outside [A-Za-z0-9_]
CORAL_API bool is_there_special_char(std::string_view str) noexcept;
//! Percent-encode URL string
CORAL_API std::string trans_string_to_url(const std::string& str);

CORAL_API std::string to_upper_string(std::string_view str);
CORAL_API std::string to_lower_string(std::string_view str);

CORAL_API bool starts_with(std::string_view str, std::string_view prefix) noexcept;
CORAL_API bool ends_with(std::string_view str, std::string_view suffix) noexcept;
CORAL_API bool contains(std::string_view str, std::string_view needle) noexcept;
CORAL_API bool equals_ignore_case(std::string_view a, std::string_view b) noexcept;
CORAL_API bool wildcard_match(std::string_view pattern, std::string_view text) noexcept;

CORAL_API std::string replace_all(std::string_view str,
                                  std::string_view from,
                                  std::string_view to);
CORAL_API std::string pad_left(std::string_view str, size_t total_width, char pad_char = ' ');
CORAL_API std::string pad_right(std::string_view str, size_t total_width, char pad_char = ' ');
CORAL_API std::string repeat_string(std::string_view str, size_t count);

//! Zero-allocation string_view trimmers
CORAL_API std::string_view trim_view(std::string_view str) noexcept;
CORAL_API std::string_view trim_left_view(std::string_view str) noexcept;
CORAL_API std::string_view trim_right_view(std::string_view str) noexcept;

//! Trim leading and trailing whitespace (preserves internal spaces)
CORAL_API std::string trim_string(const std::string& str);
CORAL_API std::string trim_string_right(const std::string& str);
CORAL_API std::string trim_string_left(const std::string& str);

//! Lock-free, dynamic-length printf-style string formatters
CORAL_API std::string format_string(const char* format, ...);
CORAL_API size_t print_string(std::string& str, size_t max_size_hint, const char* format, ...);
CORAL_API size_t append_string(std::string& str, size_t max_size_hint, const char* format, ...);

//! Splitting & Joining
CORAL_API vec_str split_string(const std::string& str, char delimiter, bool trim_option = true);
CORAL_API vec_str split_string(const std::string& str, bool (*predicate)(char c), bool trim_option = true);
CORAL_API vec_str split_string(const std::string& str,
                               bool (*predicate)(char c),
                               bool (*not_predicate)(char c),
                               bool trim_option = true);
CORAL_API std::vector<std::string_view> split_views(std::string_view str,
                                                    char delimiter,
                                                    bool skip_empty = false);
CORAL_API std::string join_strings(const vec_str& parts, std::string_view separator = ",");

template <typename container_t>
void split_string(container_t& container,
                  const std::string& str_source,
                  const std::string& delimiters = " \t\n,|") {
    const std::string::size_type len = str_source.length();
    std::string::size_type i = 0;
    while (i < len) {
        i = str_source.find_first_not_of(delimiters, i);
        if (i == std::string::npos) return;
        const std::string::size_type j = str_source.find_first_of(delimiters, i);
        if (j == std::string::npos) {
            container.insert(container.end(), str_source.substr(i));
            return;
        }
        container.insert(container.end(), str_source.substr(i, j - i));
        i = j + 1;
    }
}

template <typename container_t>
std::string merge_string_with_delimiter(const container_t& container, char delimiter = ',') {
    if (container.empty()) return {};
    auto it = container.begin();
    std::ostringstream oss;
    oss << *it;
    while (++it != container.end()) {
        oss << delimiter << *it;
    }
    return oss.str();
}

CORAL_API bool getline_after_remove_cr(std::istream& is, std::string& str);
CORAL_API std::string get_value_from_string(std::string& str_src, const std::string& str_cmp);

//-------------------------------------------------------------------------------------------------
// Numeric & Value Conversions
//-------------------------------------------------------------------------------------------------
template <typename num_t>
std::optional<num_t> try_parse_number(std::string_view str) {
    str = trim_view(str);
    if (str.empty()) {
        return std::nullopt;
    }
    if constexpr (std::is_integral_v<num_t> && !std::is_same_v<num_t, bool>) {
        if (!str.empty() && str.front() == '+') {
            str.remove_prefix(1);
        }
        num_t out{};
        const auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), out);
        if (ec == std::errc() && ptr == str.data() + str.size()) {
            return out;
        }
        return std::nullopt;
    } else {
        std::istringstream parser{std::string(str)};
        parser.imbue(std::locale::classic());
        num_t out{};
        parser >> out;
        if (!parser.fail() && parser.eof()) {
            return out;
        }
        return std::nullopt;
    }
}

template <typename num_t>
bool string_to_number(const std::string& str, num_t& value) {
    if (auto parsed = try_parse_number<num_t>(str)) {
        value = *parsed;
        return true;
    }
    return false;
}

template <typename elem_t>
std::string to_string(const elem_t& val) {
    std::ostringstream oss;
    oss << val;
    return oss.str();
}

CORAL_API std::pair<std::string, std::string> string_to_pair(const std::string& str, char ch = '=');

template <typename first_t, typename second_t>
std::string pair_to_string(const std::pair<first_t, second_t>& p, char ch = '=') {
    std::ostringstream oss;
    oss << p.first << ch << p.second;
    return oss.str();
}

CORAL_API std::string any_to_string(const std::any& val);
inline std::string bool_to_string(bool flag) { return flag ? "PASS" : "FAIL"; }
inline bool string_to_bool(std::string_view str) {
    const std::string up = to_upper_string(trim_view(str));
    return up == "PASS" || up == "TRUE" || up == "1" || up == "YES" || up == "ON";
}

//-------------------------------------------------------------------------------------------------
// System & Filesystem Utilities (Cross-Platform std::filesystem)
//-------------------------------------------------------------------------------------------------
CORAL_API std::string get_host_name();
CORAL_API std::string get_env(const std::string& name, const std::string& fallback = "");

CORAL_API bool uncompress(const std::string& compressed_file_name, std::string& uncompress_file_name);
CORAL_API std::vector<uint8_t> gzip_compress(const void* data, size_t len);
CORAL_API std::vector<uint8_t> gzip_decompress(const void* data, size_t len);
CORAL_API std::vector<uint8_t> bz2_compress(const void* data, size_t len);
CORAL_API std::vector<uint8_t> bz2_decompress(const void* data, size_t len);

CORAL_API vec_str directory_file_list(const std::string& directory,
                                      bool dir_path_flag = true,
                                      bool recursion_flag = false);
CORAL_API vec_str directory_file_list(const std::string& directory,
                                      const std::string& pattern,
                                      bool dir_path_flag = true,
                                      bool recursion_flag = false);
CORAL_API std::string get_file_name_from_full_path(const std::string& full_path);
CORAL_API std::string file_stem(const std::string& file_name);
CORAL_API std::string file_name_extension(const std::string& file_name);
CORAL_API int64_t file_size(const std::string& file_name);
CORAL_API int move_file(const std::string& src_file_name, const std::string& dest_file_name);
CORAL_API int copy_file(const std::string& src_file_name, const std::string& dest_file_name);
CORAL_API int exist_file(const std::string& file_name);
CORAL_API bool create_directories(const std::string& dir_path);
CORAL_API bool remove_file(const std::string& file_path);

template <typename container_t>
bool compare_file(const container_t& c) {
    if (c.size() <= 1) return true;
    const auto base_size = coral::file_size(c[0]);
    if (base_size < 0) return false;
    std::ifstream ifs1(c[0], std::ios::binary);
    if (!ifs1) return false;
    std::string content1(static_cast<size_t>(base_size), '\0');
    if (base_size > 0) {
        ifs1.read(&content1[0], base_size);
    }
    for (size_t j = 1; j < c.size(); ++j) {
        if (coral::file_size(c[j]) != base_size) return false;
        std::ifstream ifs2(c[j], std::ios::binary);
        if (!ifs2) return false;
        std::string content2(static_cast<size_t>(base_size), '\0');
        if (base_size > 0) {
            ifs2.read(&content2[0], base_size);
        }
        if (content1 != content2) return false;
    }
    return true;
}

CORAL_API std::istream& find_string_pos_in_file(std::istream& infile, const std::string& str);

//-------------------------------------------------------------------------------------------------
// Container, Functional, Retry, Random & Mathematical / Statistical Utilities
//-------------------------------------------------------------------------------------------------
template <typename iter_t, typename rng_t>
iter_t select_an_element_randomly(iter_t start, iter_t end, rng_t& rng) {
    const auto dist = std::distance(start, end);
    if (dist <= 0) return end;
    std::uniform_int_distribution<decltype(dist)> dis(0, dist - 1);
    std::advance(start, dis(rng));
    return start;
}

template <typename iter_t>
iter_t select_an_element_randomly(iter_t start, iter_t end) {
    return select_an_element_randomly(start, end, detail::thread_rng());
}

template <typename container_t, typename data_t>
size_t find_data_pos_in_container(const container_t& cnt, const data_t& data) {
    const auto pos = std::find(cnt.begin(), cnt.end(), data);
    if (pos == cnt.end()) {
        std::ostringstream oss;
        oss << "There is no " << data << " in the container:" << typeid(cnt).name();
        throw coral::data_find_error(oss.str());
    }
    return static_cast<size_t>(std::distance(cnt.begin(), pos));
}

template <typename input_iter_t, typename output_iter_t, typename pred_t>
output_iter_t copy_if(input_iter_t begin, input_iter_t end, output_iter_t dest_begin, pred_t pred) {
    while (begin != end) {
        if (pred(*begin)) *dest_begin++ = *begin;
        ++begin;
    }
    return dest_begin;
}

struct delete_object {
    template <typename elem_t>
    void operator()(const elem_t* ptr) const noexcept {
        delete ptr;
    }
};

//! Retry callable with exponential backoff on exception
template <typename fn_t>
auto retry_with_backoff(fn_t&& fn,
                        size_t max_attempts = 3,
                        std::chrono::milliseconds initial_delay = std::chrono::milliseconds(50),
                        double backoff_factor = 2.0) -> std::invoke_result_t<fn_t> {
    if (max_attempts == 0) max_attempts = 1;
    auto delay = initial_delay;
    for (size_t attempt = 1;; ++attempt) {
        try {
            return fn();
        } catch (...) {
            if (attempt >= max_attempts) {
                throw;
            }
            std::this_thread::sleep_for(delay);
            delay = std::chrono::milliseconds(
                static_cast<int64_t>(static_cast<double>(delay.count()) * backoff_factor));
        }
    }
}

CORAL_API double round_float(double x, int precision) noexcept;
CORAL_API void beta_dist_param(double mean, double var, double& alpha, double& beta) noexcept;

template <typename num_t>
constexpr int sign(num_t val) noexcept {
    return (val < num_t{}) ? 1 : 0;
}

template <typename elem_t>
constexpr const elem_t& clamp_value(const elem_t& val, const elem_t& lo, const elem_t& hi) noexcept {
    return (val < lo) ? lo : ((hi < val) ? hi : val);
}

//! O(N) median using std::nth_element
template <typename container_t>
double median(const container_t& c) {
    if (c.empty()) {
        throw coral::container_empty_error(__FUNCTION__);
    }
    std::vector<double> tmp(c.begin(), c.end());
    const size_t n = tmp.size();
    const size_t mid = n / 2;
    std::nth_element(tmp.begin(), tmp.begin() + static_cast<ptrdiff_t>(mid), tmp.end());
    const double upper = tmp[mid];
    if (n % 2 == 1) {
        return upper;
    }
    const double lower = *std::max_element(tmp.begin(), tmp.begin() + static_cast<ptrdiff_t>(mid));
    return 0.5 * (lower + upper);
}

//! Numerically stable single-pass Welford sample mean and variance
template <typename container_t>
void mean_var(const container_t& c, double& sum, double& mean, double& var) {
    if (c.empty()) {
        throw coral::container_empty_error(__FUNCTION__);
    }
    sum = 0.0;
    mean = 0.0;
    double m2 = 0.0;
    size_t count = 0;
    for (const auto& raw_x : c) {
        const double x = static_cast<double>(raw_x);
        ++count;
        sum += x;
        const double delta = x - mean;
        mean += delta / static_cast<double>(count);
        const double delta2 = x - mean;
        m2 += delta * delta2;
    }
    var = (count > 1) ? (m2 / static_cast<double>(count - 1)) : 0.0;
    if (!std::isfinite(mean)) mean = 0.0;
    if (!std::isfinite(var))  var = 0.0;
}

template <typename container_t>
double stddev(const container_t& c) {
    double sum = 0.0, mean = 0.0, var = 0.0;
    mean_var(c, sum, mean, var);
    return std::sqrt(var);
}

template <typename container_t>
std::pair<double, double> min_max(const container_t& c) {
    if (c.empty()) {
        throw coral::container_empty_error(__FUNCTION__);
    }
    const auto [min_it, max_it] = std::minmax_element(c.begin(), c.end());
    return {static_cast<double>(*min_it), static_cast<double>(*max_it)};
}

template <typename container_t>
double percentile(const container_t& c, double p) {
    if (c.empty()) {
        throw coral::container_empty_error(__FUNCTION__);
    }
    std::vector<double> sorted(c.begin(), c.end());
    std::sort(sorted.begin(), sorted.end());
    const double clamped = clamp_value(p, 0.0, 100.0) / 100.0;
    const double idx = clamped * static_cast<double>(sorted.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = static_cast<size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

//! Thread-safe random number generator (pure snake_case API)
class CORAL_API random {
public:
    explicit random(int min_val = 0, int max_val = RAND_MAX) noexcept
        : range_min_(min_val), range_max_(max_val) {}

    void set_range(int min_val = 0, int max_val = RAND_MAX) noexcept {
        range_min_ = min_val;
        range_max_ = max_val;
    }

    //! Half-open [min, max) generator using thread-local mt19937_64
    int exec_number_generate() {
        if (range_max_ <= range_min_ + 1) {
            return range_min_;
        }
        std::uniform_int_distribution<int> dist(range_min_, range_max_ - 1);
        return dist(detail::thread_rng());
    }

    int generate() { return exec_number_generate(); }

    static int64_t next_int(int64_t min_inclusive, int64_t max_inclusive) {
        if (max_inclusive < min_inclusive) {
            std::swap(min_inclusive, max_inclusive);
        }
        std::uniform_int_distribution<int64_t> dist(min_inclusive, max_inclusive);
        return dist(detail::thread_rng());
    }

    static double next_real(double min_val = 0.0, double max_val = 1.0) {
        if (max_val < min_val) {
            std::swap(min_val, max_val);
        }
        std::uniform_real_distribution<double> dist(min_val, max_val);
        return dist(detail::thread_rng());
    }

    static bool next_bool(double true_probability = 0.5) {
        std::bernoulli_distribution dist(clamp_value(true_probability, 0.0, 1.0));
        return dist(detail::thread_rng());
    }

    static std::string random_alnum(size_t length);

private:
    int range_min_ = 0;
    int range_max_ = RAND_MAX;
};

} // namespace coral

#endif // __CORAL_UTILITY_H__
