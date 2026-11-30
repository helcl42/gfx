#ifndef GFX_BACKEND_REMOTE_CODEC_CODEC_H
#define GFX_BACKEND_REMOTE_CODEC_CODEC_H

#include <gfx/gfx.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <tuple>

namespace gfx::backend::remote::codec {

// How a swapchain's frames and a device link's bytes travel between the server and the client.
// Another encoding is a value here, its encoder and decoder in files of their own, and a case in each of
// Codec.cpp's lookups and factories; one that needs a library gets a CMake option
enum class Encoding : uint8_t {
    Raw = 1,
    DeltaLz4 = 2, // BUILD_REMOTE_LZ4
    Jpeg = 3, // BUILD_REMOTE_JPEG; loses detail, 8-bit RGBA and BGRA images only
};

// What both ends know of the bytes they encode and decode: how many, and the image they hold
struct Layout {
    uint32_t size;
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format; // UNDEFINED for bytes that hold no image
};

inline auto fields(Layout& v) { return std::tie(v.size, v.width, v.height, v.bytesPerRow, v.format); }

// A swapchain's frames, rows padded for the server's texture-to-buffer copy
Layout swapchainLayout(GfxExtent2D extent, GfxFormat format);

class Encoder {
public:
    virtual ~Encoder() = default;

    // Takes layout.size bytes; empty when it fails. The returned bytes stay valid until the next call, and no longer than data
    virtual std::span<const uint8_t> encode(const uint8_t* data) = 0;
};

class Decoder {
public:
    virtual ~Decoder() = default;

    // Writes layout.size bytes into data, which still holds what was decoded last; false for bytes that do not decode
    virtual bool decode(const uint8_t* encoded, size_t size, uint8_t* data) = 0;
};

// Null for an encoding this build lacks or that cannot carry the layout's format
std::unique_ptr<Encoder> createEncoder(Encoding encoding, const Layout& layout);
std::unique_ptr<Decoder> createDecoder(Encoding encoding, const Layout& layout);

// The encoding this build has by the name ("raw", "delta-lz4" or "jpeg") or by the API's value; false for one it lacks.
// A null or empty name and DEFAULT pick delta-lz4 where it is built, raw otherwise
bool toEncoding(const char* name, Encoding& encoding);
bool toEncoding(GfxImageEncoding imageEncoding, Encoding& encoding);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_CODEC_H
