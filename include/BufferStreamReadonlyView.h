#pragma once
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "buffer_types/basic_buffer_view.h"
#include "func/buffer_reader.h"

namespace BufferStream {
/// This buffer is a reader that views external data and treats it as a stream.
class BufferStreamReadonlyView : public buffer_reader, public basic_buffer_view {

public:
    /// Create by passing a pointer to raw data.
    /// @param buffer The underlaying data that we'll be reading from.
    /// @param bufferLen_ The length of that buffer (in terms of T)
    template<BufferStreamPODType T>
    BufferStreamReadonlyView(T* buffer, std::uint64_t bufferLen_):
        basic_buffer_view(reinterpret_cast<std::byte*>(buffer), sizeof(T) * bufferLen_, ResizeCallback{nullptr}) {}

    template<BufferStreamPODType T, std::uint64_t N>
    explicit BufferStreamReadonlyView(T(&buffer)[N])
        : BufferStreamReadonlyView(buffer, sizeof(T) * N) {}

    template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
    explicit BufferStreamReadonlyView(T(&buffer)[M][N])
        : BufferStreamReadonlyView(buffer, sizeof(T) * M * N) {}

    template<BufferStreamNonResizableContiguousContainer T>
    explicit BufferStreamReadonlyView(T& buffer)
            : BufferStreamReadonlyView(buffer.data(), buffer.size() * sizeof(typename T::value_type)) {}


    /// Create by passing a ResizableContigousContainer (such as std::vector for example)
    /// @param buffer - The container
    template<BufferStreamResizableContiguousContainer T>
    explicit BufferStreamReadonlyView(T& buffer)
            : BufferStreamReadonlyView(buffer.data(), buffer.size() * sizeof(typename T::value_type)) {}
};
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif