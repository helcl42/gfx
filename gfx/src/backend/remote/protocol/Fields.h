#ifndef GFX_BACKEND_REMOTE_PROTOCOL_FIELDS_H
#define GFX_BACKEND_REMOTE_PROTOCOL_FIELDS_H

#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstddef>
#include <tuple>
#include <type_traits>

namespace gfx::backend::remote::protocol {

// Each wire struct's fields in order; pointers are listed but do not travel. forEachField checks each list is complete
inline auto fields(GfxChainHeader& v) { return std::tie(v.sType, v.pNext); }
inline auto fields(GfxColor& v) { return std::tie(v.r, v.g, v.b, v.a); }
inline auto fields(GfxExtent2D& v) { return std::tie(v.width, v.height); }
inline auto fields(GfxExtent3D& v) { return std::tie(v.width, v.height, v.depth); }
inline auto fields(GfxOrigin2D& v) { return std::tie(v.x, v.y); }
inline auto fields(GfxOrigin3D& v) { return std::tie(v.x, v.y, v.z); }
inline auto fields(GfxViewport& v) { return std::tie(v.x, v.y, v.width, v.height, v.minDepth, v.maxDepth); }
inline auto fields(GfxScissorRect& v) { return std::tie(v.origin, v.extent); }
inline auto fields(GfxDrawIndirectCommand& v) { return std::tie(v.vertexCount, v.instanceCount, v.firstVertex, v.firstInstance); }
inline auto fields(GfxDrawIndexedIndirectCommand& v) { return std::tie(v.indexCount, v.instanceCount, v.firstIndex, v.baseVertex, v.firstInstance); }
inline auto fields(GfxDispatchIndirectCommand& v) { return std::tie(v.workgroupCountX, v.workgroupCountY, v.workgroupCountZ); }
inline auto fields(GfxMemoryBarrier& v) { return std::tie(v.srcStageMask, v.dstStageMask, v.srcAccessMask, v.dstAccessMask); }
inline auto fields(GfxBufferBarrier& v) { return std::tie(v.buffer, v.srcStageMask, v.dstStageMask, v.srcAccessMask, v.dstAccessMask, v.offset, v.size, v.srcQueueFamilyIndex, v.dstQueueFamilyIndex); }
inline auto fields(GfxTextureBarrier& v) { return std::tie(v.texture, v.oldLayout, v.newLayout, v.srcStageMask, v.dstStageMask, v.srcAccessMask, v.dstAccessMask, v.baseMipLevel, v.mipLevelCount, v.baseArrayLayer, v.arrayLayerCount, v.srcQueueFamilyIndex, v.dstQueueFamilyIndex); }
inline auto fields(GfxLoadStoreOps& v) { return std::tie(v.loadOp, v.storeOp); }
inline auto fields(GfxRenderPassColorAttachmentTarget& v) { return std::tie(v.format, v.sampleCount, v.ops, v.finalLayout); }
inline auto fields(GfxRenderPassColorAttachment& v) { return std::tie(v.target, v.resolveTarget); }
inline auto fields(GfxRenderPassDepthStencilAttachmentTarget& v) { return std::tie(v.format, v.sampleCount, v.depthOps, v.stencilOps, v.finalLayout); }
inline auto fields(GfxRenderPassDepthStencilAttachment& v) { return std::tie(v.target, v.resolveTarget); }
inline auto fields(GfxRenderPassDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.colorAttachments, v.colorAttachmentCount, v.depthStencilAttachment); }
inline auto fields(GfxRenderPassMultiviewDescriptor& v) { return std::tie(v.sType, v.pNext, v.viewMask, v.correlationMasks, v.correlationMaskCount); }
inline auto fields(GfxFramebufferAttachment& v) { return std::tie(v.view, v.resolveTarget); }
inline auto fields(GfxFramebufferDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.renderPass, v.colorAttachments, v.colorAttachmentCount, v.depthStencilAttachment, v.extent); }
inline auto fields(GfxRenderPassBeginDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.renderPass, v.framebuffer, v.colorClearValues, v.colorClearValueCount, v.depthClearValue, v.stencilClearValue, v.occlusionQuerySet, v.timestampQuerySet); }
inline auto fields(GfxComputePassBeginDescriptor& v) { return std::tie(v.sType, v.pNext, v.label); }
inline auto fields(GfxRenderBundleEncoderDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.renderPass); }
inline auto fields(GfxCopyBufferToBufferDescriptor& v) { return std::tie(v.source, v.sourceOffset, v.destination, v.destinationOffset, v.size); }
inline auto fields(GfxCopyBufferToTextureDescriptor& v) { return std::tie(v.source, v.sourceOffset, v.bytesPerRow, v.rowsPerImage, v.destination, v.origin, v.extent, v.mipLevel, v.mipLevelCount, v.arrayLayer, v.aspect, v.finalLayout); }
inline auto fields(GfxCopyTextureToBufferDescriptor& v) { return std::tie(v.source, v.origin, v.mipLevel, v.mipLevelCount, v.arrayLayer, v.aspect, v.destination, v.destinationOffset, v.bytesPerRow, v.rowsPerImage, v.extent, v.finalLayout); }
inline auto fields(GfxCopyTextureToTextureDescriptor& v) { return std::tie(v.source, v.sourceOrigin, v.sourceMipLevel, v.sourceArrayLayer, v.sourceFinalLayout, v.destination, v.destinationOrigin, v.destinationMipLevel, v.destinationArrayLayer, v.destinationFinalLayout, v.extent, v.mipLevelCount); }
inline auto fields(GfxBlitTextureToTextureDescriptor& v) { return std::tie(v.source, v.sourceOrigin, v.sourceExtent, v.sourceMipLevel, v.sourceArrayLayer, v.sourceFinalLayout, v.destination, v.destinationOrigin, v.destinationExtent, v.destinationMipLevel, v.destinationArrayLayer, v.destinationFinalLayout, v.filter); }
inline auto fields(GfxWriteTextureDescriptor& v) { return std::tie(v.texture, v.origin, v.extent, v.mipLevel, v.arrayLayer, v.aspect, v.bytesPerRow, v.rowsPerImage, v.finalLayout); }
inline auto fields(GfxPipelineBarrierDescriptor& v) { return std::tie(v.sType, v.pNext, v.memoryBarriers, v.memoryBarrierCount, v.bufferBarriers, v.bufferBarrierCount, v.textureBarriers, v.textureBarrierCount); }
inline auto fields(GfxInstanceDescriptor& v) { return std::tie(v.sType, v.pNext, v.backend, v.applicationName, v.applicationVersion, v.enabledExtensions, v.enabledExtensionCount); }
inline auto fields(GfxAdapterDescriptor& v) { return std::tie(v.sType, v.pNext, v.adapterIndex, v.preference); }
inline auto fields(GfxAdapterInfo& v) { return std::tie(v.name, v.driverDescription, v.vendorID, v.deviceID, v.adapterType, v.backend); }
inline auto fields(GfxTextureInfo& v) { return std::tie(v.type, v.size, v.arrayLayerCount, v.mipLevelCount, v.sampleCount, v.format, v.usage); }
inline auto fields(GfxBufferInfo& v) { return std::tie(v.size, v.usage, v.memoryProperties); }
inline auto fields(GfxDeviceLimits& v) { return std::tie(v.minUniformBufferOffsetAlignment, v.minStorageBufferOffsetAlignment, v.maxUniformBufferBindingSize, v.maxStorageBufferBindingSize, v.maxBufferSize, v.maxTextureDimension1D, v.maxTextureDimension2D, v.maxTextureDimension3D, v.maxTextureArrayLayers, v.maxBindGroups, v.maxColorAttachments, v.maxVertexAttributes, v.maxVertexBuffers, v.maxVertexBufferArrayStride, v.maxSamplerAnisotropy, v.maxComputeWorkgroupSizeX, v.maxComputeWorkgroupSizeY, v.maxComputeWorkgroupSizeZ, v.maxComputeInvocationsPerWorkgroup, v.maxComputeWorkgroupsPerDimension, v.maxComputeWorkgroupStorageSize, v.timestampPeriod); }
inline auto fields(GfxQueueFamilyProperties& v) { return std::tie(v.flags, v.queueCount); }
inline auto fields(GfxQueueRequest& v) { return std::tie(v.queueFamilyIndex, v.queueIndex, v.priority); }
inline auto fields(GfxDeviceDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.queueRequests, v.queueRequestCount, v.enabledExtensions, v.enabledExtensionCount); }
inline auto fields(GfxBufferDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.size, v.usage, v.memoryProperties); }
inline auto fields(GfxBufferImportDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.nativeHandle, v.size, v.usage); }
inline auto fields(GfxTextureDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.type, v.size, v.arrayLayerCount, v.mipLevelCount, v.sampleCount, v.format, v.usage); }
inline auto fields(GfxTextureImportDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.nativeHandle, v.type, v.size, v.arrayLayerCount, v.mipLevelCount, v.sampleCount, v.format, v.usage, v.currentLayout); }
inline auto fields(GfxTextureViewDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.viewType, v.format, v.baseMipLevel, v.mipLevelCount, v.baseArrayLayer, v.arrayLayerCount, v.aspect); }
inline auto fields(GfxSamplerDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.addressModeU, v.addressModeV, v.addressModeW, v.magFilter, v.minFilter, v.mipmapFilter, v.lodMinClamp, v.lodMaxClamp, v.compare, v.maxAnisotropy); }
inline auto fields(GfxShaderDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.sourceType, v.code, v.codeSize, v.entryPoint); }
inline auto fields(GfxConstantEntry& v) { return std::tie(v.id, v.type, v.value); }
inline auto fields(GfxBlendComponent& v) { return std::tie(v.operation, v.srcFactor, v.dstFactor); }
inline auto fields(GfxBlendState& v) { return std::tie(v.color, v.alpha); }
inline auto fields(GfxColorTargetState& v) { return std::tie(v.format, v.blend, v.writeMask); }
inline auto fields(GfxVertexAttribute& v) { return std::tie(v.format, v.offset, v.shaderLocation); }
inline auto fields(GfxVertexBufferLayout& v) { return std::tie(v.arrayStride, v.attributes, v.attributeCount, v.stepMode); }
inline auto fields(GfxVertexState& v) { return std::tie(v.module, v.entryPoint, v.buffers, v.bufferCount, v.constants, v.constantCount); }
inline auto fields(GfxFragmentState& v) { return std::tie(v.module, v.entryPoint, v.targets, v.targetCount, v.constants, v.constantCount); }
inline auto fields(GfxComputeState& v) { return std::tie(v.module, v.entryPoint, v.constants, v.constantCount); }
inline auto fields(GfxPrimitiveState& v) { return std::tie(v.topology, v.stripIndexFormat, v.frontFace, v.cullMode, v.polygonMode); }
inline auto fields(GfxStencilFaceState& v) { return std::tie(v.compare, v.failOp, v.depthFailOp, v.passOp); }
inline auto fields(GfxDepthStencilState& v) { return std::tie(v.format, v.depthWriteEnabled, v.depthCompare, v.stencilFront, v.stencilBack, v.stencilReadMask, v.stencilWriteMask, v.depthBias, v.depthBiasSlopeScale, v.depthBiasClamp); }
inline auto fields(GfxRenderPipelineDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.renderPass, v.vertex, v.fragment, v.primitive, v.depthStencil, v.sampleCount, v.bindGroupLayouts, v.bindGroupLayoutCount); }
inline auto fields(GfxComputePipelineDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.compute, v.bindGroupLayouts, v.bindGroupLayoutCount); }
inline auto fields(decltype(GfxBindGroupLayoutEntry::uniformBuffer)& v) { return std::tie(v.hasDynamicOffset, v.minBindingSize); }
inline auto fields(decltype(GfxBindGroupLayoutEntry::storageBuffer)& v) { return std::tie(v.hasDynamicOffset, v.minBindingSize, v.access); }
inline auto fields(decltype(GfxBindGroupLayoutEntry::sampler)& v) { return std::tie(v.type); }
inline auto fields(decltype(GfxBindGroupLayoutEntry::texture)& v) { return std::tie(v.sampleType, v.viewDimension, v.multisampled); }
inline auto fields(decltype(GfxBindGroupLayoutEntry::storageTexture)& v) { return std::tie(v.format, v.viewDimension, v.access); }
inline auto fields(GfxBindGroupLayoutEntry& v) { return std::tie(v.binding, v.visibility, v.type, v.count, v.uniformBuffer, v.storageBuffer, v.sampler, v.texture, v.storageTexture); }
inline auto fields(GfxBindGroupLayoutDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.entries, v.entryCount); }
inline auto fields(GfxBindGroupDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.layout, v.entries, v.entryCount); }
inline auto fields(GfxFenceDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.signaled); }
inline auto fields(GfxSemaphoreDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.type, v.initialValue); }
inline auto fields(GfxQuerySetDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.type, v.count); }
inline auto fields(GfxOcclusionQueryDescriptor& v) { return std::tie(v.sType, v.pNext, v.mode); }
inline auto fields(GfxQueueInfo& v) { return std::tie(v.queueFamilyIndex, v.queueIndex); }
inline auto fields(GfxNativeExtensionsDescriptor& v) { return std::tie(v.sType, v.pNext, v.nativeExtensions, v.nativeExtensionCount); }
inline auto fields(GfxNativeLayersDescriptor& v) { return std::tie(v.sType, v.pNext, v.nativeLayers, v.nativeLayerCount); }
inline auto fields(GfxCommandEncoderDescriptor& v) { return std::tie(v.sType, v.pNext, v.label, v.queue); }
inline auto fields(GfxSubmitDescriptor& v) { return std::tie(v.sType, v.pNext, v.commandEncoders, v.commandEncoderCount, v.waitSemaphores, v.waitValues, v.waitStages, v.waitSemaphoreCount, v.signalSemaphores, v.signalValues, v.signalSemaphoreCount, v.signalFence); }
inline auto fields(gfx::link::BufferRegion& v) { return std::tie(v.buffer, v.offset, v.size); }
inline auto fields(gfx::link::TextureRegion& v) { return std::tie(v.texture, v.origin, v.extent, v.mipLevel, v.mipLevelCount, v.arrayLayer, v.aspect, v.finalLayout, v.bytesPerRow, v.rowsPerImage); }

namespace detail {

    // Converts to any type: a struct takes as many as it has fields
    struct AnyField {
        template <typename T>
        operator T() const;
    };

    template <typename T, typename... Fields>
    constexpr size_t fieldCount()
    {
        if constexpr (requires { T{ Fields{}..., AnyField{} }; }) {
            return fieldCount<T, Fields..., AnyField>();
        } else {
            return sizeof...(Fields);
        }
    }

} // namespace detail

template <typename T, typename F>
void forEachField(T& value, F&& visit)
{
    using Plain = std::remove_const_t<T>;
    const auto listed = fields(const_cast<Plain&>(value));
    static_assert(std::tuple_size_v<std::remove_const_t<decltype(listed)>> == detail::fieldCount<Plain>(), "a field is missing from its struct's fields() list");
    std::apply([&](auto&... field) { (visit(field), ...); }, listed);
}

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_FIELDS_H
