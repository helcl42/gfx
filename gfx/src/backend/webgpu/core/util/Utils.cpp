#include "Utils.h"

#include "common/Timeout.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>

namespace gfx::backend::webgpu::core {

#ifndef __EMSCRIPTEN__
namespace {

    // Pauses between polls double up to the longest, the most a wait ends late
    constexpr uint64_t MIN_POLL_PAUSE_NS = 10'000;
    constexpr uint64_t MAX_POLL_PAUSE_NS = 500'000;

} // namespace
#endif

WGPUStringView toStringView(const char* str)
{
    if (!str) {
        return WGPUStringView{ nullptr, WGPU_STRLEN };
    }
    return WGPUStringView{ str, WGPU_STRLEN };
}

std::string toString(WGPUStringView view)
{
    if (!view.data) {
        return {};
    }
    return view.length == WGPU_STRLEN ? std::string(view.data) : std::string(view.data, view.length);
}

bool hasDepth(WGPUTextureFormat format)
{
    return format == WGPUTextureFormat_Depth16Unorm || format == WGPUTextureFormat_Depth24Plus || format == WGPUTextureFormat_Depth24PlusStencil8 || format == WGPUTextureFormat_Depth32Float || format == WGPUTextureFormat_Depth32FloatStencil8;
}

bool hasStencil(WGPUTextureFormat format)
{
    return format == WGPUTextureFormat_Stencil8 || format == WGPUTextureFormat_Depth24PlusStencil8 || format == WGPUTextureFormat_Depth32FloatStencil8;
}

uint32_t getFormatBytesPerPixel(WGPUTextureFormat format)
{
    switch (format) {
    case WGPUTextureFormat_R8Unorm:
    case WGPUTextureFormat_R8Snorm:
    case WGPUTextureFormat_R8Uint:
    case WGPUTextureFormat_R8Sint:
    case WGPUTextureFormat_Stencil8:
        return 1;
    case WGPUTextureFormat_R16Uint:
    case WGPUTextureFormat_R16Sint:
    case WGPUTextureFormat_R16Float:
    case WGPUTextureFormat_RG8Unorm:
    case WGPUTextureFormat_RG8Snorm:
    case WGPUTextureFormat_RG8Uint:
    case WGPUTextureFormat_RG8Sint:
    case WGPUTextureFormat_Depth16Unorm:
        return 2;
    case WGPUTextureFormat_R32Float:
    case WGPUTextureFormat_R32Uint:
    case WGPUTextureFormat_R32Sint:
    case WGPUTextureFormat_RG16Uint:
    case WGPUTextureFormat_RG16Sint:
    case WGPUTextureFormat_RG16Float:
    case WGPUTextureFormat_RGBA8Unorm:
    case WGPUTextureFormat_RGBA8UnormSrgb:
    case WGPUTextureFormat_RGBA8Snorm:
    case WGPUTextureFormat_RGBA8Uint:
    case WGPUTextureFormat_RGBA8Sint:
    case WGPUTextureFormat_BGRA8Unorm:
    case WGPUTextureFormat_BGRA8UnormSrgb:
    case WGPUTextureFormat_RGB10A2Unorm:
    case WGPUTextureFormat_RG11B10Ufloat:
    case WGPUTextureFormat_RGB9E5Ufloat:
    case WGPUTextureFormat_Depth24Plus:
    case WGPUTextureFormat_Depth24PlusStencil8:
    case WGPUTextureFormat_Depth32Float:
        return 4;
    case WGPUTextureFormat_RG32Float:
    case WGPUTextureFormat_RG32Uint:
    case WGPUTextureFormat_RG32Sint:
    case WGPUTextureFormat_RGBA16Uint:
    case WGPUTextureFormat_RGBA16Sint:
    case WGPUTextureFormat_RGBA16Float:
    case WGPUTextureFormat_Depth32FloatStencil8:
        return 8;
    case WGPUTextureFormat_RGBA32Float:
    case WGPUTextureFormat_RGBA32Uint:
    case WGPUTextureFormat_RGBA32Sint:
        return 16;
    // Compressed formats - return block size / block dimensions
    case WGPUTextureFormat_BC1RGBAUnorm:
    case WGPUTextureFormat_BC1RGBAUnormSrgb:
    case WGPUTextureFormat_BC4RUnorm:
    case WGPUTextureFormat_BC4RSnorm:
        return 8; // 64 bits per 4x4 block = 8 bytes, but width is in blocks
    case WGPUTextureFormat_BC2RGBAUnorm:
    case WGPUTextureFormat_BC2RGBAUnormSrgb:
    case WGPUTextureFormat_BC3RGBAUnorm:
    case WGPUTextureFormat_BC3RGBAUnormSrgb:
    case WGPUTextureFormat_BC5RGUnorm:
    case WGPUTextureFormat_BC5RGSnorm:
    case WGPUTextureFormat_BC6HRGBUfloat:
    case WGPUTextureFormat_BC6HRGBFloat:
    case WGPUTextureFormat_BC7RGBAUnorm:
    case WGPUTextureFormat_BC7RGBAUnormSrgb:
        return 16; // 128 bits per 4x4 block = 16 bytes
    case WGPUTextureFormat_ETC2RGB8Unorm:
    case WGPUTextureFormat_ETC2RGB8UnormSrgb:
    case WGPUTextureFormat_ETC2RGB8A1Unorm:
    case WGPUTextureFormat_ETC2RGB8A1UnormSrgb:
    case WGPUTextureFormat_EACR11Unorm:
    case WGPUTextureFormat_EACR11Snorm:
        return 8;
    case WGPUTextureFormat_ETC2RGBA8Unorm:
    case WGPUTextureFormat_ETC2RGBA8UnormSrgb:
    case WGPUTextureFormat_EACRG11Unorm:
    case WGPUTextureFormat_EACRG11Snorm:
        return 16;
    case WGPUTextureFormat_ASTC4x4Unorm:
    case WGPUTextureFormat_ASTC4x4UnormSrgb:
    case WGPUTextureFormat_ASTC5x4Unorm:
    case WGPUTextureFormat_ASTC5x4UnormSrgb:
    case WGPUTextureFormat_ASTC5x5Unorm:
    case WGPUTextureFormat_ASTC5x5UnormSrgb:
    case WGPUTextureFormat_ASTC6x5Unorm:
    case WGPUTextureFormat_ASTC6x5UnormSrgb:
    case WGPUTextureFormat_ASTC6x6Unorm:
    case WGPUTextureFormat_ASTC6x6UnormSrgb:
    case WGPUTextureFormat_ASTC8x5Unorm:
    case WGPUTextureFormat_ASTC8x5UnormSrgb:
    case WGPUTextureFormat_ASTC8x6Unorm:
    case WGPUTextureFormat_ASTC8x6UnormSrgb:
    case WGPUTextureFormat_ASTC8x8Unorm:
    case WGPUTextureFormat_ASTC8x8UnormSrgb:
    case WGPUTextureFormat_ASTC10x5Unorm:
    case WGPUTextureFormat_ASTC10x5UnormSrgb:
    case WGPUTextureFormat_ASTC10x6Unorm:
    case WGPUTextureFormat_ASTC10x6UnormSrgb:
    case WGPUTextureFormat_ASTC10x8Unorm:
    case WGPUTextureFormat_ASTC10x8UnormSrgb:
    case WGPUTextureFormat_ASTC10x10Unorm:
    case WGPUTextureFormat_ASTC10x10UnormSrgb:
    case WGPUTextureFormat_ASTC12x10Unorm:
    case WGPUTextureFormat_ASTC12x10UnormSrgb:
    case WGPUTextureFormat_ASTC12x12Unorm:
    case WGPUTextureFormat_ASTC12x12UnormSrgb:
        return 16; // 128 bits per block
    case WGPUTextureFormat_Undefined:
    default:
        return 0;
    }
}

uint32_t getAspectTexelSize(WGPUTextureFormat format, WGPUTextureAspect aspect)
{
    if (aspect == WGPUTextureAspect_StencilOnly) {
        return 1; // Stencil data is always 1 byte/texel
    }
    if (aspect == WGPUTextureAspect_DepthOnly) {
        switch (format) {
        case WGPUTextureFormat_Depth16Unorm:
            return 2;
        case WGPUTextureFormat_Depth32Float:
        case WGPUTextureFormat_Depth32FloatStencil8:
            return 4;
        case WGPUTextureFormat_Depth24Plus:
        case WGPUTextureFormat_Depth24PlusStencil8:
        default:
            // The depth aspect of depth24plus(-stencil8) has no defined buffer layout in
            // WebGPU - such copies are rejected by the implementation. 0 makes misuse visible.
            return 0;
        }
    }
    return getFormatBytesPerPixel(format);
}

bool isCompressedWGPUFormat(WGPUTextureFormat format)
{
    return (format >= WGPUTextureFormat_BC1RGBAUnorm && format <= WGPUTextureFormat_BC7RGBAUnormSrgb)
        || (format >= WGPUTextureFormat_ETC2RGB8Unorm && format <= WGPUTextureFormat_EACRG11Snorm)
        || (format >= WGPUTextureFormat_ASTC4x4Unorm && format <= WGPUTextureFormat_ASTC12x12UnormSrgb);
}

void getWGPUFormatBlockDimensions(WGPUTextureFormat format, uint32_t* outWidth, uint32_t* outHeight)
{
    uint32_t width = 1;
    uint32_t height = 1;
    switch (format) {
    case WGPUTextureFormat_ASTC5x4Unorm:
    case WGPUTextureFormat_ASTC5x4UnormSrgb:
        width = 5;
        height = 4;
        break;
    case WGPUTextureFormat_ASTC5x5Unorm:
    case WGPUTextureFormat_ASTC5x5UnormSrgb:
        width = 5;
        height = 5;
        break;
    case WGPUTextureFormat_ASTC6x5Unorm:
    case WGPUTextureFormat_ASTC6x5UnormSrgb:
        width = 6;
        height = 5;
        break;
    case WGPUTextureFormat_ASTC6x6Unorm:
    case WGPUTextureFormat_ASTC6x6UnormSrgb:
        width = 6;
        height = 6;
        break;
    case WGPUTextureFormat_ASTC8x5Unorm:
    case WGPUTextureFormat_ASTC8x5UnormSrgb:
        width = 8;
        height = 5;
        break;
    case WGPUTextureFormat_ASTC8x6Unorm:
    case WGPUTextureFormat_ASTC8x6UnormSrgb:
        width = 8;
        height = 6;
        break;
    case WGPUTextureFormat_ASTC8x8Unorm:
    case WGPUTextureFormat_ASTC8x8UnormSrgb:
        width = 8;
        height = 8;
        break;
    case WGPUTextureFormat_ASTC10x5Unorm:
    case WGPUTextureFormat_ASTC10x5UnormSrgb:
        width = 10;
        height = 5;
        break;
    case WGPUTextureFormat_ASTC10x6Unorm:
    case WGPUTextureFormat_ASTC10x6UnormSrgb:
        width = 10;
        height = 6;
        break;
    case WGPUTextureFormat_ASTC10x8Unorm:
    case WGPUTextureFormat_ASTC10x8UnormSrgb:
        width = 10;
        height = 8;
        break;
    case WGPUTextureFormat_ASTC10x10Unorm:
    case WGPUTextureFormat_ASTC10x10UnormSrgb:
        width = 10;
        height = 10;
        break;
    case WGPUTextureFormat_ASTC12x10Unorm:
    case WGPUTextureFormat_ASTC12x10UnormSrgb:
        width = 12;
        height = 10;
        break;
    case WGPUTextureFormat_ASTC12x12Unorm:
    case WGPUTextureFormat_ASTC12x12UnormSrgb:
        width = 12;
        height = 12;
        break;
    default:
        if (isCompressedWGPUFormat(format)) {
            width = 4; // BC, ETC2, EAC, and ASTC 4x4 all use 4x4 blocks
            height = 4;
        }
        break;
    }
    if (outWidth) {
        *outWidth = width;
    }
    if (outHeight) {
        *outHeight = height;
    }
}

uint32_t getPackedBytesPerRow(WGPUTextureFormat format, WGPUTextureAspect aspect, uint32_t width)
{
    uint32_t blockWidth = 1;
    getWGPUFormatBlockDimensions(format, &blockWidth, nullptr);
    return ((width + blockWidth - 1) / blockWidth) * getAspectTexelSize(format, aspect);
}

WGPUFuture queueWorkDoneFuture(WGPUQueue queue)
{
    // Completion is observed through waitForFuture
    WGPUQueueWorkDoneCallbackInfo callbackInfo = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
    callbackInfo.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void*, void*) {};
    return wgpuQueueOnSubmittedWorkDone(queue, callbackInfo);
}

// Dawn's WaitAny holds the device lock while it blocks, stalling other threads' calls, so a native wait polls
// instead and sleeps outside the lock
bool waitForFuture(WGPUInstance instance, WGPUFuture future, uint64_t timeoutNs)
{
    WGPUFutureWaitInfo waitInfo = WGPU_FUTURE_WAIT_INFO_INIT;
    waitInfo.future = future;
#ifdef __EMSCRIPTEN__
    return wgpuInstanceWaitAny(instance, 1, &waitInfo, timeoutNs) == WGPUWaitStatus_Success;
#else
    const auto start = std::chrono::steady_clock::now();
    uint64_t pauseNs = MIN_POLL_PAUSE_NS;
    while (true) {
        const WGPUWaitStatus status = wgpuInstanceWaitAny(instance, 1, &waitInfo, 0);
        if (status != WGPUWaitStatus_TimedOut) {
            return status == WGPUWaitStatus_Success;
        }
        const uint64_t remainingNs = gfx::common::remainingNs(start, timeoutNs);
        if (remainingNs == 0) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::nanoseconds(std::min(pauseNs, remainingNs)));
        pauseNs = std::min(pauseNs * 2, MAX_POLL_PAUSE_NS);
    }
#endif
}

} // namespace gfx::backend::webgpu::core