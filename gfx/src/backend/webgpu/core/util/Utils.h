#ifndef GFX_WEBGPU_UTILS_H
#define GFX_WEBGPU_UTILS_H

#include "../../common/Common.h"

#include <string>

namespace gfx::backend::webgpu::core {

WGPUStringView toStringView(const char* str);
std::string toString(WGPUStringView view);

bool hasDepth(WGPUTextureFormat format);
bool hasStencil(WGPUTextureFormat format);

// Get bytes per pixel for a texture format
uint32_t getFormatBytesPerPixel(WGPUTextureFormat format);

// Get the size in bytes of one texel in buffer memory for a given aspect of a format
uint32_t getAspectTexelSize(WGPUTextureFormat format, WGPUTextureAspect aspect);

// Block-compressed format utilities
bool isCompressedWGPUFormat(WGPUTextureFormat format);
// Block dimensions in texels (1x1 for uncompressed formats)
void getWGPUFormatBlockDimensions(WGPUTextureFormat format, uint32_t* outWidth, uint32_t* outHeight);

// Tightly packed bytes per row of an aspect (block-aware: blocks-per-row * bytes-per-block)
uint32_t getPackedBytesPerRow(WGPUTextureFormat format, WGPUTextureAspect aspect, uint32_t width);

// Completes once the work submitted to the queue is done
WGPUFuture queueWorkDoneFuture(WGPUQueue queue);
// Returns whether the future completed within timeoutNs (0 polls); a completed future stays completed
bool waitForFuture(WGPUInstance instance, WGPUFuture future, uint64_t timeoutNs);

} // namespace gfx::backend::webgpu::core

#endif // GFX_WEBGPU_UTILS_H