#ifndef GFX_BACKEND_REMOTE_PROTOCOL_WIRE_H
#define GFX_BACKEND_REMOTE_PROTOCOL_WIRE_H

#include "Fields.h"

#include <gfx/gfx.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

namespace gfx::backend::remote::protocol {

// What the client asks of the server, each after a CommandHeader; Signatures.h gives each command's arguments
enum class Command : uint16_t {
    CreateInstance = 1,
    InstanceDestroy,
    InstanceRequestAdapter,
    InstanceEnumerateAdapters,

    AdapterCreateDevice,
    AdapterGetLimits,

    DeviceDestroy,
    DeviceGetQueue,
    DeviceGetQueueByIndex,
    DeviceWaitIdle,
    DeviceGetLimits,
    DeviceSupportsShaderFormat,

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

    DeviceCreateDownloadLink,
    DeviceCreateUploadLink,
    DeviceLinkDestroy,
    DeviceLinkDownload,
    DeviceLinkUpload,

    // Not a command: one past the last
    Count,
};

// What the server tells the client, each after a MessageHeader
enum class MessageKind : uint8_t {
    Reply = 1, // A ReplyHeader, then the command's outputs when it succeeded; replies may come out of order
    Error = 2, // A CommandError
    Log = 3, // A LogHeader, then the text the server logged while running the client's commands
};

// Every message starts with the size of what follows its header
struct CommandHeader {
    uint32_t size;
    Command command;
    uint32_t request; // 0 when no reply is awaited
};

struct MessageHeader {
    uint32_t size;
    MessageKind kind;
};

struct ReplyHeader {
    uint32_t request;
    GfxResult result;
};

// A command whose reply nobody awaits failed
struct CommandError {
    Command command;
    GfxResult result;
};

struct LogHeader {
    GfxLogLevel level;
};

inline auto fields(CommandHeader& v) { return std::tie(v.size, v.command, v.request); }
inline auto fields(MessageHeader& v) { return std::tie(v.size, v.kind); }
inline auto fields(ReplyHeader& v) { return std::tie(v.request, v.result); }
inline auto fields(CommandError& v) { return std::tie(v.command, v.result); }
inline auto fields(LogHeader& v) { return std::tie(v.level); }

// Presents of one swapchain that may be on their way at once; the server keeps a readback for each
inline constexpr uint32_t PRESENTS_IN_FLIGHT = 2;

// Raised when the protocol changes in a way the struct fields do not show
inline constexpr uint32_t PROTOCOL_VERSION = 11;

// CommandHeader and MessageHeader on the wire
inline constexpr size_t COMMAND_HEADER_SIZE = sizeof(uint32_t) + sizeof(Command) + sizeof(uint32_t);
inline constexpr size_t MESSAGE_HEADER_SIZE = sizeof(uint32_t) + sizeof(MessageKind);

// A string is its uint32 length and bytes; this length marks a null pointer
inline constexpr uint32_t NULL_STRING = 0xFFFFFFFFu;

// The layouts gfxDeviceGetAccessFlagsForLayout answers for, UNDEFINED through PRESENT_SRC
inline constexpr uint32_t TEXTURE_LAYOUT_COUNT = GFX_TEXTURE_LAYOUT_PRESENT_SRC + 1;

// The formats a device reports support for when it is created, UNDEFINED through the last one
inline constexpr uint32_t FORMAT_COUNT = GFX_FORMAT_ASTC_12X12_UNORM_SRGB + 1;

// Values travel little-endian, the same on every ABI: structs field by field, scalars as WireScalar, pointers not at all
static_assert(std::endian::native == std::endian::little);

// long, unsigned long and size_t take 8 bytes on the wire whatever the ABI
template <typename T>
using WireScalar = std::conditional_t<std::is_same_v<T, long>, int64_t, std::conditional_t<std::is_same_v<T, unsigned long>, uint64_t, T>>;

class Writer {
public:
    void bytes(const void* data, size_t size);
    void string(const char* text);

    template <typename T>
    void value(const T& value)
    {
        if constexpr (std::is_pointer_v<T>) {
        } else if constexpr (requires { writeValue(*this, value); }) {
            writeValue(*this, value);
        } else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
            const WireScalar<T> scalar = value;
            bytes(&scalar, sizeof(scalar));
        } else {
            forEachField(value, [this](const auto& field) { this->value(field); });
        }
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
    // As Writer::string wrote it; empty for a null pointer or when the message ends first
    std::optional<std::string_view> string();

    template <typename T>
    void value(T& value)
    {
        if constexpr (std::is_pointer_v<T>) {
            value = nullptr;
        } else if constexpr (requires { readValue(*this, value); }) {
            readValue(*this, value);
        } else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
            WireScalar<T> scalar{};
            bytes(&scalar, sizeof(scalar));
            value = static_cast<T>(scalar);
        } else {
            forEachField(value, [this](auto& field) { this->value(field); });
        }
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

template <typename T, size_t N>
void writeValue(Writer& writer, const std::array<T, N>& items)
{
    for (const T& item : items) {
        writer.value(item);
    }
}

template <typename T, size_t N>
void readValue(Reader& reader, std::array<T, N>& items)
{
    for (T& item : items) {
        reader.value(item);
    }
}

inline void writeValue(Writer& writer, const std::string& text)
{
    writer.value(static_cast<uint32_t>(text.size()));
    writer.bytes(text.data(), text.size());
}

inline void readValue(Reader& reader, std::string& text)
{
    text = reader.string().value_or(std::string_view());
}

template <typename T>
void writeValue(Writer& writer, const std::vector<T>& items)
{
    writer.value(static_cast<uint32_t>(items.size()));
    for (const T& item : items) {
        writer.value(item);
    }
}

// Each item takes at least a byte, so a longer count fails the reader
template <typename T>
void readValue(Reader& reader, std::vector<T>& items)
{
    const auto count = reader.value<uint32_t>();
    if (count > reader.remaining()) {
        reader.fail();
        return;
    }
    items.resize(count);
    for (T& item : items) {
        reader.value(item);
    }
}

// Every member of the union fits in its first 4 bytes
inline void writeValue(Writer& writer, const GfxConstantValue& value)
{
    static_assert(sizeof(GfxConstantValue) == sizeof(uint32_t));
    writer.bytes(&value, sizeof(value));
}

inline void readValue(Reader& reader, GfxConstantValue& value)
{
    reader.bytes(&value, sizeof(value));
}

// The union's buffer range travels; its handles go through the archive
inline void writeValue(Writer& writer, const GfxBindGroupEntry& entry)
{
    writer.value(entry.binding);
    writer.value(entry.arrayElement);
    writer.value(entry.type);
    if (entry.type == GFX_BIND_GROUP_ENTRY_TYPE_BUFFER) {
        writer.value(entry.resource.buffer.offset);
        writer.value(entry.resource.buffer.size);
    }
}

inline void readValue(Reader& reader, GfxBindGroupEntry& entry)
{
    entry = {};
    reader.value(entry.binding);
    reader.value(entry.arrayElement);
    reader.value(entry.type);
    if (entry.type == GFX_BIND_GROUP_ENTRY_TYPE_BUFFER) {
        reader.value(entry.resource.buffer.offset);
        reader.value(entry.resource.buffer.size);
    }
}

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
