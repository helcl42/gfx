#ifndef GFX_BACKEND_REMOTE_SERVER_SESSION_DISPATCH_H
#define GFX_BACKEND_REMOTE_SERVER_SESSION_DISPATCH_H

#include "../wire/ArgumentReader.h"
#include "Server.h"

#include "common/Logger.h"

#include "../../protocol/Serialization.h"
#include "../../protocol/Signatures.h"
#include "../../protocol/Wire.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <tuple>
#include <type_traits>

// What the server's source files share: destroying the client's objects, and the member templates that read a
// command's arguments and run it
namespace gfx::backend::remote::server::session {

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

// What is made from it may outlive it, as on the backends: a texture's views
template <typename H>
inline constexpr bool CHILDREN_MAY_OUTLIVE = std::is_same_v<H, GfxTexture>;

// Refused while objects made from it exist that may not outlive it; a refused object stays until the client disconnects
template <typename H>
GfxResult destroy(objects::ObjectTable& objects, uint64_t id)
{
    if constexpr (CHILDREN_MAY_OUTLIVE<H>) {
        objects.orphanChildren(id);
    }
    if (objects.hasDescendants(id)) {
        common::Logger::instance().logError("remote server: cannot destroy an object while objects made from it exist; it stays until the client disconnects");
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return destroyObject(objects.take<H>(id));
}

// A command's argument as the server holds it while the command runs
template <typename P>
struct Slot {
    P value{};

    void read(wire::ArgumentReader& archive) { protocol::argument(archive, value); }
    void write(protocol::Writer&) const {}
    P get() const { return value; }
};

// An output holds what the call writes, which the reply carries back
template <protocol::Output P>
struct Slot<P> {
    std::remove_pointer_t<P> value{};

    void read(wire::ArgumentReader&) {}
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
    wire::ArgumentReader archive(reader, m_arena, m_objects);
    std::apply([&](auto&... slot) { (slot.read(archive), ...); }, slots);
    // A command cut short never runs; the session ends with it
    if (!reader.ok()) {
        return;
    }
    if (archive.unknown()) {
        m_answer.check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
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
    } else if (m_answer.awaited()) {
        m_answer.reply(run(), [&](protocol::Writer& writer) { std::apply([&](auto&... slot) { (slot.write(writer), ...); }, slots); });
    } else {
        m_answer.check(run());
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
            if (m_answer.check(Signature::create(m_objects.get<typename Signature::Parent>(parentId), descriptor, &object))) {
                m_objects.put(id, parentId, object, [object] { destroyObject(object); });
            }
        });
    } else if constexpr (requires { typename Signature::Destroyed; }) {
        serve<C>(reader, [this](uint64_t id) { return destroy<typename Signature::Destroyed>(m_objects, id); });
    } else {
        return false;
    }
    return true;
}

} // namespace gfx::backend::remote::server::session

#endif // GFX_BACKEND_REMOTE_SERVER_SESSION_DISPATCH_H
