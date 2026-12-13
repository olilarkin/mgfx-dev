// Stand-in for the header of the same name in Chromium's zlib, which ANGLE uses
// to pack cached program binaries and shaders. Covers the calls ANGLE makes, on
// the system's zlib.
#pragma once

#include <zlib.h>

#include <cstdint>

namespace zlib_internal {

enum WrapperType { ZLIB, GZIP, ZRAW };

inline int windowBits(WrapperType type)
{
    return type == GZIP ? MAX_WBITS + 16 : type == ZRAW ? -MAX_WBITS : MAX_WBITS;
}

// compressBound() allows for zlib's 6 byte wrapper, gzip's takes 18.
inline uLong GzipExpectedCompressedSize(uLong size) { return compressBound(size) + 12; }

// A gzip stream ends with its uncompressed size, in little endian.
inline uint32_t GetGzipUncompressedSize(const Bytef* data, size_t size)
{
    if (size < 4) return 0;
    const Bytef* p = data + size - 4;
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

inline int CompressHelper(WrapperType type, Bytef* dest, uLongf* destLength, const Bytef* source,
                          uLong sourceLength, int level, void* (*)(size_t), void (*)(void*))
{
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(source);
    stream.avail_in = uInt(sourceLength);
    stream.next_out = dest;
    stream.avail_out = uInt(*destLength);
    if (stream.avail_in != sourceLength || stream.avail_out != *destLength) return Z_BUF_ERROR;
    int result = deflateInit2(&stream, level, Z_DEFLATED, windowBits(type), 8, Z_DEFAULT_STRATEGY);
    if (result != Z_OK) return result;
    result = deflate(&stream, Z_FINISH);
    *destLength = stream.total_out;
    deflateEnd(&stream);
    return result == Z_STREAM_END ? Z_OK : result == Z_OK ? Z_BUF_ERROR : result;
}

inline int GzipCompressHelper(Bytef* dest, uLongf* destLength, const Bytef* source,
                              uLong sourceLength, void* (*alloc)(size_t), void (*release)(void*))
{
    return CompressHelper(GZIP, dest, destLength, source, sourceLength, Z_DEFAULT_COMPRESSION,
                          alloc, release);
}

inline int GzipUncompressHelper(Bytef* dest, uLongf* destLength, const Bytef* source,
                                uLong sourceLength)
{
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(source);
    stream.avail_in = uInt(sourceLength);
    stream.next_out = dest;
    stream.avail_out = uInt(*destLength);
    if (stream.avail_in != sourceLength || stream.avail_out != *destLength) return Z_BUF_ERROR;
    int result = inflateInit2(&stream, windowBits(GZIP));
    if (result != Z_OK) return result;
    result = inflate(&stream, Z_FINISH);
    *destLength = stream.total_out;
    inflateEnd(&stream);
    return result == Z_STREAM_END ? Z_OK : result == Z_OK ? Z_BUF_ERROR : result;
}

} // namespace zlib_internal
