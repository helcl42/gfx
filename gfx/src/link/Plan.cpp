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
    outPlan = {
        size,
        GfxCopyBufferToBufferDescriptor{ copy.source, copy.sourceOffset, nullptr, 0, size },
        GfxCopyBufferToBufferDescriptor{ nullptr, 0, copy.destination, copy.destinationOffset, size },
        Image{},
    };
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
    GfxCopyBufferToTextureDescriptor fromStaging = copy;
    fromStaging.source = nullptr;
    fromStaging.sourceOffset = 0;
    outPlan = { size, GfxCopyBufferToBufferDescriptor{ copy.source, copy.sourceOffset, nullptr, 0, size }, fromStaging,
        textureImage(info.format, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow) };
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
    GfxCopyTextureToBufferDescriptor toStaging = copy;
    toStaging.destination = nullptr;
    toStaging.destinationOffset = 0;
    outPlan = { size, toStaging, GfxCopyBufferToBufferDescriptor{ nullptr, 0, copy.destination, copy.destinationOffset, size },
        textureImage(info.format, copy.aspect, copy.extent, copy.mipLevelCount, copy.bytesPerRow) };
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

    GfxCopyTextureToBufferDescriptor toStaging{};
    toStaging.source = copy.source;
    toStaging.origin = copy.sourceOrigin;
    toStaging.mipLevel = copy.sourceMipLevel;
    toStaging.mipLevelCount = copy.mipLevelCount;
    toStaging.arrayLayer = copy.sourceArrayLayer;
    toStaging.aspect = GFX_TEXTURE_ASPECT_ALL;
    toStaging.extent = copy.extent;
    toStaging.finalLayout = copy.sourceFinalLayout;

    GfxCopyBufferToTextureDescriptor fromStaging{};
    fromStaging.destination = copy.destination;
    fromStaging.origin = copy.destinationOrigin;
    fromStaging.extent = copy.extent;
    fromStaging.mipLevel = copy.destinationMipLevel;
    fromStaging.mipLevelCount = copy.mipLevelCount;
    fromStaging.arrayLayer = copy.destinationArrayLayer;
    fromStaging.aspect = GFX_TEXTURE_ASPECT_ALL;
    fromStaging.finalLayout = copy.destinationFinalLayout;

    const uint64_t size = textureCopySize(source, GFX_TEXTURE_ASPECT_ALL, copy.extent, copy.mipLevelCount, 0, 0);
    if (size == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    outPlan = { size, toStaging, fromStaging, textureImage(source.format, GFX_TEXTURE_ASPECT_ALL, copy.extent, copy.mipLevelCount, 0) };
    return GFX_RESULT_SUCCESS;
}

GfxResult record(GfxCommandEncoder encoder, const ReadStep& step, GfxBuffer staging)
{
    if (const auto* bufferCopy = std::get_if<GfxCopyBufferToBufferDescriptor>(&step)) {
        GfxCopyBufferToBufferDescriptor copy = *bufferCopy;
        copy.destination = staging;
        return gfxCommandEncoderCopyBufferToBuffer(encoder, &copy);
    }
    GfxCopyTextureToBufferDescriptor copy = std::get<GfxCopyTextureToBufferDescriptor>(step);
    copy.destination = staging;
    return gfxCommandEncoderCopyTextureToBuffer(encoder, &copy);
}

GfxResult record(GfxCommandEncoder encoder, const WriteStep& step, GfxBuffer staging)
{
    if (const auto* bufferCopy = std::get_if<GfxCopyBufferToBufferDescriptor>(&step)) {
        GfxCopyBufferToBufferDescriptor copy = *bufferCopy;
        copy.source = staging;
        return gfxCommandEncoderCopyBufferToBuffer(encoder, &copy);
    }
    GfxCopyBufferToTextureDescriptor copy = std::get<GfxCopyBufferToTextureDescriptor>(step);
    copy.source = staging;
    return gfxCommandEncoderCopyBufferToTexture(encoder, &copy);
}

} // namespace gfx::link
