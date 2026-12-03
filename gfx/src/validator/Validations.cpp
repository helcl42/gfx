#include "Validations.h"

#include "common/Extensions.h"
#include "util/Utils.h"

#include <algorithm>
#include <cstdint>

namespace gfx::validator {

namespace {

    GfxResult validateAdapterDescriptor(const GfxAdapterDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_SUCCESS;
        }

        // With UNDEFINED preference the index picks the adapter; UINT32_MAX is the internal sentinel, never an index
        if (descriptor->preference == GFX_ADAPTER_PREFERENCE_UNDEFINED && descriptor->adapterIndex == UINT32_MAX) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateSwapchainDescriptor(const GfxSwapchainDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->surface) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->extent.width == 0 || descriptor->extent.height == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->imageCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->format == GFX_FORMAT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->usage == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->presentMode < GFX_PRESENT_MODE_IMMEDIATE || descriptor->presentMode > GFX_PRESENT_MODE_MAILBOX) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateDeviceDescriptor(const GfxDeviceDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_SUCCESS;
        }

        if (descriptor->queueRequests != nullptr && descriptor->queueRequestCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->queueRequests == nullptr && descriptor->queueRequestCount != 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->queueRequests != nullptr) {
            for (uint32_t i = 0; i < descriptor->queueRequestCount; ++i) {
                const GfxQueueRequest& request = descriptor->queueRequests[i];

                if (request.priority < 0.0f || request.priority > 1.0f) {
                    return GFX_RESULT_ERROR_INVALID_ARGUMENT;
                }
            }
        }

        if (descriptor->enabledExtensions != nullptr && descriptor->enabledExtensionCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->enabledExtensions == nullptr && descriptor->enabledExtensionCount != 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateBufferDescriptor(const GfxBufferDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->size == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->usage == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->memoryProperties == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        {
            constexpr uint32_t validFlags = GFX_MEMORY_PROPERTY_DEVICE_LOCAL | GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT | GFX_MEMORY_PROPERTY_HOST_CACHED;

            if (descriptor->memoryProperties & ~validFlags) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }

            if ((descriptor->memoryProperties & GFX_MEMORY_PROPERTY_HOST_COHERENT) && !(descriptor->memoryProperties & GFX_MEMORY_PROPERTY_HOST_VISIBLE)) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }

            if ((descriptor->memoryProperties & GFX_MEMORY_PROPERTY_HOST_CACHED) && !(descriptor->memoryProperties & GFX_MEMORY_PROPERTY_HOST_VISIBLE)) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }

        {
            const bool hasMapUsage = (descriptor->usage & (GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_MAP_WRITE)) != 0;
            const bool hasHostVisible = (descriptor->memoryProperties & GFX_MEMORY_PROPERTY_HOST_VISIBLE) != 0;

            if (hasMapUsage && !hasHostVisible) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateTextureDescriptor(const GfxTextureDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        switch (descriptor->type) {
        case GFX_TEXTURE_TYPE_1D:
            if (descriptor->size.width == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        case GFX_TEXTURE_TYPE_2D:
            if (descriptor->size.width == 0 || descriptor->size.height == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        case GFX_TEXTURE_TYPE_3D:
            if (descriptor->size.width == 0 || descriptor->size.height == 0 || descriptor->size.depth == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        default:
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->format == GFX_FORMAT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->usage == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->mipLevelCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->arrayLayerCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateBufferImportDescriptor(const GfxBufferImportDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->nativeHandle) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->size == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->usage == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateTextureImportDescriptor(const GfxTextureImportDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->nativeHandle) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        switch (descriptor->type) {
        case GFX_TEXTURE_TYPE_1D:
            if (descriptor->size.width == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        case GFX_TEXTURE_TYPE_2D:
            if (descriptor->size.width == 0 || descriptor->size.height == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        case GFX_TEXTURE_TYPE_3D:
            if (descriptor->size.width == 0 || descriptor->size.height == 0 || descriptor->size.depth == 0) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            break;
        default:
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->usage == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->mipLevelCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->arrayLayerCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateSamplerDescriptor(const GfxSamplerDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->magFilter < GFX_FILTER_MODE_NEAREST || descriptor->magFilter > GFX_FILTER_MODE_LINEAR) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->minFilter < GFX_FILTER_MODE_NEAREST || descriptor->minFilter > GFX_FILTER_MODE_LINEAR) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->mipmapFilter < GFX_FILTER_MODE_NEAREST || descriptor->mipmapFilter > GFX_FILTER_MODE_LINEAR) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->addressModeU < GFX_ADDRESS_MODE_REPEAT || descriptor->addressModeU > GFX_ADDRESS_MODE_CLAMP_TO_EDGE) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->addressModeV < GFX_ADDRESS_MODE_REPEAT || descriptor->addressModeV > GFX_ADDRESS_MODE_CLAMP_TO_EDGE) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->addressModeW < GFX_ADDRESS_MODE_REPEAT || descriptor->addressModeW > GFX_ADDRESS_MODE_CLAMP_TO_EDGE) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // WebGPU rule: anisotropic filtering requires linear filtering
        if (descriptor->maxAnisotropy > 1 && (descriptor->magFilter != GFX_FILTER_MODE_LINEAR || descriptor->minFilter != GFX_FILTER_MODE_LINEAR || descriptor->mipmapFilter != GFX_FILTER_MODE_LINEAR)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateShaderDescriptor(const GfxShaderDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->sourceType != GFX_SHADER_SOURCE_WGSL && descriptor->sourceType != GFX_SHADER_SOURCE_SPIRV) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->code || descriptor->codeSize == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // SPIR-V is made of 32-bit words
        if (descriptor->sourceType == GFX_SHADER_SOURCE_SPIRV && descriptor->codeSize % 4 != 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateTextureViewDescriptor(const GfxTextureViewDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->format == GFX_FORMAT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->mipLevelCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->arrayLayerCount == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateBindGroupLayoutDescriptor(const GfxBindGroupLayoutDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->entryCount > 0 && !descriptor->entries) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    bool hasBindGroupEntry(const GfxBindGroupDescriptor* descriptor, uint32_t binding, uint32_t arrayElement)
    {
        for (uint32_t i = 0; i < descriptor->entryCount; ++i) {
            if (descriptor->entries[i].binding == binding && descriptor->entries[i].arrayElement == arrayElement) {
                return true;
            }
        }
        return false;
    }

    GfxResult validateBindGroupDescriptor(const GfxBindGroupDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->layout) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->entryCount > 0 && !descriptor->entries) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateConstants(const GfxConstantEntry* constants, uint32_t constantCount)
    {
        if (constantCount == 0) {
            return GFX_RESULT_SUCCESS;
        }

        if (!constants) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        for (uint32_t i = 0; i < constantCount; ++i) {
            switch (constants[i].type) {
            case GFX_CONSTANT_TYPE_BOOL:
            case GFX_CONSTANT_TYPE_I32:
            case GFX_CONSTANT_TYPE_U32:
            case GFX_CONSTANT_TYPE_F32:
                break;
            default:
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }

            // Duplicate ids would make the applied value depend on entry order
            for (uint32_t j = i + 1; j < constantCount; ++j) {
                if (constants[j].id == constants[i].id) {
                    return GFX_RESULT_ERROR_INVALID_ARGUMENT;
                }
            }
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateRenderPipelineDescriptor(const GfxRenderPipelineDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->vertex) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->renderPass) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // A pipeline must write a color target or depth-stencil, as in WebGPU
        if ((!descriptor->fragment || descriptor->fragment->targetCount == 0) && !descriptor->depthStencil) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->fragment && descriptor->fragment->targetCount > 0 && !descriptor->fragment->targets) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        GfxResult constantsResult = validateConstants(descriptor->vertex->constants, descriptor->vertex->constantCount);
        if (constantsResult != GFX_RESULT_SUCCESS) {
            return constantsResult;
        }

        if (descriptor->fragment) {
            constantsResult = validateConstants(descriptor->fragment->constants, descriptor->fragment->constantCount);
            if (constantsResult != GFX_RESULT_SUCCESS) {
                return constantsResult;
            }
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateComputePipelineDescriptor(const GfxComputePipelineDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->compute || !descriptor->compute->module) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return validateConstants(descriptor->compute->constants, descriptor->compute->constantCount);
    }

    GfxResult validateRenderPassDescriptor(const GfxRenderPassDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->colorAttachmentCount > 0 && !descriptor->colorAttachments) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // A depth/stencil resolve goes from a multisampled attachment to a single-sampled one of the same format
        if (descriptor->depthStencilAttachment && descriptor->depthStencilAttachment->resolveTarget) {
            const GfxRenderPassDepthStencilAttachmentTarget& target = descriptor->depthStencilAttachment->target;
            const GfxRenderPassDepthStencilAttachmentTarget& resolveTarget = *descriptor->depthStencilAttachment->resolveTarget;
            if (target.sampleCount == GFX_SAMPLE_COUNT_1 || resolveTarget.sampleCount != GFX_SAMPLE_COUNT_1 || resolveTarget.format != target.format) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            if (resolveTarget.finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }

        // A texture cannot be left in the UNDEFINED layout
        for (uint32_t i = 0; i < descriptor->colorAttachmentCount; ++i) {
            const GfxRenderPassColorAttachment& attachment = descriptor->colorAttachments[i];
            if (attachment.target.finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED || (attachment.resolveTarget && attachment.resolveTarget->finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED)) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }
        if (descriptor->depthStencilAttachment && descriptor->depthStencilAttachment->target.finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateFramebufferDescriptor(const GfxFramebufferDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->renderPass) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->extent.width == 0 || descriptor->extent.height == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->colorAttachmentCount > 0 && !descriptor->colorAttachments) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // A depth/stencil resolve target needs the attachment it resolves
        if (descriptor->depthStencilAttachment.resolveTarget && !descriptor->depthStencilAttachment.view) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateRenderPassBeginDescriptor(const GfxRenderPassBeginDescriptor* descriptor, bool isBundle)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->renderPass) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        // A render bundle records without a framebuffer
        if (!isBundle && !descriptor->framebuffer) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->colorClearValueCount > 0 && !descriptor->colorClearValues) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateComputePassBeginDescriptor(const GfxComputePassBeginDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    // offset + size within limit, without overflowing
    bool fitsWithin(uint64_t offset, uint64_t size, uint64_t limit)
    {
        return size <= limit && offset <= limit - size;
    }

    GfxResult validateCopyBufferToBufferDescriptor(const Facts& facts, const GfxCopyBufferToBufferDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->source || !descriptor->destination) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        const uint64_t sourceSize = facts.bufferInfo(descriptor->source).size;
        // GFX_WHOLE_SIZE copies the rest of the source
        const uint64_t size = descriptor->size == GFX_WHOLE_SIZE ? sourceSize - std::min(descriptor->sourceOffset, sourceSize) : descriptor->size;
        if (size == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (!fitsWithin(descriptor->sourceOffset, size, sourceSize) || !fitsWithin(descriptor->destinationOffset, size, facts.bufferInfo(descriptor->destination).size)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    // Buffer<->texture copies take an aspect the format has, never both of depth-stencil, in rows of whole texels
    GfxResult validateCopyAspectAndRowPitch(GfxFormat format, GfxTextureAspect aspect, uint32_t bytesPerRow)
    {
        if (aspect == GFX_TEXTURE_ASPECT_ALL && gfx::util::hasDepth(format) && gfx::util::hasStencil(format)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        const uint32_t texelSize = gfx::util::getCopyTexelSize(format, aspect);
        if (texelSize == 0 || bytesPerRow % texelSize != 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        return GFX_RESULT_SUCCESS;
    }

    // Row pitches are multiples of 256 bytes (as in WebGPU); several levels each take the default layout
    GfxResult validateBufferCopyLayout(uint32_t bytesPerRow, uint32_t rowsPerImage, uint32_t mipLevelCount)
    {
        if (bytesPerRow % 256 != 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (mipLevelCount > 1 && (bytesPerRow != 0 || rowsPerImage != 0)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        return GFX_RESULT_SUCCESS;
    }

    // At least one existing level; several levels are copied whole, any array layers
    GfxResult validateCopyMipLevels(const GfxTextureInfo& info, uint32_t mipLevel, uint32_t mipLevelCount, const GfxOrigin3D& origin, const GfxExtent3D& extent)
    {
        if (mipLevelCount == 0 || mipLevel >= info.mipLevelCount || mipLevelCount > info.mipLevelCount - mipLevel) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (mipLevelCount == 1) {
            return GFX_RESULT_SUCCESS;
        }
        const bool is3D = info.type == GFX_TEXTURE_TYPE_3D;
        const bool wholeLevel = origin.x == 0 && origin.y == 0 && (!is3D || origin.z == 0)
            && extent.width == std::max(info.size.width >> mipLevel, 1u) && extent.height == std::max(info.size.height >> mipLevel, 1u)
            && (!is3D || extent.depth == std::max(info.size.depth >> mipLevel, 1u));
        return wholeLevel ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    // Inside the block-rounded mip level and the layers; extent.depth counts 3D slices from origin.z, else layers from arrayLayer
    bool isWithinTexture(const GfxTextureInfo& info, const GfxOrigin3D& origin, const GfxExtent3D& extent, uint32_t mipLevel, uint32_t arrayLayer)
    {
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        gfx::util::getFormatBlockDimensions(info.format, &blockWidth, &blockHeight);
        const auto levelSize = [mipLevel](uint32_t size, uint32_t block) { return (uint64_t{ std::max(size >> mipLevel, 1u) } + block - 1) / block * block; };
        if (!fitsWithin(origin.x, extent.width, levelSize(info.size.width, blockWidth)) || !fitsWithin(origin.y, extent.height, levelSize(info.size.height, blockHeight))) {
            return false;
        }
        if (info.type == GFX_TEXTURE_TYPE_3D) {
            return fitsWithin(origin.z, extent.depth, levelSize(info.size.depth, 1));
        }
        return fitsWithin(arrayLayer, extent.depth, info.arrayLayerCount);
    }

    uint64_t packedRowBytes(GfxFormat format, GfxTextureAspect aspect, uint32_t width)
    {
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        gfx::util::getFormatBlockDimensions(format, &blockWidth, &blockHeight);
        return (uint64_t{ width } + blockWidth - 1) / blockWidth * gfx::util::getCopyTexelSize(format, aspect);
    }

    // A row pitch, when given, holds a row and an image height an image
    bool layoutHoldsExtent(GfxFormat format, GfxTextureAspect aspect, const GfxExtent3D& extent, uint32_t bytesPerRow, uint32_t rowsPerImage)
    {
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        gfx::util::getFormatBlockDimensions(format, &blockWidth, &blockHeight);
        const uint64_t rows = (uint64_t{ extent.height } + blockHeight - 1) / blockHeight;
        return (bytesPerRow == 0 || bytesPerRow >= packedRowBytes(format, aspect, extent.width)) && (rowsPerImage == 0 || rowsPerImage >= rows);
    }

    GfxResult validateCopyBufferToTextureDescriptor(const Facts& facts, const GfxCopyBufferToTextureDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->source || !descriptor->destination) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->extent.width == 0 || descriptor->extent.height == 0 || descriptor->extent.depth == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        const GfxTextureInfo info = facts.textureInfo(descriptor->destination);
        GfxResult aspectResult = validateCopyAspectAndRowPitch(info.format, descriptor->aspect, descriptor->bytesPerRow);
        if (aspectResult != GFX_RESULT_SUCCESS) {
            return aspectResult;
        }
        if (!gfx::util::canCopyAspectFromBuffer(info.format, descriptor->aspect)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        GfxResult mipResult = validateCopyMipLevels(info, descriptor->mipLevel, descriptor->mipLevelCount, descriptor->origin, descriptor->extent);
        if (mipResult != GFX_RESULT_SUCCESS) {
            return mipResult;
        }
        GfxResult layoutResult = validateBufferCopyLayout(descriptor->bytesPerRow, descriptor->rowsPerImage, descriptor->mipLevelCount);
        if (layoutResult != GFX_RESULT_SUCCESS) {
            return layoutResult;
        }

        if (!isWithinTexture(info, descriptor->origin, descriptor->extent, descriptor->mipLevel, descriptor->arrayLayer)
            || !layoutHoldsExtent(info.format, descriptor->aspect, descriptor->extent, descriptor->bytesPerRow, descriptor->rowsPerImage)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        const uint64_t bytes = gfx::util::getCopyBufferSize(info.format, descriptor->aspect, info.type == GFX_TEXTURE_TYPE_3D, descriptor->extent, descriptor->mipLevelCount, descriptor->bytesPerRow, descriptor->rowsPerImage);
        return fitsWithin(descriptor->sourceOffset, bytes, facts.bufferInfo(descriptor->source).size) ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult validateCopyTextureToBufferDescriptor(const Facts& facts, const GfxCopyTextureToBufferDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->source || !descriptor->destination) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->extent.width == 0 || descriptor->extent.height == 0 || descriptor->extent.depth == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        const GfxTextureInfo info = facts.textureInfo(descriptor->source);
        GfxResult aspectResult = validateCopyAspectAndRowPitch(info.format, descriptor->aspect, descriptor->bytesPerRow);
        if (aspectResult != GFX_RESULT_SUCCESS) {
            return aspectResult;
        }
        if (!gfx::util::canCopyAspectToBuffer(info.format, descriptor->aspect)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        GfxResult mipResult = validateCopyMipLevels(info, descriptor->mipLevel, descriptor->mipLevelCount, descriptor->origin, descriptor->extent);
        if (mipResult != GFX_RESULT_SUCCESS) {
            return mipResult;
        }
        GfxResult layoutResult = validateBufferCopyLayout(descriptor->bytesPerRow, descriptor->rowsPerImage, descriptor->mipLevelCount);
        if (layoutResult != GFX_RESULT_SUCCESS) {
            return layoutResult;
        }

        if (!isWithinTexture(info, descriptor->origin, descriptor->extent, descriptor->mipLevel, descriptor->arrayLayer)
            || !layoutHoldsExtent(info.format, descriptor->aspect, descriptor->extent, descriptor->bytesPerRow, descriptor->rowsPerImage)) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        const uint64_t bytes = gfx::util::getCopyBufferSize(info.format, descriptor->aspect, info.type == GFX_TEXTURE_TYPE_3D, descriptor->extent, descriptor->mipLevelCount, descriptor->bytesPerRow, descriptor->rowsPerImage);
        return fitsWithin(descriptor->destinationOffset, bytes, facts.bufferInfo(descriptor->destination).size) ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult validateCopyTextureToTextureDescriptor(const Facts& facts, const GfxCopyTextureToTextureDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->source || !descriptor->destination) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->sourceFinalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED || descriptor->destinationFinalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->extent.width == 0 || descriptor->extent.height == 0 || descriptor->extent.depth == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        const GfxTextureInfo source = facts.textureInfo(descriptor->source);
        const GfxTextureInfo destination = facts.textureInfo(descriptor->destination);
        GfxResult sourceResult = validateCopyMipLevels(source, descriptor->sourceMipLevel, descriptor->mipLevelCount, descriptor->sourceOrigin, descriptor->extent);
        if (sourceResult != GFX_RESULT_SUCCESS) {
            return sourceResult;
        }
        GfxResult destinationResult = validateCopyMipLevels(destination, descriptor->destinationMipLevel, descriptor->mipLevelCount, descriptor->destinationOrigin, descriptor->extent);
        if (destinationResult != GFX_RESULT_SUCCESS) {
            return destinationResult;
        }

        const bool within = isWithinTexture(source, descriptor->sourceOrigin, descriptor->extent, descriptor->sourceMipLevel, descriptor->sourceArrayLayer)
            && isWithinTexture(destination, descriptor->destinationOrigin, descriptor->extent, descriptor->destinationMipLevel, descriptor->destinationArrayLayer);
        return within ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    // Blits and mipmaps use transfer commands on Vulkan but render on WebGPU, so they need the usage of both
    bool hasBlitSourceUsage(const GfxTextureInfo& info)
    {
        const GfxTextureUsageFlags required = GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_TEXTURE_BINDING;
        return (info.usage & required) == required;
    }

    bool hasBlitDestinationUsage(const GfxTextureInfo& info)
    {
        const GfxTextureUsageFlags required = GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_RENDER_ATTACHMENT;
        return (info.usage & required) == required;
    }

    GfxResult validateBlitTextureToTextureDescriptor(const Facts& facts, const GfxBlitTextureToTextureDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (!descriptor->source || !descriptor->destination) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (descriptor->sourceFinalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED || descriptor->destinationFinalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (!hasBlitSourceUsage(facts.textureInfo(descriptor->source)) || !hasBlitDestinationUsage(facts.textureInfo(descriptor->destination))) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->sourceExtent.width == 0 || descriptor->sourceExtent.height == 0 || descriptor->sourceExtent.depth == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->destinationExtent.width == 0 || descriptor->destinationExtent.height == 0 || descriptor->destinationExtent.depth == 0) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    GfxResult validatePipelineBarrierDescriptor(const GfxPipelineBarrierDescriptor* descriptor)
    {
        if (!descriptor) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->memoryBarrierCount > 0 && !descriptor->memoryBarriers) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->bufferBarrierCount > 0 && !descriptor->bufferBarriers) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        if (descriptor->textureBarrierCount > 0 && !descriptor->textureBarriers) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }

        return GFX_RESULT_SUCCESS;
    }

    // WebGPU has no 1D array textures
    GfxResult validateTextureSupported(GfxBackend backend, GfxTextureType type, uint32_t arrayLayerCount)
    {
        if (backend == GFX_BACKEND_WEBGPU && type == GFX_TEXTURE_TYPE_1D && arrayLayerCount > 1) {
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
        return GFX_RESULT_SUCCESS;
    }

    GfxResult validateFormatSupported(const Facts& facts, GfxDevice device, GfxFormat format)
    {
        return facts.isFormatSupported(device, format) ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }

} // anonymous namespace

GfxResult validateCreateInstance(const Facts& facts, const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance)
{
    if (!outInstance) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    // An instance can only enable the extensions its backend supports
    if (descriptor != nullptr && descriptor->enabledExtensions != nullptr) {
        const std::vector<const char*> supportedExtensions = facts.supportedInstanceExtensions();
        if (!gfx::common::areExtensionsSupported(supportedExtensions, descriptor->enabledExtensions, descriptor->enabledExtensionCount)) {
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
    }

    return GFX_RESULT_SUCCESS;
}

GfxResult validateInstanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter)
{
    if (!instance || !outAdapter) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateAdapterDescriptor(descriptor);
}

GfxResult validateInstanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount)
{
    if (!instance || !adapterCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateInstanceGetNativeHandle(GfxInstance instance, void** outHandle)
{
    if (!instance || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateEnumerateInstanceExtensions(uint32_t* extensionCount)
{
    if (!extensionCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterCreateDevice(const Facts& facts, GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice)
{
    if (!adapter || !outDevice) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateDeviceDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }

    // Each queue request names a family and an index the adapter has
    if (descriptor != nullptr && descriptor->queueRequests != nullptr) {
        const std::vector<GfxQueueFamilyProperties> queueFamilies = facts.queueFamilies(adapter);
        for (uint32_t i = 0; i < descriptor->queueRequestCount; ++i) {
            const GfxQueueRequest& request = descriptor->queueRequests[i];
            if (request.queueFamilyIndex >= queueFamilies.size()) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
            if (request.queueIndex >= queueFamilies[request.queueFamilyIndex].queueCount) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }
    }

    // A device can only enable the extensions its adapter supports
    if (descriptor != nullptr && descriptor->enabledExtensions != nullptr) {
        const std::vector<const char*> supportedExtensions = facts.supportedDeviceExtensions(adapter);
        if (!gfx::common::areExtensionsSupported(supportedExtensions, descriptor->enabledExtensions, descriptor->enabledExtensionCount)) {
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
    }

    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterGetNativeHandle(GfxAdapter adapter, void** outHandle)
{
    if (!adapter || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo)
{
    if (!adapter || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits)
{
    if (!adapter || !outLimits) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount)
{
    if (!adapter || !queueFamilyCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterGetQueueFamilySurfaceSupport(GfxAdapter adapter, GfxSurface surface, bool* outSupported)
{
    if (!adapter || !surface || !outSupported) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount)
{
    if (!adapter || !extensionCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceGetNativeHandle(GfxDevice device, void** outHandle)
{
    if (!device || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceSupportsShaderFormat(GfxDevice device, bool* outSupported)
{
    if (!device || !outSupported) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceSupportsFormat(GfxDevice device, bool* outSupported)
{
    if (!device || !outSupported) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceGetQueue(GfxDevice device, GfxQueue* outQueue)
{
    if (!device || !outQueue) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceGetQueueByIndex(GfxDevice device, GfxQueue* outQueue)
{
    if (!device || !outQueue) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateInstanceCreateSurface(const Facts& facts, GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface)
{
    if (!instance || !descriptor || !outSurface) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (!facts.isInstanceExtensionEnabled(instance, GFX_INSTANCE_EXTENSION_SURFACE)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateSwapchain(const Facts& facts, GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain)
{
    if (!device || !descriptor || !outSwapchain) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateSwapchainDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    if (!facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_SWAPCHAIN)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateBuffer(GfxDevice device, const GfxBufferDescriptor* descriptor, GfxBuffer* outBuffer)
{
    if (!device || !descriptor || !outBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateBufferDescriptor(descriptor);
}

GfxResult validateDeviceImportBuffer(GfxDevice device, const GfxBufferImportDescriptor* descriptor, GfxBuffer* outBuffer)
{
    if (!device || !outBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateBufferImportDescriptor(descriptor);
}

GfxResult validateDeviceCreateTexture(const Facts& facts, GfxDevice device, const GfxTextureDescriptor* descriptor, GfxTexture* outTexture)
{
    if (!device || !descriptor || !outTexture) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateTextureDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    GfxResult supportResult = validateTextureSupported(facts.runningBackend(device), descriptor->type, descriptor->arrayLayerCount);
    if (supportResult != GFX_RESULT_SUCCESS) {
        return supportResult;
    }
    return validateFormatSupported(facts, device, descriptor->format);
}

GfxResult validateDeviceImportTexture(const Facts& facts, GfxDevice device, const GfxTextureImportDescriptor* descriptor, GfxTexture* outTexture)
{
    if (!device || !outTexture) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateTextureImportDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    return validateTextureSupported(facts.runningBackend(device), descriptor->type, descriptor->arrayLayerCount);
}

GfxResult validateDeviceCreateSampler(GfxDevice device, const GfxSamplerDescriptor* descriptor, GfxSampler* outSampler)
{
    if (!device || !descriptor || !outSampler) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateSamplerDescriptor(descriptor);
}

GfxResult validateDeviceCreateShader(GfxDevice device, const GfxShaderDescriptor* descriptor, GfxShader* outShader)
{
    if (!device || !descriptor || !outShader) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateShaderDescriptor(descriptor);
}

GfxResult validateDeviceCreateBindGroupLayout(GfxDevice device, const GfxBindGroupLayoutDescriptor* descriptor, GfxBindGroupLayout* outLayout)
{
    if (!device || !descriptor || !outLayout) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateBindGroupLayoutDescriptor(descriptor);
}

GfxResult validateDeviceCreateBindGroup(const Facts& facts, GfxDevice device, const GfxBindGroupDescriptor* descriptor, GfxBindGroup* outBindGroup)
{
    if (!device || !descriptor || !outBindGroup) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateBindGroupDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }

    // WebGPU rule: every layout binding, and each element of an array binding, needs an entry
    for (const LayoutBinding& layoutBinding : facts.layoutBindings(descriptor->layout)) {
        for (uint32_t arrayElement = 0; arrayElement < layoutBinding.count; ++arrayElement) {
            if (!hasBindGroupEntry(descriptor, layoutBinding.binding, arrayElement)) {
                return GFX_RESULT_ERROR_INVALID_ARGUMENT;
            }
        }
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateRenderPipeline(const Facts& facts, GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline)
{
    if (!device || !descriptor || !outPipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    if (descriptor->primitive && descriptor->primitive->polygonMode != GFX_POLYGON_MODE_FILL) {
        if (!facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_NON_SOLID_FILL)) {
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
    }
    // WebGPU has no front-and-back culling
    if (facts.runningBackend(device) == GFX_BACKEND_WEBGPU && descriptor->primitive && descriptor->primitive->cullMode == GFX_CULL_MODE_FRONT_AND_BACK) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }

    GfxResult descriptorResult = validateRenderPipelineDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }

    if (descriptor->fragment) {
        for (uint32_t i = 0; i < descriptor->fragment->targetCount; ++i) {
            GfxResult formatResult = validateFormatSupported(facts, device, descriptor->fragment->targets[i].format);
            if (formatResult != GFX_RESULT_SUCCESS) {
                return formatResult;
            }
        }
    }
    if (descriptor->depthStencil) {
        return validateFormatSupported(facts, device, descriptor->depthStencil->format);
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline)
{
    if (!device || !descriptor || !outPipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateComputePipelineDescriptor(descriptor);
}

GfxResult validateDeviceCreateRenderPass(const Facts& facts, GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass)
{
    if (!device || !descriptor || !outRenderPass) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateRenderPassDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    if (gfx::util::findRenderPassMultiview(descriptor) && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_MULTIVIEW)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    if (descriptor->depthStencilAttachment && descriptor->depthStencilAttachment->resolveTarget && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_DEPTH_STENCIL_RESOLVE)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }

    for (uint32_t i = 0; i < descriptor->colorAttachmentCount; ++i) {
        GfxResult formatResult = validateFormatSupported(facts, device, descriptor->colorAttachments[i].target.format);
        if (formatResult != GFX_RESULT_SUCCESS) {
            return formatResult;
        }
    }
    if (descriptor->depthStencilAttachment) {
        return validateFormatSupported(facts, device, descriptor->depthStencilAttachment->target.format);
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateFramebuffer(const Facts& facts, GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer)
{
    if (!device || !descriptor || !outFramebuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateFramebufferDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    if (descriptor->depthStencilAttachment.resolveTarget && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_DEPTH_STENCIL_RESOLVE)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateCommandEncoder(const Facts& facts, GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder)
{
    if (!device || !descriptor || !outEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (descriptor->queue && !facts.isQueueOfDevice(descriptor->queue, device)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder)
{
    if (!device || !descriptor || !outEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateFence(GfxDevice device, const GfxFenceDescriptor*, GfxFence* outFence)
{
    if (!device || !outFence) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateSemaphore(const Facts& facts, GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore)
{
    if (!device || !outSemaphore) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    if (descriptor && descriptor->type == GFX_SEMAPHORE_TYPE_TIMELINE && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_TIMELINE_SEMAPHORE)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceCreateQuerySet(const Facts& facts, GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet)
{
    if (!device || !descriptor || !outQuerySet) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (descriptor->count == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (descriptor->type == GFX_QUERY_TYPE_TIMESTAMP && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_TIMESTAMP_QUERY)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    if (gfx::util::isPreciseOcclusionQuery(descriptor) && !facts.isDeviceExtensionEnabled(device, GFX_DEVICE_EXTENSION_OCCLUSION_QUERY_PRECISE)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits)
{
    if (!device || !outLimits) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSurfaceGetInfo(GfxSurface surface, GfxSurfaceInfo* outInfo)
{
    if (!surface || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSurfaceEnumerateSupportedFormats(GfxSurface surface, uint32_t* formatCount)
{
    if (!surface || !formatCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSurfaceEnumerateSupportedPresentModes(GfxSurface surface, uint32_t* presentModeCount)
{
    if (!surface || !presentModeCount) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo)
{
    if (!swapchain || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainAcquireNextImage(GfxSwapchain swapchain, uint32_t* outImageIndex)
{
    if (!swapchain || !outImageIndex) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainGetTextureView(GfxSwapchain swapchain, GfxTextureView* outView)
{
    if (!swapchain || !outView) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView)
{
    if (!swapchain || !outView) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor)
{
    if (!swapchain) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (presentDescriptor && presentDescriptor->sType != GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferGetInfo(GfxBuffer buffer, GfxBufferInfo* outInfo)
{
    if (!buffer || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferGetNativeHandle(GfxBuffer buffer, void** outHandle)
{
    if (!buffer || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferMap(GfxBuffer buffer, void** outMappedPointer)
{
    if (!buffer || !outMappedPointer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureGetInfo(GfxTexture texture, GfxTextureInfo* outInfo)
{
    if (!texture || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureGetNativeHandle(GfxTexture texture, void** outHandle)
{
    if (!texture || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureGetLayout(GfxTexture texture, GfxTextureLayout* outLayout)
{
    if (!texture || !outLayout) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureCreateView(const Facts& facts, GfxTexture texture, const GfxTextureViewDescriptor* descriptor, GfxTextureView* outView)
{
    if (!texture || !outView) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    GfxResult descriptorResult = validateTextureViewDescriptor(descriptor);
    if (descriptorResult != GFX_RESULT_SUCCESS) {
        return descriptorResult;
    }
    // WebGPU has no 1D array views
    if (facts.runningBackend(texture) == GFX_BACKEND_WEBGPU && descriptor->viewType == GFX_TEXTURE_VIEW_TYPE_1D_ARRAY) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }

    const GfxFormat format = facts.textureInfo(texture).format;

    // WebGPU rule: a view keeps its texture's format, as textures declare no other view formats
    if (descriptor->format != format) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    // A single-aspect view needs that aspect in the texture's format
    if ((descriptor->aspect == GFX_TEXTURE_ASPECT_DEPTH_ONLY && !gfx::util::hasDepth(format)) || (descriptor->aspect == GFX_TEXTURE_ASPECT_STENCIL_ONLY && !gfx::util::hasStencil(format))) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }

    return GFX_RESULT_SUCCESS;
}

GfxResult validateQueueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo)
{
    if (!queue || !outInfo) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateQueueGetNativeHandle(GfxQueue queue, void** outHandle)
{
    if (!queue || !outHandle) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateQueueSubmit(const Facts& facts, GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor)
{
    if (!queue || !submitDescriptor) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (submitDescriptor->waitSemaphoreCount > 0 && (!submitDescriptor->waitSemaphores || !submitDescriptor->waitStages)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if ((submitDescriptor->commandEncoderCount > 0 && !submitDescriptor->commandEncoders) || (submitDescriptor->signalSemaphoreCount > 0 && !submitDescriptor->signalSemaphores)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    const uint32_t queueFamily = facts.queueFamily(queue);
    for (uint32_t i = 0; i < submitDescriptor->commandEncoderCount; ++i) {
        GfxCommandEncoder encoder = submitDescriptor->commandEncoders[i];
        if (!encoder) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        // A render bundle is executed inside a pass, never submitted
        if (facts.isRenderBundleEncoder(encoder) || facts.commandEncoderQueueFamily(encoder) != queueFamily) {
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateQueueWriteBuffer(const Facts& facts, GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size)
{
    if (!queue || !buffer || !data) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (facts.isBufferMapped(buffer)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return fitsWithin(offset, size, facts.bufferInfo(buffer).size) ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
}

GfxResult validateQueueWriteTexture(const Facts& facts, GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize)
{
    if (!queue || !descriptor || !descriptor->texture || !data) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (descriptor->finalLayout == GFX_TEXTURE_LAYOUT_UNDEFINED) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (descriptor->extent.width == 0 || descriptor->extent.height == 0 || descriptor->extent.depth == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    const GfxTextureInfo info = facts.textureInfo(descriptor->texture);
    if (!gfx::util::canCopyAspectFromBuffer(info.format, descriptor->aspect)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxResult aspectResult = validateCopyAspectAndRowPitch(info.format, descriptor->aspect, descriptor->bytesPerRow);
    if (aspectResult != GFX_RESULT_SUCCESS) {
        return aspectResult;
    }
    GfxResult mipResult = validateCopyMipLevels(info, descriptor->mipLevel, 1, descriptor->origin, descriptor->extent);
    if (mipResult != GFX_RESULT_SUCCESS) {
        return mipResult;
    }

    if (!isWithinTexture(info, descriptor->origin, descriptor->extent, descriptor->mipLevel, descriptor->arrayLayer)
        || !layoutHoldsExtent(info.format, descriptor->aspect, descriptor->extent, descriptor->bytesPerRow, descriptor->rowsPerImage)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Unlike a buffer's, the data's rows are packed when bytesPerRow is 0
    const uint32_t rowPitch = descriptor->bytesPerRow != 0 ? descriptor->bytesPerRow : static_cast<uint32_t>(packedRowBytes(info.format, descriptor->aspect, descriptor->extent.width));
    const uint64_t bytes = gfx::util::getCopyBufferSize(info.format, descriptor->aspect, info.type == GFX_TEXTURE_TYPE_3D, descriptor->extent, 1, rowPitch, descriptor->rowsPerImage);
    return bytes <= dataSize ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
}

GfxResult validateCommandEncoderBeginRenderPass(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass)
{
    if (!commandEncoder || !outRenderPass) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateRenderPassBeginDescriptor(beginDescriptor, facts.isRenderBundleEncoder(commandEncoder));
}

GfxResult validateCommandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass)
{
    if (!commandEncoder || !outComputePass) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateComputePassBeginDescriptor(beginDescriptor);
}

GfxResult validateCommandEncoderCopyBufferToBuffer(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateCopyBufferToBufferDescriptor(facts, descriptor);
}

GfxResult validateCommandEncoderCopyBufferToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateCopyBufferToTextureDescriptor(facts, descriptor);
}

GfxResult validateCommandEncoderCopyTextureToBuffer(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateCopyTextureToBufferDescriptor(facts, descriptor);
}

GfxResult validateCommandEncoderCopyTextureToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateCopyTextureToTextureDescriptor(facts, descriptor);
}

GfxResult validateCommandEncoderBlitTextureToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validateBlitTextureToTextureDescriptor(facts, descriptor);
}

GfxResult validateCommandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return validatePipelineBarrierDescriptor(descriptor);
}

GfxResult validateCommandEncoderGenerateMipmaps(const Facts& facts, GfxCommandEncoder commandEncoder, GfxTexture texture)
{
    if (!commandEncoder || !texture) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Each level is blitted from the one above, so the texture is both blit source and destination
    const GfxTextureInfo info = facts.textureInfo(texture);
    if (!hasBlitSourceUsage(info) || !hasBlitDestinationUsage(info)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderGenerateMipmapsRange(const Facts& facts, GfxCommandEncoder commandEncoder, GfxTexture texture)
{
    if (!commandEncoder || !texture) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Each level is blitted from the one above, so the texture is both blit source and destination
    const GfxTextureInfo info = facts.textureInfo(texture);
    if (!hasBlitSourceUsage(info) || !hasBlitDestinationUsage(info)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet)
{
    if (!commandEncoder || !querySet) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet)
{
    if (!commandEncoder || !querySet) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderResolveQuerySet(const Facts& facts, GfxCommandEncoder commandEncoder, GfxQuerySet querySet, GfxBuffer destinationBuffer, uint64_t destinationOffset)
{
    if (!commandEncoder || !querySet || !destinationBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // WebGPU rule: query results resolve to a 256-byte aligned buffer offset
    if (destinationOffset % 256 != 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (!(facts.bufferInfo(destinationBuffer).usage & GFX_BUFFER_USAGE_QUERY_RESOLVE)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline)
{
    if (!renderPassEncoder || !pipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, GfxBindGroup bindGroup)
{
    if (!renderPassEncoder || !bindGroup) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetVertexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer)
{
    if (!renderPassEncoder || !buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer)
{
    if (!renderPassEncoder || !buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport)
{
    if (!renderPassEncoder || !viewport) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor)
{
    if (!renderPassEncoder || !scissor) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color)
{
    if (!renderPassEncoder || !color) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder)
{
    if (!renderPassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer)
{
    if (!renderPassEncoder || !indirectBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer)
{
    if (!renderPassEncoder || !indirectBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderBeginOcclusionQuery(const Facts& facts, GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet)
{
    if (!renderPassEncoder || !querySet) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (!facts.isPassOcclusionQuerySet(renderPassEncoder, querySet)) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder)
{
    if (!renderPassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline)
{
    if (!computePassEncoder || !pipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, GfxBindGroup bindGroup)
{
    if (!computePassEncoder || !bindGroup) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer)
{
    if (!computePassEncoder || !indirectBuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateFenceGetStatus(GfxFence fence, bool* isSignaled)
{
    if (!fence || !isSignaled) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSemaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType)
{
    if (!semaphore || !outType) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSemaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue)
{
    if (!semaphore || !outValue) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateInstanceDestroy(GfxInstance instance)
{
    if (!instance) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateAdapterDestroy(GfxAdapter adapter)
{
    if (!adapter) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceDestroy(GfxDevice device)
{
    if (!device) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateDeviceWaitIdle(GfxDevice device)
{
    if (!device) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSurfaceDestroy(GfxSurface surface)
{
    if (!surface) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSwapchainDestroy(GfxSwapchain swapchain)
{
    if (!swapchain) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferDestroy(GfxBuffer buffer)
{
    if (!buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferUnmap(GfxBuffer buffer)
{
    if (!buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferFlushMappedRange(GfxBuffer buffer)
{
    if (!buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBufferInvalidateMappedRange(GfxBuffer buffer)
{
    if (!buffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureDestroy(GfxTexture texture)
{
    if (!texture) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateTextureViewDestroy(GfxTextureView textureView)
{
    if (!textureView) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSamplerDestroy(GfxSampler sampler)
{
    if (!sampler) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateShaderDestroy(GfxShader shader)
{
    if (!shader) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBindGroupLayoutDestroy(GfxBindGroupLayout bindGroupLayout)
{
    if (!bindGroupLayout) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateBindGroupDestroy(GfxBindGroup bindGroup)
{
    if (!bindGroup) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPipelineDestroy(GfxRenderPipeline renderPipeline)
{
    if (!renderPipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePipelineDestroy(GfxComputePipeline computePipeline)
{
    if (!computePipeline) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassDestroy(GfxRenderPass renderPass)
{
    if (!renderPass) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateFramebufferDestroy(GfxFramebuffer framebuffer)
{
    if (!framebuffer) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateQuerySetDestroy(GfxQuerySet querySet)
{
    if (!querySet) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateQueueWaitIdle(GfxQueue queue)
{
    if (!queue) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderDestroy(GfxCommandEncoder commandEncoder)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderEnd(GfxCommandEncoder commandEncoder)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateCommandEncoderBegin(GfxCommandEncoder commandEncoder)
{
    if (!commandEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder)
{
    if (!renderPassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder)
{
    if (!renderPassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder)
{
    if (!renderPassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateRenderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount)
{
    if (!renderPassEncoder || !bundleEncoders || bundleCount == 0) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePassEncoderDispatch(GfxComputePassEncoder computePassEncoder)
{
    if (!computePassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateComputePassEncoderEnd(GfxComputePassEncoder computePassEncoder)
{
    if (!computePassEncoder) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateFenceDestroy(GfxFence fence)
{
    if (!fence) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateFenceWait(GfxFence fence)
{
    if (!fence) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateFenceReset(GfxFence fence)
{
    if (!fence) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSemaphoreDestroy(GfxSemaphore semaphore)
{
    if (!semaphore) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSemaphoreSignal(GfxSemaphore semaphore)
{
    if (!semaphore) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult validateSemaphoreWait(GfxSemaphore semaphore)
{
    if (!semaphore) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return GFX_RESULT_SUCCESS;
}

} // namespace gfx::validator
