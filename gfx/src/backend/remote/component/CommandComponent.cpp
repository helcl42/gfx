#include "CommandComponent.h"

#include "backend/remote/client/Calls.h"
#include "validator/Validations.h"

namespace gfx::backend::remote::component {

// CommandEncoder functions
GfxResult CommandComponent::deviceCreateCommandEncoder(GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateCommandEncoder(m_facts, device, descriptor, outEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::CommandEncoder>(protocol::Command::DeviceCreateCommandEncoder, device, descriptor, outEncoder);
    if (result == GFX_RESULT_SUCCESS) {
        client::toObject<client::CommandEncoder>(*outEncoder)->queueFamily = descriptor->queue ? client::toObject<client::Queue>(descriptor->queue)->info.queueFamilyIndex : client::toObject<client::Device>(device)->defaultQueueFamily;
    }
    return result;
}

GfxResult CommandComponent::deviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateRenderBundleCommandEncoder(device, descriptor, outEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::CommandEncoder>(protocol::Command::DeviceCreateRenderBundleCommandEncoder, device, descriptor, outEncoder);
    if (result == GFX_RESULT_SUCCESS) {
        client::toObject<client::CommandEncoder>(*outEncoder)->bundle = true;
    }
    return result;
}

GfxResult CommandComponent::commandEncoderDestroy(GfxCommandEncoder commandEncoder) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderDestroy(commandEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::CommandEncoderDestroy, commandEncoder);
}

GfxResult CommandComponent::commandEncoderBeginRenderPass(GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderBeginRenderPass(m_facts, commandEncoder, beginDescriptor, outRenderPass);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::RenderPassEncoder>(protocol::Command::CommandEncoderBeginRenderPass, commandEncoder, beginDescriptor, outRenderPass);
    if (result == GFX_RESULT_SUCCESS) {
        client::toObject<client::RenderPassEncoder>(*outRenderPass)->occlusionQuerySetId = client::objectId(beginDescriptor->occlusionQuerySet);
    }
    return result;
}

GfxResult CommandComponent::commandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderBeginComputePass(commandEncoder, beginDescriptor, outComputePass);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::CommandEncoderBeginComputePass, commandEncoder, beginDescriptor, outComputePass);
}

GfxResult CommandComponent::commandEncoderCopyBufferToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderCopyBufferToBuffer(commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderCopyBufferToBuffer, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyBufferToTexture(GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderCopyBufferToTexture(m_facts, commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderCopyBufferToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyTextureToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderCopyTextureToBuffer(m_facts, commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderCopyTextureToBuffer, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyTextureToTexture(GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderCopyTextureToTexture(m_facts, commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderCopyTextureToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderBlitTextureToTexture(GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderBlitTextureToTexture(m_facts, commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderBlitTextureToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderPipelineBarrier(commandEncoder, descriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::record(protocol::Command::CommandEncoderPipelineBarrier, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderGenerateMipmaps(GfxCommandEncoder commandEncoder, GfxTexture texture) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderGenerateMipmaps(m_facts, commandEncoder, texture);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderGenerateMipmaps, commandEncoder, client::objectId(texture));
}

GfxResult CommandComponent::commandEncoderGenerateMipmapsRange(GfxCommandEncoder commandEncoder, GfxTexture texture, uint32_t baseMipLevel, uint32_t levelCount) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderGenerateMipmapsRange(m_facts, commandEncoder, texture);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderGenerateMipmapsRange, commandEncoder, client::objectId(texture), baseMipLevel, levelCount);
}

GfxResult CommandComponent::commandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderWriteTimestamp(commandEncoder, querySet);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderWriteTimestamp, commandEncoder, client::objectId(querySet), queryIndex);
}

GfxResult CommandComponent::commandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderResetQuerySet(commandEncoder, querySet);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderResetQuerySet, commandEncoder, client::objectId(querySet), firstQuery, queryCount);
}

GfxResult CommandComponent::commandEncoderResolveQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount, GfxBuffer destinationBuffer, uint64_t destinationOffset) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderResolveQuerySet(m_facts, commandEncoder, querySet, destinationBuffer, destinationOffset);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderResolveQuerySet, commandEncoder, client::objectId(querySet), firstQuery, queryCount, client::objectId(destinationBuffer), destinationOffset);
}

GfxResult CommandComponent::commandEncoderEnd(GfxCommandEncoder commandEncoder) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderEnd(commandEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderEnd, commandEncoder);
}

GfxResult CommandComponent::commandEncoderBegin(GfxCommandEncoder commandEncoder) const
{
    GfxResult validationResult = gfx::validator::validateCommandEncoderBegin(commandEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::CommandEncoderBegin, commandEncoder);
}

// RenderPassEncoder functions
GfxResult CommandComponent::renderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetPipeline(renderPassEncoder, pipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetPipeline, renderPassEncoder, client::objectId(pipeline));
}

GfxResult CommandComponent::renderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetBindGroup(renderPassEncoder, bindGroup);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    client::Object* object = client::toObject(renderPassEncoder);
    return object->connection.post(protocol::Command::RenderPassEncoderSetBindGroup, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(index);
        writer.value(client::objectId(bindGroup));
        client::writeValues(writer, dynamicOffsets, dynamicOffsetCount);
    });
}

GfxResult CommandComponent::renderPassEncoderSetVertexBuffer(GfxRenderPassEncoder renderPassEncoder, uint32_t slot, GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetVertexBuffer(renderPassEncoder, buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetVertexBuffer, renderPassEncoder, slot, client::objectId(buffer), offset, size);
}

GfxResult CommandComponent::renderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer, GfxIndexFormat format, uint64_t offset, uint64_t size) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetIndexBuffer(renderPassEncoder, buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetIndexBuffer, renderPassEncoder, client::objectId(buffer), format, offset, size);
}

GfxResult CommandComponent::renderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetViewport(renderPassEncoder, viewport);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetViewport, renderPassEncoder, *viewport);
}

GfxResult CommandComponent::renderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetScissorRect(renderPassEncoder, scissor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetScissorRect, renderPassEncoder, *scissor);
}

GfxResult CommandComponent::renderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetBlendConstant(renderPassEncoder, color);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetBlendConstant, renderPassEncoder, *color);
}

GfxResult CommandComponent::renderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder, uint32_t reference) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderSetStencilReference(renderPassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderSetStencilReference, renderPassEncoder, reference);
}

GfxResult CommandComponent::renderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderDraw(renderPassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderDraw, renderPassEncoder, vertexCount, instanceCount, firstVertex, firstInstance);
}

GfxResult CommandComponent::renderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex, uint32_t firstInstance) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderDrawIndexed(renderPassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderDrawIndexed, renderPassEncoder, indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
}

GfxResult CommandComponent::renderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderDrawIndirect(renderPassEncoder, indirectBuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderDrawIndirect, renderPassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::renderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderDrawIndexedIndirect(renderPassEncoder, indirectBuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderDrawIndexedIndirect, renderPassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::renderPassEncoderBeginOcclusionQuery(GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderBeginOcclusionQuery(m_facts, renderPassEncoder, querySet);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderBeginOcclusionQuery, renderPassEncoder, client::objectId(querySet), queryIndex);
}

GfxResult CommandComponent::renderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderEndOcclusionQuery(renderPassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::RenderPassEncoderEndOcclusionQuery, renderPassEncoder);
}

GfxResult CommandComponent::renderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderEnd(renderPassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::RenderPassEncoderEnd, renderPassEncoder);
}

GfxResult CommandComponent::renderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassEncoderExecuteBundles(renderPassEncoder, bundleEncoders, bundleCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    client::Object* object = client::toObject(renderPassEncoder);
    return object->connection.post(protocol::Command::RenderPassEncoderExecuteBundles, [&](protocol::Writer& writer) {
        writer.value(object->id);
        client::writeHandles(writer, bundleEncoders, bundleCount);
    });
}

// ComputePassEncoder functions
GfxResult CommandComponent::computePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline) const
{
    GfxResult validationResult = gfx::validator::validateComputePassEncoderSetPipeline(computePassEncoder, pipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::ComputePassEncoderSetPipeline, computePassEncoder, client::objectId(pipeline));
}

GfxResult CommandComponent::computePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
    GfxResult validationResult = gfx::validator::validateComputePassEncoderSetBindGroup(computePassEncoder, bindGroup);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    client::Object* object = client::toObject(computePassEncoder);
    return object->connection.post(protocol::Command::ComputePassEncoderSetBindGroup, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(index);
        writer.value(client::objectId(bindGroup));
        client::writeValues(writer, dynamicOffsets, dynamicOffsetCount);
    });
}

GfxResult CommandComponent::computePassEncoderDispatch(GfxComputePassEncoder computePassEncoder, uint32_t workgroupCountX, uint32_t workgroupCountY, uint32_t workgroupCountZ) const
{
    GfxResult validationResult = gfx::validator::validateComputePassEncoderDispatch(computePassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::ComputePassEncoderDispatch, computePassEncoder, workgroupCountX, workgroupCountY, workgroupCountZ);
}

GfxResult CommandComponent::computePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    GfxResult validationResult = gfx::validator::validateComputePassEncoderDispatchIndirect(computePassEncoder, indirectBuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send(protocol::Command::ComputePassEncoderDispatchIndirect, computePassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::computePassEncoderEnd(GfxComputePassEncoder computePassEncoder) const
{
    GfxResult validationResult = gfx::validator::validateComputePassEncoderEnd(computePassEncoder);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::ComputePassEncoderEnd, computePassEncoder);
}

} // namespace gfx::backend::remote::component
