#include "link/Link.h"

namespace gfx::link {

namespace {

    constexpr uint32_t DEFAULT_TRANSFERS_IN_FLIGHT = 2;

    template <typename Descriptor>
    GfxResult describeLink(const Descriptor& descriptor, LinkInfo& outInfo)
    {
        if (!descriptor.sourceDevice || !descriptor.sourceQueue || !descriptor.destinationDevice || !descriptor.destinationQueue) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        switch (descriptor.encoding) {
        case GFX_LINK_ENCODING_DEFAULT:
        case GFX_LINK_ENCODING_RAW:
        case GFX_LINK_ENCODING_DELTA_LZ4:
        case GFX_LINK_ENCODING_JPEG:
            break;
        default:
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        outInfo.source = { descriptor.sourceDevice, descriptor.sourceQueue };
        outInfo.destination = { descriptor.destinationDevice, descriptor.destinationQueue };
        outInfo.encoding = descriptor.encoding;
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
