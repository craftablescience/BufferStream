// ReSharper disable CppDiscardedPostfixOperatorResult
// ReSharper disable CppRedundantTypenameKeyword
// ReSharper disable CppUnusedIncludeDirective

#pragma once

#include <functional>

#include "BufferStreamReadOnly.h"

constexpr auto BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE = "Attempted to write value out of buffer bounds!";

class BufferStream : public BufferStreamReadOnly {
public:
	using ResizeCallback = std::function<std::byte*(BufferStream* stream, std::uint64_t newLen)>;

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



	template<BufferStreamPODType T>
	BufferStream& write(const T& obj) {
		if (this->bufferPos + sizeof(T) > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T)) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		std::memcpy(this->buffer + this->bufferPos, &obj, sizeof(T));
		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(reinterpret_cast<T*>(this->buffer + this->bufferPos));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(this->buffer + this->bufferPos));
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
						swap_endian(reinterpret_cast<T*>(this->buffer + this->bufferPos));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(this->buffer + this->bufferPos));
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
		this->bufferPos += sizeof(T);

		return *this;
	}

	template<BufferStreamPODType T>
	BufferStream& operator<<(const T& obj) {
		return this->write(obj);
	}

	template<BufferStreamPODType T = std::byte>
	BufferStream& pad(std::uint64_t n = 1, T value = {}) {
		for (std::uint64_t i = 0; i < n; i++) {
			this->write<T>(value);
		}
		return *this;
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& write(const T(&obj)[N]) {
		if (this->bufferPos + sizeof(T) * N > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T) * N) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if constexpr (BufferStreamPODByteType<T>) {
			std::memcpy(this->buffer + this->bufferPos, obj, N);
			this->bufferPos += N;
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



	template<BufferStreamPODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& write(const T(&obj)[M][N]) {
		if (this->bufferPos + sizeof(T) * M * N > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T) * M * N) && this->useExceptions) {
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
	BufferStream& operator<<(const T(&obj)[M][N]) {
		return this->write(obj);
	}

	template<BufferStreamPODType T, std::uint64_t N>
	BufferStream& write(const std::array<T, N>& obj) {
		if (this->bufferPos + sizeof(T) * N > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T) * N) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if constexpr (BufferStreamPODByteType<T>) {
			std::memcpy(this->buffer + this->bufferPos, obj.data(), N);
			this->bufferPos += N;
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




	template<BufferStreamPossiblyNonContiguousResizableContainer T>
	BufferStream& write(const T& obj) {
		if (this->bufferPos + sizeof(typename T::value_type) * obj.size() > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(typename T::value_type) * obj.size()) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if (!obj.size()) {
			return *this;
		}

		if constexpr (BufferStreamPODByteType<typename T::value_type> && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)) {
			std::memcpy(this->buffer + this->bufferPos, obj.data(), obj.size());
			this->bufferPos += obj.size();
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

	template<BufferStreamPODType T>
	BufferStream& write(const T* obj, std::uint64_t n) {
		if (this->bufferPos + sizeof(T) * n > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T) * n) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if (!n) {
			return *this;
		}

		if constexpr (BufferStreamPODByteType<T> && (BufferStreamNonResizableContiguousContainer<T> || BufferStreamResizableContiguousContainer<T>)) {
			std::memcpy(this->buffer + this->bufferPos, obj, n);
			this->bufferPos += n;
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<BufferStreamPODType T>
	BufferStream& write(const std::span<T>& obj) {
		if (this->bufferPos + sizeof(T) * obj.size() > this->bufferLen && !this->resize_buffer(this->bufferPos + sizeof(T) * obj.size()) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		if (obj.empty()) {
			return *this;
		}

		if constexpr (BufferStreamPODByteType<T>) {
			std::memcpy(this->buffer + this->bufferPos, obj.data(), obj.size());
			this->bufferPos += obj.size();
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


	BufferStream& write(std::string_view obj, bool addNullTerminator = true, std::uint64_t maxSize = 0) {
		static_assert(BufferStreamPODByteType<typename std::string_view::value_type>, "String char width must be 1 byte!");

		const bool bundledTerminator = !obj.empty() && obj[obj.size() - 1] == '\0';
		if (maxSize == 0) {
			// Add true,  bundled true  - one null terminator
			// Add false, bundled true  - null terminator removed
			// Add true,  bundled false - one null terminator
			// Add false, bundled false - no null terminator
			maxSize = obj.size() + addNullTerminator - bundledTerminator;
		}
		if (this->bufferPos + maxSize > this->bufferLen && !this->resize_buffer(this->bufferPos + maxSize) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		for (std::uint64_t i = 0; i < maxSize; i++) {
			if (i < obj.size()) {
				this->write(obj[i]);
			} else {
				this->write('\0');
			}
		}
		return *this;
	}

	BufferStream& operator<<(std::string_view obj) {
		return this->write(obj);
	}

	BufferStream& write(const std::string& obj, bool addNullTerminator = true, std::uint64_t maxSize = 0) {
		return this->write(std::string_view{obj}, addNullTerminator, maxSize);
	}

	BufferStream& operator<<(const std::string& obj) {
		return this->write(std::string_view{obj});
	}

protected:
	ResizeCallback bufferResizeCallback;

	[[nodiscard]] bool resize_buffer(std::uint64_t newLen) {
		if (!this->bufferResizeCallback) {
			return false;
		}
		this->buffer = this->bufferResizeCallback(this, newLen);
		this->bufferLen = newLen;
		return true;
	}
};
