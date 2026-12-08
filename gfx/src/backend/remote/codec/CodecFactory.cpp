#include "CodecFactory.h"

#include "raw/Raw.h"
#ifdef GFX_REMOTE_LZ4
#include "deltalz4/DeltaLz4.h"
#endif
#ifdef GFX_REMOTE_JPEG
#include "jpeg/Jpeg.h"
#ifdef GFX_HAS_EMSCRIPTEN
#include "jpeg/BrowserJpeg.h"
#endif
#endif

namespace gfx::backend::remote::codec {

std::unique_ptr<IEncoder> createEncoder(Encoding encoding, const Layout& layout)
{
    switch (encoding) {
    case Encoding::Raw:
        return std::make_unique<raw::Encoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case Encoding::DeltaLz4:
        return std::make_unique<deltalz4::Encoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case Encoding::Jpeg:
        return jpeg::isImage(layout) ? std::make_unique<jpeg::Encoder>(layout) : nullptr;
#endif
    default:
        return nullptr;
    }
}

std::unique_ptr<IDecoder> createDecoder(Encoding encoding, const Layout& layout)
{
    switch (encoding) {
    case Encoding::Raw:
        return std::make_unique<raw::Decoder>(layout);
#ifdef GFX_REMOTE_LZ4
    case Encoding::DeltaLz4:
        return std::make_unique<deltalz4::Decoder>(layout);
#endif
#ifdef GFX_REMOTE_JPEG
    case Encoding::Jpeg:
        if (!jpeg::isImage(layout)) {
            return nullptr;
        }
#ifdef GFX_HAS_EMSCRIPTEN
        if (jpeg::browserDecodes()) {
            return std::make_unique<jpeg::BrowserDecoder>(layout);
        }
#endif
        return std::make_unique<jpeg::Decoder>(layout);
#endif
    default:
        return nullptr;
    }
}

} // namespace gfx::backend::remote::codec
