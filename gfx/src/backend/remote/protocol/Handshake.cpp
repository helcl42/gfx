#include "Handshake.h"

#include "Wire.h"

#include <gfx/gfx.h>

#include <cstring>
#include <initializer_list>

namespace gfx::backend::remote::protocol {

namespace {

    constexpr char MAGIC[4] = { 'G', 'F', 'X', 'R' };

    template <typename... T>
    constexpr uint64_t fingerprintOf()
    {
        uint64_t hash = 14695981039346656037ull;
        for (const uint64_t value : { uint64_t{ PROTOCOL_VERSION }, uint64_t{ sizeof(T) }..., uint64_t{ alignof(T) }... }) {
            hash = (hash ^ value) * 1099511628211ull;
        }
        return hash;
    }

    // Every struct and enum of gfx.h that crosses the wire, inside a descriptor or on its own
    constexpr uint64_t FINGERPRINT = fingerprintOf<Command, MessageKind, GfxResult, GfxStructureType, GfxFormat,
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

} // namespace

uint64_t layoutFingerprint()
{
    return FINGERPRINT;
}

Greeting greetServer(transport::Transport& transport)
{
    uint8_t hello[sizeof(MAGIC) + sizeof(FINGERPRINT)];
    std::memcpy(hello, MAGIC, sizeof(MAGIC));
    std::memcpy(hello + sizeof(MAGIC), &FINGERPRINT, sizeof(FINGERPRINT));
    uint8_t accepted = 0;
    if (!transport.send(hello, sizeof(hello)) || !transport.receive(&accepted, sizeof(accepted))) {
        return Greeting::Lost;
    }
    return accepted == 1 ? Greeting::Accepted : Greeting::Refused;
}

Greeting greetClient(transport::Transport& transport)
{
    uint8_t hello[sizeof(MAGIC) + sizeof(FINGERPRINT)];
    if (!transport.receive(hello, sizeof(hello))) {
        return Greeting::Lost;
    }
    uint64_t fingerprint = 0;
    std::memcpy(&fingerprint, hello + sizeof(MAGIC), sizeof(fingerprint));
    const bool matches = std::memcmp(hello, MAGIC, sizeof(MAGIC)) == 0 && fingerprint == FINGERPRINT;
    const uint8_t accepted = matches ? 1 : 0;
    if (!transport.send(&accepted, sizeof(accepted))) {
        return Greeting::Lost;
    }
    return matches ? Greeting::Accepted : Greeting::Refused;
}

} // namespace gfx::backend::remote::protocol
