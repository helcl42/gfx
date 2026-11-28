#include "Server.h"

#include "Decoder.h"
#include "Dispatch.h"

namespace gfx::backend::remote::server {

bool Server::dispatchCommand(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateCommandEncoder:
        create(reader, gfxDeviceCreateCommandEncoder);
        return true;
    case protocol::Command::DeviceCreateRenderBundleCommandEncoder:
        create(reader, gfxDeviceCreateRenderBundleCommandEncoder);
        return true;
    case protocol::Command::CommandEncoderDestroy:
        destroy<GfxCommandEncoder>(reader.value<uint64_t>());
        return true;
    case protocol::Command::CommandEncoderBeginRenderPass:
        create(reader, gfxCommandEncoderBeginRenderPass);
        return true;
    case protocol::Command::CommandEncoderBeginComputePass:
        create(reader, gfxCommandEncoderBeginComputePass);
        return true;
    case protocol::Command::CommandEncoderCopyBufferToBuffer:
        record(reader, gfxCommandEncoderCopyBufferToBuffer);
        return true;
    case protocol::Command::CommandEncoderCopyBufferToTexture:
        record(reader, gfxCommandEncoderCopyBufferToTexture);
        return true;
    case protocol::Command::CommandEncoderCopyTextureToBuffer:
        record(reader, gfxCommandEncoderCopyTextureToBuffer);
        return true;
    case protocol::Command::CommandEncoderCopyTextureToTexture:
        record(reader, gfxCommandEncoderCopyTextureToTexture);
        return true;
    case protocol::Command::CommandEncoderBlitTextureToTexture:
        record(reader, gfxCommandEncoderBlitTextureToTexture);
        return true;
    case protocol::Command::CommandEncoderPipelineBarrier:
        record(reader, gfxCommandEncoderPipelineBarrier);
        return true;
    case protocol::Command::CommandEncoderGenerateMipmaps: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        check(gfxCommandEncoderGenerateMipmaps(encoder, object<GfxTexture>(reader)));
        return true;
    }
    case protocol::Command::CommandEncoderGenerateMipmapsRange: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto texture = object<GfxTexture>(reader);
        const auto baseMipLevel = reader.value<uint32_t>();
        const auto levelCount = reader.value<uint32_t>();
        check(gfxCommandEncoderGenerateMipmapsRange(encoder, texture, baseMipLevel, levelCount));
        return true;
    }
    case protocol::Command::CommandEncoderWriteTimestamp: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        check(gfxCommandEncoderWriteTimestamp(encoder, querySet, reader.value<uint32_t>()));
        return true;
    }
    case protocol::Command::CommandEncoderResetQuerySet: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        const auto firstQuery = reader.value<uint32_t>();
        const auto queryCount = reader.value<uint32_t>();
        check(gfxCommandEncoderResetQuerySet(encoder, querySet, firstQuery, queryCount));
        return true;
    }
    case protocol::Command::CommandEncoderResolveQuerySet: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        const auto firstQuery = reader.value<uint32_t>();
        const auto queryCount = reader.value<uint32_t>();
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        check(gfxCommandEncoderResolveQuerySet(encoder, querySet, firstQuery, queryCount, buffer, offset));
        return true;
    }
    case protocol::Command::CommandEncoderEnd:
        check(gfxCommandEncoderEnd(object<GfxCommandEncoder>(reader)));
        return true;
    case protocol::Command::CommandEncoderBegin:
        check(gfxCommandEncoderBegin(object<GfxCommandEncoder>(reader)));
        return true;
    case protocol::Command::RenderPassEncoderSetPipeline: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        check(gfxRenderPassEncoderSetPipeline(pass, object<GfxRenderPipeline>(reader)));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetBindGroup:
    case protocol::Command::ComputePassEncoderSetBindGroup: {
        const auto id = reader.value<uint64_t>();
        const auto index = reader.value<uint32_t>();
        const auto bindGroup = object<GfxBindGroup>(reader);
        const uint32_t* offsets = nullptr;
        uint32_t offsetCount = reader.value<uint32_t>();
        Decoder(reader, m_arena, m_objects).values(offsets, offsetCount);
        if (command == protocol::Command::RenderPassEncoderSetBindGroup) {
            check(gfxRenderPassEncoderSetBindGroup(m_objects.get<GfxRenderPassEncoder>(id), index, bindGroup, offsets, offsetCount));
        } else {
            check(gfxComputePassEncoderSetBindGroup(m_objects.get<GfxComputePassEncoder>(id), index, bindGroup, offsets, offsetCount));
        }
        return true;
    }
    case protocol::Command::RenderPassEncoderSetVertexBuffer: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto slot = reader.value<uint32_t>();
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        check(gfxRenderPassEncoderSetVertexBuffer(pass, slot, buffer, offset, size));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetIndexBuffer: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto format = reader.value<GfxIndexFormat>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        check(gfxRenderPassEncoderSetIndexBuffer(pass, buffer, format, offset, size));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetViewport: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto viewport = reader.value<GfxViewport>();
        check(gfxRenderPassEncoderSetViewport(pass, &viewport));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetScissorRect: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto scissor = reader.value<GfxScissorRect>();
        check(gfxRenderPassEncoderSetScissorRect(pass, &scissor));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetBlendConstant: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto color = reader.value<GfxColor>();
        check(gfxRenderPassEncoderSetBlendConstant(pass, &color));
        return true;
    }
    case protocol::Command::RenderPassEncoderSetStencilReference: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        check(gfxRenderPassEncoderSetStencilReference(pass, reader.value<uint32_t>()));
        return true;
    }
    case protocol::Command::RenderPassEncoderDraw: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto vertexCount = reader.value<uint32_t>();
        const auto instanceCount = reader.value<uint32_t>();
        const auto firstVertex = reader.value<uint32_t>();
        const auto firstInstance = reader.value<uint32_t>();
        check(gfxRenderPassEncoderDraw(pass, vertexCount, instanceCount, firstVertex, firstInstance));
        return true;
    }
    case protocol::Command::RenderPassEncoderDrawIndexed: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto indexCount = reader.value<uint32_t>();
        const auto instanceCount = reader.value<uint32_t>();
        const auto firstIndex = reader.value<uint32_t>();
        const auto baseVertex = reader.value<int32_t>();
        const auto firstInstance = reader.value<uint32_t>();
        check(gfxRenderPassEncoderDrawIndexed(pass, indexCount, instanceCount, firstIndex, baseVertex, firstInstance));
        return true;
    }
    case protocol::Command::RenderPassEncoderDrawIndirect:
    case protocol::Command::RenderPassEncoderDrawIndexedIndirect: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        if (command == protocol::Command::RenderPassEncoderDrawIndirect) {
            check(gfxRenderPassEncoderDrawIndirect(pass, buffer, offset));
        } else {
            check(gfxRenderPassEncoderDrawIndexedIndirect(pass, buffer, offset));
        }
        return true;
    }
    case protocol::Command::RenderPassEncoderBeginOcclusionQuery: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        check(gfxRenderPassEncoderBeginOcclusionQuery(pass, querySet, reader.value<uint32_t>()));
        return true;
    }
    case protocol::Command::RenderPassEncoderEndOcclusionQuery:
        check(gfxRenderPassEncoderEndOcclusionQuery(object<GfxRenderPassEncoder>(reader)));
        return true;
    case protocol::Command::RenderPassEncoderEnd:
        destroy<GfxRenderPassEncoder>(reader.value<uint64_t>());
        return true;
    case protocol::Command::RenderPassEncoderExecuteBundles: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const GfxCommandEncoder* bundles = nullptr;
        uint32_t bundleCount = reader.value<uint32_t>();
        Decoder decoder(reader, m_arena, m_objects);
        decoder.handles(bundles, bundleCount);
        if (decoder.unknown()) {
            check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        } else if (reader.ok()) {
            check(gfxRenderPassEncoderExecuteBundles(pass, bundles, bundleCount));
        }
        return true;
    }
    case protocol::Command::ComputePassEncoderSetPipeline: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        check(gfxComputePassEncoderSetPipeline(pass, object<GfxComputePipeline>(reader)));
        return true;
    }
    case protocol::Command::ComputePassEncoderDispatch: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        const auto x = reader.value<uint32_t>();
        const auto y = reader.value<uint32_t>();
        const auto z = reader.value<uint32_t>();
        check(gfxComputePassEncoderDispatch(pass, x, y, z));
        return true;
    }
    case protocol::Command::ComputePassEncoderDispatchIndirect: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        check(gfxComputePassEncoderDispatchIndirect(pass, buffer, reader.value<uint64_t>()));
        return true;
    }
    case protocol::Command::ComputePassEncoderEnd:
        destroy<GfxComputePassEncoder>(reader.value<uint64_t>());
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
