#include "FrameCodec.h"

#include "DeltaLz4.h"

#include "util/Utils.h"

#include <cstring>

namespace gfx::backend::remote::codec {

namespace {

    struct NamedEncoding {
        const char* name;
        FrameEncoding encoding;
    };

    constexpr NamedEncoding ENCODINGS[] = {
        { "delta-lz4", FrameEncoding::DeltaLz4 },
    };

} // namespace

uint32_t frameBytesPerRow(uint32_t width, GfxFormat format)
{
    return static_cast<uint32_t>(util::alignUp(uint64_t{ width } * gfxGetFormatBytesPerPixel(format), 256));
}

std::unique_ptr<FrameEncoder> createFrameEncoder(FrameEncoding encoding, const FrameLayout& layout)
{
    switch (encoding) {
    case FrameEncoding::DeltaLz4:
        return std::make_unique<DeltaLz4Encoder>(layout);
    }
    return nullptr;
}

std::unique_ptr<FrameDecoder> createFrameDecoder(FrameEncoding encoding, const FrameLayout& layout)
{
    switch (encoding) {
    case FrameEncoding::DeltaLz4:
        return std::make_unique<DeltaLz4Decoder>(layout);
    }
    return nullptr;
}

bool parseFrameEncoding(const char* name, FrameEncoding& encoding)
{
    if (!name || !*name) {
        encoding = FrameEncoding::DeltaLz4;
        return true;
    }
    for (const NamedEncoding& named : ENCODINGS) {
        if (std::strcmp(named.name, name) == 0) {
            encoding = named.encoding;
            return true;
        }
    }
    return false;
}

} // namespace gfx::backend::remote::codec
