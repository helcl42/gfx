#include "Handshake.h"

#include "Wire.h"

#include <gfx/gfx.h>

#include <cstring>
#include <type_traits>

namespace gfx::backend::remote::protocol {

namespace {

    constexpr char MAGIC[4] = { 'G', 'F', 'X', 'R' };

    // Hashes each type's fields: kind and wire size, in order
    class Shape {
    public:
        Shape()
        {
            mix(PROTOCOL_VERSION);
        }

        template <typename T>
        void add()
        {
            const T value{};
            visit(value);
        }

        uint64_t hash() const
        {
            return m_hash;
        }

    private:
        enum Kind : uint64_t {
            Scalar = 1,
            Pointer,
            Custom,
            StructBegin,
            StructEnd,
        };

        void mix(uint64_t value)
        {
            m_hash = (m_hash ^ value) * 1099511628211ull;
        }

        template <typename T>
        void visit(const T& value)
        {
            if constexpr (requires(Writer& writer) { writeValue(writer, value); }) {
                Writer writer;
                writer.value(value);
                mix(Custom);
                mix(writer.size());
            } else if constexpr (std::is_pointer_v<T>) {
                mix(Pointer);
            } else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
                Writer writer;
                writer.value(value);
                mix(Scalar);
                mix(writer.size());
            } else {
                mix(StructBegin);
                forEachField(value, [this](const auto& field) { visit(field); });
                mix(StructEnd);
            }
        }

        uint64_t m_hash = 14695981039346656037ull;
    };

    template <typename... T>
    uint64_t fingerprintOf()
    {
        Shape shape;
        (shape.add<T>(), ...);
        return shape.hash();
    }

} // namespace

// Every struct and enum of gfx.h that crosses the wire, inside a descriptor or on its own
uint64_t layoutFingerprint()
{
    static const uint64_t fingerprint = fingerprintOf<Command, MessageKind, GfxResult, GfxStructureType, GfxFormat,
        GfxChainHeader, GfxColor, GfxExtent2D, GfxExtent3D, GfxOrigin2D, GfxOrigin3D, GfxViewport, GfxScissorRect,
        GfxDrawIndirectCommand, GfxDrawIndexedIndirectCommand, GfxDispatchIndirectCommand, GfxMemoryBarrier, GfxBufferBarrier,
        GfxTextureBarrier, GfxLoadStoreOps, GfxRenderPassColorAttachmentTarget, GfxRenderPassColorAttachment,
        GfxRenderPassDepthStencilAttachmentTarget, GfxRenderPassDepthStencilAttachment, GfxRenderPassDescriptor,
        GfxRenderPassMultiviewDescriptor, GfxFramebufferAttachment, GfxFramebufferDescriptor, GfxRenderPassBeginDescriptor,
        GfxComputePassBeginDescriptor, GfxRenderBundleEncoderDescriptor, GfxCopyBufferToBufferDescriptor,
        GfxCopyBufferToTextureDescriptor, GfxCopyTextureToBufferDescriptor, GfxCopyTextureToTextureDescriptor,
        GfxBlitTextureToTextureDescriptor, GfxWriteTextureDescriptor, GfxPipelineBarrierDescriptor, GfxInstanceDescriptor,
        GfxAdapterDescriptor, GfxAdapterInfo, GfxTextureInfo, GfxBufferInfo, GfxDeviceLimits, GfxQueueFamilyProperties,
        GfxQueueRequest, GfxDeviceDescriptor, GfxBufferDescriptor, GfxBufferImportDescriptor, GfxTextureDescriptor,
        GfxTextureImportDescriptor, GfxTextureViewDescriptor, GfxSamplerDescriptor, GfxShaderDescriptor, GfxConstantValue,
        GfxConstantEntry, GfxBlendComponent, GfxBlendState, GfxColorTargetState, GfxVertexAttribute, GfxVertexBufferLayout,
        GfxVertexState, GfxFragmentState, GfxComputeState, GfxPrimitiveState, GfxStencilFaceState, GfxDepthStencilState,
        GfxRenderPipelineDescriptor, GfxComputePipelineDescriptor, GfxBindGroupLayoutEntry, GfxBindGroupLayoutDescriptor,
        GfxBindGroupEntry, GfxBindGroupDescriptor, GfxFenceDescriptor, GfxSemaphoreDescriptor, GfxQuerySetDescriptor,
        GfxOcclusionQueryDescriptor, GfxQueueInfo, GfxNativeExtensionsDescriptor, GfxNativeLayersDescriptor,
        GfxCommandEncoderDescriptor, GfxSubmitDescriptor>();
    return fingerprint;
}

Greeting greetServer(transport::Transport& stream, GfxBackend& serverBackend)
{
    const uint64_t fingerprint = layoutFingerprint();
    uint8_t hello[sizeof(MAGIC) + sizeof(fingerprint)];
    std::memcpy(hello, MAGIC, sizeof(MAGIC));
    std::memcpy(hello + sizeof(MAGIC), &fingerprint, sizeof(fingerprint));
    uint8_t accepted = 0;
    if (!stream.send(hello, sizeof(hello)) || !stream.receive(&accepted, sizeof(accepted))) {
        return Greeting::Lost;
    }
    if (accepted != 1) {
        return Greeting::Refused;
    }
    int32_t backend = 0;
    if (!stream.receive(&backend, sizeof(backend))) {
        return Greeting::Lost;
    }
    serverBackend = static_cast<GfxBackend>(backend);
    return Greeting::Accepted;
}

Greeting greetClient(transport::Transport& stream, GfxBackend backend)
{
    uint8_t hello[sizeof(MAGIC) + sizeof(uint64_t)];
    if (!stream.receive(hello, sizeof(hello))) {
        return Greeting::Lost;
    }
    uint64_t fingerprint = 0;
    std::memcpy(&fingerprint, hello + sizeof(MAGIC), sizeof(fingerprint));
    const bool matches = std::memcmp(hello, MAGIC, sizeof(MAGIC)) == 0 && fingerprint == layoutFingerprint();
    const uint8_t accepted = matches ? 1 : 0;
    if (!stream.send(&accepted, sizeof(accepted))) {
        return Greeting::Lost;
    }
    if (!matches) {
        return Greeting::Refused;
    }
    const int32_t value = backend;
    return stream.send(&value, sizeof(value)) ? Greeting::Accepted : Greeting::Lost;
}

} // namespace gfx::backend::remote::protocol
