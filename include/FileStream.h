// ReSharper disable CppRedundantTypenameKeyword

#pragma once

#include <filesystem>
#include <fstream>

#include "BufferStream.h"

class FileStream : public BufferStream {
public:
	enum FileStreamOptions {
		OPT_READ                  = 1 << 0,
		OPT_WRITE                 = 1 << 1,
		OPT_APPEND                = 1 << 2,
		OPT_TRUNCATE              = 1 << 3,
		OPT_CREATE_IF_NONEXISTENT = 1 << 4,
	};

	explicit FileStream(const std::filesystem::path& path, int options = OPT_READ):
		BufferStream(1) // Create a buffer for continous data ownership
		{

		if (std::error_code ec; (options & OPT_CREATE_IF_NONEXISTENT && !std::filesystem::exists(path, ec)) || ec) {
			if (!std::filesystem::exists(path.parent_path(), ec)) {
				std::filesystem::create_directories(path.parent_path(), ec);
			}
			std::ofstream create{path, std::ios::trunc};
		}
		this->openMode = std::ios::binary;
		if (options & OPT_READ) {
			openMode |= std::ios::in;
		}
		if (options & OPT_WRITE) {
			openMode |= std::ios::out;
		}
		if (options & OPT_APPEND) {
			openMode |= std::ios::out;
			openMode |= std::ios::app;
		}
		if (options & OPT_TRUNCATE) {
			openMode |= std::ios::out;
			openMode |= std::ios::trunc;
		}
		this->file.open(path, openMode);
		this->file.unsetf(std::ios::skipws);
		this->bufferLen = std::filesystem::file_size(path);
	}

	~FileStream() override {
		this->file.close();
	}


protected:
	mutable std::fstream file;
	std::ios::openmode openMode;

	BufferStreamReadOnly& read_raw(std::byte* obj, const std::uint64_t size) override {
		std::uint64_t cur_pos = file.tellg();
		if (this->useExceptions && cur_pos + size > this->bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		file.read(reinterpret_cast<char*>(obj), size);
		file.seekp(file.tellg()); // Enforce cursor parity.

		return static_cast<BufferStreamReadOnly&>(*this);
	}

	[[nodiscard]] std::byte byte_at(const std::uint64_t index) const override {
		if (this->useExceptions && index >= bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}

		auto cur = file.tellg();
		file.seekg(index);
		std::byte byte{};
		file.read(reinterpret_cast<char*>(&byte), 1);
		file.seekg(cur);
		return byte;
	}

	[[nodiscard]] std::byte* buffer_view(const std::uint64_t size) const override {
		assert(false && size && "Buffer_view is unavailable on FileStream"); // Yes I know size is unused dumb compiler, you shouldn't be throwing an error for this tho
		return this->buffer; // buffer is still valid, but it's of length 1 and empty.
	}

	BufferStream& write_raw(const std::byte* obj, const std::uint64_t size) override {
		std::uint64_t cur_pos = file.tellp();
		if (cur_pos + size > this->bufferLen && !this->resize_buffer(cur_pos + size) && this->useExceptions) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_WRITE_ERROR_MESSAGE};
		}

		file.write(reinterpret_cast<const char*>(obj), size);
		file.seekg(file.tellp()); // Enforce cursor parity.
		return *this;
	}

	bool resize_buffer(std::uint64_t newLen) override {
		return (this->openMode & std::ios::out) != 0 && newLen != 0;
	}

public:
	[[nodiscard]] std::uint64_t tell() const override {
		return this->file.tellg();
	}

	/// Moves the pointer to the specified offset.
	/// @param offset The offset from the start/current/end
	/// @param offsetFrom Where the offset is applied from: start / current / end. If "end" is selected, the offset will be applied in the reverse direction.
	BufferStreamReadOnly& seek(std::int64_t offset, std::ios::seekdir offsetFrom) override {
		switch (offsetFrom) {
			/// ERROR CHECKING
			case std::ios::beg:
				if (this->useExceptions && (std::cmp_greater(offset, this->bufferLen) || offset < 0)) {
					throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
				}
				break;
			case std::ios::cur:
				if (this->useExceptions && (std::cmp_greater(this->bufferPos + offset, this->bufferLen) || static_cast<int64_t>(this->bufferPos) + offset < 0)) {
					throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
				}
				break;
			case std::ios::end:
				if (this->useExceptions && (std::cmp_greater(offset, this->bufferLen) || offset < 0)) {
					throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
				}
				break;
			default:
				break;
		}


		this->file.seekg(offset, offsetFrom);
		this->file.seekp(offset, offsetFrom);
		return *this;
	}

	/// Moves the pointer to the specified offset.
	BufferStreamReadOnly& seek(std::uint64_t offset) override {
		if (this->useExceptions && offset > this->bufferLen) {
			throw std::overflow_error{BUFFERSTREAM_OVERFLOW_READ_ERROR_MESSAGE};
		}
		this->file.seekp(offset);
		this->file.seekg(offset);

		return *this;
	}


};
