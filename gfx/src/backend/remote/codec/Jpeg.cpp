#include "Jpeg.h"

#include <turbojpeg.h>

namespace gfx::backend::remote::codec {

namespace {

    constexpr int QUALITY = 85;
    constexpr int SUBSAMPLING = TJSAMP_420;

    int pixelFormat(GfxFormat format)
    {
        switch (format) {
        case GFX_FORMAT_R8G8B8A8_UNORM:
        case GFX_FORMAT_R8G8B8A8_UNORM_SRGB:
            return TJPF_RGBA;
        case GFX_FORMAT_B8G8R8A8_UNORM:
        case GFX_FORMAT_B8G8R8A8_UNORM_SRGB:
            return TJPF_BGRA;
        default:
            return TJPF_UNKNOWN;
        }
    }

} // namespace

bool isJpegImage(const FrameLayout& layout)
{
    const uint64_t rowBytes = uint64_t{ layout.width } * 4;
    return pixelFormat(layout.format) != TJPF_UNKNOWN && layout.width != 0 && layout.height != 0 && rowBytes <= layout.bytesPerRow
        && uint64_t{ layout.bytesPerRow } * (layout.height - 1) + rowBytes <= layout.size;
}

JpegEncoder::JpegEncoder(const FrameLayout& layout)
    : m_layout(layout)
    , m_pixelFormat(pixelFormat(layout.format))
    , m_handle(tj3Init(TJINIT_COMPRESS), tj3Destroy)
    , m_jpeg(tj3JPEGBufSize(static_cast<int>(layout.width), static_cast<int>(layout.height), SUBSAMPLING))
{
    tj3Set(m_handle.get(), TJPARAM_QUALITY, QUALITY);
    tj3Set(m_handle.get(), TJPARAM_SUBSAMP, SUBSAMPLING);
    // m_jpeg fits the largest JPEG of a frame, so it is written in place
    tj3Set(m_handle.get(), TJPARAM_NOREALLOC, 1);
}

std::span<const uint8_t> JpegEncoder::encode(const uint8_t* pixels)
{
    unsigned char* jpeg = m_jpeg.data();
    size_t size = m_jpeg.size();
    if (tj3Compress8(m_handle.get(), pixels, static_cast<int>(m_layout.width), static_cast<int>(m_layout.bytesPerRow), static_cast<int>(m_layout.height), m_pixelFormat, &jpeg, &size) != 0) {
        return {};
    }
    return { m_jpeg.data(), size };
}

JpegDecoder::JpegDecoder(const FrameLayout& layout)
    : m_layout(layout)
    , m_pixelFormat(pixelFormat(layout.format))
    , m_handle(tj3Init(TJINIT_DECOMPRESS), tj3Destroy)
{
}

bool JpegDecoder::decode(const uint8_t* bytes, size_t size, uint8_t* pixels)
{
    void* handle = m_handle.get();
    if (tj3DecompressHeader(handle, bytes, size) != 0 || tj3Get(handle, TJPARAM_JPEGWIDTH) != static_cast<int>(m_layout.width)
        || tj3Get(handle, TJPARAM_JPEGHEIGHT) != static_cast<int>(m_layout.height)) {
        return false;
    }
    return tj3Decompress8(handle, bytes, size, pixels, static_cast<int>(m_layout.bytesPerRow), m_pixelFormat) == 0;
}

} // namespace gfx::backend::remote::codec
