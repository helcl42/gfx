#ifndef GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H
#define GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H

#include <gfx/gfx.h>

#include <type_traits>

// One description per struct drives both directions: an Archive either writes the fields (client)
// or reads them into decoder storage (server). Each struct travels as raw bytes first, then every
// pointer and handle it holds is written again on its own, so the reader can replace them.
namespace gfx::backend::remote::protocol {

template <typename F>
bool withExtension(GfxStructureType type, F&& visit)
{
    switch (type) {
    case GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR:
        visit(std::type_identity<GfxRenderPassMultiviewDescriptor>{});
        return true;
    case GFX_STRUCTURE_TYPE_OCCLUSION_QUERY_DESCRIPTOR:
        visit(std::type_identity<GfxOcclusionQueryDescriptor>{});
        return true;
    case GFX_STRUCTURE_TYPE_NATIVE_EXTENSIONS_DESCRIPTOR:
        visit(std::type_identity<GfxNativeExtensionsDescriptor>{});
        return true;
    case GFX_STRUCTURE_TYPE_NATIVE_LAYERS_DESCRIPTOR:
        visit(std::type_identity<GfxNativeLayersDescriptor>{});
        return true;
    default:
        return false;
    }
}

template <typename A>
void serialize(A& ar, GfxRenderPassMultiviewDescriptor& d)
{
    ar.value(d);
    ar.values(d.correlationMasks, d.correlationMaskCount);
}

template <typename A>
void serialize(A& ar, GfxOcclusionQueryDescriptor& d)
{
    ar.value(d);
}

template <typename A>
void serialize(A& ar, GfxNativeExtensionsDescriptor& d)
{
    ar.value(d);
    ar.strings(d.nativeExtensions, d.nativeExtensionCount);
}

template <typename A>
void serialize(A& ar, GfxNativeLayersDescriptor& d)
{
    ar.value(d);
    ar.strings(d.nativeLayers, d.nativeLayerCount);
}

template <typename A>
void serialize(A& ar, GfxInstanceDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.applicationName);
    ar.strings(d.enabledExtensions, d.enabledExtensionCount);
}

template <typename A>
void serialize(A& ar, GfxAdapterDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
}

template <typename A>
void serialize(A& ar, GfxDeviceDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.values(d.queueRequests, d.queueRequestCount);
    ar.strings(d.enabledExtensions, d.enabledExtensionCount);
}

// Descriptors holding nothing but plain fields after their chain and label
template <typename A, typename D>
    requires(std::is_same_v<D, GfxBufferDescriptor> || std::is_same_v<D, GfxTextureDescriptor>
        || std::is_same_v<D, GfxTextureViewDescriptor> || std::is_same_v<D, GfxSamplerDescriptor>
        || std::is_same_v<D, GfxFenceDescriptor> || std::is_same_v<D, GfxSemaphoreDescriptor>
        || std::is_same_v<D, GfxQuerySetDescriptor> || std::is_same_v<D, GfxComputePassBeginDescriptor>)
void serialize(A& ar, D& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
}

template <typename A>
void serialize(A& ar, GfxShaderDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.blob(d.code, d.codeSize);
    ar.string(d.entryPoint);
}

template <typename A>
void serialize(A& ar, GfxBindGroupLayoutDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.values(d.entries, d.entryCount);
}

template <typename A>
void serialize(A& ar, GfxBindGroupDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.layout);
    ar.array(d.entries, d.entryCount, [&](GfxBindGroupEntry& entry) {
        ar.value(entry);
        switch (entry.type) {
        case GFX_BIND_GROUP_ENTRY_TYPE_BUFFER:
            ar.handle(entry.resource.buffer.buffer);
            break;
        case GFX_BIND_GROUP_ENTRY_TYPE_SAMPLER:
            ar.handle(entry.resource.sampler);
            break;
        case GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW:
            ar.handle(entry.resource.textureView);
            break;
        default:
            break;
        }
    });
}

template <typename A>
void serialize(A& ar, GfxRenderPipelineDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.renderPass);
    ar.optional(d.vertex, [&](GfxVertexState& vertex) {
        ar.value(vertex);
        ar.handle(vertex.module);
        ar.string(vertex.entryPoint);
        ar.array(vertex.buffers, vertex.bufferCount, [&](GfxVertexBufferLayout& layout) {
            ar.value(layout);
            ar.values(layout.attributes, layout.attributeCount);
        });
        ar.values(vertex.constants, vertex.constantCount);
    });
    ar.optional(d.fragment, [&](GfxFragmentState& fragment) {
        ar.value(fragment);
        ar.handle(fragment.module);
        ar.string(fragment.entryPoint);
        ar.array(fragment.targets, fragment.targetCount, [&](GfxColorTargetState& target) {
            ar.value(target);
            ar.optional(target.blend);
        });
        ar.values(fragment.constants, fragment.constantCount);
    });
    ar.optional(d.primitive);
    ar.optional(d.depthStencil);
    ar.handles(d.bindGroupLayouts, d.bindGroupLayoutCount);
}

template <typename A>
void serialize(A& ar, GfxComputePipelineDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.optional(d.compute, [&](GfxComputeState& compute) {
        ar.value(compute);
        ar.handle(compute.module);
        ar.string(compute.entryPoint);
        ar.values(compute.constants, compute.constantCount);
    });
    ar.handles(d.bindGroupLayouts, d.bindGroupLayoutCount);
}

template <typename A>
void serialize(A& ar, GfxRenderPassDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.array(d.colorAttachments, d.colorAttachmentCount, [&](GfxRenderPassColorAttachment& attachment) {
        ar.value(attachment);
        ar.optional(attachment.resolveTarget);
    });
    ar.optional(d.depthStencilAttachment, [&](GfxRenderPassDepthStencilAttachment& attachment) {
        ar.value(attachment);
        ar.optional(attachment.resolveTarget);
    });
}

template <typename A>
void serialize(A& ar, GfxFramebufferDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.renderPass);
    ar.array(d.colorAttachments, d.colorAttachmentCount, [&](GfxFramebufferAttachment& attachment) {
        ar.value(attachment);
        ar.handle(attachment.view);
        ar.handle(attachment.resolveTarget);
    });
    ar.handle(d.depthStencilAttachment.view);
    ar.handle(d.depthStencilAttachment.resolveTarget);
}

template <typename A>
void serialize(A& ar, GfxCommandEncoderDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.queue);
}

template <typename A>
void serialize(A& ar, GfxRenderBundleEncoderDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.renderPass);
}

template <typename A>
void serialize(A& ar, GfxRenderPassBeginDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.string(d.label);
    ar.handle(d.renderPass);
    ar.handle(d.framebuffer);
    ar.values(d.colorClearValues, d.colorClearValueCount);
    ar.handle(d.occlusionQuerySet);
    ar.handle(d.timestampQuerySet);
}

template <typename A>
void serialize(A& ar, GfxCopyBufferToBufferDescriptor& d)
{
    ar.value(d);
    ar.handle(d.source);
    ar.handle(d.destination);
}

template <typename A>
void serialize(A& ar, GfxCopyBufferToTextureDescriptor& d)
{
    ar.value(d);
    ar.handle(d.source);
    ar.handle(d.destination);
}

template <typename A>
void serialize(A& ar, GfxCopyTextureToBufferDescriptor& d)
{
    ar.value(d);
    ar.handle(d.source);
    ar.handle(d.destination);
}

template <typename A>
void serialize(A& ar, GfxCopyTextureToTextureDescriptor& d)
{
    ar.value(d);
    ar.handle(d.source);
    ar.handle(d.destination);
}

template <typename A>
void serialize(A& ar, GfxBlitTextureToTextureDescriptor& d)
{
    ar.value(d);
    ar.handle(d.source);
    ar.handle(d.destination);
}

template <typename A>
void serialize(A& ar, GfxWriteTextureDescriptor& d)
{
    ar.value(d);
    ar.handle(d.texture);
}

template <typename A>
void serialize(A& ar, GfxPipelineBarrierDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.values(d.memoryBarriers, d.memoryBarrierCount);
    ar.array(d.bufferBarriers, d.bufferBarrierCount, [&](GfxBufferBarrier& barrier) {
        ar.value(barrier);
        ar.handle(barrier.buffer);
    });
    ar.array(d.textureBarriers, d.textureBarrierCount, [&](GfxTextureBarrier& barrier) {
        ar.value(barrier);
        ar.handle(barrier.texture);
    });
}

template <typename A>
void serialize(A& ar, GfxSubmitDescriptor& d)
{
    ar.value(d);
    ar.chain(d.pNext);
    ar.handles(d.commandEncoders, d.commandEncoderCount);
    ar.handles(d.waitSemaphores, d.waitSemaphoreCount);
    ar.optionalValues(d.waitValues, d.waitSemaphoreCount);
    ar.optionalValues(d.waitStages, d.waitSemaphoreCount);
    ar.handles(d.signalSemaphores, d.signalSemaphoreCount);
    ar.optionalValues(d.signalValues, d.signalSemaphoreCount);
    ar.handle(d.signalFence);
}

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H
