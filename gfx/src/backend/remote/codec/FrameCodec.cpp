#include "FrameCodec.h"

#include "Raw.h"
#ifdef GFX_REMOTE_LZ4
#include "DeltaLz4.h"
#endif
#ifdef GFX_REMOTE_JPEG
#include "Jpeg.h"
#endif

#include "util/Utils.h"

#include <cstring>

namespace gfx::backend::remote::codec {

namespace {

#ifdef GFX_REMOTE_LZ4
    constexpr FrameEncoding DEFAULT_ENCODING = FrameEncoding::DeltaLz4;
#else
    constexpr FrameEncoding DEFAULT_ENCODING = FrameEncoding::Raw;
#endif

} // namespace

FrameLayout swapchainLayout(GfxExtent2D extent, GfxFormat format)
{
    const auto bytesPerRow = static_cast<uint32_t>(util::alignUp(uint64_t{ extent.width } * gfxGetFormatBytesPerPixel(format), 256));
    return { bytesPerRow * extent.height, extent.width, extent.height, bytesPerRow, format };
}

std::unique_ptr<FrameEncoder> createFrameEncoder(FrameEncoding encoding, const FrameLayout& layout)
{
    switch (encoding) {
    case FrameEncoding::Raw:
        return std::make_unique<RawEncoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case FrameEncoding::DeltaLz4:
        return std::make_unique<DeltaLz4Encoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case FrameEncoding::Jpeg:
        return isJpegImage(layout) ? std::make_unique<JpegEncoder>(layout) : nullptr;
#endif
    default:
        return nullptr;
    }
}

std::unique_ptr<FrameDecoder> createFrameDecoder(FrameEncoding encoding, const FrameLayout& layout)
{
    switch (encoding) {
    case FrameEncoding::Raw:
        return std::make_unique<RawDecoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case FrameEncoding::DeltaLz4:
        return std::make_unique<DeltaLz4Decoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case FrameEncoding::Jpeg:
        return isJpegImage(layout) ? std::make_unique<JpegDecoder>(layout) : nullptr;
#endif
    default:
        return nullptr;
    }
}

bool toFrameEncoding(const char* name, FrameEncoding& encoding)
{
    if (!name || !*name) {
        return toFrameEncoding(GFX_FRAME_ENCODING_DEFAULT, encoding);
    }
    if (std::strcmp(name, "raw") == 0) {
        return toFrameEncoding(GFX_FRAME_ENCODING_RAW, encoding);
    }
    if (std::strcmp(name, "delta-lz4") == 0) {
        return toFrameEncoding(GFX_FRAME_ENCODING_DELTA_LZ4, encoding);
    }
    if (std::strcmp(name, "jpeg") == 0) {
        return toFrameEncoding(GFX_FRAME_ENCODING_JPEG, encoding);
    }
    return false;
}

bool toFrameEncoding(GfxFrameEncoding frameEncoding, FrameEncoding& encoding)
{
    switch (frameEncoding) {
    case GFX_FRAME_ENCODING_DEFAULT:
        encoding = DEFAULT_ENCODING;
        return true;
    case GFX_FRAME_ENCODING_RAW:
        encoding = FrameEncoding::Raw;
        return true;
#ifdef GFX_REMOTE_LZ4
    case GFX_FRAME_ENCODING_DELTA_LZ4:
        encoding = FrameEncoding::DeltaLz4;
        return true;
#endif
#ifdef GFX_REMOTE_JPEG
    case GFX_FRAME_ENCODING_JPEG:
        encoding = FrameEncoding::Jpeg;
        return true;
#endif
    default:
        return false;
    }
}

bool toFrameEncoding(GfxLinkEncoding linkEncoding, FrameEncoding& encoding)
{
    switch (linkEncoding) {
    case GFX_LINK_ENCODING_DEFAULT:
        return toFrameEncoding(GFX_FRAME_ENCODING_DEFAULT, encoding);
    case GFX_LINK_ENCODING_RAW:
        return toFrameEncoding(GFX_FRAME_ENCODING_RAW, encoding);
    case GFX_LINK_ENCODING_DELTA_LZ4:
        return toFrameEncoding(GFX_FRAME_ENCODING_DELTA_LZ4, encoding);
    case GFX_LINK_ENCODING_JPEG:
        return toFrameEncoding(GFX_FRAME_ENCODING_JPEG, encoding);
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::codec
