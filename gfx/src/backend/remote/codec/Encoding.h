#ifndef GFX_BACKEND_REMOTE_CODEC_ENCODING_H
#define GFX_BACKEND_REMOTE_CODEC_ENCODING_H

#include <gfx/gfx.h>

#include <cstdint>

namespace gfx::backend::remote::codec {

// How a swapchain's frames and a device link's bytes travel between the server and the client.
// Another encoding is a value here, its encoder and decoder in a folder of their own, and a case in toEncoding and in
// CodecFactory.cpp's factories; one that needs a library gets a CMake option
enum class Encoding : uint8_t {
    Raw = 1,
    DeltaLz4 = 2, // BUILD_REMOTE_LZ4
    Jpeg = 3, // BUILD_REMOTE_JPEG; loses detail, 8-bit RGBA and BGRA images only
};

// The encoding this build has by the name ("raw", "delta-lz4" or "jpeg") or by the API's value; false for one it lacks.
// A null or empty name and DEFAULT pick delta-lz4 where it is built, raw otherwise
bool toEncoding(const char* name, Encoding& encoding);
bool toEncoding(GfxImageEncoding imageEncoding, Encoding& encoding);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_ENCODING_H
