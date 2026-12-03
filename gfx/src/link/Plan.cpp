#include "link/Plan.h"

#include "util/Utils.h"

namespace gfx::link {

namespace {

    // Buffer copies move whole 4-byte words
    GfxResult validateBufferBytes(uint64_t size)
    {
        return size != 0 && size % 4 == 0 ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    uint64_t textureCopySize(const GfxTextureInfo& info, GfxTextureAspect aspect, const GfxExtent3D& extent, uint32_t mipLevelCount, uint32_t bytesPerRow, uint32_t rowsPerImage)
    {
        return gfx::util::getCopyBufferSize(info.format, aspect, info.type == GFX_TEXTURE_TYPE_3D, extent, mipLevelCount, bytesPerRow, rowsPerImage);
    }

    // Whole texels only: no block-compressed format, no single aspect of a depth-stencil one
    Image textureImage(GfxFormat format, GfxTextureAspect aspect, const GfxExtent3D& extent, uint32_t mipLevelCount, uint32_t bytesPerRow)
    {
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        gfx::util::getFormatBlockDimensions(format, &blockWidth, &blockHeight);
        if (mipLevelCount != 1 || extent.depth != 1 || aspect != GFX_TEXTURE_ASPECT_ALL || blockWidth != 1 || blockHeight != 1) {
            return Image{};
        }
        return { extent.width, extent.height, static_cast<uint32_t>(gfx::util::getCopyRowPitch(format, aspect, extent.width, bytesPerRow)), format };
    }

} // namespace

GfxResult makePlan(const GfxCopyBufferToBufferDescriptor& copy, Plan& outPlan)
{
    if (!copy.source || !copy.destination) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    uint64_t size = copy.size;
    if (size == GFX_WHOLE_SIZE) {
        GfxBufferInfo info{};
        const GfxResult result = gfxBufferGetInfo(copy.source, &info);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        if (copy.sourceOffset > info.size) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        size = info.size - copy.sourceOffset;
    }
    const GfxResult result = validateBufferBytes(size);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const BufferRegion read{ copy.source, copy.sourceOffset, size };
    const BufferRegion write{ copy.destination, copy.destinationOffset, size };
    outPlan = { size, read, write, Image{} };
    return GFX_RESULT_SUCCESS;
}

GfxResult makePlan(const GfxCopyBufferToTextureDescriptor& copy, Plan& outPlan)
{
    if (!copy.source || !copy.destination) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxTextureInfo info{};
    GfxResult result = gfxTextureGetInfo(copy.destination, &info);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const uint64_t size = textureCopySize(info, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow, copy.rowsPerImage);
    result = validateBufferBytes(size);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const BufferRegion read{ copy.source, copy.sourceOffset, size };
    const TextureRegion write{ copy.destination, copy.origin, copy.extent, copy.mipLevel, copy.mipLevelCount, copy.arrayLayer, copy.aspect, copy.finalLayout, copy.bytesPerRow, copy.rowsPerImage };
    outPlan = { size, read, write, textureImage(info.format, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow) };
    return GFX_RESULT_SUCCESS;
}

GfxResult makePlan(const GfxCopyTextureToBufferDescriptor& copy, Plan& outPlan)
{
    if (!copy.source || !copy.destination) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxTextureInfo info{};
    GfxResult result = gfxTextureGetInfo(copy.source, &info);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const uint64_t size = textureCopySize(info, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow, copy.rowsPerImage);
    result = validateBufferBytes(size);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const TextureRegion read{ copy.source, copy.origin, copy.extent, copy.mipLevel, copy.mipLevelCount, copy.arrayLayer, copy.aspect, copy.finalLayout, copy.bytesPerRow, copy.rowsPerImage };
    const BufferRegion write{ copy.destination, copy.destinationOffset, size };
    outPlan = { size, read, write, textureImage(info.format, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow) };
    return GFX_RESULT_SUCCESS;
}

// Staged in the default buffer layout (bytesPerRow = 0, rowsPerImage = 0)
GfxResult makePlan(const GfxCopyTextureToTextureDescriptor& copy, Plan& outPlan)
{
    if (!copy.source || !copy.destination) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxTextureInfo source{};
    GfxTextureInfo destination{};
    GfxResult result = gfxTextureGetInfo(copy.source, &source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxTextureGetInfo(copy.destination, &destination);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    if (source.format != destination.format || copy.mipLevelCount == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Buffer copies take no multisampled textures and few depth formats
    if (source.sampleCount != GFX_SAMPLE_COUNT_1 || destination.sampleCount != GFX_SAMPLE_COUNT_1
        || !gfx::util::canCopyAspectToBuffer(source.format, GFX_TEXTURE_ASPECT_ALL) || !gfx::util::canCopyAspectFromBuffer(source.format, GFX_TEXTURE_ASPECT_ALL)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    const uint64_t size = textureCopySize(source, GFX_TEXTURE_ASPECT_ALL, copy.extent, copy.mipLevelCount, 0, 0);
    if (size == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    const TextureRegion read{ copy.source, copy.sourceOrigin, copy.extent, copy.sourceMipLevel, copy.mipLevelCount, copy.sourceArrayLayer, GFX_TEXTURE_ASPECT_ALL, copy.sourceFinalLayout, 0, 0 };
    const TextureRegion write{ copy.destination, copy.destinationOrigin, copy.extent, copy.destinationMipLevel, copy.mipLevelCount, copy.destinationArrayLayer, GFX_TEXTURE_ASPECT_ALL, copy.destinationFinalLayout, 0, 0 };
    outPlan = { size, read, write, textureImage(source.format, GFX_TEXTURE_ASPECT_ALL, copy.extent, copy.mipLevelCount, 0) };
    return GFX_RESULT_SUCCESS;
}

GfxResult recordRead(GfxCommandEncoder encoder, const Region& region, GfxBuffer staging)
{
    if (const auto* bufferRegion = std::get_if<BufferRegion>(&region)) {
        const GfxCopyBufferToBufferDescriptor copy{ bufferRegion->buffer, bufferRegion->offset, staging, 0, bufferRegion->size };
        return gfxCommandEncoderCopyBufferToBuffer(encoder, &copy);
    }
    const auto& textureRegion = std::get<TextureRegion>(region);
    GfxCopyTextureToBufferDescriptor copy{};
    copy.source = textureRegion.texture;
    copy.destination = staging;
    copy.origin = textureRegion.origin;
    copy.extent = textureRegion.extent;
    copy.mipLevel = textureRegion.mipLevel;
    copy.mipLevelCount = textureRegion.mipLevelCount;
    copy.arrayLayer = textureRegion.arrayLayer;
    copy.aspect = textureRegion.aspect;
    copy.finalLayout = textureRegion.finalLayout;
    copy.bytesPerRow = textureRegion.bytesPerRow;
    copy.rowsPerImage = textureRegion.rowsPerImage;
    return gfxCommandEncoderCopyTextureToBuffer(encoder, &copy);
}

GfxResult recordWrite(GfxCommandEncoder encoder, const Region& region, GfxBuffer staging)
{
    if (const auto* bufferRegion = std::get_if<BufferRegion>(&region)) {
        const GfxCopyBufferToBufferDescriptor copy{ staging, 0, bufferRegion->buffer, bufferRegion->offset, bufferRegion->size };
        return gfxCommandEncoderCopyBufferToBuffer(encoder, &copy);
    }
    const auto& textureRegion = std::get<TextureRegion>(region);
    GfxCopyBufferToTextureDescriptor copy{};
    copy.source = staging;
    copy.destination = textureRegion.texture;
    copy.origin = textureRegion.origin;
    copy.extent = textureRegion.extent;
    copy.mipLevel = textureRegion.mipLevel;
    copy.mipLevelCount = textureRegion.mipLevelCount;
    copy.arrayLayer = textureRegion.arrayLayer;
    copy.aspect = textureRegion.aspect;
    copy.finalLayout = textureRegion.finalLayout;
    copy.bytesPerRow = textureRegion.bytesPerRow;
    copy.rowsPerImage = textureRegion.rowsPerImage;
    return gfxCommandEncoderCopyBufferToTexture(encoder, &copy);
}

} // namespace gfx::link
