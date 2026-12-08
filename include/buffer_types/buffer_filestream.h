#pragma once

#include "buffer_interface.h"
#include <filesystem>
#include <fstream>

namespace BufferStream {

constexpr auto BUFFFILESTREAM_MODE_WRITE_ERROR_MESSAGE = "Attempted to write into a file opened in read mode!";
enum FileStreamOptions {
    OPT_READ                  = 1 << 0,
    OPT_WRITE                 = 1 << 1,
    OPT_APPEND                = 1 << 2,
    OPT_TRUNCATE              = 1 << 3,
    OPT_CREATE_IF_NONEXISTENT = 1 << 4,
};

class buffer_filestream : public virtual buffer_interface {

protected:
    mutable std::fstream file;
    std::ios::openmode openMode;
    std::uint64_t file_size;


    buffer_filestream(const std::filesystem::path& path, int options) {
        if (std::error_code ec; (options & OPT_CREATE_IF_NONEXISTENT && !std::filesystem::exists(path, ec)) || ec) {
            if (!std::filesystem::exists(path.parent_path(), ec)) {
                std::filesystem::create_directories(path.parent_path(), ec);
            }
            std::ofstream create{path, std::ios::trunc};
        }
        this->openMode = std::ios::binary;
        if (options & OPT_READ) {
            openMode |= std::ios::in;
        }
        if (options & OPT_WRITE) {
            openMode |= std::ios::out;
        }
        if (options & OPT_APPEND) {
            openMode |= std::ios::out;
            openMode |= std::ios::app;
        }
        if (options & OPT_TRUNCATE) {
            openMode |= std::ios::out;
            openMode |= std::ios::trunc;
        }
        this->file.open(path, openMode);
        this->file.unsetf(std::ios::skipws);
        this->file_size = std::filesystem::file_size(path);
    }

    ~buffer_filestream() override {
        this->file.close();
    }

    buffer_filestream& read_from_buffer(std::byte* obj, const std::uint64_t size) override {
        if (this->useExceptions && static_cast<std::uint64_t>(file.tellg()) + size > this->file_size) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
        }

        file.read(reinterpret_cast<char*>(obj), size);
        file.seekp(file.tellg()); // Enforce cursor parity.

        return *this;
    }

    buffer_filestream& write_into_buffer(const std::byte* obj, const std::uint64_t size) override {

        assert((this->openMode & std::ios::out) != 0 && BUFFFILESTREAM_MODE_WRITE_ERROR_MESSAGE);

        std::uint64_t cur_pos = file.tellp();
        if (cur_pos + size > this->file_size && !this->resize_buffer(cur_pos + size) && this->useExceptions) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
        }

        file.write(reinterpret_cast<const char*>(obj), size);
        this->file_size += size;
        file.seekg(file.tellp()); // Enforce cursor parity.
        return *this;
    }

    bool resize_buffer(std::uint64_t) override {
        return true;
    }

public:
    /// Return the size of the buffer in bytes.
    [[nodiscard]] std::uint64_t size() const override {
        return this->file_size;
    };

    [[nodiscard]] std::uint64_t tell() const override {
        return this->file.tellg();
    }

    /// Moves the pointer to the specified offset.
    /// @param offset The offset from the start/current/end
    /// @param offsetFrom Where the offset is applied from: start / current / end. If "end" is selected, the offset will be applied in the reverse direction.
    buffer_filestream& seek(std::int64_t offset, std::ios::seekdir offsetFrom) override {
        std::uint64_t cur_pos = this->file.tellg();
        switch (offsetFrom) {
            /// ERROR CHECKING
            case std::ios::beg:
                if (this->useExceptions && (std::cmp_greater(offset, cur_pos) || offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                break;
            case std::ios::cur:
                if (this->useExceptions && (std::cmp_greater(cur_pos + offset, cur_pos) || static_cast<int64_t>(cur_pos) + offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                break;
            case std::ios::end:
                if (this->useExceptions && (std::cmp_greater(offset, cur_pos) || offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                break;
            default:
                break;
        }


        this->file.seekg(offset, offsetFrom);
        this->file.seekp(offset, offsetFrom);
        return *this;
    }

    /// Moves the pointer to the specified offset.
    buffer_filestream& seek(std::uint64_t offset) override {
        if (this->useExceptions && offset > static_cast<std::uint64_t>(file.tellg())) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
        }
        this->file.seekp(offset);
        this->file.seekg(offset);

        return *this;
    }
};
}