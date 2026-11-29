/*!
    \file       utility.cpp
    \brief      Implementation of string, filesystem, compression, and math utilities
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "utility.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

#if CORAL_HAS_ZLIB
    #include <zlib.h>
#endif

#if CORAL_HAS_BZIP2
    #include <bzlib.h>
#endif

#if defined(CORAL_OS_POSIX)
    #include <sys/wait.h>
    #include <unistd.h>
#endif

namespace coral {

namespace fs = std::filesystem;

namespace {
std::string vformat_dynamic(const char* format, va_list ap) {
    if (!format) {
        return {};
    }
    char stack_buf[512];
    va_list ap_copy;
    va_copy(ap_copy, ap);
    const int len = std::vsnprintf(stack_buf, sizeof(stack_buf), format, ap);
    if (len < 0) {
        va_end(ap_copy);
        return {};
    }
    if (static_cast<size_t>(len) < sizeof(stack_buf)) {
        va_end(ap_copy);
        return std::string(stack_buf, static_cast<size_t>(len));
    }
    std::string out(static_cast<size_t>(len), '\0');
    std::vsnprintf(&out[0], out.size() + 1, format, ap_copy);
    va_end(ap_copy);
    return out;
}
} // namespace

bool is_comma(char c) noexcept { return c == ','; }
bool is_not_comma(char c) noexcept { return c != ','; }
bool is_whitespace(char c) noexcept { return std::isspace(static_cast<unsigned char>(c)) != 0; }
bool is_not_whitespace(char c) noexcept { return !is_whitespace(c); }
bool compare_char(char c1, char c2) noexcept { return c1 == c2; }

char to_upper(char c) noexcept {
    return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
}

char to_lower(char c) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool is_string_number(std::string_view str) noexcept {
    if (str.empty()) {
        return false;
    }
    for (char ch : str) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

bool is_there_special_char(std::string_view str) noexcept {
    return std::any_of(str.begin(), str.end(), [](char ch) {
        const auto uch = static_cast<unsigned char>(ch);
        return !(std::isalnum(uch) || uch == '_');
    });
}

std::string trans_string_to_url(const std::string& str) {
    return url_encode(str);
}

std::string to_upper_string(std::string_view str) {
    std::string out;
    out.resize(str.size());
    std::transform(str.begin(), str.end(), out.begin(), to_upper);
    return out;
}

std::string to_lower_string(std::string_view str) {
    std::string out;
    out.resize(str.size());
    std::transform(str.begin(), str.end(), out.begin(), to_lower);
    return out;
}

bool starts_with(std::string_view str, std::string_view prefix) noexcept {
    return str.size() >= prefix.size() && str.substr(0, prefix.size()) == prefix;
}

bool ends_with(std::string_view str, std::string_view suffix) noexcept {
    return str.size() >= suffix.size() &&
           str.substr(str.size() - suffix.size(), suffix.size()) == suffix;
}

bool contains(std::string_view str, std::string_view needle) noexcept {
    return str.find(needle) != std::string_view::npos;
}

bool equals_ignore_case(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (to_lower(a[i]) != to_lower(b[i])) {
            return false;
        }
    }
    return true;
}

bool wildcard_match(std::string_view pattern, std::string_view text) noexcept {
    size_t p = 0, t = 0;
    size_t star_idx = std::string_view::npos;
    size_t match_idx = 0;

    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star_idx = p++;
            match_idx = t;
        } else if (star_idx != std::string_view::npos) {
            p = star_idx + 1;
            t = ++match_idx;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

std::string replace_all(std::string_view str, std::string_view from, std::string_view to) {
    if (from.empty()) {
        return std::string(str);
    }
    std::string out;
    out.reserve(str.size());
    size_t pos = 0;
    while (pos < str.size()) {
        const size_t found = str.find(from, pos);
        if (found == std::string_view::npos) {
            out.append(str.data() + pos, str.size() - pos);
            break;
        }
        out.append(str.data() + pos, found - pos);
        out.append(to.data(), to.size());
        pos = found + from.size();
    }
    return out;
}

std::string pad_left(std::string_view str, size_t total_width, char pad_char) {
    if (str.size() >= total_width) {
        return std::string(str);
    }
    std::string out(total_width - str.size(), pad_char);
    out.append(str.data(), str.size());
    return out;
}

std::string pad_right(std::string_view str, size_t total_width, char pad_char) {
    if (str.size() >= total_width) {
        return std::string(str);
    }
    std::string out(str);
    out.append(total_width - str.size(), pad_char);
    return out;
}

std::string repeat_string(std::string_view str, size_t count) {
    if (str.empty() || count == 0) {
        return {};
    }
    std::string out;
    out.reserve(str.size() * count);
    for (size_t i = 0; i < count; ++i) {
        out.append(str.data(), str.size());
    }
    return out;
}

std::string_view trim_left_view(std::string_view str) noexcept {
    size_t idx = 0;
    while (idx < str.size() && is_whitespace(str[idx])) {
        ++idx;
    }
    return str.substr(idx);
}

std::string_view trim_right_view(std::string_view str) noexcept {
    size_t len = str.size();
    while (len > 0 && is_whitespace(str[len - 1])) {
        --len;
    }
    return str.substr(0, len);
}

std::string_view trim_view(std::string_view str) noexcept {
    return trim_right_view(trim_left_view(str));
}

std::string trim_string(const std::string& str) {
    return std::string(trim_view(str));
}

std::string trim_string_right(const std::string& str) {
    return std::string(trim_right_view(str));
}

std::string trim_string_left(const std::string& str) {
    return std::string(trim_left_view(str));
}

std::string format_string(const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    std::string out = vformat_dynamic(format, ap);
    va_end(ap);
    return out;
}

size_t print_string(std::string& str, size_t max_size_hint, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    str = vformat_dynamic(format, ap);
    va_end(ap);
    if (max_size_hint > 0 && str.size() >= max_size_hint) {
        str.resize(max_size_hint - 1);
    }
    return str.size();
}

size_t append_string(std::string& str, size_t max_size_hint, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    std::string piece = vformat_dynamic(format, ap);
    va_end(ap);
    if (max_size_hint > 0 && piece.size() >= max_size_hint) {
        piece.resize(max_size_hint - 1);
    }
    str.append(piece);
    return str.size();
}

vec_str split_string(const std::string& str, char delimiter, bool trim_option) {
    vec_str vs;
    if (str.empty()) {
        return vs;
    }
    size_t start = 0;
    while (start <= str.size()) {
        const size_t end = str.find(delimiter, start);
        std::string_view token = (end == std::string::npos)
                                     ? std::string_view(str).substr(start)
                                     : std::string_view(str).substr(start, end - start);
        if (trim_option) {
            token = trim_view(token);
        }
        vs.emplace_back(token);
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
        if (start == str.size()) {
            vs.emplace_back("");
            break;
        }
    }
    return vs;
}

vec_str split_string(const std::string& str, bool (*predicate)(char c), bool trim_option) {
    vec_str vs;
    auto i = str.begin();
    while (i != str.end()) {
        auto j = std::find_if(i, str.end(), predicate);
        if (i == j) {
            vs.emplace_back("");
        } else {
            std::string tok(i, j);
            vs.push_back(trim_option ? trim_string(tok) : std::move(tok));
        }
        if (j != str.end()) {
            i = j + 1;
            if (i == str.end()) {
                vs.emplace_back("");
            }
        } else {
            i = j;
        }
    }
    return vs;
}

vec_str split_string(const std::string& str,
                     bool (*predicate)(char c),
                     bool (*not_predicate)(char c),
                     bool trim_option) {
    vec_str vs;
    auto i = str.begin();
    while (i != str.end()) {
        i = std::find_if(i, str.end(), not_predicate);
        auto j = std::find_if(i, str.end(), predicate);
        if (i != str.end()) {
            std::string tok(i, j);
            vs.push_back(trim_option ? trim_string(tok) : std::move(tok));
        }
        i = j;
    }
    return vs;
}

std::vector<std::string_view> split_views(std::string_view str, char delimiter, bool skip_empty) {
    std::vector<std::string_view> out;
    if (str.empty()) {
        return out;
    }
    size_t start = 0;
    while (start <= str.size()) {
        const size_t end = str.find(delimiter, start);
        const std::string_view tok = (end == std::string_view::npos)
                                         ? str.substr(start)
                                         : str.substr(start, end - start);
        if (!skip_empty || !tok.empty()) {
            out.push_back(tok);
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return out;
}

std::string join_strings(const vec_str& parts, std::string_view separator) {
    if (parts.empty()) {
        return {};
    }
    size_t total = separator.size() * (parts.size() - 1);
    for (const auto& p : parts) total += p.size();
    std::string out;
    out.reserve(total);
    out.append(parts[0]);
    for (size_t i = 1; i < parts.size(); ++i) {
        out.append(separator);
        out.append(parts[i]);
    }
    return out;
}

bool getline_after_remove_cr(std::istream& is, std::string& str) {
    if (!std::getline(is, str)) {
        return false;
    }
    if (!str.empty() && str.back() == '\r') {
        str.pop_back();
    } else if (str.find('\r') != std::string::npos) {
        str.erase(std::remove(str.begin(), str.end(), '\r'), str.end());
    }
    return true;
}

std::string get_value_from_string(std::string& str_src, const std::string& str_cmp) {
    if (str_cmp.empty()) {
        return {};
    }
    const size_t pos = str_src.find(str_cmp);
    if (pos != std::string::npos) {
        std::string head = str_src.substr(0, pos);
        str_src.erase(0, pos + str_cmp.size());
        return head;
    }
    return {};
}

std::pair<std::string, std::string> string_to_pair(const std::string& str, char ch) {
    if (str.empty()) {
        return {"", ""};
    }
    const size_t idx = str.find(ch);
    if (idx != std::string::npos) {
        return {std::string(trim_view(std::string_view(str).substr(0, idx))),
                std::string(trim_view(std::string_view(str).substr(idx + 1)))};
    }
    return {trim_string(str), ""};
}

std::string any_to_string(const std::any& val) {
    if (!val.has_value()) return {};
    const auto& ti = val.type();
    if (ti == typeid(bool))               return std::any_cast<bool>(val) ? "true" : "false";
    if (ti == typeid(char))               return std::string(1, std::any_cast<char>(val));
    if (ti == typeid(int))                return std::to_string(std::any_cast<int>(val));
    if (ti == typeid(long))               return std::to_string(std::any_cast<long>(val));
    if (ti == typeid(long long))          return std::to_string(std::any_cast<long long>(val));
    if (ti == typeid(unsigned))           return std::to_string(std::any_cast<unsigned>(val));
    if (ti == typeid(unsigned long))      return std::to_string(std::any_cast<unsigned long>(val));
    if (ti == typeid(unsigned long long)) return std::to_string(std::any_cast<unsigned long long>(val));
    if (ti == typeid(float))              return std::to_string(std::any_cast<float>(val));
    if (ti == typeid(double))             return std::to_string(std::any_cast<double>(val));
    if (ti == typeid(long double))        return std::to_string(std::any_cast<long double>(val));
    if (ti == typeid(std::string))        return std::any_cast<const std::string&>(val);
    if (ti == typeid(const char*)) {
        const char* s = std::any_cast<const char*>(val);
        return s ? std::string(s) : std::string();
    }
    return {};
}

std::string get_host_name() {
    return os_hostname();
}

std::string get_env(const std::string& name, const std::string& fallback) {
    return safe_getenv(name.c_str(), fallback.c_str());
}

std::vector<uint8_t> gzip_compress(const void* data, size_t len) {
#if CORAL_HAS_ZLIB
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        throw process_error("zlib deflateInit2 failed");
    }
    CORAL_DEFER(deflateEnd(&zs));

    zs.next_in = reinterpret_cast<Bytef*>(const_cast<void*>(data));
    zs.avail_in = static_cast<uInt>(len);

    std::vector<uint8_t> out;
    out.reserve(len / 2 + 64);
    uint8_t chunk[16384];
    int ret = Z_OK;
    do {
        zs.next_out = chunk;
        zs.avail_out = sizeof(chunk);
        ret = deflate(&zs, Z_FINISH);
        const size_t have = sizeof(chunk) - zs.avail_out;
        out.insert(out.end(), chunk, chunk + have);
    } while (ret == Z_OK);

    if (ret != Z_STREAM_END) {
        throw process_error("zlib gzip compression failed");
    }
    return out;
#else
    (void)data;
    (void)len;
    throw process_error("Coral was built without zlib support (CORAL_HAS_ZLIB=0)");
#endif
}

std::vector<uint8_t> gzip_decompress(const void* data, size_t len) {
#if CORAL_HAS_ZLIB
    if (!data || len == 0) return {};
    z_stream zs{};
    if (inflateInit2(&zs, 15 + 32) != Z_OK) {
        throw process_error("zlib inflateInit2 failed");
    }
    CORAL_DEFER(inflateEnd(&zs));

    zs.next_in = reinterpret_cast<Bytef*>(const_cast<void*>(data));
    zs.avail_in = static_cast<uInt>(len);

    std::vector<uint8_t> out;
    out.reserve(len * 2);
    uint8_t chunk[16384];
    int ret = Z_OK;
    do {
        zs.next_out = chunk;
        zs.avail_out = sizeof(chunk);
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            throw process_error("zlib gzip decompression failed");
        }
        const size_t have = sizeof(chunk) - zs.avail_out;
        out.insert(out.end(), chunk, chunk + have);
    } while (ret != Z_STREAM_END);

    return out;
#else
    (void)data;
    (void)len;
    throw process_error("Coral was built without zlib support (CORAL_HAS_ZLIB=0)");
#endif
}

std::vector<uint8_t> bz2_compress(const void* data, size_t len) {
#if CORAL_HAS_BZIP2
    unsigned int dest_len = static_cast<unsigned int>(len + len / 100 + 600);
    std::vector<uint8_t> out(dest_len);
    int rc = BZ2_bzBuffToBuffCompress(
        reinterpret_cast<char*>(out.data()), &dest_len,
        const_cast<char*>(static_cast<const char*>(data)),
        static_cast<unsigned int>(len), 9, 0, 30);
    if (rc != BZ_OK) {
        throw process_error("libbz2 compression failed");
    }
    out.resize(dest_len);
    return out;
#else
    (void)data;
    (void)len;
    throw process_error("Coral was built without bzip2 support (CORAL_HAS_BZIP2=0)");
#endif
}

std::vector<uint8_t> bz2_decompress(const void* data, size_t len) {
#if CORAL_HAS_BZIP2
    if (!data || len == 0) return {};
    unsigned int cap = static_cast<unsigned int>(len * 4 + 1024);
    while (true) {
        std::vector<uint8_t> out(cap);
        unsigned int dest_len = cap;
        int rc = BZ2_bzBuffToBuffDecompress(
            reinterpret_cast<char*>(out.data()), &dest_len,
            const_cast<char*>(static_cast<const char*>(data)),
            static_cast<unsigned int>(len), 0, 0);
        if (rc == BZ_OK) {
            out.resize(dest_len);
            return out;
        }
        if (rc == BZ_OUTBUFF_FULL) {
            cap *= 2;
            continue;
        }
        throw process_error("libbz2 decompression failed");
    }
#else
    (void)data;
    (void)len;
    throw process_error("Coral was built without bzip2 support (CORAL_HAS_BZIP2=0)");
#endif
}

bool uncompress(const std::string& compressed_file_name, std::string& uncompress_file_name) {
    (void)uncompress_file_name;
    const std::string ext = file_name_extension(compressed_file_name);
    if (ext.empty() || compressed_file_name.size() <= ext.size() + 1) {
        return false;
    }
    const std::string target_out =
        compressed_file_name.substr(0, compressed_file_name.size() - (ext.size() + 1));

#if CORAL_HAS_ZLIB
    if (ext == "gz") {
        gzFile gz = gzopen(compressed_file_name.c_str(), "rb");
        if (!gz) return false;
        std::ofstream ofs(target_out, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            gzclose(gz);
            return false;
        }
        char buf[16384];
        int n = 0;
        while ((n = gzread(gz, buf, sizeof(buf))) > 0) {
            ofs.write(buf, n);
        }
        const bool ok = (n == 0) && ofs.good();
        gzclose(gz);
        ofs.close();
        if (ok) {
            std::error_code ec;
            fs::remove(compressed_file_name, ec);
            uncompress_file_name = target_out;
        }
        return ok;
    }
#endif

#if CORAL_HAS_BZIP2
    if (ext == "bz2") {
        FILE* f = std::fopen(compressed_file_name.c_str(), "rb");
        if (!f) return false;
        int bzerr = BZ_OK;
        BZFILE* bzf = BZ2_bzReadOpen(&bzerr, f, 0, 0, nullptr, 0);
        if (bzerr != BZ_OK) {
            std::fclose(f);
            return false;
        }
        std::ofstream ofs(target_out, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            BZ2_bzReadClose(&bzerr, bzf);
            std::fclose(f);
            return false;
        }
        char buf[16384];
        while (bzerr == BZ_OK) {
            int n = BZ2_bzRead(&bzerr, bzf, buf, sizeof(buf));
            if ((bzerr == BZ_OK || bzerr == BZ_STREAM_END) && n > 0) {
                ofs.write(buf, n);
            }
        }
        const bool ok = (bzerr == BZ_STREAM_END) && ofs.good();
        BZ2_bzReadClose(&bzerr, bzf);
        std::fclose(f);
        ofs.close();
        if (ok) {
            std::error_code ec;
            fs::remove(compressed_file_name, ec);
            uncompress_file_name = target_out;
        }
        return ok;
    }
#endif

#if defined(CORAL_OS_POSIX)
    const char* prog = nullptr;
    if      (ext == "bz2") prog = "bzip2";
    else if (ext == "gz")  prog = "gzip";
    else if (ext == "xz")  prog = "xz";
    else if (ext == "Z")   prog = "compress";
    else return false;

    const pid_t cpid = ::fork();
    if (cpid < 0) {
        return false;
    }
    if (cpid == 0) {
        ::execlp(prog, prog, "-df", compressed_file_name.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(cpid, &status, 0) < 0) {
        return false;
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        uncompress_file_name = target_out;
        return true;
    }
#endif
    return false;
}

vec_str directory_file_list(const std::string& directory, bool dir_path_flag, bool recursion_flag) {
    return directory_file_list(directory, "", dir_path_flag, recursion_flag);
}

vec_str directory_file_list(const std::string& directory,
                            const std::string& pattern,
                            bool dir_path_flag,
                            bool recursion_flag) {
    vec_str file_names;
    if (directory.empty()) {
        return file_names;
    }

    std::error_code ec;
    const fs::path base(directory);
    if (!fs::exists(base, ec) || !fs::is_directory(base, ec)) {
        throw domain_error("Directory does not exist or cannot be opened: " + directory);
    }

    auto collect_entry = [&](const fs::directory_entry& entry) {
        std::error_code st_ec;
        if (!entry.is_regular_file(st_ec)) {
            return;
        }
        const std::string name_only = entry.path().filename().string();
        if (!pattern.empty() && name_only.find(pattern) == std::string::npos) {
            return;
        }
        file_names.push_back(dir_path_flag ? entry.path().generic_string() : name_only);
    };

    if (recursion_flag) {
        for (const auto& entry : fs::recursive_directory_iterator(base, ec)) {
            collect_entry(entry);
        }
    } else {
        for (const auto& entry : fs::directory_iterator(base, ec)) {
            collect_entry(entry);
        }
    }
    return file_names;
}

std::string get_file_name_from_full_path(const std::string& full_path) {
    return fs::path(full_path).filename().string();
}

std::string file_stem(const std::string& file_name) {
    return fs::path(file_name).stem().string();
}

std::string file_name_extension(const std::string& file_name) {
    std::string ext = fs::path(file_name).extension().string();
    if (!ext.empty() && ext.front() == '.') {
        ext.erase(0, 1);
    }
    return ext;
}

int64_t file_size(const std::string& file_name) {
    std::error_code ec;
    if (!fs::exists(file_name, ec) || !fs::is_regular_file(file_name, ec)) {
        return -1;
    }
    const auto sz = fs::file_size(file_name, ec);
    return ec ? -1 : static_cast<int64_t>(sz);
}

int move_file(const std::string& src_file_name, const std::string& dest_file_name) {
    if (src_file_name.empty() || dest_file_name.empty() || src_file_name == dest_file_name) {
        return -1;
    }
    std::error_code ec;
    if (!fs::exists(src_file_name, ec)) {
        return -1;
    }
    fs::rename(src_file_name, dest_file_name, ec);
    if (!ec) {
        return 0;
    }
    // Fallback for cross-device / cross-volume moves
    if (fs::copy_file(src_file_name, dest_file_name, fs::copy_options::overwrite_existing, ec) && !ec) {
        if (fs::remove(src_file_name, ec) && !ec) {
            return 0;
        }
    }
    return -1;
}

int copy_file(const std::string& src_file_name, const std::string& dest_file_name) {
    if (src_file_name.empty() || dest_file_name.empty() || src_file_name == dest_file_name) {
        return -1;
    }
    std::error_code ec;
    if (!fs::exists(src_file_name, ec)) {
        return -1;
    }
    if (fs::copy_file(src_file_name, dest_file_name, fs::copy_options::overwrite_existing, ec) && !ec) {
        return 1;
    }
    return -1;
}

int exist_file(const std::string& file_name) {
    std::error_code ec;
    return fs::exists(file_name, ec) ? 0 : -1;
}

bool create_directories(const std::string& dir_path) {
    if (dir_path.empty()) return false;
    std::error_code ec;
    fs::create_directories(dir_path, ec);
    return !ec && fs::is_directory(dir_path, ec);
}

bool remove_file(const std::string& file_path) {
    if (file_path.empty()) return false;
    std::error_code ec;
    return fs::remove(file_path, ec) && !ec;
}

std::istream& find_string_pos_in_file(std::istream& infile, const std::string& str) {
    infile.clear();
    infile.seekg(0, std::ios::beg);
    std::string line;
    while (getline_after_remove_cr(infile, line)) {
        if (line.rfind(str, 0) == 0) {
            return infile;
        }
    }
    throw data_find_error(std::string(__FUNCTION__) + ": '" + str + "' not found at start of any line.");
}

double round_float(double x, int precision) noexcept {
    const double scale = std::pow(10.0, precision);
    return std::round(x * scale) / scale;
}

void beta_dist_param(double mean, double var, double& alpha, double& beta) noexcept {
    if (mean <= 0.0 || mean >= 1.0 || var <= 0.0) {
        alpha = 0.0;
        beta = 0.0;
        return;
    }
    alpha = ((1.0 - mean) / var - 1.0 / mean) * (mean * mean);
    beta = alpha * (1.0 / mean - 1.0);
}

std::string random::random_alnum(size_t length) {
    static constexpr char alnum_chars[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::uniform_int_distribution<size_t> dist(0, sizeof(alnum_chars) - 2);
    auto& rng = detail::thread_rng();
    std::string out(length, '\0');
    for (size_t i = 0; i < length; ++i) {
        out[i] = alnum_chars[dist(rng)];
    }
    return out;
}

} // namespace coral
