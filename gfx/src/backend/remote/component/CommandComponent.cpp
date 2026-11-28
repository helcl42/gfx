#include "CommandComponent.h"

#include "backend/remote/client/Calls.h"

namespace gfx::backend::remote::component {

// CommandEncoder functions
GfxResult CommandComponent::deviceCreateCommandEncoder(GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    return client::create(protocol::Command::DeviceCreateCommandEncoder, device, descriptor, outEncoder);
}

GfxResult CommandComponent::deviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    return client::create(protocol::Command::DeviceCreateRenderBundleCommandEncoder, device, descriptor, outEncoder);
}

GfxResult CommandComponent::commandEncoderDestroy(GfxCommandEncoder commandEncoder) const
{
    return client::destroy(protocol::Command::CommandEncoderDestroy, commandEncoder);
}

GfxResult CommandComponent::commandEncoderBeginRenderPass(GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass) const
{
    return client::create(protocol::Command::CommandEncoderBeginRenderPass, commandEncoder, beginDescriptor, outRenderPass);
}

GfxResult CommandComponent::commandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass) const
{
    return client::create(protocol::Command::CommandEncoderBeginComputePass, commandEncoder, beginDescriptor, outComputePass);
}

GfxResult CommandComponent::commandEncoderCopyBufferToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderCopyBufferToBuffer, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyBufferToTexture(GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderCopyBufferToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyTextureToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderCopyTextureToBuffer, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderCopyTextureToTexture(GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderCopyTextureToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderBlitTextureToTexture(GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderBlitTextureToTexture, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor) const
{
    return client::record(protocol::Command::CommandEncoderPipelineBarrier, commandEncoder, descriptor);
}

GfxResult CommandComponent::commandEncoderGenerateMipmaps(GfxCommandEncoder commandEncoder, GfxTexture texture) const
{
    return client::send(protocol::Command::CommandEncoderGenerateMipmaps, commandEncoder, client::objectId(texture));
}

GfxResult CommandComponent::commandEncoderGenerateMipmapsRange(GfxCommandEncoder commandEncoder, GfxTexture texture, uint32_t baseMipLevel, uint32_t levelCount) const
{
    return client::send(protocol::Command::CommandEncoderGenerateMipmapsRange, commandEncoder, client::objectId(texture), baseMipLevel, levelCount);
}

GfxResult CommandComponent::commandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    return client::send(protocol::Command::CommandEncoderWriteTimestamp, commandEncoder, client::objectId(querySet), queryIndex);
}

GfxResult CommandComponent::commandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount) const
{
    return client::send(protocol::Command::CommandEncoderResetQuerySet, commandEncoder, client::objectId(querySet), firstQuery, queryCount);
}

GfxResult CommandComponent::commandEncoderResolveQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount, GfxBuffer destinationBuffer, uint64_t destinationOffset) const
{
    return client::send(protocol::Command::CommandEncoderResolveQuerySet, commandEncoder, client::objectId(querySet), firstQuery, queryCount, client::objectId(destinationBuffer), destinationOffset);
}

GfxResult CommandComponent::commandEncoderEnd(GfxCommandEncoder commandEncoder) const
{
    return client::send(protocol::Command::CommandEncoderEnd, commandEncoder);
}

GfxResult CommandComponent::commandEncoderBegin(GfxCommandEncoder commandEncoder) const
{
    return client::send(protocol::Command::CommandEncoderBegin, commandEncoder);
}

// RenderPassEncoder functions
GfxResult CommandComponent::renderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline) const
{
    return client::send(protocol::Command::RenderPassEncoderSetPipeline, renderPassEncoder, client::objectId(pipeline));
}

GfxResult CommandComponent::renderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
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
    return client::send(protocol::Command::RenderPassEncoderSetVertexBuffer, renderPassEncoder, slot, client::objectId(buffer), offset, size);
}

GfxResult CommandComponent::renderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer, GfxIndexFormat format, uint64_t offset, uint64_t size) const
{
    return client::send(protocol::Command::RenderPassEncoderSetIndexBuffer, renderPassEncoder, client::objectId(buffer), format, offset, size);
}

GfxResult CommandComponent::renderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport) const
{
    return client::send(protocol::Command::RenderPassEncoderSetViewport, renderPassEncoder, *viewport);
}

GfxResult CommandComponent::renderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor) const
{
    return client::send(protocol::Command::RenderPassEncoderSetScissorRect, renderPassEncoder, *scissor);
}

GfxResult CommandComponent::renderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color) const
{
    return client::send(protocol::Command::RenderPassEncoderSetBlendConstant, renderPassEncoder, *color);
}

GfxResult CommandComponent::renderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder, uint32_t reference) const
{
    return client::send(protocol::Command::RenderPassEncoderSetStencilReference, renderPassEncoder, reference);
}

GfxResult CommandComponent::renderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) const
{
    return client::send(protocol::Command::RenderPassEncoderDraw, renderPassEncoder, vertexCount, instanceCount, firstVertex, firstInstance);
}

GfxResult CommandComponent::renderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex, uint32_t firstInstance) const
{
    return client::send(protocol::Command::RenderPassEncoderDrawIndexed, renderPassEncoder, indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
}

GfxResult CommandComponent::renderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return client::send(protocol::Command::RenderPassEncoderDrawIndirect, renderPassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::renderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return client::send(protocol::Command::RenderPassEncoderDrawIndexedIndirect, renderPassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::renderPassEncoderBeginOcclusionQuery(GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    return client::send(protocol::Command::RenderPassEncoderBeginOcclusionQuery, renderPassEncoder, client::objectId(querySet), queryIndex);
}

GfxResult CommandComponent::renderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder) const
{
    return client::send(protocol::Command::RenderPassEncoderEndOcclusionQuery, renderPassEncoder);
}

GfxResult CommandComponent::renderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder) const
{
    return client::destroy(protocol::Command::RenderPassEncoderEnd, renderPassEncoder);
}

GfxResult CommandComponent::renderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount) const
{
    client::Object* object = client::toObject(renderPassEncoder);
    return object->connection.post(protocol::Command::RenderPassEncoderExecuteBundles, [&](protocol::Writer& writer) {
        writer.value(object->id);
        client::writeHandles(writer, bundleEncoders, bundleCount);
    });
}

// ComputePassEncoder functions
GfxResult CommandComponent::computePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline) const
{
    return client::send(protocol::Command::ComputePassEncoderSetPipeline, computePassEncoder, client::objectId(pipeline));
}

GfxResult CommandComponent::computePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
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
    return client::send(protocol::Command::ComputePassEncoderDispatch, computePassEncoder, workgroupCountX, workgroupCountY, workgroupCountZ);
}

GfxResult CommandComponent::computePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return client::send(protocol::Command::ComputePassEncoderDispatchIndirect, computePassEncoder, client::objectId(indirectBuffer), indirectOffset);
}

GfxResult CommandComponent::computePassEncoderEnd(GfxComputePassEncoder computePassEncoder) const
{
    return client::destroy(protocol::Command::ComputePassEncoderEnd, computePassEncoder);
}

} // namespace gfx::backend::remote::component
