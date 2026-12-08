#include "Handshake.h"

#include "Wire.h"

#include <gfx/gfx.h>

#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace gfx::backend::remote::protocol {

namespace {

    constexpr char MAGIC[4] = { 'G', 'F', 'X', 'R' };
    constexpr size_t HELLO_SIZE = sizeof(MAGIC) + sizeof(uint64_t);

    enum class Answer : uint8_t {
        Refused = 0,
        Accepted = 1,
        Unauthorized = 2,
    };

    // In constant time, so timing reveals nothing about a guess
    bool sameToken(const std::string& presented, const std::string& expected)
    {
        uint8_t difference = presented.size() == expected.size() ? 0 : 1;
        for (size_t i = 0; i < expected.size(); ++i) {
            difference |= static_cast<uint8_t>(expected[i] ^ (i < presented.size() ? presented[i] : 0));
        }
        return difference == 0;
    }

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
                forEachField(value, [this](const auto& field) { this->visit(field); });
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

// The hello is the magic, the fingerprint, the token's size and the token. A server refuses a foreign fingerprint
// before reading on, as another version's hello may end there
Greeting greetServer(transport::ITransport& stream, const std::string& token, GfxBackend& serverBackend)
{
    const uint64_t fingerprint = layoutFingerprint();
    const auto tokenSize = static_cast<uint32_t>(token.size());
    std::vector<uint8_t> hello(HELLO_SIZE + sizeof(tokenSize) + token.size());
    std::memcpy(hello.data(), MAGIC, sizeof(MAGIC));
    std::memcpy(hello.data() + sizeof(MAGIC), &fingerprint, sizeof(fingerprint));
    std::memcpy(hello.data() + HELLO_SIZE, &tokenSize, sizeof(tokenSize));
    std::memcpy(hello.data() + HELLO_SIZE + sizeof(tokenSize), token.data(), token.size());
    Answer answer{};
    if (!stream.send(hello.data(), hello.size()) || !stream.receive(&answer, sizeof(answer))) {
        return Greeting::Lost;
    }
    if (answer == Answer::Unauthorized) {
        return Greeting::Unauthorized;
    }
    if (answer != Answer::Accepted) {
        return Greeting::Refused;
    }
    int32_t backend = 0;
    if (!stream.receive(&backend, sizeof(backend))) {
        return Greeting::Lost;
    }
    serverBackend = static_cast<GfxBackend>(backend);
    return Greeting::Accepted;
}

Greeting greetClient(transport::ITransport& stream, const std::string& token, GfxBackend backend)
{
    uint8_t hello[HELLO_SIZE];
    if (!stream.receive(hello, sizeof(hello))) {
        return Greeting::Lost;
    }
    uint64_t fingerprint = 0;
    std::memcpy(&fingerprint, hello + sizeof(MAGIC), sizeof(fingerprint));
    if (std::memcmp(hello, MAGIC, sizeof(MAGIC)) != 0 || fingerprint != layoutFingerprint()) {
        const Answer refused = Answer::Refused;
        return stream.send(&refused, sizeof(refused)) ? Greeting::Refused : Greeting::Lost;
    }
    uint32_t tokenSize = 0;
    if (!stream.receive(&tokenSize, sizeof(tokenSize))) {
        return Greeting::Lost;
    }
    // A longer token is refused unread
    std::string presented;
    if (tokenSize <= GFX_REMOTE_MAX_TOKEN_SIZE) {
        presented.resize(tokenSize);
        if (!stream.receive(presented.data(), presented.size())) {
            return Greeting::Lost;
        }
    }
    if (tokenSize > GFX_REMOTE_MAX_TOKEN_SIZE || (!token.empty() && !sameToken(presented, token))) {
        const Answer unauthorized = Answer::Unauthorized;
        return stream.send(&unauthorized, sizeof(unauthorized)) ? Greeting::Unauthorized : Greeting::Lost;
    }
    const Answer accepted = Answer::Accepted;
    const int32_t value = backend;
    return stream.send(&accepted, sizeof(accepted)) && stream.send(&value, sizeof(value)) ? Greeting::Accepted : Greeting::Lost;
}

} // namespace gfx::backend::remote::protocol
