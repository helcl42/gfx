#ifndef GFX_UTIL_UTILS_H
#define GFX_UTIL_UTILS_H

#include <gfx/gfx.h>

namespace gfx::util {

// Alignment utilities
uint64_t alignUp(uint64_t value, uint64_t alignment);
uint64_t alignDown(uint64_t value, uint64_t alignment);

// Format utilities
uint32_t getFormatBytesPerPixel(GfxFormat format);
uint32_t getFormatBlockSize(GfxFormat format);
void getFormatBlockDimensions(GfxFormat format, uint32_t* outWidth, uint32_t* outHeight);

// Compressed format families
enum class FormatCompressionFamily {
    None, // Uncompressed format
    BC,
    ETC2,
    ASTC,
};
FormatCompressionFamily getFormatCompressionFamily(GfxFormat format);
bool isCompressedFormat(GfxFormat format);

bool hasDepth(GfxFormat format);
bool hasStencil(GfxFormat format);

// WebGPU rule for buffer<->texture copies and texture writes: depth goes through a buffer only for depth16unorm,
// and out of a depth32float texture; stencil always does
bool canCopyAspectToBuffer(GfxFormat format, GfxTextureAspect aspect);
bool canCopyAspectFromBuffer(GfxFormat format, GfxTextureAspect aspect);

// Bytes per texel (per block if compressed) of an aspect in a buffer; 0 if the format lacks it
uint32_t getCopyTexelSize(GfxFormat format, GfxTextureAspect aspect);
// Bytes a buffer<->texture copy covers from its buffer offset, levels back to back; 0 for an empty extent, UINT64_MAX on overflow
uint64_t getCopyBufferSize(GfxFormat format, GfxTextureAspect aspect, bool is3D, GfxExtent3D extent, uint32_t mipLevelCount, uint32_t bytesPerRow, uint32_t rowsPerImage);
// bytesPerRow, or for 0 the smallest valid pitch: a multiple of 256 and of the texel size
uint64_t getCopyRowPitch(GfxFormat format, GfxTextureAspect aspect, uint32_t width, uint32_t bytesPerRow);

// Descriptor chain utilities
bool isPreciseOcclusionQuery(const GfxQuerySetDescriptor* descriptor);
const GfxRenderPassMultiviewDescriptor* findRenderPassMultiview(const GfxRenderPassDescriptor* descriptor);
const GfxRemoteInstanceDescriptor* findRemoteInstance(const GfxInstanceDescriptor* descriptor);
const GfxDeviceLinkSourceDescriptor* findDeviceLinkSource(const GfxDeviceLinkTransferDescriptor* descriptor);
const GfxDeviceLinkDestinationDescriptor* findDeviceLinkDestination(const GfxDeviceLinkTransferDescriptor* descriptor);

// Result to string conversion
const char* resultToString(GfxResult result);

// Returns the CAMetalLayer* backing the NSWindow's content view, creating one if needed.
// Cocoa (macOS) only - returns nullptr on other platforms and for a null window.
void* getMetalLayerFromCocoaWindow(void* cocoaWindow);

} // namespace gfx::util

#endif // GFX_UTIL_UTILS_H