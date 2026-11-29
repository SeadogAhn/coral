/*!
    \file       file_object.cpp
    \brief      RAII file manager and atomic file writer implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "file_object.h"
#include "encoding.h"
#include "exception.h"
#include "id_generator.h"
#include "utility.h"

#include <filesystem>
#include <sstream>
#include <system_error>

namespace coral {

namespace fs = std::filesystem;

file_object::file_object(std::string path) : path_(std::move(path)) {}

bool file_object::exists() const noexcept {
    std::error_code ec;
    return !path_.empty() && fs::exists(path_, ec);
}

int64_t file_object::size() const noexcept {
    return coral::file_size(path_);
}

bool file_object::remove() const noexcept {
    return coral::remove_file(path_);
}

std::string file_object::read_text() const {
    std::ifstream ifs(path_, std::ios::binary);
    if (!ifs) {
        throw stream_error("Failed to open file for reading: " + path_);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::vector<uint8_t> file_object::read_bytes() const {
    std::ifstream ifs(path_, std::ios::binary | std::ios::ate);
    if (!ifs) {
        throw stream_error("Failed to open binary file for reading: " + path_);
    }
    const auto end_pos = ifs.tellg();
    if (end_pos <= 0) {
        return {};
    }
    std::vector<uint8_t> buf(static_cast<size_t>(end_pos));
    ifs.seekg(0, std::ios::beg);
    ifs.read(reinterpret_cast<char*>(buf.data()), end_pos);
    return buf;
}

std::vector<std::string> file_object::read_lines() const {
    std::ifstream ifs(path_);
    if (!ifs) {
        throw stream_error("Failed to open file for line reading: " + path_);
    }
    std::vector<std::string> lines;
    std::string line;
    while (getline_after_remove_cr(ifs, line)) {
        lines.push_back(std::move(line));
    }
    return lines;
}

void file_object::write_text(std::string_view content) const {
    write_bytes(content.data(), content.size());
}

void file_object::write_bytes(const void* data, size_t len) const {
    const fs::path target(path_);
    if (target.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
    }
    std::ofstream ofs(path_, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        throw stream_error("Failed to open file for writing: " + path_);
    }
    if (data && len > 0) {
        ofs.write(static_cast<const char*>(data), static_cast<std::streamsize>(len));
    }
    ofs.flush();
    if (!ofs.good()) {
        throw stream_error("I/O error while writing file: " + path_);
    }
}

void file_object::append_text(std::string_view content) const {
    const fs::path target(path_);
    if (target.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
    }
    std::ofstream ofs(path_, std::ios::binary | std::ios::app);
    if (!ofs) {
        throw stream_error("Failed to open file for appending: " + path_);
    }
    if (!content.empty()) {
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    }
    ofs.flush();
}

void file_object::write_atomic(std::string_view content) const {
    write_atomic_bytes(content.data(), content.size());
}

void file_object::write_atomic_bytes(const void* data, size_t len) const {
    const fs::path target(path_);
    if (target.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
    }
    const std::string tmp_path = path_ + ".tmp." + uuid_v4();
    {
        std::ofstream ofs(tmp_path, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            throw stream_error("Failed to create temporary file for atomic write: " + tmp_path);
        }
        if (data && len > 0) {
            ofs.write(static_cast<const char*>(data), static_cast<std::streamsize>(len));
        }
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            std::error_code rm_ec;
            fs::remove(tmp_path, rm_ec);
            throw stream_error("Failed to flush temporary file for atomic write: " + tmp_path);
        }
    }

    std::error_code ec;
    fs::rename(tmp_path, target, ec);
    if (ec) {
        // On Windows, rename over existing file may require removing destination if permissions lock
        fs::remove(target, ec);
        ec.clear();
        fs::rename(tmp_path, target, ec);
        if (ec) {
            std::error_code rm_ec;
            fs::remove(tmp_path, rm_ec);
            throw stream_error("Failed to atomically replace file: " + path_);
        }
    }
}

std::string file_object::sha256() const {
    int64_t fsize = 0;
    std::string digest_hex;
    uint32_t crc_val = 0;
    if (!compute_file_hashes(path_, fsize, digest_hex, crc_val)) {
        throw stream_error("Failed to stream SHA-256 for file: " + path_);
    }
    return digest_hex;
}

uint32_t file_object::crc32() const {
    int64_t fsize = 0;
    std::string digest_hex;
    uint32_t crc_val = 0;
    if (!compute_file_hashes(path_, fsize, digest_hex, crc_val)) {
        throw stream_error("Failed to stream CRC-32 for file: " + path_);
    }
    return crc_val;
}

std::string file_object::read_all_text(const std::string& file_path) {
    return file_object(file_path).read_text();
}

std::vector<uint8_t> file_object::read_all_bytes(const std::string& file_path) {
    return file_object(file_path).read_bytes();
}

std::vector<std::string> file_object::read_all_lines(const std::string& file_path) {
    return file_object(file_path).read_lines();
}

void file_object::write_all_text(const std::string& file_path, std::string_view content) {
    file_object(file_path).write_text(content);
}

void file_object::write_all_bytes(const std::string& file_path, const void* data, size_t len) {
    file_object(file_path).write_bytes(data, len);
}

void file_object::write_atomic_text(const std::string& file_path, std::string_view content) {
    file_object(file_path).write_atomic(content);
}

} // namespace coral
