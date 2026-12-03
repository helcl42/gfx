#ifndef GFX_BACKEND_REMOTE_PROTOCOL_SIGNATURES_H
#define GFX_BACKEND_REMOTE_PROTOCOL_SIGNATURES_H

#include "Serialization.h"
#include "Wire.h"

#include "link/Link.h"
#include "link/Plan.h"

#include "../codec/Codec.h"

#include <gfx/gfx.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// What each command carries: the client writes its arguments as these types and the server reads them as the same
// ones, each laid out by argument(); an output comes back in the reply
namespace gfx::backend::remote::protocol {

// The bytes of a mapped range, which the reply carries into the client's copy of the mapping
struct MappedRange {
    void* data;
    uint64_t size;
};

inline void writeValue(Writer& writer, const MappedRange& range)
{
    writer.bytes(range.data, static_cast<size_t>(range.size));
}

inline void readValue(Reader& reader, MappedRange& range)
{
    reader.bytes(range.data, static_cast<size_t>(range.size));
}

// What the client keeps of an adapter
struct AdapterDescription {
    std::string name;
    std::string driverDescription;
    uint32_t vendorID;
    uint32_t deviceID;
    GfxAdapterType adapterType;
    GfxBackend backend;
    std::vector<GfxQueueFamilyProperties> queueFamilies;
    std::vector<std::string> extensions;
};

inline auto fields(AdapterDescription& v) { return std::tie(v.name, v.driverDescription, v.vendorID, v.deviceID, v.adapterType, v.backend, v.queueFamilies, v.extensions); }

// The server's answers the client keeps of a device, taken when it is created
struct DeviceTraits {
    std::array<GfxAccessFlags, TEXTURE_LAYOUT_COUNT> accessFlags;
    std::array<bool, FORMAT_COUNT> supportedFormats;
    uint32_t defaultQueueFamily;
};

inline auto fields(DeviceTraits& v) { return std::tie(v.accessFlags, v.supportedFormats, v.defaultQueueFamily); }

namespace detail {

    template <typename F>
    struct FunctionParameters;

    template <typename R, typename... P>
    struct FunctionParameters<R (*)(P...)> {
        using Type = std::tuple<P...>;
    };

} // namespace detail

template <auto Function>
using ParametersOf = typename detail::FunctionParameters<decltype(Function)>::Type;

// Runs Function with the arguments as the client passed them
template <auto Function>
struct Runs {
    static constexpr auto run = Function;
    using Parameters = ParametersOf<Function>;
};

// Creates an object with Function: the parent's id, the id the client gave the new object, and the descriptor
template <auto Function>
struct Creates {
    static constexpr auto create = Function;
    using Parent = std::tuple_element_t<0, ParametersOf<Function>>;
    using Descriptor = std::tuple_element_t<1, ParametersOf<Function>>;
    using Created = std::remove_pointer_t<std::tuple_element_t<2, ParametersOf<Function>>>;
    using Parameters = std::tuple<uint64_t, uint64_t, Descriptor>;
};

// Destroys an object of type H, found by its id
template <typename H>
struct Destroys {
    using Destroyed = H;
    using Parameters = std::tuple<uint64_t>;
};

// Handled by hand on the server, with these parameters
template <typename... P>
struct Carries {
    using Parameters = std::tuple<P...>;
};

// The API passes an array as a pointer and a count, which travel as one List; data travels as Bytes
inline GfxResult renderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, uint32_t index, GfxBindGroup bindGroup, List<uint32_t> dynamicOffsets)
{
    return gfxRenderPassEncoderSetBindGroup(renderPassEncoder, index, bindGroup, dynamicOffsets.items, dynamicOffsets.count);
}

inline GfxResult renderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, List<GfxCommandEncoder> bundleEncoders)
{
    return gfxRenderPassEncoderExecuteBundles(renderPassEncoder, bundleEncoders.items, bundleEncoders.count);
}

inline GfxResult computePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, uint32_t index, GfxBindGroup bindGroup, List<uint32_t> dynamicOffsets)
{
    return gfxComputePassEncoderSetBindGroup(computePassEncoder, index, bindGroup, dynamicOffsets.items, dynamicOffsets.count);
}

inline GfxResult queueWriteBuffer(GfxQueue queue, GfxBuffer buffer, uint64_t offset, Bytes data)
{
    return gfxQueueWriteBuffer(queue, buffer, offset, data.data, data.size);
}

inline GfxResult queueWriteTexture(GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, Bytes data)
{
    return gfxQueueWriteTexture(queue, descriptor, data.data, data.size);
}

template <Command C>
struct Signature;

// Ids stand for the objects only the server's own tables know, and for parents the new object is kept under
template <>
struct Signature<Command::CreateInstance> : Carries<uint64_t, const GfxInstanceDescriptor*> {};
template <>
struct Signature<Command::InstanceDestroy> : Destroys<GfxInstance> {};
template <>
struct Signature<Command::InstanceRequestAdapter> : Carries<uint64_t, uint64_t, const GfxAdapterDescriptor*, AdapterDescription*> {};
// The ids to keep the adapters under; the count of all adapters, and a description of each one kept
template <>
struct Signature<Command::InstanceEnumerateAdapters> : Carries<uint64_t, List<uint64_t>, uint32_t*, std::vector<AdapterDescription>*> {};

template <>
struct Signature<Command::AdapterCreateDevice> : Carries<uint64_t, uint64_t, const GfxDeviceDescriptor*, DeviceTraits*> {};
template <>
struct Signature<Command::AdapterGetLimits> : Runs<gfxAdapterGetLimits> {};

template <>
struct Signature<Command::DeviceDestroy> : Destroys<GfxDevice> {};
template <>
struct Signature<Command::DeviceGetQueue> : Carries<uint64_t, uint64_t, GfxQueueInfo*> {};
template <>
struct Signature<Command::DeviceGetQueueByIndex> : Carries<uint64_t, uint64_t, uint32_t, uint32_t, GfxQueueInfo*> {};
template <>
struct Signature<Command::DeviceWaitIdle> : Runs<gfxDeviceWaitIdle> {};
template <>
struct Signature<Command::DeviceGetLimits> : Runs<gfxDeviceGetLimits> {};
template <>
struct Signature<Command::DeviceSupportsShaderFormat> : Runs<gfxDeviceSupportsShaderFormat> {};

template <>
struct Signature<Command::QueueSubmit> : Runs<gfxQueueSubmit> {};
template <>
struct Signature<Command::QueueWriteBuffer> : Runs<queueWriteBuffer> {};
template <>
struct Signature<Command::QueueWriteTexture> : Runs<queueWriteTexture> {};
template <>
struct Signature<Command::QueueWaitIdle> : Runs<gfxQueueWaitIdle> {};

// The ids of the views the client hands out for the swapchain's images
template <>
struct Signature<Command::DeviceCreateSwapchain> : Carries<uint64_t, uint64_t, GfxExtent2D, GfxFormat, GfxTextureUsageFlags, codec::Encoding, List<uint64_t>> {};
template <>
struct Signature<Command::SwapchainDestroy> : Carries<uint64_t> {};
template <>
struct Signature<Command::SwapchainAcquireNextImage> : Carries<uint64_t, GfxSemaphore, GfxFence> {};
// The image and the semaphores to wait for; the reply carries the encoded frame
template <>
struct Signature<Command::SwapchainPresent> : Carries<uint64_t, uint32_t, List<GfxSemaphore>> {};

template <>
struct Signature<Command::DeviceCreateBuffer> : Creates<gfxDeviceCreateBuffer> {};
template <>
struct Signature<Command::BufferDestroy> : Carries<uint64_t> {};
template <>
struct Signature<Command::BufferMap> : Carries<uint64_t, uint64_t, uint64_t, MappedRange*> {};
// The client's copy of the mapping
template <>
struct Signature<Command::BufferUnmap> : Carries<uint64_t, Bytes> {};
template <>
struct Signature<Command::BufferFlushMappedRange> : Carries<uint64_t, uint64_t, Bytes> {};
template <>
struct Signature<Command::BufferInvalidateMappedRange> : Carries<uint64_t, uint64_t, uint64_t, MappedRange*> {};

template <>
struct Signature<Command::DeviceCreateTexture> : Creates<gfxDeviceCreateTexture> {};
template <>
struct Signature<Command::TextureDestroy> : Destroys<GfxTexture> {};
template <>
struct Signature<Command::TextureGetLayout> : Runs<gfxTextureGetLayout> {};
template <>
struct Signature<Command::TextureCreateView> : Creates<gfxTextureCreateView> {};
template <>
struct Signature<Command::TextureViewDestroy> : Destroys<GfxTextureView> {};

template <>
struct Signature<Command::DeviceCreateSampler> : Creates<gfxDeviceCreateSampler> {};
template <>
struct Signature<Command::SamplerDestroy> : Destroys<GfxSampler> {};
template <>
struct Signature<Command::DeviceCreateShader> : Creates<gfxDeviceCreateShader> {};
template <>
struct Signature<Command::ShaderDestroy> : Destroys<GfxShader> {};
template <>
struct Signature<Command::DeviceCreateBindGroupLayout> : Creates<gfxDeviceCreateBindGroupLayout> {};
template <>
struct Signature<Command::BindGroupLayoutDestroy> : Destroys<GfxBindGroupLayout> {};
template <>
struct Signature<Command::DeviceCreateBindGroup> : Creates<gfxDeviceCreateBindGroup> {};
template <>
struct Signature<Command::BindGroupDestroy> : Destroys<GfxBindGroup> {};
template <>
struct Signature<Command::DeviceCreateRenderPipeline> : Creates<gfxDeviceCreateRenderPipeline> {};
template <>
struct Signature<Command::RenderPipelineDestroy> : Destroys<GfxRenderPipeline> {};
template <>
struct Signature<Command::DeviceCreateComputePipeline> : Creates<gfxDeviceCreateComputePipeline> {};
template <>
struct Signature<Command::ComputePipelineDestroy> : Destroys<GfxComputePipeline> {};
template <>
struct Signature<Command::DeviceCreateRenderPass> : Creates<gfxDeviceCreateRenderPass> {};
template <>
struct Signature<Command::RenderPassDestroy> : Destroys<GfxRenderPass> {};
template <>
struct Signature<Command::DeviceCreateFramebuffer> : Creates<gfxDeviceCreateFramebuffer> {};
template <>
struct Signature<Command::FramebufferDestroy> : Destroys<GfxFramebuffer> {};

template <>
struct Signature<Command::DeviceCreateCommandEncoder> : Creates<gfxDeviceCreateCommandEncoder> {};
template <>
struct Signature<Command::DeviceCreateRenderBundleCommandEncoder> : Creates<gfxDeviceCreateRenderBundleCommandEncoder> {};
template <>
struct Signature<Command::CommandEncoderDestroy> : Destroys<GfxCommandEncoder> {};
template <>
struct Signature<Command::CommandEncoderBeginRenderPass> : Creates<gfxCommandEncoderBeginRenderPass> {};
template <>
struct Signature<Command::CommandEncoderBeginComputePass> : Creates<gfxCommandEncoderBeginComputePass> {};
template <>
struct Signature<Command::CommandEncoderCopyBufferToBuffer> : Runs<gfxCommandEncoderCopyBufferToBuffer> {};
template <>
struct Signature<Command::CommandEncoderCopyBufferToTexture> : Runs<gfxCommandEncoderCopyBufferToTexture> {};
template <>
struct Signature<Command::CommandEncoderCopyTextureToBuffer> : Runs<gfxCommandEncoderCopyTextureToBuffer> {};
template <>
struct Signature<Command::CommandEncoderCopyTextureToTexture> : Runs<gfxCommandEncoderCopyTextureToTexture> {};
template <>
struct Signature<Command::CommandEncoderBlitTextureToTexture> : Runs<gfxCommandEncoderBlitTextureToTexture> {};
template <>
struct Signature<Command::CommandEncoderPipelineBarrier> : Runs<gfxCommandEncoderPipelineBarrier> {};
template <>
struct Signature<Command::CommandEncoderGenerateMipmaps> : Runs<gfxCommandEncoderGenerateMipmaps> {};
template <>
struct Signature<Command::CommandEncoderGenerateMipmapsRange> : Runs<gfxCommandEncoderGenerateMipmapsRange> {};
template <>
struct Signature<Command::CommandEncoderWriteTimestamp> : Runs<gfxCommandEncoderWriteTimestamp> {};
template <>
struct Signature<Command::CommandEncoderResetQuerySet> : Runs<gfxCommandEncoderResetQuerySet> {};
template <>
struct Signature<Command::CommandEncoderResolveQuerySet> : Runs<gfxCommandEncoderResolveQuerySet> {};
template <>
struct Signature<Command::CommandEncoderEnd> : Runs<gfxCommandEncoderEnd> {};
template <>
struct Signature<Command::CommandEncoderBegin> : Runs<gfxCommandEncoderBegin> {};

template <>
struct Signature<Command::RenderPassEncoderSetPipeline> : Runs<gfxRenderPassEncoderSetPipeline> {};
template <>
struct Signature<Command::RenderPassEncoderSetBindGroup> : Runs<renderPassEncoderSetBindGroup> {};
template <>
struct Signature<Command::RenderPassEncoderSetVertexBuffer> : Runs<gfxRenderPassEncoderSetVertexBuffer> {};
template <>
struct Signature<Command::RenderPassEncoderSetIndexBuffer> : Runs<gfxRenderPassEncoderSetIndexBuffer> {};
template <>
struct Signature<Command::RenderPassEncoderSetViewport> : Runs<gfxRenderPassEncoderSetViewport> {};
template <>
struct Signature<Command::RenderPassEncoderSetScissorRect> : Runs<gfxRenderPassEncoderSetScissorRect> {};
template <>
struct Signature<Command::RenderPassEncoderSetBlendConstant> : Runs<gfxRenderPassEncoderSetBlendConstant> {};
template <>
struct Signature<Command::RenderPassEncoderSetStencilReference> : Runs<gfxRenderPassEncoderSetStencilReference> {};
template <>
struct Signature<Command::RenderPassEncoderDraw> : Runs<gfxRenderPassEncoderDraw> {};
template <>
struct Signature<Command::RenderPassEncoderDrawIndexed> : Runs<gfxRenderPassEncoderDrawIndexed> {};
template <>
struct Signature<Command::RenderPassEncoderDrawIndirect> : Runs<gfxRenderPassEncoderDrawIndirect> {};
template <>
struct Signature<Command::RenderPassEncoderDrawIndexedIndirect> : Runs<gfxRenderPassEncoderDrawIndexedIndirect> {};
template <>
struct Signature<Command::RenderPassEncoderBeginOcclusionQuery> : Runs<gfxRenderPassEncoderBeginOcclusionQuery> {};
template <>
struct Signature<Command::RenderPassEncoderEndOcclusionQuery> : Runs<gfxRenderPassEncoderEndOcclusionQuery> {};
// A pass encoder's end is its destruction
template <>
struct Signature<Command::RenderPassEncoderEnd> : Destroys<GfxRenderPassEncoder> {};
template <>
struct Signature<Command::RenderPassEncoderExecuteBundles> : Runs<renderPassEncoderExecuteBundles> {};

template <>
struct Signature<Command::ComputePassEncoderSetPipeline> : Runs<gfxComputePassEncoderSetPipeline> {};
template <>
struct Signature<Command::ComputePassEncoderSetBindGroup> : Runs<computePassEncoderSetBindGroup> {};
template <>
struct Signature<Command::ComputePassEncoderDispatch> : Runs<gfxComputePassEncoderDispatch> {};
template <>
struct Signature<Command::ComputePassEncoderDispatchIndirect> : Runs<gfxComputePassEncoderDispatchIndirect> {};
template <>
struct Signature<Command::ComputePassEncoderEnd> : Destroys<GfxComputePassEncoder> {};

template <>
struct Signature<Command::DeviceCreateFence> : Creates<gfxDeviceCreateFence> {};
// The fence's id; another thread's wait still pending on it ends with NOT_FOUND
template <>
struct Signature<Command::FenceDestroy> : Carries<uint64_t> {};
template <>
struct Signature<Command::FenceGetStatus> : Runs<gfxFenceGetStatus> {};
// The fence and the timeout; the server answers once the fence signals, serving other commands meanwhile
template <>
struct Signature<Command::FenceWait> : Carries<uint64_t, uint64_t> {};
// The fence's id; another thread's wait still pending on it keeps waiting
template <>
struct Signature<Command::FenceReset> : Carries<uint64_t> {};

template <>
struct Signature<Command::DeviceCreateSemaphore> : Creates<gfxDeviceCreateSemaphore> {};
// The semaphore's id; another thread's wait still pending on it ends with NOT_FOUND
template <>
struct Signature<Command::SemaphoreDestroy> : Carries<uint64_t> {};
template <>
struct Signature<Command::SemaphoreSignal> : Runs<gfxSemaphoreSignal> {};
template <>
struct Signature<Command::SemaphoreWait> : Carries<uint64_t, uint64_t, uint64_t> {};
template <>
struct Signature<Command::SemaphoreGetValue> : Runs<gfxSemaphoreGetValue> {};

template <>
struct Signature<Command::DeviceCreateQuerySet> : Creates<gfxDeviceCreateQuerySet> {};
template <>
struct Signature<Command::QuerySetDestroy> : Destroys<GfxQuerySet> {};

// The server's queue, the encoding, the size, the transfers in flight and the server's step: reading a download's source,
// writing an upload's destination
template <>
struct Signature<Command::DeviceCreateDownloadLink> : Carries<uint64_t, uint64_t, GfxQueue, codec::Encoding, codec::Layout, uint32_t, gfx::link::ReadStep> {};
template <>
struct Signature<Command::DeviceCreateUploadLink> : Carries<uint64_t, uint64_t, GfxQueue, codec::Encoding, codec::Layout, uint32_t, gfx::link::WriteStep> {};
template <>
struct Signature<Command::DeviceLinkDestroy> : Carries<uint64_t> {};
// The semaphores the read waits for; the reply carries the encoded bytes
template <>
struct Signature<Command::DeviceLinkDownload> : Carries<uint64_t, gfx::link::Semaphores> {};
// The semaphores the write waits for and signals, its fence and the encoded bytes
template <>
struct Signature<Command::DeviceLinkUpload> : Carries<uint64_t, gfx::link::Semaphores, gfx::link::Semaphores, GfxFence, Bytes> {};

static_assert([]<size_t... I>(std::index_sequence<I...>) {
    return (requires { typename Signature<static_cast<Command>(I + 1)>::Parameters; } && ...);
}(std::make_index_sequence<static_cast<size_t>(Command::Count) - 1>()),
    "every command needs a Signature");

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_SIGNATURES_H
