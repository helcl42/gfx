#include "Encoding.h"

#include <cstring>

namespace gfx::backend::remote::codec {

namespace {

#ifdef GFX_REMOTE_LZ4
    constexpr Encoding DEFAULT_ENCODING = Encoding::DeltaLz4;
#else
    constexpr Encoding DEFAULT_ENCODING = Encoding::Raw;
#endif

} // namespace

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
