#pragma once

#include "buffer_reader.h"

namespace BufferStream {
class buffer_writer : public buffer_reader {

public:
	/// Write a POD type object into the stream
	/// @param obj The object to write.
	template<BufferStreamPODType T>
	buffer_writer& write(const T& obj) {
		if (!this->test_write(sizeof(T))) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					T obj_copy{obj}; // copy the object
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(&obj_copy);
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(&obj_copy));
					} else {
						// Just don't swap the bytes...
						if (this->useExceptions) {
							throw std::invalid_argument{BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE};
						}
					}
					this->write_into_buffer(reinterpret_cast<const std::byte*>(&obj_copy), sizeof(T));
				} else {
					this->write_into_buffer(reinterpret_cast<const std::byte*>(&obj), sizeof(T));
				}
			} else if constexpr (std::endian::native == std::endian::big) {
				if (!this->bigEndian) {

					T obj_copy{obj}; // copy the object

					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(reinterpret_cast<T*>(&obj_copy));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(&obj_copy));
					} else {
						// Just don't swap the bytes...
						if (this->useExceptions) {
							throw std::invalid_argument{BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE};
						}
					}
					this->write_into_buffer(reinterpret_cast<const std::byte*>(&obj_copy), sizeof(T));
				} else {
					this->write_into_buffer(reinterpret_cast<const std::byte*>(&obj), sizeof(T));
				}
			} else {
				static_assert("Need to investigate what the proper endianness of this platform is!");
			}
		} else {
			this->write_into_buffer(reinterpret_cast<const std::byte*>(&obj), sizeof(T));
		}

		return *this;
	}

	template<BufferStreamPODType T>
	buffer_writer& operator<<(const T& obj) {
		return this->write(obj);
	}

	/// Pad the stream with n objects of a POD type
	/// @param n The amount of objects to write
	/// @param value The object to write n times
	template<BufferStreamPODType T = std::byte>
	buffer_writer& pad(std::uint64_t n = 1, T value = {}) {
		for (std::uint64_t i = 0; i < n; i++) {
			this->write<T>(value);
		}
		return *this;
	}

	/// Write an array into the buffer.
	template<BufferStreamPODType T, std::uint64_t N>
	buffer_writer& write(const T(&obj)[N]) {
		if (!this->test_write(sizeof(T) * N)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_into_buffer(reinterpret_cast<const std::byte*>(obj), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	buffer_writer& operator<<(const T(&obj)[N]) {
		return this->write(obj);
	}


	/// Write a 2D array into the stream
	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	buffer_writer& write(const T(&obj)[M][N]) {
		if (!this->test_write(sizeof(T) * N * M)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->write(obj[i][j]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	buffer_writer& operator<<(const T(&obj)[M][N]) {
		return this->write(obj);
	}

	/// Write an std::array of POD types into the stream
	template<BufferStreamPODType T, std::uint64_t N>
	buffer_writer& write(const std::array<T, N>& obj) {
		if (!this->test_write(sizeof(T) * N)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_into_buffer(reinterpret_cast<const std::byte*>(obj.data()), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	buffer_writer& operator<<(const std::array<T, N>& obj) {
		return this->write(obj);
	}

	/// Write a container into the stream.
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	buffer_writer& write(const T& obj) {
		if (!obj.size()) {
			return *this;
		}

		if (!this->test_write(obj.size())) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		// If the container is contigous and our endianess matches, we can skip copying object by object
		if constexpr (BufferStreamPODByteType<typename T::value_type> && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)) {
			if (ENDIAN_MATCH) {
				this->write_into_buffer(reinterpret_cast<const std::byte*>(obj.data()), sizeof(typename T::value_type) * obj.size());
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
	buffer_writer& operator<<(const T& obj) {
		return this->write(obj);
	}

	/// Write a C-style array into the stream
	/// @param obj Pointer to the first object
	/// @param n The length of the array
	template<BufferStreamPODType T>
	buffer_writer& write(const T* obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		if (!this->test_write(sizeof(T) * n)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		// && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)
		// ^ This was removed from the if check, no idea why it was here in the first place?
		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->write_into_buffer(reinterpret_cast<const std::byte*>(obj), sizeof(T) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}


	/// Write a span object into the stream.
	template<BufferStreamPODType T>
	buffer_writer& write(const std::span<T>& obj) {
		if (obj.empty()) {
			return *this;
		}

		if (!this->test_write(obj.size())) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if constexpr (BufferStreamPODByteType<T>) {
			this->write_into_buffer(reinterpret_cast<const std::byte*>(obj.data()), sizeof(T) * obj.size());
		} else {
			for (decltype(obj.size()) i = 0; i < obj.size(); i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T>
	buffer_writer& operator<<(const std::span<T>& obj) {
		return this->write(obj);
	}

	/// Write a string_view into the stream.
	/// @param obj The string_view to write
	/// @param ensureNullTerminated If the string_view is not null-terminated, this will make sure there is a null terminator at the end.
	/// @param maxSize The maximum size of the string (rest is omitted). MaxSize also counts the null terminator option (if obj.size() >= maxSize and nullTerminator == True => the last char of string gets replaced with the null terminator!).
	buffer_writer& write(std::string_view obj, bool ensureNullTerminated = true, std::uint64_t maxSize = 0) {
		static_assert(BufferStreamPODByteType<typename std::string_view::value_type>, "String char width must be 1 byte!");

		const bool nt_already_there = !obj.empty() && obj[obj.size() - 1] == '\0';

		if (!maxSize) {
			maxSize = obj.size() + 1;
		}

		if (!this->test_write(sizeof(typename std::string_view::value_type) * maxSize)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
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

	buffer_writer& operator<<(std::string_view obj) {
		return this->write(obj);
	}

	buffer_writer& write(const std::string& obj, bool ensureNullTerminated = true, std::uint64_t maxSize = 0) {
		return this->write(std::string_view{obj}, ensureNullTerminated, maxSize);
	}

	buffer_writer& operator<<(const std::string& obj) {
		return this->write(std::string_view{obj});
	}

};
}