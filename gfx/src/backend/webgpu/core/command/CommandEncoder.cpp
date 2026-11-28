#include "../command/CommandEncoder.h"

#include "../render/RenderPass.h"
#include "../resource/Buffer.h"
#include "../resource/Texture.h"
#include "../system/Device.h"
#include "../util/Blit.h"
#include "../util/Utils.h"

#include <algorithm>
#include <stdexcept>

namespace gfx::backend::webgpu::core {

namespace {

    WGPUCommandEncoder createEncoder(WGPUDevice device, const char* label = nullptr)
    {
        WGPUCommandEncoderDescriptor desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        if (label) {
            desc.label = toStringView(label);
        }

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &desc);
        if (!encoder) {
            throw std::runtime_error("Failed to create WebGPU CommandEncoder");
        }
        return encoder;
    }

    void destroyEncoder(WGPUCommandEncoder& encoder)
    {
        if (encoder) {
            wgpuCommandEncoderRelease(encoder);
            encoder = nullptr;
        }
    }

    WGPURenderBundleEncoder createBundleEncoder(WGPUDevice device, const RenderPassCreateInfo& passInfo)
    {
        std::vector<WGPUTextureFormat> colorFormats;
        for (const auto& colorAtt : passInfo.colorAttachments) {
            colorFormats.push_back(colorAtt.format);
        }

        const WGPUTextureFormat depthStencilFormat = passInfo.depthStencilAttachment.has_value()
            ? passInfo.depthStencilAttachment->format
            : WGPUTextureFormat_Undefined;

        WGPURenderBundleEncoderDescriptor desc = WGPU_RENDER_BUNDLE_ENCODER_DESCRIPTOR_INIT;
        desc.colorFormats = colorFormats.data();
        desc.colorFormatCount = static_cast<uint32_t>(colorFormats.size());
        desc.depthStencilFormat = depthStencilFormat;
        desc.sampleCount = passInfo.sampleCount;

        WGPURenderBundleEncoder encoder = wgpuDeviceCreateRenderBundleEncoder(device, &desc);
        if (!encoder) {
            throw std::runtime_error("Failed to create WebGPU render bundle encoder");
        }
        return encoder;
    }

    void destroyBundleEncoder(WGPURenderBundleEncoder& encoder)
    {
        if (encoder) {
            wgpuRenderBundleEncoderRelease(encoder);
            encoder = nullptr;
        }
    }

    struct CopyLevelRegion {
        WGPUOrigin3D origin;
        WGPUExtent3D extent;
    };

    // One level copies the given region; several copy whole levels (extent.depthOrArrayLayers stays the layer count),
    // in whole blocks as WebGPU requires, so a level smaller than a block is copied as one block
    CopyLevelRegion getCopyLevelRegion(Texture* texture, const WGPUOrigin3D& origin, const WGPUExtent3D& extent, uint32_t mipLevel, uint32_t mipLevelCount)
    {
        if (mipLevelCount == 1) {
            return { origin, extent };
        }
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        getWGPUFormatBlockDimensions(texture->getFormat(), &blockWidth, &blockHeight);
        const auto levelSize = [mipLevel](uint32_t size, uint32_t block) { return (std::max(size >> mipLevel, 1u) + block - 1) / block * block; };
        const WGPUExtent3D size = texture->getSize();
        const bool is3D = texture->getDimension() == WGPUTextureDimension_3D;
        return {
            { 0, 0, 0 },
            { levelSize(size.width, blockWidth), levelSize(size.height, blockHeight), is3D ? levelSize(size.depthOrArrayLayers, 1) : extent.depthOrArrayLayers },
        };
    }

    // bytesPerRow = 0 rounds the packed row up to a multiple of 256, as WebGPU requires
    WGPUTexelCopyBufferLayout getBufferCopyLayout(uint64_t offset, uint32_t bytesPerRow, uint32_t rowsPerImage, WGPUTextureFormat format, WGPUTextureAspect aspect, const WGPUExtent3D& extent)
    {
        uint32_t blockHeight = 1;
        getWGPUFormatBlockDimensions(format, nullptr, &blockHeight);
        WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        layout.offset = offset;
        layout.bytesPerRow = bytesPerRow != 0 ? bytesPerRow : (getPackedBytesPerRow(format, aspect, extent.width) + 255) / 256 * 256;
        layout.rowsPerImage = rowsPerImage != 0 ? rowsPerImage : (extent.height + blockHeight - 1) / blockHeight; // rows of blocks for compressed formats
        return layout;
    }

    uint64_t getBufferCopySize(const WGPUTexelCopyBufferLayout& layout, const WGPUExtent3D& extent)
    {
        return uint64_t{ layout.bytesPerRow } * layout.rowsPerImage * extent.depthOrArrayLayers;
    }

    // For 1D/2D textures origin.z selects the array layer; for 3D textures it is the depth slice
    WGPUTexelCopyTextureInfo getTextureCopyInfo(Texture* texture, uint32_t mipLevel, const WGPUOrigin3D& origin, uint32_t arrayLayer, WGPUTextureAspect aspect)
    {
        WGPUTexelCopyTextureInfo info = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        info.texture = texture->handle();
        info.mipLevel = mipLevel;
        info.origin = origin;
        if (texture->getDimension() != WGPUTextureDimension_3D) {
            info.origin.z = arrayLayer;
        }
        info.aspect = aspect;
        return info;
    }

} // anonymous namespace

CommandEncoder::CommandEncoder(Device* device, const CommandEncoderCreateInfo& createInfo)
    : m_device(device)
    , m_isBundleEncoder(false)
    , m_encoder(createEncoder(device->handle(), createInfo.label))
{
}

CommandEncoder::CommandEncoder(Device* device)
    : m_device(device)
    , m_isBundleEncoder(true)
{
}

CommandEncoder::~CommandEncoder()
{
    if (m_renderBundle) {
        wgpuRenderBundleRelease(m_renderBundle);
    }
    destroyBundleEncoder(m_bundleEncoder);
    if (m_commandBuffer) {
        wgpuCommandBufferRelease(m_commandBuffer);
    }
    destroyEncoder(m_encoder);
}

WGPUCommandEncoder CommandEncoder::handle() const
{
    return m_encoder;
}

WGPUCommandBuffer CommandEncoder::commandBuffer() const
{
    return m_commandBuffer;
}

Device* CommandEncoder::getDevice() const
{
    return m_device;
}

bool CommandEncoder::isBundleEncoder() const
{
    return m_isBundleEncoder;
}

void CommandEncoder::beginBundle(RenderPass* renderPass)
{
    destroyBundleEncoder(m_bundleEncoder);
    if (m_renderBundle) {
        wgpuRenderBundleRelease(m_renderBundle);
        m_renderBundle = nullptr;
    }

    m_bundleEncoder = createBundleEncoder(m_device->handle(), renderPass->getCreateInfo());
}

void CommandEncoder::end()
{
    if (m_isBundleEncoder) {
        if (!m_bundleEncoder) {
            return;
        }
        WGPURenderBundleDescriptor bundleDesc = WGPU_RENDER_BUNDLE_DESCRIPTOR_INIT;
        m_renderBundle = wgpuRenderBundleEncoderFinish(m_bundleEncoder, &bundleDesc);
        destroyBundleEncoder(m_bundleEncoder);
    } else {
        if (!m_encoder) {
            return;
        }
        WGPUCommandBufferDescriptor cmdDesc = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
        m_commandBuffer = wgpuCommandEncoderFinish(m_encoder, &cmdDesc);
        destroyEncoder(m_encoder);
    }
}

WGPURenderBundleEncoder CommandEncoder::getBundleEncoder() const
{
    return m_bundleEncoder;
}

WGPURenderBundle CommandEncoder::getRenderBundle() const
{
    return m_renderBundle;
}

void CommandEncoder::begin()
{
    if (m_encoder) {
        return; // Already have an active encoder
    }

    // Release previous command buffer if any
    if (m_commandBuffer) {
        wgpuCommandBufferRelease(m_commandBuffer);
        m_commandBuffer = nullptr;
    }

    m_encoder = createEncoder(m_device->handle());
}

void CommandEncoder::reset()
{
    // Release old state
    if (m_commandBuffer) {
        wgpuCommandBufferRelease(m_commandBuffer);
        m_commandBuffer = nullptr;
    }
    destroyEncoder(m_encoder);

    m_encoder = createEncoder(m_device->handle());
}

// Copy operations
void CommandEncoder::copyBufferToBuffer(Buffer* source, uint64_t sourceOffset, Buffer* destination, uint64_t destinationOffset, uint64_t size)
{
    const uint64_t copySize = (size == WGPU_WHOLE_SIZE) ? (source->getSize() - sourceOffset) : size;
    wgpuCommandEncoderCopyBufferToBuffer(m_encoder, source->handle(), sourceOffset, destination->handle(), destinationOffset, copySize);
}

void CommandEncoder::copyBufferToTexture(Buffer* source, uint64_t sourceOffset, Texture* destination, const WGPUOrigin3D& origin, const WGPUExtent3D& extent, uint32_t mipLevel, uint32_t mipLevelCount, uint32_t arrayLayer, uint32_t bytesPerRow, uint32_t rowsPerImage, WGPUTextureAspect aspect)
{
    for (uint32_t level = 0; level < mipLevelCount; ++level) {
        const CopyLevelRegion region = getCopyLevelRegion(destination, origin, extent, mipLevel + level, mipLevelCount);

        WGPUTexelCopyBufferInfo sourceInfo = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        sourceInfo.buffer = source->handle();
        sourceInfo.layout = getBufferCopyLayout(sourceOffset, bytesPerRow, rowsPerImage, destination->getFormat(), aspect, region.extent);
        const WGPUTexelCopyTextureInfo destInfo = getTextureCopyInfo(destination, mipLevel + level, region.origin, arrayLayer, aspect);

        wgpuCommandEncoderCopyBufferToTexture(m_encoder, &sourceInfo, &destInfo, &region.extent);
        sourceOffset += getBufferCopySize(sourceInfo.layout, region.extent);
    }
}

void CommandEncoder::copyTextureToBuffer(Texture* source, const WGPUOrigin3D& origin, uint32_t mipLevel, uint32_t mipLevelCount, uint32_t arrayLayer, Buffer* destination, uint64_t destinationOffset, const WGPUExtent3D& extent, uint32_t bytesPerRow, uint32_t rowsPerImage, WGPUTextureAspect aspect)
{
    for (uint32_t level = 0; level < mipLevelCount; ++level) {
        const CopyLevelRegion region = getCopyLevelRegion(source, origin, extent, mipLevel + level, mipLevelCount);

        const WGPUTexelCopyTextureInfo sourceInfo = getTextureCopyInfo(source, mipLevel + level, region.origin, arrayLayer, aspect);
        WGPUTexelCopyBufferInfo destInfo = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        destInfo.buffer = destination->handle();
        destInfo.layout = getBufferCopyLayout(destinationOffset, bytesPerRow, rowsPerImage, source->getFormat(), aspect, region.extent);

        wgpuCommandEncoderCopyTextureToBuffer(m_encoder, &sourceInfo, &destInfo, &region.extent);
        destinationOffset += getBufferCopySize(destInfo.layout, region.extent);
    }
}

void CommandEncoder::copyTextureToTexture(Texture* source, const WGPUOrigin3D& sourceOrigin, uint32_t sourceMipLevel, uint32_t sourceArrayLayer, Texture* destination, const WGPUOrigin3D& destinationOrigin, uint32_t destinationMipLevel, uint32_t destinationArrayLayer, const WGPUExtent3D& extent, uint32_t mipLevelCount)
{
    for (uint32_t level = 0; level < mipLevelCount; ++level) {
        const CopyLevelRegion sourceRegion = getCopyLevelRegion(source, sourceOrigin, extent, sourceMipLevel + level, mipLevelCount);
        const CopyLevelRegion destinationRegion = getCopyLevelRegion(destination, destinationOrigin, extent, destinationMipLevel + level, mipLevelCount);

        const WGPUTexelCopyTextureInfo sourceInfo = getTextureCopyInfo(source, sourceMipLevel + level, sourceRegion.origin, sourceArrayLayer, WGPUTextureAspect_All);
        const WGPUTexelCopyTextureInfo destInfo = getTextureCopyInfo(destination, destinationMipLevel + level, destinationRegion.origin, destinationArrayLayer, WGPUTextureAspect_All);

        wgpuCommandEncoderCopyTextureToTexture(m_encoder, &sourceInfo, &destInfo, &sourceRegion.extent);
    }
}

void CommandEncoder::blitTextureToTexture(Texture* source, const WGPUOrigin3D& sourceOrigin, const WGPUExtent3D& sourceExtent, uint32_t sourceMipLevel, uint32_t sourceArrayLayer, Texture* destination, const WGPUOrigin3D& destinationOrigin, const WGPUExtent3D& destinationExtent, uint32_t destinationMipLevel, uint32_t destinationArrayLayer, WGPUFilterMode filter)
{
    // Get the Blit helper from the device
    Blit* blit = m_device->getBlit();

    WGPUOrigin3D srcOrigin = sourceOrigin;
    WGPUOrigin3D dstOrigin = destinationOrigin;
    if (source->getDimension() != WGPUTextureDimension_3D) {
        srcOrigin.z = sourceArrayLayer;
        dstOrigin.z = destinationArrayLayer;
    }

    blit->execute(m_encoder,
        source->handle(), srcOrigin, sourceExtent, sourceMipLevel,
        destination->handle(), dstOrigin, destinationExtent, destinationMipLevel,
        filter);
}

void CommandEncoder::writeTimestamp(WGPUQuerySet querySet, uint32_t queryIndex)
{
    wgpuCommandEncoderWriteTimestamp(m_encoder, querySet, queryIndex);
}

void CommandEncoder::resetQuerySet(WGPUQuerySet querySet, uint32_t firstQuery, uint32_t queryCount)
{
    // WebGPU handles query reset implicitly - no-op
    (void)querySet;
    (void)firstQuery;
    (void)queryCount;
}

void CommandEncoder::resolveQuerySet(WGPUQuerySet querySet, uint32_t firstQuery, uint32_t queryCount, WGPUBuffer buffer, uint64_t destinationOffset)
{
    wgpuCommandEncoderResolveQuerySet(m_encoder, querySet, firstQuery, queryCount, buffer, destinationOffset);
}

} // namespace gfx::backend::webgpu::core