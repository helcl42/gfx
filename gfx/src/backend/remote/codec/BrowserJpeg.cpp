#include "BrowserJpeg.h"

#include <emscripten/emscripten.h>

// An old copyTo ignores the format and keeps I420: 24 bytes here instead of RGBA's 64
EM_JS(int, canDecodeJpegInBrowser, (), {
    if (typeof ImageDecoder == "undefined" || typeof VideoFrame == "undefined") {
        return 0;
    }
    try {
        const frame = new VideoFrame(new Uint8Array(24), { format : "I420", codedWidth : 4, codedHeight : 4, timestamp : 0 });
        const size = frame.allocationSize({ format : "RGBA" });
        frame.close();
        return size == 64 ? 1 : 0;
    } catch (error) {
        return 0;
    }
});

// Rows bytesPerRow apart, without the last row's padding; 0 for bytes that do not decode to width by height
EM_ASYNC_JS(int, decodeJpegInBrowser, (const uint8_t* encoded, size_t size, uint8_t* data, uint32_t width, uint32_t height, uint32_t bytesPerRow, int bgra), {
    let decoder;
    let image;
    try {
        decoder = new ImageDecoder({ data : HEAPU8.slice(encoded, encoded + size), type : "image/jpeg" });
        image = (await decoder.decode()).image;
        if (image.displayWidth != width || image.displayHeight != height) {
            return 0;
        }
        if (!Module.jpegPixels || Module.jpegPixels.length != bytesPerRow * height) {
            Module.jpegPixels = new Uint8Array(bytesPerRow * height);
        }
        await image.copyTo(Module.jpegPixels, { format : bgra ? "BGRA" : "RGBA", layout : [ { offset : 0, stride : bytesPerRow } ] });
        HEAPU8.set(Module.jpegPixels.subarray(0, bytesPerRow * (height - 1) + width * 4), data);
        return 1;
    } catch (error) {
        return 0;
    } finally {
        if (image) {
            image.close();
        }
        if (decoder) {
            decoder.close();
        }
    }
});

namespace gfx::backend::remote::codec {

bool browserDecodesJpeg()
{
    return canDecodeJpegInBrowser() != 0;
}

BrowserJpegDecoder::BrowserJpegDecoder(const Layout& layout)
    : m_layout(layout)
    , m_bgra(layout.format == GFX_FORMAT_B8G8R8A8_UNORM || layout.format == GFX_FORMAT_B8G8R8A8_UNORM_SRGB)
    , m_bytes(layout.size)
{
}

std::span<const uint8_t> BrowserJpegDecoder::decode(std::span<const uint8_t> encoded)
{
    if (decodeJpegInBrowser(encoded.data(), encoded.size(), m_bytes.data(), m_layout.width, m_layout.height, m_layout.bytesPerRow, m_bgra) == 0) {
        return {};
    }
    return m_bytes;
}

} // namespace gfx::backend::remote::codec
