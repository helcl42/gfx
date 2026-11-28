#ifndef GFX_BACKEND_REMOTE_SERVER_DISPATCH_H
#define GFX_BACKEND_REMOTE_SERVER_DISPATCH_H

#include "Decoder.h"
#include "Server.h"

#include "backend/remote/protocol/Serialization.h"
#include "backend/remote/protocol/Wire.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <utility>

// What the server's source files share: helpers and the member templates that decode, create, destroy and answer
namespace gfx::backend::remote::server {

// Offscreen textures are never presented, so whatever the client meant for its window is left ready to copy
inline GfxTextureLayout offscreen(GfxTextureLayout layout)
{
    return layout == GFX_TEXTURE_LAYOUT_PRESENT_SRC ? GFX_TEXTURE_LAYOUT_TRANSFER_SRC : layout;
}

template <typename D>
void adapt(D&)
{
}

inline void adapt(GfxRenderPassDescriptor& descriptor)
{
    for (uint32_t i = 0; i < descriptor.colorAttachmentCount; ++i) {
        auto& attachment = const_cast<GfxRenderPassColorAttachment&>(descriptor.colorAttachments[i]);
        attachment.target.finalLayout = offscreen(attachment.target.finalLayout);
        if (attachment.resolveTarget) {
            auto& resolve = const_cast<GfxRenderPassColorAttachmentTarget&>(*attachment.resolveTarget);
            resolve.finalLayout = offscreen(resolve.finalLayout);
        }
    }
}

inline void adapt(GfxPipelineBarrierDescriptor& descriptor)
{
    for (uint32_t i = 0; i < descriptor.textureBarrierCount; ++i) {
        auto& barrier = const_cast<GfxTextureBarrier&>(descriptor.textureBarriers[i]);
        barrier.oldLayout = offscreen(barrier.oldLayout);
        barrier.newLayout = offscreen(barrier.newLayout);
    }
}

// A pass encoder's end is its destruction
inline GfxResult destroyObject(GfxInstance object) { return gfxInstanceDestroy(object); }
inline GfxResult destroyObject(GfxDevice object) { return gfxDeviceDestroy(object); }
inline GfxResult destroyObject(GfxBuffer object) { return gfxBufferDestroy(object); }
inline GfxResult destroyObject(GfxTexture object) { return gfxTextureDestroy(object); }
inline GfxResult destroyObject(GfxTextureView object) { return gfxTextureViewDestroy(object); }
inline GfxResult destroyObject(GfxSampler object) { return gfxSamplerDestroy(object); }
inline GfxResult destroyObject(GfxShader object) { return gfxShaderDestroy(object); }
inline GfxResult destroyObject(GfxBindGroupLayout object) { return gfxBindGroupLayoutDestroy(object); }
inline GfxResult destroyObject(GfxBindGroup object) { return gfxBindGroupDestroy(object); }
inline GfxResult destroyObject(GfxRenderPipeline object) { return gfxRenderPipelineDestroy(object); }
inline GfxResult destroyObject(GfxComputePipeline object) { return gfxComputePipelineDestroy(object); }
inline GfxResult destroyObject(GfxRenderPass object) { return gfxRenderPassDestroy(object); }
inline GfxResult destroyObject(GfxFramebuffer object) { return gfxFramebufferDestroy(object); }
inline GfxResult destroyObject(GfxCommandEncoder object) { return gfxCommandEncoderDestroy(object); }
inline GfxResult destroyObject(GfxRenderPassEncoder object) { return gfxRenderPassEncoderEnd(object); }
inline GfxResult destroyObject(GfxComputePassEncoder object) { return gfxComputePassEncoderEnd(object); }
inline GfxResult destroyObject(GfxFence object) { return gfxFenceDestroy(object); }
inline GfxResult destroyObject(GfxSemaphore object) { return gfxSemaphoreDestroy(object); }
inline GfxResult destroyObject(GfxQuerySet object) { return gfxQuerySetDestroy(object); }

template <typename H>
H Server::object(protocol::Reader& reader) const
{
    return m_objects.get<H>(reader.value<uint64_t>());
}

template <typename D>
bool Server::decode(protocol::Reader& reader, D& descriptor, const D*& decoded)
{
    decoded = nullptr;
    if (!reader.value<bool>()) {
        return reader.ok();
    }
    Decoder decoder(reader, m_arena, m_objects);
    protocol::serialize(decoder, descriptor);
    if (!reader.ok()) {
        return false;
    }
    if (decoder.unknown()) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return false;
    }
    adapt(descriptor);
    decoded = &descriptor;
    return true;
}

template <typename Parent, typename D, typename H>
void Server::create(protocol::Reader& reader, GfxResult (*function)(Parent, const D*, H*))
{
    const auto parentId = reader.value<uint64_t>();
    const auto id = reader.value<uint64_t>();
    D descriptor{};
    const D* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        return;
    }
    H handle = nullptr;
    if (check(function(m_objects.get<Parent>(parentId), decoded, &handle))) {
        m_objects.put(id, parentId, handle, [handle] { destroyObject(handle); });
    }
}

template <typename H>
void Server::destroy(uint64_t id)
{
    const auto handle = m_objects.get<H>(id);
    m_objects.erase(id);
    check(destroyObject(handle));
}

template <typename D>
void Server::record(protocol::Reader& reader, GfxResult (*function)(GfxCommandEncoder, const D*))
{
    const auto encoder = object<GfxCommandEncoder>(reader);
    D descriptor{};
    const D* decoded = nullptr;
    if (decode(reader, descriptor, decoded)) {
        check(function(encoder, decoded));
    }
}

template <typename F>
void Server::reply(GfxResult result, F&& write)
{
    sendReply(m_request, result, std::forward<F>(write));
    m_request = 0;
}

template <typename F>
void Server::sendReply(uint32_t request, GfxResult result, F&& write)
{
    m_output.clear();
    m_output.value(uint32_t{});
    m_output.value(protocol::MessageKind::Reply);
    m_output.value(request);
    m_output.value(result);
    if (result == GFX_RESULT_SUCCESS) {
        write(m_output);
    }
    m_output.patch(0, static_cast<uint32_t>(m_output.size() - protocol::MESSAGE_HEADER_SIZE));
    m_transport->send(m_output.data(), m_output.size());
}

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_DISPATCH_H
