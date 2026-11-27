#include "FrameCodec.h"

#include "util/Utils.h"

#include <lz4.h>

#include <cstring>
#include <vector>

namespace gfx::backend::remote {

namespace {

    struct NamedEncoding {
        const char* name;
        FrameEncoding encoding;
    };

    constexpr NamedEncoding ENCODINGS[] = {
        { "delta-lz4", FrameEncoding::DeltaLz4 },
    };

    size_t frameSize(const FrameLayout& layout)
    {
        return size_t{ layout.bytesPerRow } * layout.height;
    }

    class DeltaLz4Encoder : public FrameEncoder {
    public:
        explicit DeltaLz4Encoder(size_t size)
            : m_previous(size)
            , m_delta(size)
            , m_packed(static_cast<size_t>(LZ4_compressBound(static_cast<int>(size))))
        {
        }

        std::span<const uint8_t> encode(const uint8_t* pixels) override
        {
            for (size_t i = 0; i < m_delta.size(); ++i) {
                m_delta[i] = pixels[i] ^ m_previous[i];
            }
            std::memcpy(m_previous.data(), pixels, m_previous.size());
            const int packedSize = LZ4_compress_default(reinterpret_cast<const char*>(m_delta.data()), reinterpret_cast<char*>(m_packed.data()), static_cast<int>(m_delta.size()), static_cast<int>(m_packed.size()));
            return { m_packed.data(), static_cast<size_t>(packedSize > 0 ? packedSize : 0) };
        }

    private:
        std::vector<uint8_t> m_previous;
        std::vector<uint8_t> m_delta;
        std::vector<uint8_t> m_packed;
    };

    class DeltaLz4Decoder : public FrameDecoder {
    public:
        explicit DeltaLz4Decoder(size_t size)
            : m_delta(size)
        {
        }

        bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) override
        {
            const int unpacked = LZ4_decompress_safe(reinterpret_cast<const char*>(bytes), reinterpret_cast<char*>(m_delta.data()), static_cast<int>(size), static_cast<int>(m_delta.size()));
            if (unpacked != static_cast<int>(m_delta.size())) {
                return false;
            }
            for (size_t i = 0; i < m_delta.size(); ++i) {
                pixels[i] ^= m_delta[i];
            }
            return true;
        }

    private:
        std::vector<uint8_t> m_delta;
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
        return std::make_unique<DeltaLz4Encoder>(frameSize(layout));
    }
    return nullptr;
}

std::unique_ptr<FrameDecoder> createFrameDecoder(FrameEncoding encoding, const FrameLayout& layout)
{
    switch (encoding) {
    case FrameEncoding::DeltaLz4:
        return std::make_unique<DeltaLz4Decoder>(frameSize(layout));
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

} // namespace gfx::backend::remote
