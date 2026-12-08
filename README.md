# BufferStream
A header-only C++20 library to quickly read/write objects from/to a buffer.

## Short overview
The library includes polymorphic classes that serve a purpose for reading and writing objects neatly into a buffer.

Each predefined class consists of two subclasses, one that represents the actual buffer, and a second one implementing reading/writing methods.
Both of these classes derive from the `buffer_interface` class, although it has no uses as almost all its methods are protected.

In `include/` you can find already made combinations, such as BufferStreamOwning, FileStream and more;
`include/buffer_types/` directory contains the buffer representations, and `include/func` contains the reading and writing classes - 
implementations of the interface to manipulate the buffer.

As mentioned, all of these classes are polymorphic, meaning that when implementing this library you aren't restricted to one type of the buffer class.
For example, let's say that you are creating a function that needs to read from a buffer. In this case the most logical choice would be to
have the `buffer_reader` (defined in `func/buffer_reader.h`) class as an argument (by reference or pointer, remember!). This way you can have any
buffer class whether it's BufferStreamOwning or FileStream; able to be used with your function!

### List of available combinations:
- BufferStreamOwning - This is a buffer that owns the data it represents. Meaning that it will copy the data on creation
and won't modify any objects outside. It has reading and writing abilities. 
- BufferStreamReadonlyView - This is a buffer that has no ownership of the data it represents, it's essentially a view onto data that
resides in another place. It only has reading abilities guaranteeing that the object it reads from will not change.
- BufferStreamWritableView - Similar to BufferStreamReadonlyView, however:
  - It can write to the original data where it's been created from,
  - It accepts a callback parameter (lambda function) that allows it to resize when it runs out of space,
  - When creating from a continous STL container, it automatically creates the resize function if `resizable` is true.

- FileStream - A buffer wrapper around a file. It has reading (always) and writing (only if the file has been opened with write permissions) abilities.



### 

## Usage

### Open

Create a stream from any contiguous STL type:
```cpp
// Vector
std::vector buffer<unsigned char>;
BufferStreamReadonlyView stream{buffer};

// String
std::string chars;
BufferStreamWritableView stream{chars};
```

Or create a stream from a C array:
```cpp
// 1D
std::byte buffer[10] {};
BufferStreamOwning stream{buffer};

// 2D
std::byte buffer[1][1] {{{}}};
BufferStream|...| stream{buffer};
```

Or create a stream from a raw pointer:
```cpp
std::byte* buffer = ...;
std::uint64_t length = ...;
BufferStream|...| stream{buffer, length};
```

### Read

Reading can be done by value:
```cpp
auto value = stream.read<std::uint32_t>();
```

Or by reference:
```cpp
std::uint32_t value;

stream.read(value);
// -- OR --
stream >> value;
```

It's possible to read STL containers by reference:
```cpp
std::vector<char> chars;
stream.read(chars, 3);
```

Strings are supported:
```cpp
// All of those functions also work by reference
std::string str_ref;
stream.read(str_ref, 12); // Max 12 chars, up to null terminator
stream.read(str_ref, 12, false) // 12 Chars, skip null terminators

// Equivalent to stream.read(str_ref)
stream >> str_ref;
```

It's possible to read arrays and vectors of `std::byte` values with the earlier functions,
but convenience functions are provided since this is such a common operation:
```cpp
// Equivalent to:         bytesArray = stream.read<std::byte, 10>();
std::array<std::byte, 10> bytesArray = stream.read_bytes<10>();

// Equivalent to:      bytesVector = stream.read<std::vector<std::byte>>(10);
std::vector<std::byte> bytesVector = stream.read_bytes(10);
```

### Write

Writing is done much the same way as reading:
```cpp
std::uint32_t value;

stream.write(value);
// -- OR --
stream << value;
```

It's possible to write from STL containers:
```cpp
std::array<int, 4> ints;
std::deque<float> floats;
...
stream << ints;
stream << floats;
```

Strings are supported:
```cpp
// Write string and null terminator
std::string str = "Hello world";
stream << str;

// Write string without null terminator
stream.write(str, false);

// Write string with null terminator, with a maximum length of 6 characters
stream.write(str, true, 6);
// Stream stores "Hello\0"
```


### Seek

Seeking works similarly to how it works in an istream:
```cpp
stream.seek(0); // Seek to beginning of the stream
stream.seek(1, std::ios::beg); // Seek 1 byte ahead of the beginning of the stream
stream.seek(1, std::ios::cur); // Seek 1 byte forward
stream.seek(1, std::ios::end); // Seek 1 byte behind the end of the stream
```

Tell reports the cursor's position from the beginning of the stream:
```cpp
stream.seek(2);
stream.tell(); // Returns 2
```

Peek can read an object directly after the cursor without advancing:
```cpp
stream.peek(); // Returns byte after the cursor
stream.peek<uint16_t>(); // Returns 2-byte integer after the cursor
```

At is a more advanced version of peek that can read an object from anywhere in the stream.
It supports everything `BufferStream::read` does, but with two extra arguments for offset and offset direction:
```cpp
stream.at(0); // Returns the 0-th byte
stream.at(1, std::ios::cur); // Returns the byte 1 byte after the cursor
stream.at<uint16_t>(0); // Returns the 2-byte integer starting at the start of the stream
stream.at<uint16_t>(-1, std::ios::cur); // Returns the 2-byte integer starting 1 byte before the cursor
```

Skip can skip over a given type:
```cpp
stream.skip(); // Skips 1 byte
stream.skip(2); // Skips 2 bytes

stream.skip<std::uint16_t>(); // Skips 2 bytes (uint16 is 2 bytes wide)
stream.skip<std::uint16_t>(2); // Skips 4 bytes (uint16 is 2 bytes wide)
```

The seek method has two overloads that treat the first argument differently:
- `seek(std::uint64_t)` - uses the argument as an absolute position of the cursor,
- `seek(std::int64_t, offset)` - uses the first argument as length of the offset.

```cpp
stream.seek(-1, std::ios::cur); // Seek 1 byte backward
stream.seek(20) // Move the cursor to the 20th byte

stream.skip(-2); // Skips 2 bytes backward (equivalent to stream.seek(-2, std::ios::cur))
stream.skip(2); // Skips 2 bytes forward (equivalent to stream.seek_u(2u, std::ios::cur))
```

### Miscellaneous

Methods that accept a reference or otherwise have no useful return value may be chained. However, due to polymorphism you cannot chain methods
that would require downcasts of the polymorphic objects. Meaning e.g. you can't do `stream.read(...).write(...)`, but you can do
`stream.write(...).read(...)`, since `buffer_writer` inherits from `buffer_reader`.
```cpp
stream
	.read(x) // Belongs to buffer_reader
	.skip<std::uint32_t>() // buffer_reader
	.read(y) // buffer_reader
	.seek(4, std::ios::end) // buffer_reader
	//.write(z); // Error
stream.write(z);

// When read or write are the only methods being called in the chain, this works too
stream >> x >> y >> z
stream << w;
```

Attempting to read OOB will result in a `std::overflow_error` exception by default. The buffer class has no resizing capability, 
writing OOB will result in this exception as well. If an exception is thrown during a call to a method on a stream,
the stream state will not be modified. This behavior can be disabled:
```cpp
std::vector<std::byte> buffer{{}}; // size 1
BufferStream stream{buffer};

stream.set_exceptions_enabled(false);
stream.read<std::int32_t>(); // Won't throw an exception, but don't ever do this please - it's UB
```

Big-Endian conversion may be enabled as follows. Keep in mind that if big-endian support is enabled,
POD types composed of other types such as structs will need to be decomposed when reading or writing
them. If they are not decomposed, the data will not be modified to fit the desired endianness, and
if exceptions are enabled `std::invalid_argument` will be thrown:
```cpp
int x = 0xAB'CD'EF'00;
BufferStreamReadonlyView stream{reinterpret_cast<std::byte*>(&x), sizeof(int)};
stream.set_big_endian(true);
stream.read<int>(); // 0x00'EF'CD'AB

struct Vector {
	std::int64_t x;
	std::int64_t y;
};

auto vec = stream.read<Vector>(); // INCORRECT - Will throw exception!

Vector vec{};
stream >> vec.x >> vec.y; // Correct
```

When writing to a std container, the stream will automatically resize the container by
powers of two when it needs more space. Automatic resizing on writes that would otherwise exceed the capacity of the container
can be disabled by adding an argument to the constructor:
```cpp
std::vector<std::byte> buffer(32);
BufferStreamWritableView stream{buffer, false};
```

Additionally, since the container size is adjusted by powers of two, do not treat the size
of the container as the size of the stream! When the program is finished writing to the stream,
resize the buffer to the stream's size before using it anywhere:
```cpp
std::vector<std::byte> buffer;
BufferStreamWritableView stream{buffer};
...
// Keep in mind the stream size is measured in bytes
buffer.resize(stream.size());
...
// It may also be convenient to copy the data to a new container
std::vector<std::byte> newData;
stream.seek(0);
stream.read(newData, stream.size());
```

Files can be opened using the `FileStream` class.
```cpp
FileStream stream{"path/to/file.bin"};
```
