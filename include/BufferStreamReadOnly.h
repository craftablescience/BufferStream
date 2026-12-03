#pragma once

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <cstddef>
#include <ios>
#include <iterator>
#include <bit>
#include <span>
#include <vector>
#include <array>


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
constexpr auto BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE = "Cannot change endianness of complex types!";



/// The endianess of the stream and native match
#define ENDIAN_MATCH ((std::endian::native == std::endian::little && !this->bigEndian) || (std::endian::native == std::endian::big && this->bigEndian))

/// A buffer representation, that has only reading abilities.
class BufferStreamReadOnly {

protected:
    std::byte* buffer;
    std::uint64_t bufferLen;
    std::uint64_t bufferPos;
    bool useExceptions;
    bool bigEndian;
	bool heap; // If buffer is a heap object owned by us.


	virtual BufferStreamReadOnly& read_raw(std::byte* obj, const std::uint64_t size) {
		if (this->useExceptions && this->bufferPos + size > this->bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		std::memcpy(obj, this->buffer + this->bufferPos, size);
		this->bufferPos += size;

		return *this;
	}

	[[nodiscard]] virtual std::byte byte_at(const std::uint64_t index) const {
		if (this->useExceptions && index >= bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}
		return this->buffer[index];
	}

	[[nodiscard]] virtual std::byte* buffer_view(const std::uint64_t size) const {

		assert(!this->heap && "BufferStreamReadOnly that owns it's data cannot ensure buffer view validity! (Pointers get invalidated on buffer resize!)");

		if (this->useExceptions && this->bufferPos + size > this->bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		return this->buffer + this->bufferPos;
	}

	/// New buffer, only meant to be called from derived classes that have write abilities
	BufferStreamReadOnly(std::uint64_t size):
		bufferLen(size),
		bufferPos(0),
		useExceptions(true),
		bigEndian(false),
		heap(true) {

		this->buffer = new std::byte[size];
	}

public:
    virtual ~BufferStreamReadOnly() {
	    if (this->heap) {
		    delete [] this->buffer;
	    }
    };

    /// Create by passing a pointer to raw data.
	/// @param buffer The underlaying data that we'll be reading from. If buffer == nullptr and copy_data == true then this creates a new buffer of the specified length. Useless in BufferStreamReadOnly, but useful in BufferStream.
	/// @param bufferLen_ The length of that buffer
	/// @param copy_data Whether to copy the underlaying data or not. Useful for when you cannot guarantee the data will always exist in the lifetime of this buffer.
	template<BufferStreamPODType T>
	BufferStreamReadOnly(T* buffer, std::uint64_t bufferLen_, bool copy_data = false):
		bufferLen(sizeof(T) * bufferLen_),
		bufferPos(0),
		useExceptions(true),
		bigEndian(false),
		heap(false) {

		if (!copy_data) {
			this->buffer = reinterpret_cast<std::byte*>(buffer);
		} else {
			this->buffer = new std::byte[this->bufferLen];
			this->heap = true;
			assert(buffer != nullptr);
			std::memcpy(this->buffer, buffer, bufferLen_);
		}

	}

	template<BufferStreamPODType T, std::uint64_t N>
	explicit BufferStreamReadOnly(T(&buffer)[N], bool copy_data = false)
			: BufferStreamReadOnly(buffer, sizeof(T) * N, copy_data) {}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	explicit BufferStreamReadOnly(T(&buffer)[M][N], bool copy_data = false)
			: BufferStreamReadOnly(buffer, sizeof(T) * M * N, copy_data) {}

	template<BufferStreamNonResizableContiguousContainer T>
	explicit BufferStreamReadOnly(T& buffer, bool copy_data = false)
			: BufferStreamReadOnly(buffer.data(), buffer.size() * sizeof(typename T::value_type), copy_data) {}

	/// For buffers that are possibly non contigous. Implicitly copies the data from buffer and owns it.
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	explicit BufferStreamReadOnly(T& buffer) requires BufferStreamPODType<typename T::value_type>:
		bufferLen(sizeof(typename T::value_type) * buffer.size()),
		bufferPos(0),
		useExceptions(true),
		bigEndian(false) {

		this->buffer = new std::byte[this->bufferLen];
		this->heap = true;

		for (auto element : buffer) {
			std::memcpy(this->buffer + this->bufferPos, &element, 1);
		}

		this->bufferPos = 0;
	}

	/// PUBLIC INTERFACE

	[[nodiscard]] const std::byte* data() const {
		return this->buffer;
	}

	[[nodiscard]] std::byte* data() {
		return this->buffer;
	}

	[[nodiscard]] virtual std::uint64_t tell() const {
		return this->bufferPos;
	}

	[[nodiscard]] std::uint64_t size() const {
		return this->bufferLen;
	}

	/// Returns the execeptions enabled state.
	[[nodiscard]] bool are_exceptions_enabled() const {
		return this->useExceptions;
	}

	/// Sets the exceptions state
	BufferStreamReadOnly& set_exceptions_enabled(bool exceptions) {
		this->useExceptions = exceptions;
		return *this;
	}

	[[nodiscard]] bool is_big_endian() const {
		return this->bigEndian;
	}

	BufferStreamReadOnly& set_big_endian(bool readBigEndian) {
		this->bigEndian = readBigEndian;
		return *this;
	}

	/// Moves the pointer to the specified offset.
	/// @param offset The offset from the start/current/end
	/// @param offsetFrom Where the offset is applied from: start / current / end. If "end" is selected, the offset will be applied in the reverse direction.
	virtual BufferStreamReadOnly& seek(std::int64_t offset, std::ios::seekdir offsetFrom) {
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

	/// Moves the pointer to the specified offset.
	virtual BufferStreamReadOnly& seek(std::uint64_t offset) {
		if (this->useExceptions && offset > this->bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}
		this->bufferPos = offset;

		return *this;
	}

	//BufferStreamReadOnly* seek_u(std::uint64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
	//	return this->seek(static_cast<std::int64_t>(offset), offsetFrom);
	//}

	/// Moves the internal pointer n bytes forward or back.
	template<BufferStreamPODType T = std::byte>
	BufferStreamReadOnly& skip(std::int64_t n = 1) {
		if (!n) {
			return *this;
		}
		return this->seek(sizeof(T) * n, std::ios::cur);
	}

	//template<BufferStreamPODType T = std::byte>
	//BufferStreamReadOnly* skip_u(std::uint64_t n = 1) {
	//	return this->skip<T>(static_cast<std::int64_t>(n));
	//}

	/// Read a basic (POD) type from the buffer.
	template<BufferStreamPODType T>
	BufferStreamReadOnly& read(T& obj) {

		this->read_raw(reinterpret_cast<std::byte*>(&obj), sizeof(T));

		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(&obj);
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(&obj));
					} else {
						// Just don't swap the bytes...
						if (this->useExceptions) {
							throw std::invalid_argument{BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE};
						}
					}
				}
			} else if constexpr (std::endian::native == std::endian::big) {
				if (!this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(&obj);
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(&obj));
					} else {
						// Just don't swap the bytes...
						if (this->useExceptions) {
							throw std::invalid_argument{BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE};
						}
					}
				}
			} else {
				static_assert("Need to investigate what the proper endianness of this platform is!");
			}
		}

		return *this;
	}

	template<BufferStreamPODType T>
	BufferStreamReadOnly& operator>>(T& obj) {
		return this->read(obj);
	}

	/// Read an array from the buffer stream.
	template<BufferStreamPODType T, std::uint64_t N>
	BufferStreamReadOnly& read(T(&obj)[N]) {

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_raw(reinterpret_cast<std::byte*>(&obj), sizeof(T) * N); // If the endianess matches and we're reading a POD type we can cast the raw data onto the array, saving a lot of time.
			// However, if the endianess doesn't match, we have to account for byte swapping.
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStreamReadOnly& operator>>(T(&obj)[N]) {
		return this->read(obj);
	}

	/// Read a 2D array from the stream.
	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	BufferStreamReadOnly& read(T(&obj)[M][N]) {
		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->read(obj[i][j]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	BufferStreamReadOnly& operator>>(T(&obj)[M][N]) {
		return this->read(obj);
	}

	/// Read an std::array from the stream.
	template<BufferStreamPODType T, std::uint64_t N>
	BufferStreamReadOnly& read(std::array<T, N>& obj) {

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_raw(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStreamReadOnly& operator>>(std::array<T, N>& obj) {
		return this->read(obj);
	}

	/// Read a possibly non contigous resizable container from the stream.
	/// @param n The amount of elements to read
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	BufferStreamReadOnly& read(T& obj, std::uint64_t n) {

		obj.clear();
		if (!n) {
			return *this;
		}
		if constexpr (BufferStreamPODByteType<typename T::value_type> && BufferStreamResizableContiguousContainer<T>) {
			if (ENDIAN_MATCH) {
				obj.resize(n);
				this->read_raw(reinterpret_cast<std::byte*>(obj.data()), sizeof(typename T::value_type) * n);
			} else {
				for (std::uint64_t i = 0; i < n; i++) {
					obj.emplace_back();
					this->read<typename T::value_type>(obj.back());
				}
			}

		} else {
			// BufferStreamPossiblyNonContiguousResizableContainer doesn't guarantee T::reserve(std::uint64_t) exists!
			if constexpr (requires([[maybe_unused]] T& t) {
				{t.reserve(1)} -> std::same_as<void>;
			}) {
				obj.reserve(n);
			}
			for (std::uint64_t i = 0; i < n; i++) {
				obj.emplace_back();
				this->read<typename T::value_type>(obj.back());
			}
		}
		return *this;
	}


	//template<BufferStreamPossiblyNonContiguousResizableContainer T>
	//BufferStreamReadOnly& operator>>(T& obj) {
	//	obj.push_back(this->read<typename T::value_type>());
	//
	//	return *this;
	//}


	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	BufferStreamReadOnly& operator>>(T& obj) {
		return this->read(obj);
	}

	/// Read a (heap-like) C-like style array of objects from the stream.
	/// @param n The amount of objects to read.
	template<BufferStreamPODType T>
	BufferStreamReadOnly& read(T* obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_raw(reinterpret_cast<std::byte*>(obj), sizeof(T) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	/// Read a span from the buffer. This reads the span's size of data.
	template<BufferStreamPODType T>
	BufferStreamReadOnly& read(std::span<T>& obj) {
		if (obj.empty()) {
			return *this;
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_raw(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * obj.size());
		} else {
			for (decltype(obj.size()) i = 0; i < obj.size(); ++i) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	template<BufferStreamPODType T>
	BufferStreamReadOnly& operator>>(std::span<T>& obj) {
		return this->read(obj);
	}

	/// Read a span from the buffer.
	/// @param n The length of the span.
	template<BufferStreamPODType T>
	BufferStreamReadOnly& read(std::span<T>& obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		if (obj.empty()) {
			obj = std::span<T>{reinterpret_cast<T*>(this->buffer_view(sizeof(T) * n)), n};
			this->skip<T>(n);
		} else {
			if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
				this->read_raw(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * obj.size());
			} else {
				for (std::uint64_t i = 0; i < n; i++) {
					obj[i] = this->read<T>();
				}
			}
		}
		return *this;
	}

	/// Read a null terminated string from the buffer.
	BufferStreamReadOnly& read(std::string& obj) {
		obj.clear();
		char temp = '\0';
		do {
			this->read<char>(temp);
			obj += temp;
		} while (temp != '\0');
		return *this;
	}

	BufferStreamReadOnly& operator>>(std::string& obj) {
		return this->read(obj);
	}

	/// Read a string from the stream.
	/// @param n Maximum amount of characters to read
	/// @param stopOnNullTerminator Determines if the reading stops when \0 has been encountered, or continues past it and reads up until n amount of chars has been read.
	BufferStreamReadOnly& read(std::string& obj, std::uint64_t n, bool stopOnNullTerminator = true) {

		obj.clear();
		if (!n) {
			return *this;
		}

		obj.reserve(n);
		if (!stopOnNullTerminator && ENDIAN_MATCH) {
			obj.resize(n, '\0');
			this->read_raw(reinterpret_cast<std::byte*>(obj.data()), sizeof(char) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				char temp;
				this->read<char>(temp);
				if (temp == '\0' && stopOnNullTerminator) {
					// Read the required number of characters and exit
					// EndereK: Why? Wouldn't it make more sense to move this to where the next data structure begins?
					//this->skip<char>(n - i - 1);
					this->skip<char>(-1);
					break;
				}
				obj += temp;
			}
		}
		return *this;
	}

	/// Retrieve the byte at a given position.
	[[nodiscard]] std::byte at(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) const {
		switch (offsetFrom) {
			case std::ios::beg:
				return this->byte_at(offset);
			case std::ios::cur:
				return this->byte_at(this->tell() + offset);
			case std::ios::end:
				return this->byte_at(this->bufferLen - offset);
			default:
				break;
		}
		return {};
	}

	/// Retrieve an object at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<BufferStreamPODType T>
	[[nodiscard]] T at(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		const T val = this->seek(offset, offsetFrom).read<T>();
		this->seek(pos);
		return val;
	}

	/// Retrieve an std::array of objects at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<BufferStreamPODType T, std::uint64_t N>
	[[nodiscard]] std::array<T, N> at(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::array<T, N> val{};
		this->seek(offset, offsetFrom).read(val);
		this->seek(pos);
		return val;
	}


	/// Retrieve a container object of POD types at a given position
	/// @param n The amount of the underlaying objects to retrieve
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	[[nodiscard]] T at(std::uint64_t n, std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		T val;
		this->seek(offset, offsetFrom).read<T>(val, n);
		this->seek(pos);
		return val;
	}


	/// Retrieve a span of T objects at a given position
	/// @param n The length of the span
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<BufferStreamPODType T>
	[[nodiscard]] std::span<T> at_span(std::uint64_t n, std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::span<T> val;
		this->seek(offset, offsetFrom).read<std::span<T>>(val, n);
		this->seek(pos);
		return val;
	}

	/// Retrieve an object at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	[[nodiscard]] std::string at_string(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::string val;
		this->seek(offset, offsetFrom).read(val);
		this->seek(pos);
		return val;
	}

	/// Retrieve an object at a given position
	/// @param n Maximum length of the string
	/// @param stopOnNullTerminator Whether or not to stop when a null terminator char has been encountered.
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	[[nodiscard]] std::string at_string(std::uint64_t n, bool stopOnNullTerminator, std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::string val;
		this->seek(offset, offsetFrom).read(val, n, stopOnNullTerminator);
		this->seek(pos);
		return val;
	}

	/// Retrieve an object at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<std::uint64_t L>
	[[nodiscard]] std::array<std::byte, L> at_bytes(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::array<std::byte, L> val;
		this->seek(offset, offsetFrom).read<std::byte, L>(val);
		this->seek(pos);
		return val;
	}

	/// Retrieve an object at a given position
	/// @param length The length of bytes to retrieve
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	[[nodiscard]] std::vector<std::byte> at_bytes(std::uint64_t length, std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::vector<std::byte> val;
		this->seek(offset, offsetFrom).read<std::vector<std::byte>>(val, length);
		this->seek(pos);
		return val;
	}

	[[nodiscard]] std::byte peek() const {
		return this->at(0, std::ios::cur);
	}

	template<BufferStreamPODType T>
	[[nodiscard]] T peek() {
		return this->at<T>(0, std::ios::cur);
	}

	template<typename T>
	T read() {
		T a{};
		this->read<T>(a);
		return a;
	}

	template<BufferStreamPODType T>
	static constexpr void swap_endian(T* t) {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L // C++23
		if constexpr (std::integral<T> && std::has_unique_object_representations_v<T>) {
			*t = std::byteswap(*t);
		} else {
#endif
			auto bytes = std::bit_cast<std::array<std::byte, sizeof(T)>>(*t);
			std::ranges::reverse(bytes);
			*t = std::bit_cast<T>(bytes);
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L // C++23
		}
#endif
	}
};