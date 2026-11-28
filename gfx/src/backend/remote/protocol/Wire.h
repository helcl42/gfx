#ifndef GFX_BACKEND_REMOTE_PROTOCOL_WIRE_H
#define GFX_BACKEND_REMOTE_PROTOCOL_WIRE_H

#include <gfx/gfx.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace gfx::backend::remote::protocol {

// Client to server: [uint32 payload size][uint16 command][uint32 request][payload]; request is 0 when no reply is awaited
enum class Command : uint16_t {
    CreateInstance = 1,
    InstanceDestroy,
    InstanceRequestAdapter,
    InstanceEnumerateAdapters,

    AdapterCreateDevice,
    AdapterGetInfo,
    AdapterGetLimits,
    AdapterEnumerateQueueFamilies,
    AdapterEnumerateExtensions,

    DeviceDestroy,
    DeviceGetQueue,
    DeviceGetQueueByIndex,
    DeviceWaitIdle,
    DeviceGetLimits,
    DeviceSupportsShaderFormat,
    DeviceSupportsFormat,

    QueueSubmit,
    QueueWriteBuffer,
    QueueWriteTexture,
    QueueWaitIdle,

    DeviceCreateSwapchain,
    SwapchainDestroy,
    SwapchainAcquireNextImage,
    SwapchainPresent,

    DeviceCreateBuffer,
    BufferDestroy,
    BufferMap,
    BufferUnmap,
    BufferFlushMappedRange,
    BufferInvalidateMappedRange,

    DeviceCreateTexture,
    TextureDestroy,
    TextureGetLayout,
    TextureCreateView,
    TextureViewDestroy,

    DeviceCreateSampler,
    SamplerDestroy,
    DeviceCreateShader,
    ShaderDestroy,
    DeviceCreateBindGroupLayout,
    BindGroupLayoutDestroy,
    DeviceCreateBindGroup,
    BindGroupDestroy,
    DeviceCreateRenderPipeline,
    RenderPipelineDestroy,
    DeviceCreateComputePipeline,
    ComputePipelineDestroy,
    DeviceCreateRenderPass,
    RenderPassDestroy,
    DeviceCreateFramebuffer,
    FramebufferDestroy,

    DeviceCreateCommandEncoder,
    DeviceCreateRenderBundleCommandEncoder,
    CommandEncoderDestroy,
    CommandEncoderBeginRenderPass,
    CommandEncoderBeginComputePass,
    CommandEncoderCopyBufferToBuffer,
    CommandEncoderCopyBufferToTexture,
    CommandEncoderCopyTextureToBuffer,
    CommandEncoderCopyTextureToTexture,
    CommandEncoderBlitTextureToTexture,
    CommandEncoderPipelineBarrier,
    CommandEncoderGenerateMipmaps,
    CommandEncoderGenerateMipmapsRange,
    CommandEncoderWriteTimestamp,
    CommandEncoderResetQuerySet,
    CommandEncoderResolveQuerySet,
    CommandEncoderEnd,
    CommandEncoderBegin,

    RenderPassEncoderSetPipeline,
    RenderPassEncoderSetBindGroup,
    RenderPassEncoderSetVertexBuffer,
    RenderPassEncoderSetIndexBuffer,
    RenderPassEncoderSetViewport,
    RenderPassEncoderSetScissorRect,
    RenderPassEncoderSetBlendConstant,
    RenderPassEncoderSetStencilReference,
    RenderPassEncoderDraw,
    RenderPassEncoderDrawIndexed,
    RenderPassEncoderDrawIndirect,
    RenderPassEncoderDrawIndexedIndirect,
    RenderPassEncoderBeginOcclusionQuery,
    RenderPassEncoderEndOcclusionQuery,
    RenderPassEncoderEnd,
    RenderPassEncoderExecuteBundles,

    ComputePassEncoderSetPipeline,
    ComputePassEncoderSetBindGroup,
    ComputePassEncoderDispatch,
    ComputePassEncoderDispatchIndirect,
    ComputePassEncoderEnd,

    DeviceCreateFence,
    FenceDestroy,
    FenceGetStatus,
    FenceWait,
    FenceReset,

    DeviceCreateSemaphore,
    SemaphoreDestroy,
    SemaphoreSignal,
    SemaphoreWait,
    SemaphoreGetValue,

    DeviceCreateQuerySet,
    QuerySetDestroy,

    DeviceCreateLink,
    DeviceLinkDestroy,
    DeviceLinkTransfer,
};

// Server to client: [uint32 payload size][uint8 kind][payload]
enum class MessageKind : uint8_t {
    Reply = 1, // The command's request, GfxResult, then the output when it succeeded; replies may come out of order
    Error = 2, // Command, GfxResult of a command whose reply nobody awaits
};

// Presents of one swapchain that may be on their way at once; the server keeps a readback for each
inline constexpr uint32_t PRESENTS_IN_FLIGHT = 2;

// Raised when the wire format changes in a way the struct sizes do not show
inline constexpr uint32_t PROTOCOL_VERSION = 1;

inline constexpr size_t COMMAND_HEADER_SIZE = sizeof(uint32_t) + sizeof(Command) + sizeof(uint32_t);
inline constexpr size_t MESSAGE_HEADER_SIZE = sizeof(uint32_t) + sizeof(MessageKind);

// A string is its uint32 length and bytes; this length marks a null pointer
inline constexpr uint32_t NULL_STRING = 0xFFFFFFFFu;

// The layouts gfxDeviceGetAccessFlagsForLayout answers for, UNDEFINED through PRESENT_SRC
inline constexpr uint32_t TEXTURE_LAYOUT_COUNT = GFX_TEXTURE_LAYOUT_PRESENT_SRC + 1;

// Both ends must share one ABI: structs travel as raw bytes, then pointers and handles are patched
class Writer {
public:
    void bytes(const void* data, size_t size);
    void string(const char* text);

    template <typename T>
    void value(const T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(&value, sizeof(T));
    }

    void patch(size_t offset, uint32_t value);
    const uint8_t* data() const;
    size_t size() const;
    void clear();

private:
    std::vector<uint8_t> m_data;
};

class Reader {
public:
    Reader(const uint8_t* data, size_t size);

    void bytes(void* out, size_t size);
    const uint8_t* view(size_t size);

    template <typename T>
    void value(T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(&value, sizeof(T));
    }

    template <typename T>
    T value()
    {
        T result{};
        value(result);
        return result;
    }

    size_t remaining() const;
    bool ok() const;
    void fail();

private:
    const uint8_t* m_data;
    size_t m_size;
    size_t m_offset{};
    bool m_ok{ true };
};

// Zeroed storage for one decoded message
class Arena {
public:
    template <typename T>
    T* make(size_t count)
    {
        if (count == 0) {
            return nullptr;
        }
        const size_t blocks = (sizeof(T) * count + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t);
        return reinterpret_cast<T*>(m_blocks.emplace_back(blocks).data());
    }

    void clear();

private:
    std::vector<std::vector<std::max_align_t>> m_blocks;
};

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_WIRE_H
