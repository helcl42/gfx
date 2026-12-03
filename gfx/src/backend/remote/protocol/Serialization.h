#ifndef GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H
#define GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H

#include "link/Link.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <tuple>
#include <type_traits>
#include <variant>

// One description per struct drives both directions: an Archive either writes the fields (client)
// or reads them into decoder storage (server). A struct's plain fields travel first, its counts among
// them, then what each of its pointers and handles holds.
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

// An array as the API passes it, its items and their count
template <typename T>
struct List {
    const T* items;
    uint32_t count;
};

// Bytes the call reads, such as a buffer's new contents
struct Bytes {
    const void* data;
    uint64_t size;
};

// Every type of the API's handles
using Handles = std::tuple<GfxInstance, GfxAdapter, GfxDevice, GfxQueue, GfxBuffer, GfxTexture, GfxTextureView, GfxSampler, GfxShader,
    GfxRenderPipeline, GfxComputePipeline, GfxCommandEncoder, GfxRenderPassEncoder, GfxComputePassEncoder, GfxBindGroup,
    GfxBindGroupLayout, GfxSurface, GfxSwapchain, GfxFence, GfxSemaphore, GfxRenderPass, GfxFramebuffer, GfxQuerySet, GfxDeviceLink>;

template <typename T, typename Types>
inline constexpr bool IS_ONE_OF = false;

template <typename T, typename... Types>
inline constexpr bool IS_ONE_OF<T, std::tuple<Types...>> = (std::is_same_v<T, Types> || ...);

template <typename T>
concept Handle = IS_ONE_OF<T, Handles>;

// A pointer the call writes through; what it points to comes back in the reply
template <typename T>
concept Output = std::is_pointer_v<T> && !Handle<T> && !std::is_const_v<std::remove_pointer_t<T>>;

template <typename A, typename T>
void serialize(A& ar, List<T>& list)
{
    ar.value(list.count);
    if constexpr (Handle<T>) {
        ar.handles(list.items, list.count);
    } else {
        ar.values(list.items, list.count);
    }
}

template <typename A>
void serialize(A& ar, Bytes& bytes)
{
    ar.value(bytes.size);
    ar.bytes(bytes.data, bytes.size);
}

template <typename A>
void serialize(A& ar, gfx::link::Semaphores& semaphores)
{
    ar.value(semaphores.count);
    ar.handles(semaphores.semaphores, semaphores.count);
    ar.optionalValues(semaphores.values, semaphores.count);
}

template <typename A>
void serialize(A& ar, gfx::link::BufferRegion& region)
{
    ar.value(region);
    ar.handle(region.buffer);
}

template <typename A>
void serialize(A& ar, gfx::link::TextureRegion& region)
{
    ar.value(region);
    ar.handle(region.texture);
}

template <typename A, typename... T>
void serialize(A& ar, std::variant<T...>& value)
{
    ar.alternative(value);
}

// How a command's argument travels, by its type: a handle as its object's id, a type with a serialize() through
// it, a const pointer as whether it is null and what it points to, an output not at all, the rest as its value
template <typename A, typename T>
void argument(A& ar, T& value)
{
    if constexpr (Handle<T>) {
        ar.handle(value);
    } else if constexpr (requires { serialize(ar, value); }) {
        serialize(ar, value);
    } else if constexpr (Output<T>) {
        // Comes back in the reply
    } else if constexpr (std::is_pointer_v<T>) {
        ar.optional(value, [&](std::remove_const_t<std::remove_pointer_t<T>>& item) { argument(ar, item); });
    } else {
        ar.value(value);
    }
}

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_SERIALIZATION_H
