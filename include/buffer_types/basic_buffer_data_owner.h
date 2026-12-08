#pragma once

#include <cassert>

#include "basic_buffer_view.h"

namespace BufferStream {
/// This class is a branch of the basic_buffer_view, that owns the data it accesses.
/// What this means is that on creation it will copy the data from the constructor, and it will manage it itself without a resize callback.
class basic_buffer_data_owner : public basic_buffer_view {


protected:

    /// Construct a basic_buffer_data_owner
    /// @param buffer Pointer to the data.
    /// @param bufferLen Length of the data.
    basic_buffer_data_owner(const std::byte* buffer, std::uint64_t bufferLen):
        basic_buffer_view(nullptr, bufferLen, ResizeCallback{nullptr})
    {


        if (bufferLen == 0) { // Create an empty buffer
            this->buffer = new std::byte[16];
            this->bufferLen = 16;
        } else {
            assert(buffer != nullptr && "Cannot copy from nothing!");
            this->buffer = new std::byte[bufferLen];
            std::memcpy(this->buffer, buffer, bufferLen);
        }
    }


    /// Resize the buffer.
    /// Heap allocs are pretty expensive especially with memory copying. We only need to make sure we're past the minimum length but we will most likely overshoot.
    [[nodiscard]] bool resize_buffer(std::uint64_t minimum_length) override {
        const auto new_size = std::bit_ceil(minimum_length);
        auto* new_buffer = new std::byte[new_size];
        std::memcpy(new_buffer, this->buffer, this->bufferLen);
        this->bufferLen = new_size;
        delete [] this->buffer;
        this->buffer = new_buffer;
        return true;
    }

    ~basic_buffer_data_owner() override {
        delete [] this->buffer;
    }

};
}