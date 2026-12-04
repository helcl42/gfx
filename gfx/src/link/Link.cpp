#include "link/Link.h"

#include "util/Utils.h"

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

    GfxResult describeTexture(const Region& region, std::optional<GfxTextureInfo>& outInfo)
    {
        const auto* texture = std::get_if<TextureRegion>(&region);
        if (!texture) {
            return GFX_RESULT_SUCCESS;
        }
        GfxTextureInfo info{};
        const GfxResult result = gfxTextureGetInfo(texture->texture, &info);
        outInfo = info;
        return result;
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
        GfxResult result = makePlan(descriptor.copy, outInfo.plan);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        result = describeTexture(outInfo.plan.read, outInfo.sourceTexture);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        return describeTexture(outInfo.plan.write, outInfo.destinationTexture);
    }

    bool sameShape(const GfxTextureInfo& a, const GfxTextureInfo& b)
    {
        return a.type == b.type && a.format == b.format && a.size.width == b.size.width && a.size.height == b.size.height && a.size.depth == b.size.depth
            && a.arrayLayerCount == b.arrayLayerCount && a.mipLevelCount == b.mipLevelCount && a.sampleCount == b.sampleCount;
    }

    // The same region of the resource a transfer names: a buffer the range fits in, or a texture of the same shape
    template <typename Named>
    GfxResult retarget(const Named& named, const std::optional<GfxTextureInfo>& shape, Region& region)
    {
        if (auto* texture = std::get_if<TextureRegion>(&region)) {
            GfxTextureInfo info{};
            if (named.buffer || !named.texture || gfxTextureGetInfo(named.texture, &info) != GFX_RESULT_SUCCESS || !sameShape(info, *shape)) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            texture->texture = named.texture;
            return GFX_RESULT_SUCCESS;
        }
        auto& buffer = std::get<BufferRegion>(region);
        GfxBufferInfo info{};
        if (named.texture || !named.buffer || gfxBufferGetInfo(named.buffer, &info) != GFX_RESULT_SUCCESS || buffer.offset + buffer.size > info.size) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        buffer.buffer = named.buffer;
        return GFX_RESULT_SUCCESS;
    }

} // namespace

Link::Link(const LinkInfo& info)
    : m_read(info.plan.read)
    , m_write(info.plan.write)
    , m_sourceTexture(info.sourceTexture)
    , m_destinationTexture(info.destinationTexture)
{
}

GfxResult Link::transfer(const GfxDeviceLinkTransferDescriptor& descriptor)
{
    Transfer transfer{ m_read, m_write,
        { descriptor.waitSemaphores, descriptor.waitValues, descriptor.waitSemaphoreCount },
        { descriptor.destinationWaitSemaphores, descriptor.destinationWaitValues, descriptor.destinationWaitSemaphoreCount },
        { descriptor.signalSemaphores, descriptor.signalValues, descriptor.signalSemaphoreCount }, descriptor.signalFence };
    if (const GfxDeviceLinkSourceDescriptor* source = gfx::util::findDeviceLinkSource(&descriptor)) {
        const GfxResult result = retarget(*source, m_sourceTexture, transfer.read);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
    }
    if (const GfxDeviceLinkDestinationDescriptor* destination = gfx::util::findDeviceLinkDestination(&descriptor)) {
        const GfxResult result = retarget(*destination, m_destinationTexture, transfer.write);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
    }
    return run(transfer);
}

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
