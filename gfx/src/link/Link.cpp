#include "link/Link.h"

namespace gfx::link {

namespace {

    constexpr uint32_t DEFAULT_TRANSFERS_IN_FLIGHT = 2;

    bool toImageEncoding(GfxBufferEncoding encoding, GfxImageEncoding& outEncoding)
    {
        switch (encoding) {
        case GFX_BUFFER_ENCODING_DEFAULT:
            outEncoding = GFX_IMAGE_ENCODING_DEFAULT;
            return true;
        case GFX_BUFFER_ENCODING_RAW:
            outEncoding = GFX_IMAGE_ENCODING_RAW;
            return true;
        case GFX_BUFFER_ENCODING_DELTA_LZ4:
            outEncoding = GFX_IMAGE_ENCODING_DELTA_LZ4;
            return true;
        default:
            return false;
        }
    }

    bool toImageEncoding(GfxImageEncoding encoding, GfxImageEncoding& outEncoding)
    {
        switch (encoding) {
        case GFX_IMAGE_ENCODING_DEFAULT:
        case GFX_IMAGE_ENCODING_RAW:
        case GFX_IMAGE_ENCODING_DELTA_LZ4:
        case GFX_IMAGE_ENCODING_JPEG:
            outEncoding = encoding;
            return true;
        default:
            return false;
        }
    }

    template <typename Descriptor>
    GfxResult describeLink(const Descriptor& descriptor, LinkInfo& outInfo)
    {
        if (!descriptor.sourceDevice || !descriptor.sourceQueue || !descriptor.destinationDevice || !descriptor.destinationQueue) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (!toImageEncoding(descriptor.encoding, outInfo.encoding)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        outInfo.source = { descriptor.sourceDevice, descriptor.sourceQueue };
        outInfo.destination = { descriptor.destinationDevice, descriptor.destinationQueue };
        outInfo.transfersInFlight = descriptor.transfersInFlight == 0 ? DEFAULT_TRANSFERS_IN_FLIGHT : descriptor.transfersInFlight;
        return makePlan(descriptor.copy, outInfo.plan);
    }

} // namespace

GfxResult describe(const GfxBufferToBufferLinkDescriptor& descriptor, LinkInfo& outInfo)
{
    return describeLink(descriptor, outInfo);
}

GfxResult describe(const GfxBufferToTextureLinkDescriptor& descriptor, LinkInfo& outInfo)
{
    return describeLink(descriptor, outInfo);
}

GfxResult describe(const GfxTextureToBufferLinkDescriptor& descriptor, LinkInfo& outInfo)
{
    return describeLink(descriptor, outInfo);
}

GfxResult describe(const GfxTextureToTextureLinkDescriptor& descriptor, LinkInfo& outInfo)
{
    return describeLink(descriptor, outInfo);
}

} // namespace gfx::link
