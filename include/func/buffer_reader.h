#pragma once

#include "buffer_types/buffer_interface.h"

#include <algorithm>
#include <vector>
#include <array>


namespace BufferStream {
constexpr auto BUFFERSTREAM_BIG_ENDIAN_POD_TYPE_ERROR_MESSAGE = "Cannot change endianness of complex types!";

/// A buffer representation, that has only reading abilities.
class buffer_reader : public virtual buffer_interface {

protected:
	bool bigEndian = false;

	buffer_reader() = default;

public:

	// PUBLIC INTERFACE

	/// Returns if the stream is considered to be encoded in big endian.
	[[nodiscard]] bool is_big_endian() const {
		return this->bigEndian;
	}

	/// Sets the stream to be (or not) encoded in big endian. Doesn't change the data in the stream!
	buffer_reader& set_big_endian(bool readBigEndian) {
		this->bigEndian = readBigEndian;
		return *this;
	}


	/// Moves the internal pointer n bytes forward or back.
	template<BufferStreamPODType T = std::byte>
	buffer_reader& skip(std::int64_t n = 1) {
		if (!n) {
			return *this;
		}
		this->seek(sizeof(T) * n, std::ios::cur);
		return *this;
	}

	//template<BufferStreamPODType T = std::byte>
	//BufferStreamReadOnly* skip_u(std::uint64_t n = 1) {
	//	return this->skip<T>(static_cast<std::int64_t>(n));
	//}

	/// Read a basic (POD) type from the buffer.
	template<BufferStreamPODType T>
	buffer_reader& read(T& obj) {
		if (!this->test_read(sizeof(T))) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		this->read_from_buffer(reinterpret_cast<std::byte*>(&obj), sizeof(T));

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
	buffer_reader& operator>>(T& obj) {
		return this->read(obj);
	}

	/// Read an array from the buffer stream.
	template<BufferStreamPODType T, std::uint64_t N>
	buffer_reader& read(T(&obj)[N]) {
		if (!this->test_read(sizeof(T) * N)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_from_buffer(reinterpret_cast<std::byte*>(&obj), sizeof(T) * N); // If the endianess matches and we're reading a POD type we can cast the raw data onto the array, saving a lot of time.
			// However, if the endianess doesn't match, we have to account for byte swapping.
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	buffer_reader& operator>>(T(&obj)[N]) {
		return this->read(obj);
	}

	/// Read a 2D array from the stream.
	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	buffer_reader& read(T(&obj)[M][N]) {
		if (!this->test_read(sizeof(T) * N * M)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->read(obj[i][j]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	buffer_reader& operator>>(T(&obj)[M][N]) {
		return this->read(obj);
	}

	/// Read an std::array from the stream.
	template<BufferStreamPODType T, std::uint64_t N>
	buffer_reader& read(std::array<T, N>& obj) {
		if (!this->test_read(sizeof(T) * N)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_from_buffer(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * N);
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	buffer_reader& operator>>(std::array<T, N>& obj) {
		return this->read(obj);
	}

	/// Read a possibly non contigous resizable container from the stream.
	/// @param n The amount of elements to read
	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	buffer_reader& read(T& obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		if (!this->test_read(sizeof(typename T::value_type) * n)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		obj.clear();
		if constexpr (BufferStreamPODByteType<typename T::value_type> && BufferStreamResizableContiguousContainer<T>) {
			if (ENDIAN_MATCH) {
				obj.resize(n);
				this->read_from_buffer(reinterpret_cast<std::byte*>(obj.data()), sizeof(typename T::value_type) * n);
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
	buffer_reader& operator>>(T& obj) {
		return this->read(obj);
	}

	/// Read a (heap-like) C-like style array of objects from the stream.
	/// @param n The amount of objects to read.
	template<BufferStreamPODType T>
	buffer_reader& read(T* obj, std::uint64_t n) {
		if (!n) {
			return *this;
		}

		if (!this->test_read(sizeof(T) * n)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_from_buffer(reinterpret_cast<std::byte*>(obj), sizeof(T) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	/// Read a span from the buffer. This reads the span's size of data.
	template<BufferStreamPODType T>
	buffer_reader& read(std::span<T>& obj) {
		if (obj.empty()) {
			return *this;
		}

		if (!this->test_read(sizeof(T) * obj.size())) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_from_buffer(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * obj.size());
		} else {
			for (decltype(obj.size()) i = 0; i < obj.size(); ++i) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	template<BufferStreamPODType T>
	buffer_reader& operator>>(std::span<T>& obj) {
		return this->read(obj);
	}

	/// Read a span from the buffer.
	/// @param n The length of the span.
	template<BufferStreamPODType T>
	buffer_reader& read(std::span<T>& obj, std::uint64_t n) {

		assert(!obj.empty() && "Passed span cannot be empty!");
		if (!n) {
			n = obj.size();
		}

		if (!this->test_read(sizeof(T) * n)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		if (BufferStreamPODByteType<T> && ENDIAN_MATCH) {
			this->read_from_buffer(reinterpret_cast<std::byte*>(obj.data()), sizeof(T) * n);
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	/// Read a null terminated string from the buffer.
	buffer_reader& read(std::string& obj) {
		obj.clear();
		char temp = '\0';
		do {
			this->read<char>(temp);
			obj += temp;
		} while (temp != '\0');
		return *this;
	}

	buffer_reader& operator>>(std::string& obj) {
		return this->read(obj);
	}

	/// Read a string from the stream.
	/// @param n Maximum amount of characters to read
	/// @param stopOnNullTerminator Determines if the reading stops when \0 has been encountered, or continues past it and reads up until n amount of chars has been read.
	buffer_reader& read(std::string& obj, std::uint64_t n, bool stopOnNullTerminator = true) {
		if (!stopOnNullTerminator && !this->test_read(sizeof(typename std::string::value_type) * n)) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		obj.clear();
		if (!n) {
			return *this;
		}

		obj.reserve(n);
		if (!stopOnNullTerminator && ENDIAN_MATCH) {
			obj.resize(n, '\0');
			this->read_from_buffer(reinterpret_cast<std::byte*>(obj.data()), sizeof(char) * n);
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
	[[nodiscard]] std::byte at(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		auto old_offset = this->tell();
		this->seek(offset, offsetFrom);
		std::byte byte;
		this->read_from_buffer(&byte, 1);
		this->seek(old_offset);

		return byte;
	}

	/// Retrieve an object at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	template<BufferStreamPODType T>
	[[nodiscard]] T at(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		this->seek(offset, offsetFrom);
		T val;
		this->read<T>(val);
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
		this->seek(offset, offsetFrom);
		this->read(val);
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
		this->seek(offset, offsetFrom);
		this->read<T>(val, n);
		this->seek(pos);
		return val;
	}



	/// Retrieve an object at a given position
	/// @param offset Starting byte of the object
	/// @param offsetFrom From what point do we calculate the offset (start/current/end). If "end" is selected, the offset is applied in the reverse direction (negative value will cause a buffer overflow error!).
	[[nodiscard]] std::string at_string(std::int64_t offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const std::uint64_t pos = this->tell();
		std::string val;
		this->seek(offset, offsetFrom);
		this->read(val);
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
		this->seek(offset, offsetFrom);
		this->read(val, n, stopOnNullTerminator);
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
		this->seek(offset, offsetFrom);
		this->read<std::byte, L>(val);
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
		this->seek(offset, offsetFrom);
		this->read<std::vector<std::byte>>(val, length);
		this->seek(pos);
		return val;
	}

	[[nodiscard]] std::byte peek() {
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
}