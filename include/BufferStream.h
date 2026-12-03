// ReSharper disable CppDiscardedPostfixOperatorResult
// ReSharper disable CppRedundantTypenameKeyword
// ReSharper disable CppUnusedIncludeDirective

#pragma once

#include <functional>

#include "BufferStreamReadOnly.h"

constexpr auto BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE = "Attempted to write value out of buffer bounds!";
class BufferStream : public BufferStreamReadOnly {

protected:
	// We're using the default read method

	virtual BufferStream& write_raw(const std::byte* obj, const std::uint64_t size) {
		if (this->bufferPos + size > this->bufferLen && !this->resize_buffer(this->bufferPos + size) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		std::memcpy(this->buffer + this->bufferPos, obj, size);
		this->bufferPos += size;

		return *this;
	}

	/// Expands the buffer to fit more elements.
	[[nodiscard]] virtual bool resize_buffer(std::uint64_t newLen) {
		if (this->heap) { // We own the data, we can resize the buffer
			auto* new_buffer = new std::byte[this->bufferLen * 2]; // Heap allocs are pretty expensive especially with memory copying. We're going to disregard newlen and always resize exponentially.
			std::memcpy(new_buffer, this->buffer, this->bufferLen);
			this->bufferLen *= 2;
			delete [] this->buffer;
			this->buffer = new_buffer;
			return true;
		}

		if (!this->bufferResizeCallback) {
			return false;
		}
		this->buffer = this->bufferResizeCallback(this, newLen);
		this->bufferLen = newLen;
		return true;
	}

public:
	using ResizeCallback = std::function<std::byte*(BufferStream* stream, std::uint64_t newLen)>;

	/// Create a new buffer
	/// @param size - Preallocate space for this amount of bytes.
	BufferStream(std::uint64_t size = 1):
		BufferStreamReadOnly(size > 0 ? size : 1),
		bufferResizeCallback(ResizeCallback{nullptr}) { // No need for a resize callback, we're owning the data.

	}

	/// Create by passing a pointer to a data structure.
	/// @tparam T The type of the data buffer references, no need to specify manually.
	/// @param buffer Pointer to the internal data structure we're reading from / writing to.
	/// @param bufferLen_ Length of the internal data in terms of T
	/// @param copy_data Whether to copy the data or just act as an "overlay" of the data. If set to true, this object will copy the underlaying data and manage it itself.
	/// @param resizeCallback Function called when we want to resize. If copy_data == false and it isn't specified, this object will not be able to resize itself!
	template<BufferStreamPODType T>
	BufferStream(T* buffer, std::uint64_t bufferLen_, bool copy_data = false, ResizeCallback resizeCallback = nullptr):
			BufferStreamReadOnly(buffer, bufferLen_, copy_data),
			bufferResizeCallback(std::move(resizeCallback))
			{}

	template<BufferStreamPODType T, std::uint64_t N>
	explicit BufferStream(T(&buffer)[N], bool copy_data = false)
			: BufferStream(buffer, sizeof(T) * N, copy_data) {}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	explicit BufferStream(T(&buffer)[M][N], bool copy_data = false)
			: BufferStream(buffer, sizeof(T) * M * N, copy_data) {}

	template<BufferStreamNonResizableContiguousContainer T>
	explicit BufferStream(T& buffer, bool copy_data = false)
			: BufferStream(buffer.data(), buffer.size() * sizeof(typename T::value_type), copy_data) {}

	/// Create by passing a ResizableContigousContainer (such as std::vector for example)
	/// @param buffer - The container
	/// @param copy_data - Whether to copy (own) the data or not. If no then this acts as an "overlay" on top of the object reading from and writing to it.
	/// @param resizable - Whether to allow resizing the object passed as the buffer. If copy_data == true then this has no effect (object is always resizable).
	template<BufferStreamResizableContiguousContainer T>
	explicit BufferStream(T& buffer, bool copy_data = false, bool resizable = true)
			: BufferStream(buffer.data(), buffer.size() * sizeof(typename T::value_type), copy_data, resizable ? [&buffer](BufferStream*, std::uint64_t newLen) {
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


	/// Write a POD type object into the stream
	/// @param obj The object to write.
	template<BufferStreamPODType T>
	BufferStream& write(const T& obj) {

		this->write_raw(reinterpret_cast<const std::byte*>(&obj), sizeof(T));

		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(reinterpret_cast<T*>(this->buffer + this->bufferPos - sizeof(T)));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(this->buffer + this->bufferPos - sizeof(T)));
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
						swap_endian(reinterpret_cast<T*>(this->buffer + this->bufferPos - sizeof(T)));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(this->buffer + this->bufferPos - sizeof(T)));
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
	BufferStream& operator<<(const T& obj) {
		return this->write(obj);
	}

	/// Pad the stream with n objects of a POD type
	/// @param n The amount of objects to write
	/// @param value The object to write n times
	template<BufferStreamPODType T = std::byte>
	BufferStream& pad(std::uint64_t n = 1, T value = {}) {
		for (std::uint64_t i = 0; i < n; i++) {
			this->write<T>(value);
		}
		return *this;
	}

	/// Write an array into the buffer.
	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& write(const T(&obj)[N]) {
		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_raw(reinterpret_cast<const std::byte*>(obj), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& operator<<(const T(&obj)[N]) {
		return this->write(obj);
	}


	/// Write a 2D array into the stream
	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& write(const T(&obj)[M][N]) {

		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->write(obj[i][j]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& operator<<(const T(&obj)[M][N]) {
		return this->write(obj);
	}

	/// Write an std::array of POD types into the stream
	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& write(const std::array<T, N>& obj) {

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_raw(reinterpret_cast<const std::byte*>(obj.data()), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& operator<<(const std::array<T, N>& obj) {
		return this->write(obj);
	}

	/// Write a container into the stream.
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	BufferStream& write(const T& obj) {
		if (!obj.size()) {
			return *this;
		}

		// If the container is contigous and our endianess matches, we can skip copying object by object
		if constexpr (BufferStreamPODByteType<typename T::value_type> && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)) {
			if (ENDIAN_MATCH) {
				this->write_raw(reinterpret_cast<const std::byte*>(obj.data()), sizeof(typename T::value_type) * obj.size());
			} else {
				for (decltype(obj.size()) i = 0; i < obj.size(); i++) {
					this->write(obj[i]);
				}
			}
		} else {
			for (decltype(obj.size()) i = 0; i < obj.size(); i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	BufferStream& operator<<(const T& obj) {
		return this->write(obj);
	}

	/// Write a C-style array into the stream
	/// @param obj Pointer to the first object
	/// @param n The length of the array
	template<BufferStreamPODType T>
	BufferStream& write(const T* obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		// && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)
		// ^ This was removed from the if check, no idea why it was here in the first place?
		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_raw(reinterpret_cast<const std::byte*>(obj), sizeof(T) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}


	/// Write a span object into the stream.
	template<BufferStreamPODType T>
	BufferStream& write(const std::span<T>& obj) {
		if (obj.empty()) {
			return *this;
		}

		if constexpr (BufferStreamPODByteType<T>) {
			this->write_raw(reinterpret_cast<const std::byte*>(obj.data()), sizeof(T) * obj.size());
		} else {
			for (decltype(obj.size()) i = 0; i < obj.size(); i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T>
	BufferStream& operator<<(const std::span<T>& obj) {
		return this->write(obj);
	}

	/// Write a string_view into the stream.
	/// @param obj The string_view to write
	/// @param ensureNullTerminated If the string_view is not null-terminated, this will make sure there is a null terminator at the end.
	/// @param maxSize The maximum size of the string (rest is omitted). MaxSize also counts the null terminator option (if obj.size() >= maxSize and nullTerminator == True => the last char of string gets replaced with the null terminator!).
	BufferStream& write(std::string_view obj, bool ensureNullTerminated = true, std::uint64_t maxSize = 0) {
		static_assert(BufferStreamPODByteType<typename std::string_view::value_type>, "String char width must be 1 byte!");

		const bool nt_already_there = !obj.empty() && obj[obj.size() - 1] == '\0';

		if (!maxSize) {
			maxSize = obj.size() + 1;
		}

		for (std::uint64_t i = 0; i < maxSize; i++) {
			if (i < obj.size()) {
				this->write(obj[i]);
			} else {
				break;
			}
		}

		if (ensureNullTerminated) { // If we need to ensure the null terminator is there
			if (obj.size() < maxSize && !nt_already_there) { // If we can still fit it and it isn't already there
				this->write('\0');

			} else if (obj.size() >= maxSize && ensureNullTerminated) { // If we can't fit it
				this->seek(-static_cast<const std::int64_t>(sizeof(typename std::string_view::value_type)), std::ios::cur);
				this->write('\0');
			}
		}

		return *this;
	}

	BufferStream& operator<<(std::string_view obj) {
		return this->write(obj);
	}

	BufferStream& write(const std::string& obj, bool ensureNullTerminated = true, std::uint64_t maxSize = 0) {
		return this->write(std::string_view{obj}, ensureNullTerminated, maxSize);
	}

	BufferStream& operator<<(const std::string& obj) {
		return this->write(std::string_view{obj});
	}

protected:
	ResizeCallback bufferResizeCallback;

};
