#pragma once
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif


#include "buffer_types/basic_buffer_data_owner.h"
#include "func/buffer_writer.h"

namespace BufferStream {
class BufferStreamOwning : public buffer_writer, public basic_buffer_data_owner {
public:
    /// Create by passing a pointer to a data structure (to copy).
    /// @tparam T The type of the data buffer references, no need to specify manually.
    /// @param buffer Pointer to the internal data structure we're copying the data from.
    /// @param bufferLen_ Length of the internal data in terms of T. Pass 0 to create an empty buffer, or alternatively you can use the default constructor.
    template<BufferStreamPODType T>
    BufferStreamOwning(T* buffer, std::uint64_t bufferLen_):
            basic_buffer_data_owner(reinterpret_cast<std::byte*>(buffer), sizeof(T) * bufferLen_) {}

    /// Create a new empty buffer.
    BufferStreamOwning(): basic_buffer_data_owner(nullptr, 0) {}


    template<BufferStreamPODType T, std::uint64_t N>
    explicit BufferStreamOwning(T(&buffer)[N])
        : BufferStreamOwning(buffer, sizeof(T) * N) {}

    template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
    explicit BufferStreamOwning(T(&buffer)[M][N])
            : BufferStreamOwning(buffer, sizeof(T) * M * N) {}

    template<BufferStreamNonResizableContiguousContainer T>
    explicit BufferStreamOwning(T& buffer)
            : BufferStreamOwning(buffer.data(), buffer.size() * sizeof(typename T::value_type)) {}

    /// For buffers that are possibly non contigous.
    template<BufferStreamPossiblyNonContiguousResizableContainer T>
    explicit BufferStreamOwning(T& buffer) requires BufferStreamPODType<typename T::value_type>:
        basic_buffer_data_owner(nullptr, 0) {

        if (!this->basic_buffer_data_owner::resize_buffer(sizeof(typename T::value_type) * buffer.size())) {
            throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
        }
        for (auto element : buffer) {
            this->basic_buffer_view::write_into_buffer(reinterpret_cast<std::byte*>(&element), sizeof(typename T::value_type));
        }

        this->basic_buffer_view::seek(0);
    }
};
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif