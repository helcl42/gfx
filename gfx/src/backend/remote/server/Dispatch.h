#ifndef GFX_BACKEND_REMOTE_SERVER_DISPATCH_H
#define GFX_BACKEND_REMOTE_SERVER_DISPATCH_H

#include "Decoder.h"
#include "Server.h"

#include "backend/remote/protocol/Serialization.h"
#include "backend/remote/protocol/Signatures.h"
#include "backend/remote/protocol/Wire.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

// What the server's source files share: the member templates that read a command's arguments and run it
namespace gfx::backend::remote::server {

// Offscreen textures are never presented, so whatever the client meant for its window is left ready to copy
inline GfxTextureLayout offscreen(GfxTextureLayout layout)
{
    return layout == GFX_TEXTURE_LAYOUT_PRESENT_SRC ? GFX_TEXTURE_LAYOUT_TRANSFER_SRC : layout;
}

// The decoded descriptors live in the arena, so they can change
inline void adapt(const GfxRenderPassDescriptor* descriptor)
{
    for (uint32_t i = 0; descriptor && i < descriptor->colorAttachmentCount; ++i) {
        auto& attachment = const_cast<GfxRenderPassColorAttachment&>(descriptor->colorAttachments[i]);
        attachment.target.finalLayout = offscreen(attachment.target.finalLayout);
        if (attachment.resolveTarget) {
            auto& resolve = const_cast<GfxRenderPassColorAttachmentTarget&>(*attachment.resolveTarget);
            resolve.finalLayout = offscreen(resolve.finalLayout);
        }
    }
}

inline void adapt(const GfxPipelineBarrierDescriptor* descriptor)
{
    for (uint32_t i = 0; descriptor && i < descriptor->textureBarrierCount; ++i) {
        auto& barrier = const_cast<GfxTextureBarrier&>(descriptor->textureBarriers[i]);
        barrier.oldLayout = offscreen(barrier.oldLayout);
        barrier.newLayout = offscreen(barrier.newLayout);
    }
}

template <typename T>
void adapt(const T&)
{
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

// A command's argument as the server holds it while the command runs
template <typename P>
struct Slot {
    P value{};

    void read(Decoder& decoder) { protocol::argument(decoder, value); }
    void write(protocol::Writer&) const {}
    P get() const { return value; }
};

// An output holds what the call writes, which the reply carries back
template <protocol::Output P>
struct Slot<P> {
    std::remove_pointer_t<P> value{};

    void read(Decoder&) {}
    void write(protocol::Writer& writer) const { writer.value(value); }
    P get() { return &value; }
};

template <typename Parameters>
struct Slots;

template <typename... P>
struct Slots<std::tuple<P...>> {
    using Type = std::tuple<Slot<P>...>;
};

template <protocol::Command C, typename Handler>
void Server::serve(protocol::Reader& reader, Handler handler)
{
    typename Slots<typename protocol::Signature<C>::Parameters>::Type slots;
    Decoder decoder(reader, m_arena, m_objects);
    std::apply([&](auto&... slot) { (slot.read(decoder), ...); }, slots);
    // A command cut short never runs; the session ends with it
    if (!reader.ok()) {
        return;
    }
    if (decoder.unknown()) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::apply([](auto&... slot) { (adapt(slot.value), ...); }, slots);

    const auto run = [&] {
        return std::apply([&](auto&... slot) {
            if constexpr (std::is_member_function_pointer_v<Handler>) {
                return (this->*handler)(slot.get()...);
            } else {
                return handler(slot.get()...);
            }
        },
            slots);
    };
    if constexpr (std::is_void_v<decltype(run())>) {
        run();
    } else if (m_request != 0) {
        reply(run(), [&](protocol::Writer& writer) { std::apply([&](auto&... slot) { (slot.write(writer), ...); }, slots); });
    } else {
        check(run());
    }
}

template <protocol::Command C>
bool Server::runBySignature(protocol::Reader& reader)
{
    using Signature = protocol::Signature<C>;
    if constexpr (requires { Signature::run; }) {
        serve<C>(reader, Signature::run);
    } else if constexpr (requires { Signature::create; }) {
        serve<C>(reader, [this](uint64_t parentId, uint64_t id, typename Signature::Descriptor descriptor) {
            typename Signature::Created object = nullptr;
            if (check(Signature::create(m_objects.get<typename Signature::Parent>(parentId), descriptor, &object))) {
                m_objects.put(id, parentId, object, [object] { destroyObject(object); });
            }
        });
    } else if constexpr (requires { typename Signature::Destroyed; }) {
        serve<C>(reader, [this](uint64_t id) { destroy<typename Signature::Destroyed>(id); });
    } else {
        return false;
    }
    return true;
}

template <typename H>
void Server::destroy(uint64_t id)
{
    const auto handle = m_objects.get<H>(id);
    m_objects.erase(id);
    check(destroyObject(handle));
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
