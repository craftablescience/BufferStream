#pragma once

#include <cstdint>
#include <cstddef>
#include <concepts>
#include <ios>
#include <iterator>
#include <bit>
#include <span>

namespace BufferStream {
/// Only POD types are directly readable from the stream.
template<typename T>
concept BufferStreamPODType = std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>;

/// For types that must be one byte large, on top of BufferStreamPODType.
template<typename T>
concept BufferStreamPODByteType = BufferStreamPODType<T> && sizeof(T) == 1;

/// STL container types that can hold POD type values but can't be used as buffer storage.
/// Guarantees std::begin(T), std::end(T), and T::size() are defined. T must also hold a POD type.
template<typename T>
concept BufferStreamPossiblyNonContiguousContainer = BufferStreamPODType<typename T::value_type> && requires(T& t) {
	{std::begin(t)} -> std::same_as<typename T::iterator>;
	{std::end(t)} -> std::same_as<typename T::iterator>;
	{t.size()} -> std::convertible_to<std::uint64_t>;
};

/// STL container types that can hold POD type values and be used as buffer storage.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is NOT defined, on top of BufferStreamPossiblyNonContiguousContainer.
template<typename T>
concept BufferStreamNonResizableContiguousContainer = BufferStreamPossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<typename T::value_type*>;
} && !requires(T& t) {
	{t.resize(1)} -> std::same_as<void>;
};

/// STL const container types that can hold POD type values and be used as buffer storage.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is NOT defined, on top of BufferStreamPossiblyNonContiguousContainer.
template<typename T>
concept BufferStreamNonResizableContiguousContainerConst = BufferStreamPossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<const typename T::value_type*>;
} && !requires(T& t) {
	{t.resize(1)} -> std::same_as<void>;
};

/// STL container types that can hold POD type values, be used as buffer storage, and grow/shrink.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is defined, on top of BufferStreamPossiblyNonContiguousContainer.
template<typename T>
concept BufferStreamResizableContiguousContainer = BufferStreamPossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<typename T::value_type*>;
	{t.resize(1)} -> std::same_as<void>;
};

/// STL const container types that can hold POD type values, be used as buffer storage, and grow/shrink.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is defined, on top of BufferStreamPossiblyNonContiguousContainer.
template<typename T>
concept BufferStreamResizableContiguousContainerConst = BufferStreamPossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<const typename T::value_type*>;
	{t.resize(1)} -> std::same_as<void>;
};

/// STL container types that can hold POD type values but can't be used as buffer storage.
/// Guarantees T::clear() and T::push_back(T::value_type) are defined, on top of BufferStreamPossiblyNonContiguousContainer.
template<typename T>
concept BufferStreamPossiblyNonContiguousResizableContainer = BufferStreamPossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.clear()} -> std::same_as<void>;
	{t.push_back(typename T::value_type{})} -> std::same_as<void>;
};

constexpr auto BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE = "Attempted to read value out of buffer bounds!";
constexpr auto BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE = "Attempted to write value out of buffer bounds!";

/// The endianess of the stream and native match
#define ENDIAN_MATCH ((std::endian::native == std::endian::little && !this->bigEndian) || (std::endian::native == std::endian::big && this->bigEndian))



/// This is the very basic inteface that allows the reader and writer class to communicate with the buffer types.
class buffer_interface {
protected:
	virtual ~buffer_interface() = default;

	/// Whether to use exceptions or not.
	bool useExceptions = true;

	/// Read bytes from buffer
	/// @param obj Where to read into
	/// @param size How many bytes to read
	virtual buffer_interface& read_from_buffer(std::byte* obj, std::uint64_t size) = 0;

	/// Write bytes into the buffer.
	/// @param obj The bytes to write
	/// @param size Size of obj, how many bytes to write
	virtual buffer_interface& write_into_buffer(const std::byte* obj, std::uint64_t size) = 0;

	/// Attempt to resize the buffer.
	/// @param newLen New length of the buffer
	[[nodiscard]] virtual bool resize_buffer(std::uint64_t newLen) = 0;

	/// Returns true if we can read this many bytes.
	[[nodiscard]] virtual bool test_read(std::uint64_t size) = 0;

	/// Returns true if we can write this many bytes.
	[[nodiscard]] virtual bool test_write(std::uint64_t size) = 0;

public:
	/// Returns the execeptions enabled state.
	[[nodiscard]] bool are_exceptions_enabled() const {
		return this->useExceptions;
	}

	/// Sets the exceptions state
	void set_exceptions_enabled(const bool exceptions) {
		this->useExceptions = exceptions;
	}

	/// Return position of the cursor.
	[[nodiscard]] virtual std::uint64_t tell() const = 0;

	/// Return the size of the buffer in bytes.
	[[nodiscard]] virtual std::uint64_t size() const = 0;

	/// Moves the cursor to the specified offset.
	/// @param offset The offset from the start/current/end
	/// @param offsetFrom Where the offset is applied from: start / current / end. If "end" is selected, the offset will be applied in the reverse direction.
	virtual buffer_interface& seek(std::int64_t offset, std::ios::seekdir offsetFrom) = 0;

	/// Moves the cursor to the specified offset.
	/// @param offset The offset to move the cursor to.
	virtual buffer_interface& seek(std::uint64_t offset) = 0;
};
}