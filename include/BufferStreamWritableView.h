#pragma once
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "buffer_types/basic_buffer_view.h"
#include "func/buffer_writer.h"
namespace  BufferStream {
class BufferStreamWritableView : public buffer_writer, public basic_buffer_view {
public:
    /// Create by passing a pointer to a data structure.
    /// @tparam T The type of the data buffer references, no need to specify manually.
    /// @param buffer Pointer to the internal data structure we're reading from / writing to.
    /// @param bufferLen_ Length of the internal data in terms of T
    /// @param resizeCallback Function called when we want to resize. If nullptr then this makes the buffer non-resizable. You can then only overwrite the data, but not append.
    template<BufferStreamPODType T>
    BufferStreamWritableView(T* buffer, std::uint64_t bufferLen_, ResizeCallback resizeCallback = nullptr):
            basic_buffer_view(reinterpret_cast<std::byte*>(buffer), sizeof(T) * bufferLen_, std::move(resizeCallback)) {}


    template<BufferStreamPODType T, std::uint64_t N>
    explicit BufferStreamWritableView(T(&buffer)[N])
        : BufferStreamWritableView(buffer, sizeof(T) * N) {}

    template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
    explicit BufferStreamWritableView(T(&buffer)[M][N])
            : BufferStreamWritableView(buffer, sizeof(T) * M * N) {}

    template<BufferStreamNonResizableContiguousContainer T>
    explicit BufferStreamWritableView(T& buffer)
            : BufferStreamWritableView(buffer.data(), buffer.size() * sizeof(typename T::value_type)) {}

    /// Create by passing a ResizableContigousContainer (such as std::vector for example)
    /// @param buffer - The container
    /// @param resizable - Whether to allow resizing the object passed as the buffer.
    template<BufferStreamResizableContiguousContainer T>
    explicit BufferStreamWritableView(T& buffer, bool resizable = true)
            : BufferStreamWritableView(buffer.data(), buffer.size() * sizeof(typename T::value_type), resizable ? [&buffer](basic_buffer_view*, std::uint64_t newLen) {
                auto curSize = buffer.size();
                while (curSize * sizeof(typename T::value_type) < newLen) {
                    if (!curSize) {
                        curSize = 1;
                    } else {
                        curSize *= 2;
                    }
                }
                buffer.resize(curSize);
                return reinterpret_cast<std::byte*>(buffer.data());
            } : ResizeCallback{nullptr}) {}

};
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif