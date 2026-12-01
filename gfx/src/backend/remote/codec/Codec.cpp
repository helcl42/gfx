#include "Codec.h"

#include "Raw.h"
#ifdef GFX_REMOTE_LZ4
#include "DeltaLz4.h"
#endif
#ifdef GFX_REMOTE_JPEG
#include "Jpeg.h"
#ifdef GFX_HAS_EMSCRIPTEN
#include "BrowserJpeg.h"
#endif
#endif

#include "util/Utils.h"

#include <cstring>

namespace gfx::backend::remote::codec {

namespace {

#ifdef GFX_REMOTE_LZ4
    constexpr Encoding DEFAULT_ENCODING = Encoding::DeltaLz4;
#else
    constexpr Encoding DEFAULT_ENCODING = Encoding::Raw;
#endif

} // namespace

Layout swapchainLayout(GfxExtent2D extent, GfxFormat format)
{
    const auto bytesPerRow = static_cast<uint32_t>(util::alignUp(uint64_t{ extent.width } * gfxGetFormatBytesPerPixel(format), 256));
    return { bytesPerRow * extent.height, extent.width, extent.height, bytesPerRow, format };
}

std::unique_ptr<Encoder> createEncoder(Encoding encoding, const Layout& layout)
{
    switch (encoding) {
    case Encoding::Raw:
        return std::make_unique<RawEncoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case Encoding::DeltaLz4:
        return std::make_unique<DeltaLz4Encoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case Encoding::Jpeg:
        return isJpegImage(layout) ? std::make_unique<JpegEncoder>(layout) : nullptr;
#endif
    default:
        return nullptr;
    }
}

std::unique_ptr<Decoder> createDecoder(Encoding encoding, const Layout& layout)
{
    switch (encoding) {
    case Encoding::Raw:
        return std::make_unique<RawDecoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case Encoding::DeltaLz4:
        return std::make_unique<DeltaLz4Decoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case Encoding::Jpeg:
        if (!isJpegImage(layout)) {
            return nullptr;
        }
#ifdef GFX_HAS_EMSCRIPTEN
        if (browserDecodesJpeg()) {
            return std::make_unique<BrowserJpegDecoder>(layout);
        }
#endif
        return std::make_unique<JpegDecoder>(layout);
#endif
    default:
        return nullptr;
    }
}

bool toEncoding(const char* name, Encoding& encoding)
{
    if (!name || !*name) {
        return toEncoding(GFX_IMAGE_ENCODING_DEFAULT, encoding);
    }
    if (std::strcmp(name, "raw") == 0) {
        return toEncoding(GFX_IMAGE_ENCODING_RAW, encoding);
    }
    if (std::strcmp(name, "delta-lz4") == 0) {
        return toEncoding(GFX_IMAGE_ENCODING_DELTA_LZ4, encoding);
    }
    if (std::strcmp(name, "jpeg") == 0) {
        return toEncoding(GFX_IMAGE_ENCODING_JPEG, encoding);
    }
    return false;
}

bool toEncoding(GfxImageEncoding imageEncoding, Encoding& encoding)
{
    switch (imageEncoding) {
    case GFX_IMAGE_ENCODING_DEFAULT:
        encoding = DEFAULT_ENCODING;
        return true;
    case GFX_IMAGE_ENCODING_RAW:
        encoding = Encoding::Raw;
        return true;
#ifdef GFX_REMOTE_LZ4
    case GFX_IMAGE_ENCODING_DELTA_LZ4:
        encoding = Encoding::DeltaLz4;
        return true;
#endif
#ifdef GFX_REMOTE_JPEG
    case GFX_IMAGE_ENCODING_JPEG:
        encoding = Encoding::Jpeg;
        return true;
#endif
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::codec
