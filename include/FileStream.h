#pragma once
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "buffer_types/buffer_filestream.h"
#include "impl/buffer_writer.h"
namespace BufferStream {
class FileStream : public buffer_writer, public buffer_filestream {


public:
    explicit FileStream(const std::filesystem::path& path, int options = OPT_READ): buffer_filestream(path, options) {}

};
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif