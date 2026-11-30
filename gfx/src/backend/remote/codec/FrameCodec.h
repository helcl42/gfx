#ifndef GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H
#define GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H

#include <gfx/gfx.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace gfx::backend::remote::codec {

// How a swapchain's frames travel from the server to the client, picked when the swapchain is created.
// Another encoding is a value here, its encoder and decoder in files of their own, and a line in each of
// FrameCodec.cpp's factories and in its names for GFX_REMOTE_ENCODING; one that needs a library gets a CMake option
enum class FrameEncoding : uint8_t {
    Raw = 1,
    DeltaLz4 = 2, // BUILD_REMOTE_LZ4
    Jpeg = 3, // BUILD_REMOTE_JPEG; frames only, as it loses detail
};

// What both ends know of a swapchain's frames
struct FrameLayout {
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format;
};

// Rows padded for the server's texture-to-buffer copy
uint32_t frameBytesPerRow(uint32_t width, GfxFormat format);

class FrameEncoder {
public:
    virtual ~FrameEncoder() = default;

    // Takes bytesPerRow * height bytes; the returned bytes stay valid until the next call, and no longer than pixels
    virtual std::span<const uint8_t> encode(const uint8_t* pixels) = 0;
};

class FrameDecoder {
public:
    virtual ~FrameDecoder() = default;

    // Writes bytesPerRow * height bytes into pixels, which still hold the frame decoded last; false for bytes that do not decode
    virtual bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) = 0;
};

// Null for an encoding this build lacks or that cannot carry the layout's format
std::unique_ptr<FrameEncoder> createFrameEncoder(FrameEncoding encoding, const FrameLayout& layout);
std::unique_ptr<FrameDecoder> createFrameDecoder(FrameEncoding encoding, const FrameLayout& layout);

// "raw", "delta-lz4" or "jpeg"; a null or empty name is the default, delta-lz4 where it is built. False for a name this
// build has no encoding for
bool parseFrameEncoding(const char* name, FrameEncoding& encoding);

// False for an encoding this build lacks
bool linkFrameEncoding(GfxLinkEncoding linkEncoding, FrameEncoding& encoding);
bool swapchainFrameEncoding(GfxFrameEncoding frameEncoding, FrameEncoding& encoding);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_FRAME_CODEC_H
