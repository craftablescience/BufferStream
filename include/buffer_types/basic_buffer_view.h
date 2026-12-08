#pragma once
#include <functional>
#include <utility>

#include "buffer_types/buffer_interface.h"

namespace BufferStream {
/// Implements a buffer view, basically a window onto data that resides elsewhere.
class basic_buffer_view : virtual public buffer_interface {

public:

    /// Callback used when trying to resize the buffer. Signature:\n
    /// std::byte* function(basic_buffer_view* stream, std::uint64_t newLen)\n
    /// @param stream The basic_buffer_view object (or its descendants) that invoked the function (TIP: Use stream.size() to get the current size of the buffer)
    /// @param newLen The new length of the requested buffer.
    /// @returns Pointer to the new buffer (of size newLen) location.
    using ResizeCallback = std::function<std::byte*(basic_buffer_view* stream, std::uint64_t newLen)>;

protected:
    std::byte* buffer;
    std::uint64_t bufferLen;
    std::uint64_t bufferPos;
    ResizeCallback resize_callback;


    /// Construct a basic_buffer_view
    /// @param buffer Pointer to the data.
    /// @param bufferLen Length of the data.
    /// @param resize_callback_ When writing and trying to resize, this callback gets used. It should return a pointer to the new location of data with the size of newLen.
    basic_buffer_view(std::byte* buffer, std::uint64_t bufferLen, ResizeCallback resize_callback_):
        buffer(buffer),
        bufferLen(bufferLen),
        bufferPos(0),
        resize_callback(std::move(resize_callback_))
    {

    }

    /// Read bytes from buffer
    /// @param obj Where to read into
    /// @param size How many bytes to read
    buffer_interface& read_from_buffer(std::byte* obj, std::uint64_t size) override {
        if (this->useExceptions && this->bufferPos + size > this->bufferLen) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
        }

        std::memcpy(obj, this->buffer + this->bufferPos, size);
        this->bufferPos += size;

        return static_cast<buffer_interface&>(*this);
    }

    /// Write bytes into the buffer.
    /// @param obj The bytes to write
    /// @param size Size of obj, how many bytes to write
    buffer_interface& write_into_buffer(const std::byte* obj, std::uint64_t size) override {
        if (this->bufferPos + size > this->bufferLen && !this->resize_buffer(this->bufferPos + size) && this->useExceptions) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
        }

        std::memcpy(this->buffer + this->bufferPos, obj, size);
        this->bufferPos += size;

        return static_cast<buffer_interface&>(*this);;
    }

    /// Attempt to resize the buffer.
    /// @param newLen New length of the buffer
    [[nodiscard]] bool resize_buffer(std::uint64_t newLen) override {
        if (!this->resize_callback) {
            return false;
        }
        this->buffer = this->resize_callback(this, newLen);
        this->bufferLen = newLen;
        return true;
    }


public:
    /// View to raw data.
    [[nodiscard]] const std::byte* data() const {
        return this->buffer;
    }

    /// View to raw data
    [[nodiscard]] std::byte* data() {
        return this->buffer;
    }

    /// Location of the cursor.
    [[nodiscard]] std::uint64_t tell() const override {
        return this->bufferPos;
    }

    /// Returns the size of the buffer.
    [[nodiscard]] std::uint64_t size() const override {
        return this->bufferLen;
    }


    /// Moves the cursor to the specified offset.
    /// @param offset The offset from the start/current/end
    /// @param offsetFrom Where the offset is applied from: start / current / end. If "end" is selected, the offset will be applied in the reverse direction.
    buffer_interface& seek(std::int64_t offset, std::ios::seekdir offsetFrom) override {
        switch (offsetFrom) {
            case std::ios::beg:
                if (this->useExceptions && (std::cmp_greater(offset, this->bufferLen) || offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                this->bufferPos = offset;
                break;
            case std::ios::cur:
                if (this->useExceptions && (std::cmp_greater(this->bufferPos + offset, this->bufferLen) || static_cast<int64_t>(this->bufferPos) + offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                this->bufferPos += offset;
                break;
            case std::ios::end:
                if (this->useExceptions && (std::cmp_greater(offset, this->bufferLen) || offset < 0)) {
                    throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
                }
                this->bufferPos = this->bufferLen - offset;
                break;
            default:
                break;
        }
        return *this;
    }

    /// Moves the cursor to the specified offset.
    /// @param offset The offset to move the cursor to.
    buffer_interface& seek(std::uint64_t offset) override {
        if (this->useExceptions && offset > this->bufferLen) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
        }
        this->bufferPos = offset;

        return *this;
    }
};
}