/*!
    \file       file_object.h
    \brief      RAII file manager, atomic file writer, and streamed file hashing
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef CORAL_IO_FILE_OBJECT_H
#define CORAL_IO_FILE_OBJECT_H

#include "platform.h"

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace coral {

class CORAL_API file_object {
public:
    file_object() = default;
    explicit file_object(std::string path);
    ~file_object() = default;

    const std::string& path() const noexcept { return path_; }
    void set_path(std::string path) { path_ = std::move(path); }

    bool exists() const noexcept;
    int64_t size() const noexcept;
    bool remove() const noexcept;

    std::string read_text() const;
    std::vector<uint8_t> read_bytes() const;
    std::vector<std::string> read_lines() const;

    void write_text(std::string_view content) const;
    void write_bytes(const void* data, size_t len) const;
    void append_text(std::string_view content) const;

    //! Crash-safe write via temporary sibling file + flush + atomic rename
    void write_atomic(std::string_view content) const;
    void write_atomic_bytes(const void* data, size_t len) const;

    std::string sha256() const;
    uint32_t crc32() const;

    // Static convenience helpers
    static std::string read_all_text(const std::string& file_path);
    static std::vector<uint8_t> read_all_bytes(const std::string& file_path);
    static std::vector<std::string> read_all_lines(const std::string& file_path);
    static void write_all_text(const std::string& file_path, std::string_view content);
    static void write_all_bytes(const std::string& file_path, const void* data, size_t len);
    static void write_atomic_text(const std::string& file_path, std::string_view content);

private:
    std::string path_;
};

} // namespace coral

#endif // CORAL_IO_FILE_OBJECT_H
