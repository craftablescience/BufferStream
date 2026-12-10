// ReSharper disable CppConstexprIfDiscardedBranch
// ReSharper disable CppRedundantCastExpression
// ReSharper disable CppUnusedIncludeDirective

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include <version>

namespace bufferstream {

/// Only POD types are directly readable from the stream.
template<typename T>
concept PODType = std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>;

/// STL container types that can hold POD type values but can't be used as buffer storage.
/// Guarantees std::begin(T), std::end(T), and T::size() are defined. T must also hold a POD type.
template<typename T>
concept PossiblyNonContiguousContainer = PODType<typename T::value_type> && requires(T& t) {
	{std::begin(t)} -> std::same_as<typename T::iterator>;
	{std::end(t)} -> std::same_as<typename T::iterator>;
	{t.size()} -> std::convertible_to<std::uint64_t>;
};

/// STL container types that can hold POD type values and be used as buffer storage.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is NOT defined, on top of PossiblyNonContiguousContainer.
template<typename T>
concept NonResizableContiguousContainer = PossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<typename T::value_type*>;
} && !requires(T& t) {
	{t.resize(1)} -> std::same_as<void>;
};

/// STL const container types that can hold POD type values and be used as buffer storage.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is NOT defined, on top of PossiblyNonContiguousContainer.
template<typename T>
concept NonResizableContiguousContainerConst = PossiblyNonContiguousContainer<T> && requires(const T& t) {
	{t.data()} -> std::same_as<const typename T::value_type*>;
} && !requires(T& t) {
	{t.resize(1)} -> std::same_as<void>;
};

/// STL container types that can hold POD type values, be used as buffer storage, and grow/shrink.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is defined, on top of PossiblyNonContiguousContainer.
template<typename T>
concept ResizableContiguousContainer = PossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.data()} -> std::same_as<typename T::value_type*>;
	{t.resize(1)} -> std::same_as<void>;
};

/// STL const container types that can hold POD type values, be used as buffer storage, and grow/shrink.
/// Guarantees T::data() is defined and T::resize(std::uint64_t) is defined, on top of PossiblyNonContiguousContainer.
template<typename T>
concept ResizableContiguousContainerConst = PossiblyNonContiguousContainer<T> && requires(const T& t) {
	{t.data()} -> std::same_as<const typename T::value_type*>;
	{t.resize(1)} -> std::same_as<void>;
};

/// STL container types that can hold POD type values but can't be used as buffer storage.
/// Guarantees T::clear() and T::push_back(T::value_type) are defined, on top of PossiblyNonContiguousContainer.
template<typename T>
concept PossiblyNonContiguousResizableContainer = PossiblyNonContiguousContainer<T> && requires(T& t) {
	{t.clear()} -> std::same_as<void>;
	{t.push_back(typename T::value_type{})} -> std::same_as<void>;
};

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
static constexpr bool EXCEPTIONS_ENABLED_DEFAULT = true;
#else
static constexpr bool EXCEPTIONS_ENABLED_DEFAULT = false;
#endif

class BufferStream {
public:
	using ResizeCallback = std::function<void*(BufferStream& stream, std::uint64_t newLen)>;

	BufferStream(void* buffer, std::uint64_t length, ResizeCallback resizeCallback = nullptr)
		: buffer{buffer}
		, length{length}
		, cursor{0}
		, resizeCallback{std::move(resizeCallback)}
		, useExceptions{EXCEPTIONS_ENABLED_DEFAULT}
		, bigEndian{false}
	{}

	template<PODType T>
	BufferStream(T* buffer, std::uint64_t length, ResizeCallback resizeCallback = nullptr)
		: BufferStream{static_cast<void*>(buffer), length * sizeof(T), resizeCallback} {}

	template<PODType T, std::uint64_t N>
	explicit BufferStream(T(&buffer)[N])
		: BufferStream{buffer, sizeof(T) * N} {}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	explicit BufferStream(T(&buffer)[M][N])
		: BufferStream{buffer, sizeof(T) * M * N} {}

	template<NonResizableContiguousContainer T>
	explicit BufferStream(T& buffer)
		: BufferStream{buffer.data(), buffer.size() * sizeof(typename T::value_type)} {}

	template<ResizableContiguousContainer T>
	explicit BufferStream(T& buffer, bool resizable = true)
		: BufferStream{buffer.data(), buffer.size() * sizeof(typename T::value_type), resizable ? [&buffer](BufferStream&, std::uint64_t newLen) -> void* {
			auto curSize = buffer.size();
			while (curSize * sizeof(typename T::value_type) < newLen) {
				if (!curSize) {
					curSize = 1;
				} else {
					curSize *= 2;
				}
			}
			buffer.resize(curSize);
			return buffer.data();
		} : ResizeCallback{nullptr}} {}

	template<ResizableContiguousContainer T>
	explicit BufferStream(const std::filesystem::path& location, T& buffer, bool resizable = true)
		: BufferStream{[&location, &buffer]() -> T& {
			std::ifstream file{location, std::ios::binary};
			if (!file) {
				return buffer;
			}
			buffer.resize(std::filesystem::file_size(location));
			file.read(reinterpret_cast<std::ifstream::char_type*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
			return buffer;
		}(), resizable} {}

	[[nodiscard]] bool are_exceptions_enabled() const {
		return this->useExceptions;
	}

	BufferStream& set_exceptions_enabled(bool exceptions) {
		this->useExceptions = exceptions;
		return *this;
	}

	[[nodiscard]] bool is_big_endian() const {
		return this->bigEndian;
	}

	BufferStream& set_big_endian(bool readBigEndian) {
		this->bigEndian = readBigEndian;
		return *this;
	}

	BufferStream& seek(std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		switch (offsetFrom) {
			case std::ios::beg:
				if (std::cmp_greater(offset, this->length) || offset < 0) {
					if (this->useExceptions) {
						throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
					}
					break;
				}
				this->cursor = offset;
				break;
			case std::ios::cur:
				if (std::cmp_greater(this->cursor + offset, this->length) || static_cast<int64_t>(this->cursor) + offset < 0) {
					if (this->useExceptions) {
						throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
					}
					break;
				}
				this->cursor += offset;
				break;
			case std::ios::end:
				if (std::cmp_greater(offset, this->length) || offset < 0) {
					if (this->useExceptions) {
						throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
					}
					break;
				}
				this->cursor = this->length - offset;
				break;
			default:
				break;
		}
		return *this;
	}

	template<PODType T = std::byte>
	BufferStream& skip(std::uint64_t n = 1) {
		if (!n) {
			return *this;
		}
		return this->seek(sizeof(T) * n, std::ios::cur);
	}

	[[nodiscard]] const void* data() const {
		return this->buffer;
	}

	[[nodiscard]] void* data() {
		return this->buffer;
	}

	[[nodiscard]] std::uint64_t tell() const {
		return this->cursor;
	}

	[[nodiscard]] std::uint64_t size() const {
		return this->length;
	}

	template<PODType T>
	BufferStream& read(T& obj) {
		if (this->cursor + sizeof(T) > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			obj = {};
			return *this;
		}

		std::memcpy(&obj, static_cast<std::byte*>(this->buffer) + this->cursor, sizeof(T));
		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(&obj);
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(&obj));
					} else {
						// Just don't swap the bytes...
						static_assert(false, "Cannot change endianness of complex types!");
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
						static_assert(false, "Cannot change endianness of complex types!");
					}
				}
			} else {
				static_assert("Need to investigate what the proper endianness of this platform is!");
			}
		}
		this->cursor += sizeof(T);

		return *this;
	}

	BufferStream& operator>>(PODType auto& obj) {
		return this->read(obj);
	}

	BufferStream& read_at(PODType auto& obj, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
	}

	template<PODType T>
	BufferStream& write(const T& obj) {
		if (this->cursor + sizeof(T) > this->length && !this->resize_buffer(this->cursor + sizeof(T))) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, &obj, sizeof(T));
		if constexpr (sizeof(T) > 1) {
			if constexpr (std::endian::native == std::endian::little) {
				if (this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(reinterpret_cast<T*>(static_cast<std::byte*>(this->buffer) + this->cursor));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(static_cast<std::byte*>(this->buffer) + this->cursor));
					} else {
						// Just don't swap the bytes...
						static_assert(false, "Cannot change endianness of complex types!");
					}
				}
			} else if constexpr (std::endian::native == std::endian::big) {
				if (!this->bigEndian) {
					if constexpr (std::is_integral_v<T> || std::floating_point<T>) {
						swap_endian(reinterpret_cast<T*>(static_cast<std::byte*>(this->buffer) + this->cursor));
					} else if constexpr (std::is_enum_v<T>) {
						swap_endian(reinterpret_cast<std::underlying_type_t<T>*>(static_cast<std::byte*>(this->buffer) + this->cursor));
					} else {
						// Just don't swap the bytes...
						static_assert(false, "Cannot change endianness of complex types!");
					}
				}
			} else {
				static_assert("Need to investigate what the proper endianness of this platform is!");
			}
		}
		this->cursor += sizeof(T);

		return *this;
	}

	BufferStream& operator<<(const PODType auto& obj) {
		return this->write(obj);
	}

	template<PODType T = std::byte>
	BufferStream& pad(std::uint64_t n = 1, T value = {}) {
		for (std::uint64_t i = 0; i < n; i++) {
			this->write<T>(value);
		}
		return *this;
	}

	template<PODType T, std::uint64_t N>
	BufferStream& read(T(&obj)[N]) {
		if (this->cursor + sizeof(T) * N > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(obj, static_cast<std::byte*>(this->buffer) + this->cursor, N);
			this->cursor += N;
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t N>
	BufferStream& operator>>(T(&obj)[N]) {
		return this->read(obj);
	}

	template<PODType T, std::uint64_t N>
	BufferStream& read_at(T(&obj)[N], std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
	}

	template<PODType T, std::uint64_t N>
	BufferStream& write(const T(&obj)[N]) {
		if (this->cursor + sizeof(T) * N > this->length && !this->resize_buffer(this->cursor + sizeof(T) * N)) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, obj, N);
			this->cursor += N;
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t N>
	BufferStream& operator<<(const T(&obj)[N]) {
		return this->write(obj);
	}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& read(T(&obj)[M][N]) {
		if (this->cursor + sizeof(T) * M * N > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->read(obj[i][j]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& operator>>(T(&obj)[M][N]) {
		return this->read(obj);
	}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& read_at(T(&obj)[M][N], std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
	}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& write(const T(&obj)[M][N]) {
		if (this->cursor + sizeof(T) * M * N > this->length && !this->resize_buffer(this->cursor + sizeof(T) * M * N)) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		for (std::uint64_t i = 0; i < M; i++) {
			for (std::uint64_t j = 0; j < N; j++) {
				this->write(obj[i][j]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	BufferStream& operator<<(const T(&obj)[M][N]) {
		return this->write(obj);
	}

	template<PODType T, std::uint64_t N>
	BufferStream& read(std::array<T, N>& obj) {
		if (this->cursor + sizeof(T) * N > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(obj.data(), static_cast<std::byte*>(this->buffer) + this->cursor, N);
			this->cursor += N;
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->read(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t N>
	BufferStream& operator>>(std::array<T, N>& obj) {
		return this->read(obj);
	}

	template<PODType T, std::uint64_t N>
	BufferStream& read_at(std::array<T, N>& obj, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
	}

	template<PODType T, std::uint64_t N>
	BufferStream& write(const std::array<T, N>& obj) {
		if (this->cursor + sizeof(T) * N > this->length && !this->resize_buffer(this->cursor + sizeof(T) * N)) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, obj.data(), N);
			this->cursor += N;
		} else {
			for (std::uint64_t i = 0; i < N; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T, std::uint64_t N>
	BufferStream& operator<<(const std::array<T, N>& obj) {
		return this->write(obj);
	}

	template<PossiblyNonContiguousResizableContainer T>
	BufferStream& read(T& obj, std::uint64_t n) {
		if (this->cursor + sizeof(typename T::value_type) * n > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		obj.clear();
		if (!n) {
			return *this;
		}

		if constexpr (sizeof(typename T::value_type) == 1 && ResizableContiguousContainer<T>) {
			obj.resize(n);
			std::memcpy(obj.data(), static_cast<std::byte*>(this->buffer) + this->cursor, n);
			this->cursor += n;
		} else {
			// BufferStreamPossiblyNonContiguousResizableContainer doesn't guarantee T::reserve(std::uint64_t) exists!
			if constexpr (requires(T& t) {
				{t.reserve(1)} -> std::same_as<void>;
			}) {
				obj.reserve(n);
			}
			for (std::uint64_t i = 0; i < n; i++) {
				obj.push_back(this->read<typename T::value_type>());
			}
		}
		return *this;
	}

	BufferStream& operator>>(PossiblyNonContiguousResizableContainer auto& obj) {
		obj.push_back(this->read<typename std::remove_cvref_t<decltype(obj)>::value_type>());
		return *this;
	}

	template<PossiblyNonContiguousResizableContainer T>
	BufferStream& read_at(T& obj, std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj, n).seek(cursorOld);
	}

	template<PossiblyNonContiguousResizableContainer T>
	BufferStream& write(const T& obj) {
		if (this->cursor + sizeof(typename T::value_type) * obj.size() > this->length && !this->resize_buffer(this->cursor + sizeof(typename T::value_type) * obj.size())) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		if (!obj.size()) {
			return *this;
		}

		if constexpr (sizeof(typename T::value_type) == 1 && (NonResizableContiguousContainer<T> || ResizableContiguousContainer<T>)) {
			std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, obj.data(), obj.size());
			this->cursor += obj.size();
		} else {
			for (std::uint64_t i = 0; i < obj.size(); i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	BufferStream& operator<<(const PossiblyNonContiguousResizableContainer auto& obj) {
		return this->write(obj);
	}

	template<PODType T>
	BufferStream& read(T* obj, std::uint64_t n) {
		if (this->cursor + sizeof(T) * n > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		if (!obj || !n) {
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(obj, static_cast<std::byte*>(this->buffer) + this->cursor, n);
			this->cursor += n;
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	template<PODType T>
	BufferStream& read_at(T* obj, std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj, n).seek(cursorOld);
	}

	template<PODType T>
	BufferStream& write(const T* obj, std::uint64_t n) {
		if (this->cursor + sizeof(T) * n > this->length && !this->resize_buffer(this->cursor + sizeof(T) * n)) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		if (!obj || !n) {
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, obj, n);
			this->cursor += n;
		} else {
			for (std::uint64_t i = 0; i < n; i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T>
	BufferStream& read(std::span<T> obj) {
		if (this->cursor + sizeof(T) * obj.size() > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		if (obj.empty()) {
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(obj.data(), static_cast<std::byte*>(this->buffer) + this->cursor, obj.size());
			this->cursor += obj.size();
		} else {
			for (std::uint64_t i = 0; i < obj.size(); i++) {
				obj[i] = this->read<T>();
			}
		}
		return *this;
	}

	template<PODType T>
	BufferStream& operator>>(std::span<T> obj) {
		this->read(obj);
		return *this;
	}

	template<PODType T>
	BufferStream& read_at(std::span<T> obj, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
	}

	template<PODType T>
	requires (sizeof(T) == 1)
	BufferStream& read(std::span<T>& obj, std::uint64_t n) {
		if (this->cursor + sizeof(T) * obj.size() > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		if (!n) {
			return *this;
		}

		obj = std::span<T>{reinterpret_cast<T*>(static_cast<std::byte*>(this->buffer) + this->cursor), n};
		this->cursor += sizeof(T) * n;
		return *this;
	}

	template<PODType T>
	BufferStream& read_at(std::span<T>& obj, std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj, n).seek(cursorOld);
	}

	template<PODType T>
	BufferStream& write(std::span<T> obj) {
		if (this->cursor + sizeof(T) * obj.size() > this->length && !this->resize_buffer(this->cursor + sizeof(T) * obj.size())) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
		}

		if (obj.empty()) {
			return *this;
		}

		if constexpr (sizeof(T) == 1) {
			std::memcpy(static_cast<std::byte*>(this->buffer) + this->cursor, obj.data(), obj.size());
			this->cursor += obj.size();
		} else {
			for (std::uint64_t i = 0; i < obj.size(); i++) {
				this->write(obj[i]);
			}
		}
		return *this;
	}

	template<PODType T>
	BufferStream& operator<<(std::span<T> obj) {
		return this->write(obj);
	}

	BufferStream& read(std::string& obj) {
		obj.clear();
		char temp = this->read<char>();
		while (temp != '\0') {
			obj += temp;
			temp = this->read<char>();
		}
		return *this;
	}

	BufferStream& operator>>(std::string& obj) {
		return this->read(obj);
	}

	BufferStream& read_at(std::string& obj, std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj, n).seek(cursorOld);
	}

	BufferStream& write(std::string_view obj, bool addNullTerminator = true, std::uint64_t maxSize = 0) {
		static_assert(sizeof(std::string_view::value_type) == 1, "String char width must be 1 byte!");

		const bool bundledTerminator = !obj.empty() && obj[obj.size() - 1] == '\0';
		if (maxSize == 0) {
			// Add true,  bundled true  - one null terminator
			// Add false, bundled true  - null terminator removed
			// Add true,  bundled false - one null terminator
			// Add false, bundled false - no null terminator
			maxSize = obj.size() + addNullTerminator - bundledTerminator;
		}
		if (this->cursor + maxSize > this->length && !this->resize_buffer(this->cursor + maxSize)) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_WRITE_ERROR_MESSAGE};
			}
			return *this;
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

	BufferStream& read(std::string& obj, std::uint64_t n, bool stopOnNullTerminator = true) {
		if (this->cursor + sizeof(std::string::value_type) * n > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return *this;
		}

		obj.clear();
		if (!n) {
			return *this;
		}

		obj.reserve(n);
		for (std::uint64_t i = 0; i < n; i++) {
			const auto temp = this->read<char>();
			if (temp == '\0' && stopOnNullTerminator) {
				// Read the required number of characters and exit
				this->skip<char>(n - i - 1);
				break;
			}
			obj += temp;
		}
		return *this;
	}

	BufferStream& read_at(std::string& obj, std::uint64_t n, bool stopOnNullTerminator, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		return this->seek(offset, offsetFrom).read(obj, n, stopOnNullTerminator).seek(cursorOld);
	}

	template<PODType T>
	[[nodiscard]] T read() {
		T obj{};
		this->read(obj);
		return obj;
	}

	template<PODType T>
	[[nodiscard]] T read_at(std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		T obj{};
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
		return obj;
	}

	template<PODType T, std::uint64_t N>
	[[nodiscard]] std::array<T, N> read() {
		std::array<T, N> obj{};
		this->read(obj);
		return obj;
	}

	template<PODType T, std::uint64_t N>
	[[nodiscard]] std::array<T, N> read_at(std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		std::array<T, N> obj{};
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(obj).seek(cursorOld);
		return obj;
	}

	template<PossiblyNonContiguousResizableContainer T>
	[[nodiscard]] T read(std::uint64_t n) {
		T obj{};
		this->read(obj, n);
		return obj;
	}

	template<PossiblyNonContiguousResizableContainer T>
	[[nodiscard]] T read_at(std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		T obj{};
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(obj, n).seek(cursorOld);
		return obj;
	}

	template<PODType T>
	requires (sizeof(T) == 1)
	[[nodiscard]] std::span<T> read_span(std::uint64_t n) {
		if (this->cursor + sizeof(T) * n > this->length) {
			if (this->useExceptions) {
				throw std::overflow_error{OVERFLOW_READ_ERROR_MESSAGE};
			}
			return {};
		}

		if (!n) {
			return {};
		}

		std::span out{reinterpret_cast<T*>(static_cast<std::byte*>(this->buffer) + this->cursor), static_cast<std::span<T>::size_type>(n)};
		this->cursor += sizeof(T) * n;
		return out;
	}

	template<PODType T>
	[[nodiscard]] std::span<T> read_span_at(std::uint64_t n, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		std::span<T> obj = this->seek(offset, offsetFrom).read_span(n);
		this->seek(cursorOld);
		return obj;
	}

	[[nodiscard]] std::string read_string() {
		std::string out;
		this->read(out);
		return out;
	}

	[[nodiscard]] std::string read_string_at(std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		std::string out;
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(out).seek(cursorOld);
		return out;
	}

	[[nodiscard]] std::string read_string(std::uint64_t n, bool stopOnNullTerminator = true) {
		std::string out;
		this->read(out, n, stopOnNullTerminator);
		return out;
	}

	[[nodiscard]] std::string read_string_at(std::uint64_t n, bool stopOnNullTerminator, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		std::string out;
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(out, n, stopOnNullTerminator).seek(cursorOld);
		return out;
	}

	template<std::uint64_t L>
	[[nodiscard]] std::array<std::byte, L> read_bytes() {
		return this->read<std::byte, L>();
	}

	template<std::uint64_t L>
	[[nodiscard]] std::array<std::byte, L> read_bytes_at(std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		const auto cursorOld = this->cursor;
		const auto obj = this->seek(offset, offsetFrom).template read<std::byte, L>();
		this->seek(cursorOld);
		return obj;
	}

	[[nodiscard]] std::vector<std::byte> read_bytes(std::uint64_t size) {
		std::vector<std::byte> out;
		this->read(out, size);
		return out;
	}

	[[nodiscard]] std::vector<std::byte> read_bytes_at(std::uint64_t size, std::integral auto offset, std::ios::seekdir offsetFrom = std::ios::beg) {
		std::vector<std::byte> out;
		const auto cursorOld = this->cursor;
		this->seek(offset, offsetFrom).read(out, size).seek(cursorOld);
		return out;
	}

	template<PODType T = std::byte>
	[[nodiscard]] T peek() {
		return this->read_at<T>(0, std::ios::cur);
	}

	template<PODType T>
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

protected:
	[[nodiscard]] bool resize_buffer(std::uint64_t newLen) {
		if (!this->resizeCallback) {
			return false;
		}
		if (void* newBuffer = this->resizeCallback(*this, newLen)) {
			this->buffer = newBuffer;
			this->length = newLen;
			return true;
		}
		return false;
	}

	static constexpr auto OVERFLOW_READ_ERROR_MESSAGE = "Attempted to read value out of buffer bounds!";
	static constexpr auto OVERFLOW_WRITE_ERROR_MESSAGE = "Attempted to write value out of buffer bounds!";

	void* buffer;
	std::uint64_t length;
	std::uint64_t cursor;
	ResizeCallback resizeCallback;
	bool useExceptions;
	bool bigEndian;
};

class BufferStreamConst : public BufferStream {
public:
	BufferStreamConst(const void* buffer, std::uint64_t bufferLen)
		: BufferStream{const_cast<void*>(buffer), bufferLen} {}

	template<PODType T>
	BufferStreamConst(const T* buffer, std::uint64_t length)
		: BufferStreamConst{static_cast<const void*>(buffer), length * sizeof(T)} {}

	template<PODType T, std::uint64_t N>
	explicit BufferStreamConst(const T(&buffer)[N])
		: BufferStreamConst{buffer, sizeof(T) * N} {}

	template<PODType T, std::uint64_t M, std::uint64_t N>
	explicit BufferStreamConst(const T(&buffer)[M][N])
		: BufferStreamConst{buffer, sizeof(T) * M * N} {}

	explicit BufferStreamConst(const NonResizableContiguousContainerConst auto& buffer)
		: BufferStreamConst{buffer.data(), buffer.size() * sizeof(typename std::remove_cvref_t<decltype(buffer)>::value_type)} {}

	explicit BufferStreamConst(const ResizableContiguousContainerConst auto& buffer)
		: BufferStreamConst{buffer.data(), buffer.size() * sizeof(typename std::remove_cvref_t<decltype(buffer)>::value_type)} {}

private:
	using BufferStream::write;
	using BufferStream::operator<<;
};

} // namespace bufferstream
