#ifndef GFX_VALIDATOR_VALIDATIONS_H
#define GFX_VALIDATOR_VALIDATIONS_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::validator {

GfxResult validateCreateInstance(const Facts& facts, const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance);
GfxResult validateInstanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter);
GfxResult validateInstanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount);
GfxResult validateInstanceGetNativeHandle(GfxInstance instance, void** outHandle);
GfxResult validateEnumerateInstanceExtensions(uint32_t* extensionCount);
GfxResult validateAdapterCreateDevice(const Facts& facts, GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice);
GfxResult validateAdapterGetNativeHandle(GfxAdapter adapter, void** outHandle);
GfxResult validateAdapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo);
GfxResult validateAdapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits);
GfxResult validateAdapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount);
GfxResult validateAdapterGetQueueFamilySurfaceSupport(GfxAdapter adapter, GfxSurface surface, bool* outSupported);
GfxResult validateAdapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount);
GfxResult validateDeviceGetNativeHandle(GfxDevice device, void** outHandle);
GfxResult validateDeviceSupportsShaderFormat(GfxDevice device, bool* outSupported);
GfxResult validateDeviceSupportsFormat(GfxDevice device, bool* outSupported);
GfxResult validateDeviceGetQueue(GfxDevice device, GfxQueue* outQueue);
GfxResult validateDeviceGetQueueByIndex(GfxDevice device, GfxQueue* outQueue);
GfxResult validateInstanceCreateSurface(const Facts& facts, GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface);
GfxResult validateDeviceCreateSwapchain(const Facts& facts, GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain);
GfxResult validateDeviceCreateBuffer(GfxDevice device, const GfxBufferDescriptor* descriptor, GfxBuffer* outBuffer);
GfxResult validateDeviceImportBuffer(GfxDevice device, const GfxBufferImportDescriptor* descriptor, GfxBuffer* outBuffer);
GfxResult validateDeviceCreateTexture(const Facts& facts, GfxDevice device, const GfxTextureDescriptor* descriptor, GfxTexture* outTexture);
GfxResult validateDeviceImportTexture(const Facts& facts, GfxDevice device, const GfxTextureImportDescriptor* descriptor, GfxTexture* outTexture);
GfxResult validateDeviceCreateSampler(GfxDevice device, const GfxSamplerDescriptor* descriptor, GfxSampler* outSampler);
GfxResult validateDeviceCreateShader(GfxDevice device, const GfxShaderDescriptor* descriptor, GfxShader* outShader);
GfxResult validateDeviceCreateBindGroupLayout(GfxDevice device, const GfxBindGroupLayoutDescriptor* descriptor, GfxBindGroupLayout* outLayout);
GfxResult validateDeviceCreateBindGroup(const Facts& facts, GfxDevice device, const GfxBindGroupDescriptor* descriptor, GfxBindGroup* outBindGroup);
GfxResult validateDeviceCreateRenderPipeline(const Facts& facts, GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline);
GfxResult validateDeviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline);
GfxResult validateDeviceCreateRenderPass(const Facts& facts, GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass);
GfxResult validateDeviceCreateFramebuffer(const Facts& facts, GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer);
GfxResult validateDeviceCreateCommandEncoder(const Facts& facts, GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder);
GfxResult validateDeviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder);
GfxResult validateDeviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence);
GfxResult validateDeviceCreateSemaphore(const Facts& facts, GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore);
GfxResult validateDeviceCreateQuerySet(const Facts& facts, GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet);
GfxResult validateDeviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits);
GfxResult validateSurfaceGetInfo(GfxSurface surface, GfxSurfaceInfo* outInfo);
GfxResult validateSurfaceEnumerateSupportedFormats(GfxSurface surface, uint32_t* formatCount);
GfxResult validateSurfaceEnumerateSupportedPresentModes(GfxSurface surface, uint32_t* presentModeCount);
GfxResult validateSwapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo);
GfxResult validateSwapchainAcquireNextImage(GfxSwapchain swapchain, uint32_t* outImageIndex);
GfxResult validateSwapchainGetTextureView(GfxSwapchain swapchain, GfxTextureView* outView);
GfxResult validateSwapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView);
GfxResult validateSwapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor);
GfxResult validateBufferGetInfo(GfxBuffer buffer, GfxBufferInfo* outInfo);
GfxResult validateBufferGetNativeHandle(GfxBuffer buffer, void** outHandle);
GfxResult validateBufferMap(GfxBuffer buffer, void** outMappedPointer);
GfxResult validateTextureGetInfo(GfxTexture texture, GfxTextureInfo* outInfo);
GfxResult validateTextureGetNativeHandle(GfxTexture texture, void** outHandle);
GfxResult validateTextureGetLayout(GfxTexture texture, GfxTextureLayout* outLayout);
GfxResult validateTextureCreateView(const Facts& facts, GfxTexture texture, const GfxTextureViewDescriptor* descriptor, GfxTextureView* outView);
GfxResult validateQueueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo);
GfxResult validateQueueGetNativeHandle(GfxQueue queue, void** outHandle);
GfxResult validateQueueSubmit(const Facts& facts, GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor);
GfxResult validateQueueWriteBuffer(const Facts& facts, GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size);
GfxResult validateQueueWriteTexture(const Facts& facts, GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize);
GfxResult validateCommandEncoderBeginRenderPass(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass);
GfxResult validateCommandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass);
GfxResult validateCommandEncoderCopyBufferToBuffer(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor);
GfxResult validateCommandEncoderCopyBufferToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor);
GfxResult validateCommandEncoderCopyTextureToBuffer(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor);
GfxResult validateCommandEncoderCopyTextureToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor);
GfxResult validateCommandEncoderBlitTextureToTexture(const Facts& facts, GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor);
GfxResult validateCommandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor);
GfxResult validateCommandEncoderGenerateMipmaps(const Facts& facts, GfxCommandEncoder commandEncoder, GfxTexture texture);
GfxResult validateCommandEncoderGenerateMipmapsRange(const Facts& facts, GfxCommandEncoder commandEncoder, GfxTexture texture);
GfxResult validateCommandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet);
GfxResult validateCommandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet);
GfxResult validateCommandEncoderResolveQuerySet(const Facts& facts, GfxCommandEncoder commandEncoder, GfxQuerySet querySet, GfxBuffer destinationBuffer, uint64_t destinationOffset);
GfxResult validateRenderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline);
GfxResult validateRenderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, GfxBindGroup bindGroup);
GfxResult validateRenderPassEncoderSetVertexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer);
GfxResult validateRenderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer);
GfxResult validateRenderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport);
GfxResult validateRenderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor);
GfxResult validateRenderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color);
GfxResult validateRenderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder);
GfxResult validateRenderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer);
GfxResult validateRenderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer);
GfxResult validateRenderPassEncoderBeginOcclusionQuery(const Facts& facts, GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet);
GfxResult validateRenderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder);
GfxResult validateComputePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline);
GfxResult validateComputePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, GfxBindGroup bindGroup);
GfxResult validateComputePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer);
GfxResult validateFenceGetStatus(GfxFence fence, bool* isSignaled);
GfxResult validateSemaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType);
GfxResult validateSemaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue);

GfxResult validateInstanceDestroy(GfxInstance instance);
GfxResult validateAdapterDestroy(GfxAdapter adapter);
GfxResult validateDeviceDestroy(GfxDevice device);
GfxResult validateDeviceWaitIdle(GfxDevice device);
GfxResult validateSurfaceDestroy(GfxSurface surface);
GfxResult validateSwapchainDestroy(GfxSwapchain swapchain);
GfxResult validateBufferDestroy(GfxBuffer buffer);
GfxResult validateBufferUnmap(GfxBuffer buffer);
GfxResult validateBufferFlushMappedRange(GfxBuffer buffer);
GfxResult validateBufferInvalidateMappedRange(GfxBuffer buffer);
GfxResult validateTextureDestroy(GfxTexture texture);
GfxResult validateTextureViewDestroy(GfxTextureView textureView);
GfxResult validateSamplerDestroy(GfxSampler sampler);
GfxResult validateShaderDestroy(GfxShader shader);
GfxResult validateBindGroupLayoutDestroy(GfxBindGroupLayout bindGroupLayout);
GfxResult validateBindGroupDestroy(GfxBindGroup bindGroup);
GfxResult validateRenderPipelineDestroy(GfxRenderPipeline renderPipeline);
GfxResult validateComputePipelineDestroy(GfxComputePipeline computePipeline);
GfxResult validateRenderPassDestroy(GfxRenderPass renderPass);
GfxResult validateFramebufferDestroy(GfxFramebuffer framebuffer);
GfxResult validateQuerySetDestroy(GfxQuerySet querySet);
GfxResult validateQueueWaitIdle(GfxQueue queue);
GfxResult validateCommandEncoderDestroy(GfxCommandEncoder commandEncoder);
GfxResult validateCommandEncoderEnd(GfxCommandEncoder commandEncoder);
GfxResult validateCommandEncoderBegin(GfxCommandEncoder commandEncoder);
GfxResult validateRenderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder);
GfxResult validateRenderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder);
GfxResult validateRenderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder);
GfxResult validateRenderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount);
GfxResult validateComputePassEncoderDispatch(GfxComputePassEncoder computePassEncoder);
GfxResult validateComputePassEncoderEnd(GfxComputePassEncoder computePassEncoder);
GfxResult validateFenceDestroy(GfxFence fence);
GfxResult validateFenceWait(GfxFence fence);
GfxResult validateFenceReset(GfxFence fence);
GfxResult validateSemaphoreDestroy(GfxSemaphore semaphore);
GfxResult validateSemaphoreSignal(GfxSemaphore semaphore);
GfxResult validateSemaphoreWait(GfxSemaphore semaphore);

} // namespace gfx::validator

#endif // GFX_VALIDATOR_VALIDATIONS_H
