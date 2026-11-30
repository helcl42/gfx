#ifndef GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H
#define GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H

#include <gfx/gfx.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <tuple>

namespace gfx::backend::remote::codec {

// How a swapchain's frames and a device link's bytes travel between the server and the client.
// Another encoding is a value here, its encoder and decoder in files of their own, and a case in each of
// FrameCodec.cpp's lookups and factories; one that needs a library gets a CMake option
enum class FrameEncoding : uint8_t {
    Raw = 1,
    DeltaLz4 = 2, // BUILD_REMOTE_LZ4
    Jpeg = 3, // BUILD_REMOTE_JPEG; loses detail, 8-bit RGBA and BGRA images only
};

// What both ends know of the bytes they encode and decode: how many, and the image they hold
struct FrameLayout {
    uint32_t size;
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format; // UNDEFINED for bytes that hold no image
};

inline auto fields(FrameLayout& v) { return std::tie(v.size, v.width, v.height, v.bytesPerRow, v.format); }

// A swapchain's frames, rows padded for the server's texture-to-buffer copy
FrameLayout swapchainLayout(GfxExtent2D extent, GfxFormat format);

class FrameEncoder {
public:
    virtual ~FrameEncoder() = default;

    // Takes layout.size bytes; empty when it fails. The returned bytes stay valid until the next call, and no longer than pixels
    virtual std::span<const uint8_t> encode(const uint8_t* pixels) = 0;
};

class FrameDecoder {
public:
    virtual ~FrameDecoder() = default;

    // Writes layout.size bytes into pixels, which still hold the frame decoded last; false for bytes that do not decode
    virtual bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) = 0;
};

// Null for an encoding this build lacks or that cannot carry the layout's format
std::unique_ptr<FrameEncoder> createFrameEncoder(FrameEncoding encoding, const FrameLayout& layout);
std::unique_ptr<FrameDecoder> createFrameDecoder(FrameEncoding encoding, const FrameLayout& layout);

// The encoding this build has by the name ("raw", "delta-lz4" or "jpeg") or by the API's value; false for one it lacks.
// A null or empty name and the DEFAULT values pick delta-lz4 where it is built, raw otherwise
bool toFrameEncoding(const char* name, FrameEncoding& encoding);
bool toFrameEncoding(GfxFrameEncoding frameEncoding, FrameEncoding& encoding);
bool toFrameEncoding(GfxLinkEncoding linkEncoding, FrameEncoding& encoding);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H
