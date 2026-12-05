#ifndef GFX_CPP_GFX_HPP
#define GFX_CPP_GFX_HPP

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

// ============================================================================
// ERROR HANDLING
// ============================================================================
//
// **Error Handling Strategy:**
// - `Result` is used for operations where **recovery/retry is expected**:
//   - `Swapchain::acquireNextImage()` - Can timeout or be out-of-date (recreate swapchain)
//   - `Swapchain::present()` - Can be out-of-date or surface lost (recreate swapchain)
//   - `Fence::wait()` - Can timeout (retry) or encounter device lost (handle gracefully)
//   - `Semaphore::wait()` - Can timeout (retry) or encounter device lost (handle gracefully)
//   - `Queue::submit()` - Can encounter device lost or out-of-memory (handle gracefully)
//
// - **Exceptions** are used for programming errors and unrecoverable failures:
//   - Invalid arguments (nullptr, invalid enum values)
//   - Resource creation failures (out of memory during createBuffer, etc.)
//   - Backend not loaded or feature not supported
//
// **Usage Pattern:**
//   auto result = fence->wait(timeout);
//   if (isSuccess(result)) {
//       // Success - continue
//   } else if (result == Result::Timeout) {
//       // Timeout - retry or handle timeout
//   } else {
//       // Error - handle device lost, out of memory, etc.
//   }
//
// **Helper Functions:**
// - `isOk(result)` - Returns true for Success, Timeout, NotReady (non-error results)
// - `isError(result)` - Returns true for error codes (negative values)
// - `isSuccess(result)` - Returns true only for Success

// ============================================================================
// MEMORY OWNERSHIP AND RESOURCE LIFETIME
// ============================================================================
//
// **Smart Pointer Ownership:**
// - All objects are managed via `std::shared_ptr<T>`
// - The library uses shared ownership - objects stay alive as long as any shared_ptr exists
// - Objects are automatically destroyed when the last shared_ptr is released
// - No explicit destroy methods - use RAII and let shared_ptr handle cleanup
//
// **Resource Dependencies:**
//
// Pipelines reference other objects:
//   auto shader = device->createShader(desc);
//   auto pipeline = device->createRenderPipeline(desc); // desc references shader
//   // Pipeline keeps shader alive via internal shared_ptr
//   shader.reset(); // OK - pipeline still holds reference
//   // When pipeline is destroyed, shader is released
//
// Bind groups reference resources:
//   auto buffer = device->createBuffer(desc);
//   auto bindGroup = device->createBindGroup(desc); // desc references buffer
//   // Bind group keeps buffer alive via internal shared_ptr
//   buffer.reset(); // OK - bind group still holds reference
//
// Framebuffers reference texture views:
//   auto view = texture->createView();
//   auto framebuffer = device->createFramebuffer(desc); // desc references view
//   // Framebuffer keeps view alive
//   // View keeps texture alive
//
// **Command Encoder Lifetime:**
//   auto encoder = device->createCommandEncoder();
//   encoder->copyBuffer(src, dst, size);
//   encoder->end();
//   queue->submit({.commandEncoders = {encoder}});
//   // submit() copies commands internally - encoder can be released immediately
//   encoder.reset(); // Safe - commands are already copied to GPU
//
// **GPU Synchronization:**
//
// Objects can be released from CPU side, but GPU may still be using them:
//   auto buffer = device->createBuffer(desc);
//   queue->submit({.commandEncoders = {encoder}}); // encoder uses buffer
//   buffer.reset(); // Safe - internal reference kept until GPU finishes
//
// The library automatically keeps resources alive while GPU is using them.
// However, for performance, explicitly wait when you need certainty:
//   auto fence = device->createFence();
//   queue->submit({.commandEncoders = {encoder}, .signalFence = fence});
//   fence->wait(UINT64_MAX); // Ensure GPU finished
//   // Now safe to release and know GPU is done
//
// **Mapping Lifetime:**
//   auto buffer = device->createBuffer(desc);
//   void* ptr = buffer->map();
//   memcpy(ptr, data, size);
//   buffer->unmap();
//   // ptr is now INVALID - accessing it is undefined behavior
//   // Only one map per buffer at a time
//
// **String Ownership:**
//
// Input strings (copied by library):
//   BufferDescriptor desc{.label = "MyBuffer"};
//   auto buffer = device->createBuffer(desc);
//   // label is copied - can be freed/changed immediately
//
// Output strings (owned by objects):
//   auto info = adapter->getInfo();
//   std::string name = info.name; // Copy if needed beyond adapter lifetime
//   // info.name is only valid while adapter is alive
//
// **Best Practices:**
// - Let RAII handle cleanup - don't manually reset shared_ptr unless necessary
// - Use fences when you need deterministic cleanup timing
// - Keep resources in scope while recording commands, release after submit
// - Objects are thread-safe for concurrent access after creation completes

// ============================================================================
// THREAD SAFETY
// ============================================================================
//
// **General Rules:**
// - All `createXxx()` methods on `Device` are thread-safe and can be called concurrently
// - Reading immutable properties (getInfo(), getLimits(), etc.) is thread-safe
// - Different objects can be used concurrently from different threads
// - Using the **same object** from multiple threads requires external synchronization
//
// **Queue Operations:**
// - `Queue::submit()` - Thread-safe, can be called from multiple threads concurrently
// - `Queue::writeBuffer()` - Thread-safe
// - `Queue::writeTexture()` - Thread-safe
// - `Queue::waitIdle()` - Thread-safe
//
// **Command Encoding:**
// - `CommandEncoder` and its pass encoders (RenderPassEncoder, ComputePassEncoder) are **NOT thread-safe**
// - Each command encoder must be used by only one thread at a time
// - Multiple command encoders can be used concurrently on different threads
//
// **Synchronization Objects:**
// - `Fence::wait()` - Thread-safe, multiple threads can wait on the same fence
// - `Fence::reset()` - **NOT thread-safe**, requires external synchronization
// - `Semaphore::wait()` - Thread-safe for timeline semaphores
// - `Semaphore::signal()` - Thread-safe for timeline semaphores
//
// **Resource Access:**
// - Resources (Buffer, Texture, etc.) can be read concurrently
// - `Buffer::map()` / `Buffer::unmap()` - **NOT thread-safe**, requires external synchronization
// - Modifying resources requires external synchronization or using queued operations
//
// **Swapchain:**
// - `Swapchain::acquireNextImage()` - **NOT thread-safe**, must be called from one thread
// - `Swapchain::present()` - **NOT thread-safe**, must be called from one thread
//
// **Best Practices:**
// - Use one command encoder per thread for parallel command recording
// - Use `Queue::submit()` to submit from multiple threads safely
// - Protect swapchain operations with a mutex if accessed from multiple threads
// - Use fences/semaphores for GPU-side synchronization, not CPU threads
//
// **Example - Parallel Command Recording:**
//   // Thread 1
//   auto encoder1 = device->createCommandEncoder();
//   // ... record commands ...
//
//   // Thread 2
//   auto encoder2 = device->createCommandEncoder();
//   // ... record commands ...
//
//   // Submit from either thread (thread-safe)
//   queue->submit({.commandEncoders = {encoder1, encoder2}});

// ============================================================================
// DLL Export/Import Macros for Windows
// ============================================================================

#if defined(_WIN32) || defined(__CYGWIN__)
#ifdef GFX_CPP_BUILDING_DLL
// Building the DLL - export symbols
#ifdef __GNUC__
#define GFX_CPP_API __attribute__((dllexport))
#else
#define GFX_CPP_API __declspec(dllexport)
#endif
#else
// Using the DLL - import symbols
#ifdef __GNUC__
#define GFX_CPP_API __attribute__((dllimport))
#else
#define GFX_CPP_API __declspec(dllimport)
#endif
#endif
#else
// Non-Windows platforms - use visibility attributes for shared libraries
#if defined(__GNUC__) && __GNUC__ >= 4
#define GFX_CPP_API __attribute__((visibility("default")))
#else
#define GFX_CPP_API
#endif
#endif

namespace gfx {

// ============================================================================
// Common Constants
// ============================================================================

// Special timeout value for infinite wait (used with Fence::wait, Semaphore::wait)
inline constexpr uint64_t TimeoutInfinite = UINT64_MAX;

// Whole buffer from offset, for buffer sizes/ranges (Buffer::map, copies, barriers, bindings).
// Matches the C API's GFX_WHOLE_SIZE and Vulkan's VK_WHOLE_SIZE convention.
inline constexpr uint64_t WholeSize = UINT64_MAX;

// Sentinel for BufferBarrier/TextureBarrier src/dstQueueFamilyIndex meaning "no ownership transfer".
// Matches the C API's GFX_QUEUE_FAMILY_IGNORED and Vulkan's VK_QUEUE_FAMILY_IGNORED.
inline constexpr uint32_t QueueFamilyIgnored = UINT32_MAX;

// ============================================================================
// Core Enumerations
// ============================================================================

enum class Backend : int32_t {
    Vulkan = 0,
    WebGPU = 1,
    Remote = 2,
    Auto = 3
};

enum class AdapterType : int32_t {
    DiscreteGPU = 0,
    IntegratedGPU = 1,
    CPU = 2,
    Unknown = 3
};

enum class AdapterPreference : int32_t {
    Undefined = 0,
    LowPower = 1,
    HighPerformance = 2,
    Software = 3
};

enum class PresentMode : int32_t {
    Immediate = 0, // No vsync, immediate presentation
    Fifo = 1, // Vsync, first-in-first-out queue
    FifoRelaxed = 2, // Vsync with relaxed timing
    Mailbox = 3 // Triple buffering
};

enum class PrimitiveTopology : int32_t {
    PointList = 0,
    LineList = 1,
    LineStrip = 2,
    TriangleList = 3,
    TriangleStrip = 4
};

enum class FrontFace : int32_t {
    CounterClockwise = 0,
    Clockwise = 1
};

enum class CullMode : int32_t {
    None = 0,
    Front = 1,
    Back = 2,
    FrontAndBack = 3
};

enum class PolygonMode : int32_t {
    Fill = 0,
    Line = 1,
    Point = 2
};

enum class IndexFormat : int32_t {
    Undefined = 0,
    Uint16 = 1,
    Uint32 = 2
};

enum class VertexStepMode : int32_t {
    Vertex = 0,
    Instance = 1
};

enum class Format : int32_t {
    Undefined = 0,
    R8Unorm = 1,
    R8G8Unorm = 2,
    R8G8B8A8Unorm = 3,
    R8G8B8A8UnormSrgb = 4,
    B8G8R8A8Unorm = 5,
    B8G8R8A8UnormSrgb = 6,
    R16Float = 7,
    R16G16Float = 8,
    R16G16B16A16Float = 9,
    R32Float = 10,
    R32G32Float = 11,
    R32G32B32Float = 12,
    R32G32B32A32Float = 13,
    Depth16Unorm = 14,
    Depth32Float = 15,
    Stencil8 = 16,
    Depth24PlusStencil8 = 17,
    Depth32FloatStencil8 = 18,
    R8Sint = 19,
    R8Uint = 20,
    R8G8Sint = 21,
    R8G8Uint = 22,
    R8G8B8A8Sint = 23,
    R8G8B8A8Uint = 24,
    R16Sint = 25,
    R16Uint = 26,
    R16G16Sint = 27,
    R16G16Uint = 28,
    R16G16B16A16Sint = 29,
    R16G16B16A16Uint = 30,
    R32Sint = 31,
    R32Uint = 32,
    R32G32Sint = 33,
    R32G32Uint = 34,
    R32G32B32A32Sint = 35,
    R32G32B32A32Uint = 36,

    // Block-compressed formats, available when the GPU supports them (Device::supportsFormat)
    BC1RGBAUnorm = 37,
    BC1RGBAUnormSrgb = 38,
    BC2RGBAUnorm = 39,
    BC2RGBAUnormSrgb = 40,
    BC3RGBAUnorm = 41,
    BC3RGBAUnormSrgb = 42,
    BC4RUnorm = 43,
    BC4RSnorm = 44,
    BC5RGUnorm = 45,
    BC5RGSnorm = 46,
    BC6HRGBUfloat = 47,
    BC6HRGBSfloat = 48,
    BC7RGBAUnorm = 49,
    BC7RGBAUnormSrgb = 50,
    ETC2RGB8Unorm = 51,
    ETC2RGB8UnormSrgb = 52,
    ETC2RGB8A1Unorm = 53,
    ETC2RGB8A1UnormSrgb = 54,
    ETC2RGBA8Unorm = 55,
    ETC2RGBA8UnormSrgb = 56,
    EACR11Unorm = 57,
    EACR11Snorm = 58,
    EACRG11Unorm = 59,
    EACRG11Snorm = 60,
    ASTC4x4Unorm = 61,
    ASTC4x4UnormSrgb = 62,
    ASTC5x4Unorm = 63,
    ASTC5x4UnormSrgb = 64,
    ASTC5x5Unorm = 65,
    ASTC5x5UnormSrgb = 66,
    ASTC6x5Unorm = 67,
    ASTC6x5UnormSrgb = 68,
    ASTC6x6Unorm = 69,
    ASTC6x6UnormSrgb = 70,
    ASTC8x5Unorm = 71,
    ASTC8x5UnormSrgb = 72,
    ASTC8x6Unorm = 73,
    ASTC8x6UnormSrgb = 74,
    ASTC8x8Unorm = 75,
    ASTC8x8UnormSrgb = 76,
    ASTC10x5Unorm = 77,
    ASTC10x5UnormSrgb = 78,
    ASTC10x6Unorm = 79,
    ASTC10x6UnormSrgb = 80,
    ASTC10x8Unorm = 81,
    ASTC10x8UnormSrgb = 82,
    ASTC10x10Unorm = 83,
    ASTC10x10UnormSrgb = 84,
    ASTC12x10Unorm = 85,
    ASTC12x10UnormSrgb = 86,
    ASTC12x12Unorm = 87,
    ASTC12x12UnormSrgb = 88
};

enum class TextureType : int32_t {
    Texture1D = 0,
    Texture2D = 1,
    Texture3D = 2
};

enum class TextureViewType : int32_t {
    View1D = 0,
    View2D = 1,
    View3D = 2,
    ViewCube = 3,
    View1DArray = 4,
    View2DArray = 5,
    ViewCubeArray = 6
};

enum class StorageTextureAccess : int32_t {
    WriteOnly = 0,
    ReadOnly = 1,
    ReadWrite = 2
};

enum class StorageBufferAccess : int32_t {
    ReadOnly = 0,
    ReadWrite = 1
};

enum class SamplerBindingType : int32_t {
    Filtering = 0,
    NonFiltering = 1,
    Comparison = 2
};

enum class TextureUsage : uint32_t {
    None = 0,
    CopySrc = 1 << 0,
    CopyDst = 1 << 1,
    TextureBinding = 1 << 2,
    StorageBinding = 1 << 3,
    RenderAttachment = 1 << 4
};

enum class BufferUsage : uint32_t {
    None = 0,
    MapRead = 1 << 0,
    MapWrite = 1 << 1,
    CopySrc = 1 << 2,
    CopyDst = 1 << 3,
    Index = 1 << 4,
    Vertex = 1 << 5,
    Uniform = 1 << 6,
    Storage = 1 << 7,
    Indirect = 1 << 8,
    QueryResolve = 1 << 9
};

enum class MemoryProperty : uint32_t {
    DeviceLocal = 1 << 0,
    HostVisible = 1 << 1,
    HostCoherent = 1 << 2,
    HostCached = 1 << 3
};

enum class ShaderStage : uint32_t {
    None = 0,
    Vertex = 1 << 0,
    Fragment = 1 << 1,
    Compute = 1 << 2
};

enum class FilterMode : int32_t {
    Nearest = 0,
    Linear = 1
};

enum class AddressMode : int32_t {
    Repeat = 0,
    MirrorRepeat = 1,
    ClampToEdge = 2
};

enum class CompareFunction : int32_t {
    Undefined = 0,
    Never = 1,
    Less = 2,
    Equal = 3,
    LessEqual = 4,
    Greater = 5,
    NotEqual = 6,
    GreaterEqual = 7,
    Always = 8
};

enum class BlendOperation : int32_t {
    Add = 0,
    Subtract = 1,
    ReverseSubtract = 2,
    Min = 3,
    Max = 4
};

enum class BlendFactor : int32_t {
    Zero = 0,
    One = 1,
    Src = 2,
    OneMinusSrc = 3,
    SrcAlpha = 4,
    OneMinusSrcAlpha = 5,
    Dst = 6,
    OneMinusDst = 7,
    DstAlpha = 8,
    OneMinusDstAlpha = 9,
    SrcAlphaSaturated = 10,
    Constant = 11,
    OneMinusConstant = 12
};

enum class StencilOperation : int32_t {
    Keep = 0,
    Zero = 1,
    Replace = 2,
    IncrementClamp = 3,
    DecrementClamp = 4,
    Invert = 5,
    IncrementWrap = 6,
    DecrementWrap = 7
};

enum class SampleCount {
    Count1 = 1,
    Count2 = 2,
    Count4 = 4,
    Count8 = 8,
    Count16 = 16,
    Count32 = 32,
    Count64 = 64
};

enum class ShaderSourceType : int32_t {
    WGSL = 0, // WGSL text source (for WebGPU)
    SPIRV = 1 // SPIR-V binary (for Vulkan)
};

// Synchronization enums
enum class FenceStatus : int32_t {
    Unsignaled = 0,
    Signaled = 1,
    Error = 2
};

enum class SemaphoreType : int32_t {
    Binary = 0,
    Timeline = 1
};

enum class QueryType : int32_t {
    Occlusion = 0,
    Timestamp = 1
};

enum class OcclusionQueryMode : int32_t {
    Boolean = 0,
    Precise = 1
};

// Mirrors GfxBufferEncoding
enum class BufferEncoding : int32_t {
    Default = 0, // DeltaLz4 where it is built, Raw otherwise
    Raw = 1, // Uncompressed
    DeltaLz4 = 2 // Lossless, compresses the change since the previous transfer
};

// Mirrors GfxImageEncoding
enum class ImageEncoding : int32_t {
    Default = 0, // DeltaLz4 where it is built, Raw otherwise
    Raw = 1, // Uncompressed
    DeltaLz4 = 2, // Lossless, compresses the change since the previous image
    Jpeg = 3 // Lossy, each image on its own, far smaller once the picture moves; 8-bit RGBA and BGRA only
};

// Extension name constants (matching C API)
constexpr const char* INSTANCE_EXTENSION_SURFACE = "gfx_surface";
constexpr const char* INSTANCE_EXTENSION_DEBUG = "gfx_debug";
constexpr const char* INSTANCE_EXTENSION_XR_COMPATIBLE = "gfx_xr_compatible";
constexpr const char* DEVICE_EXTENSION_SWAPCHAIN = "gfx_swapchain";
constexpr const char* DEVICE_EXTENSION_TIMELINE_SEMAPHORE = "gfx_timeline_semaphore";
constexpr const char* DEVICE_EXTENSION_MULTIVIEW = "gfx_multiview";
constexpr const char* DEVICE_EXTENSION_NON_SOLID_FILL = "gfx_non_solid_fill";
constexpr const char* DEVICE_EXTENSION_OCCLUSION_QUERY_PRECISE = "gfx_occlusion_query_precise";
constexpr const char* DEVICE_EXTENSION_TIMESTAMP_QUERY = "gfx_timestamp_query";
constexpr const char* DEVICE_EXTENSION_DEPTH_STENCIL_RESOLVE = "gfx_depth_stencil_resolve";

enum class QueueFlags : uint32_t {
    None = 0,
    Graphics = 0x00000001,
    Compute = 0x00000002,
    Transfer = 0x00000004,
    SparseBinding = 0x00000008
};

// Result enum for operations that can fail in recoverable ways
enum class Result {
    Success = 0,
    Timeout = 1,
    NotReady = 2,
    // Error codes (negative values)
    ErrorInvalidArgument = -1,
    ErrorNotFound = -2,
    ErrorOutOfMemory = -3,
    ErrorDeviceLost = -4,
    ErrorSurfaceLost = -5,
    ErrorOutOfDate = -6,
    ErrorBackendNotLoaded = -7,
    ErrorFeatureNotSupported = -8,
    ErrorUnknown = -9,
    ErrorAccessDenied = -10 // A remote server refused the token
};

// Helper functions for Result
inline bool isOk(Result result) { return static_cast<int>(result) >= 0; }
inline bool isError(Result result) { return static_cast<int>(result) < 0; }
inline bool isSuccess(Result result) { return result == Result::Success; }

enum class LoadOp : int32_t {
    Load = 0, // Load existing contents
    Clear = 1, // Clear to specified clear value
    DontCare = 2 // Don't care about initial contents (better performance on tiled GPUs)
};

enum class StoreOp : int32_t {
    Store = 0, // Store contents after render pass
    DontCare = 1 // Don't care about contents after render pass (better performance for transient attachments)
};

enum class TextureLayout : int32_t {
    Undefined = 0,
    General = 1,
    ColorAttachment = 2,
    DepthStencilAttachment = 3,
    DepthStencilReadOnly = 4,
    ShaderReadOnly = 5,
    TransferSrc = 6,
    TransferDst = 7,
    PresentSrc = 8
};

// Texture aspect selection for copy operations on depth/stencil formats
// Combined depth-stencil formats require DepthOnly or StencilOnly for buffer<->texture copies.
enum class TextureAspect : int32_t {
    All = 0,
    DepthOnly = 1,
    StencilOnly = 2
};

enum class PipelineStage : uint32_t {
    None = 0,
    TopOfPipe = 1 << 0, // 0x00000001
    DrawIndirect = 1 << 1, // 0x00000002
    VertexInput = 1 << 2, // 0x00000004
    VertexShader = 1 << 3, // 0x00000008
    TessellationControlShader = 1 << 4, // 0x00000010
    TessellationEvaluationShader = 1 << 5, // 0x00000020
    GeometryShader = 1 << 6, // 0x00000040
    FragmentShader = 1 << 7, // 0x00000080
    EarlyFragmentTests = 1 << 8, // 0x00000100
    LateFragmentTests = 1 << 9, // 0x00000200
    ColorAttachmentOutput = 1 << 10, // 0x00000400
    ComputeShader = 1 << 11, // 0x00000800
    Transfer = 1 << 12, // 0x00001000
    BottomOfPipe = 1 << 13, // 0x00002000
    Host = 1 << 14, // 0x00004000 - host (CPU) access to mapped memory (matches Vulkan)
    AllGraphics = 1 << 15, // 0x00008000 - all graphics pipeline stages (dedicated bit, matches Vulkan)
    AllCommands = 1 << 16 // 0x00010000
};

enum class AccessFlags : uint32_t {
    None = 0,
    IndirectCommandRead = 1 << 0,
    IndexRead = 1 << 1,
    VertexAttributeRead = 1 << 2,
    UniformRead = 1 << 3,
    InputAttachmentRead = 1 << 4,
    ShaderRead = 1 << 5,
    ShaderWrite = 1 << 6,
    ColorAttachmentRead = 1 << 7,
    ColorAttachmentWrite = 1 << 8,
    DepthStencilAttachmentRead = 1 << 9,
    DepthStencilAttachmentWrite = 1 << 10,
    TransferRead = 1 << 11,
    TransferWrite = 1 << 12,
    HostRead = 1 << 13, // host (CPU) reads of mapped memory (use with PipelineStage::Host)
    HostWrite = 1 << 14, // host (CPU) writes to mapped memory (use with PipelineStage::Host)
    MemoryRead = 1 << 15,
    MemoryWrite = 1 << 16
};

// ============================================================================
// Utility Classes
// ============================================================================

template <typename T>
inline T operator|(T a, T b)
{
    using U = std::underlying_type_t<T>;
    return static_cast<T>(static_cast<U>(a) | static_cast<U>(b));
}

template <typename T>
inline T operator&(T a, T b)
{
    using U = std::underlying_type_t<T>;
    return static_cast<T>(static_cast<U>(a) & static_cast<U>(b));
}

template <typename T>
inline T operator^(T a, T b)
{
    using U = std::underlying_type_t<T>;
    return static_cast<T>(static_cast<U>(a) ^ static_cast<U>(b));
}

template <typename T>
inline T operator~(T a)
{
    using U = std::underlying_type_t<T>;
    return static_cast<T>(~static_cast<U>(a));
}

template <typename T>
inline T& operator|=(T& a, T b)
{
    using U = std::underlying_type_t<T>;
    a = static_cast<T>(static_cast<U>(a) | static_cast<U>(b));
    return a;
}

template <typename T>
inline T& operator&=(T& a, T b)
{
    using U = std::underlying_type_t<T>;
    a = static_cast<T>(static_cast<U>(a) & static_cast<U>(b));
    return a;
}

template <typename T>
inline T& operator^=(T& a, T b)
{
    using U = std::underlying_type_t<T>;
    a = static_cast<T>(static_cast<U>(a) ^ static_cast<U>(b));
    return a;
}

// Helper to check if flags are set
template <typename T>
inline bool hasFlag(T value, T flag)
{
    using U = std::underlying_type_t<T>;
    return (static_cast<U>(value) & static_cast<U>(flag)) == static_cast<U>(flag);
}

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    Color() = default;
    Color(float red, float green, float blue, float alpha = 1.0f)
        : r(red)
        , g(green)
        , b(blue)
        , a(alpha)
    {
    }
};

struct Extent3D {
    uint32_t width = 0;
    uint32_t height = 1;
    uint32_t depth = 1;

    Extent3D() = default;
    Extent3D(uint32_t w, uint32_t h = 1, uint32_t d = 1)
        : width(w)
        , height(h)
        , depth(d)
    {
    }
};

struct Origin3D {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;

    Origin3D() = default;
    Origin3D(int32_t px, int32_t py = 0, int32_t pz = 0)
        : x(px)
        , y(py)
        , z(pz)
    {
    }
};

struct Extent2D {
    uint32_t width = 0;
    uint32_t height = 0;

    Extent2D() = default;
    Extent2D(uint32_t w, uint32_t h)
        : width(w)
        , height(h)
    {
    }
};

struct Origin2D {
    int32_t x = 0;
    int32_t y = 0;

    Origin2D() = default;
    Origin2D(int32_t px, int32_t py)
        : x(px)
        , y(py)
    {
    }
};

struct Viewport {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float minDepth = 0.0f;
    float maxDepth = 1.0f;

    Viewport() = default;
    Viewport(float px, float py, float w, float h, float minD = 0.0f, float maxD = 1.0f)
        : x(px)
        , y(py)
        , width(w)
        , height(h)
        , minDepth(minD)
        , maxDepth(maxD)
    {
    }
};

struct ScissorRect {
    Origin2D origin = {};
    Extent2D extent = {};

    ScissorRect() = default;
    ScissorRect(const Origin2D& orig, const Extent2D& ext)
        : origin(orig)
        , extent(ext)
    {
    }
    ScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
        : origin(x, y)
        , extent(width, height)
    {
    }
};

// Indirect command buffer layouts. Indirect buffers passed to drawIndirect /
// drawIndexedIndirect / dispatchIndirect must contain one of these structs
// (tightly packed, identical on both backends) at the given offset.
struct DrawIndirectCommand {
    uint32_t vertexCount = 0;
    uint32_t instanceCount = 0;
    uint32_t firstVertex = 0;
    uint32_t firstInstance = 0;
};

struct DrawIndexedIndirectCommand {
    uint32_t indexCount = 0;
    uint32_t instanceCount = 0;
    uint32_t firstIndex = 0;
    int32_t baseVertex = 0;
    uint32_t firstInstance = 0;
};

struct DispatchIndirectCommand {
    uint32_t workgroupCountX = 0;
    uint32_t workgroupCountY = 0;
    uint32_t workgroupCountZ = 0;
};

// ============================================================================
// Platform Abstraction
// ============================================================================

// Common windowing system enum for all platforms
enum class WindowingSystem {
    Win32 = 0,
    Xlib = 1,
    Wayland = 2,
    XCB = 3,
    Metal = 4,
    Emscripten = 5,
    Android = 6
};

// Common platform window handle struct with union for all windowing systems
struct PlatformWindowHandle {
    struct Win32Handle {
        void* hinstance; // HINSTANCE - Application instance
        void* hwnd = nullptr; // HWND - Window handle
    };
    struct XlibHandle {
        void* display; // Display*
        unsigned long window; // Window
    };
    struct WaylandHandle {
        void* display; // wl_display*
        void* surface; // wl_surface*
    };
    struct XcbHandle {
        void* connection; // xcb_connection_t*
        uint32_t window; // xcb_window_t
    };
    struct MetalHandle {
        void* layer; // CAMetalLayer*
    };
    struct EmscriptenHandle {
        const char* canvasSelector = nullptr; // CSS selector for canvas element (e.g., "#canvas")
    };
    struct AndroidHandle {
        void* window;
    };

    union WindowHandleUnion {
        Win32Handle win32;
        XlibHandle xlib;
        WaylandHandle wayland;
        XcbHandle xcb;
        MetalHandle metal;
        EmscriptenHandle emscripten;
        AndroidHandle android;

        // Pick a default active member:
        constexpr WindowHandleUnion()
            : win32{}
        {
        }
    };

    WindowingSystem windowingSystem{};
    WindowHandleUnion handle{};

    // Factory methods for each windowing system
    static GFX_CPP_API PlatformWindowHandle fromWin32(void* hinstance, void* hwnd);
    static GFX_CPP_API PlatformWindowHandle fromXlib(void* display, unsigned long window);
    static GFX_CPP_API PlatformWindowHandle fromWayland(void* display, void* surface);
    static GFX_CPP_API PlatformWindowHandle fromXCB(void* connection, uint32_t window);
    static GFX_CPP_API PlatformWindowHandle fromMetalLayer(void* metalLayer);
    static GFX_CPP_API PlatformWindowHandle fromCocoaWindow(void* nsWindow);
    static GFX_CPP_API PlatformWindowHandle fromEmscripten(const char* canvasSelector);
    static GFX_CPP_API PlatformWindowHandle fromAndroid(void* window);
};

// ============================================================================
// Forward Declarations
// ============================================================================

class Instance;
class Adapter;
class Device;
class Queue;
class Buffer;
class Texture;
class TextureView;
class Sampler;
class Shader;
class RenderPipeline;
class ComputePipeline;
class CommandEncoder;
class RenderPassEncoder;
class ComputePassEncoder;
class BindGroup;
class BindGroupLayout;
class Surface;
class Swapchain;
class RenderPass;
class Framebuffer;
class Fence;
class Semaphore;
class QuerySet;
class DeviceLink;
class RemoteServer;

// ============================================================================
// Logging
// ============================================================================

enum class LogLevel : int32_t {
    Error = 0,
    Warning = 1,
    Info = 2,
    Debug = 3
};

using LogCallback = std::function<void(LogLevel level, const std::string& message)>;

// ============================================================================
// Extension Chain Support
// ============================================================================

// Base class for extension chain structures
// Use dynamic_cast to determine the actual type at runtime
struct ChainedStruct {
    const ChainedStruct* next = nullptr;

    ChainedStruct() = default;
    virtual ~ChainedStruct() = default;

    // Prevent copying to avoid slicing
    ChainedStruct(const ChainedStruct&) = delete;
    ChainedStruct& operator=(const ChainedStruct&) = delete;

    // Allow moving
    ChainedStruct(ChainedStruct&&) noexcept = default;
    ChainedStruct& operator=(ChainedStruct&&) noexcept = default;
};

// Native (backend-specific) extensions passed straight through to the underlying API.
// Chain to InstanceDescriptor::next or DeviceDescriptor::next. Names are forwarded to Vulkan
// without translation; ignored by the WebGPU backend. Mirrors GfxNativeExtensionsDescriptor.
struct NativeExtensionsDescriptor : public ChainedStruct {
    std::vector<std::string> nativeExtensions;
};

// Native (backend-specific) instance layers passed straight through to the underlying API.
// Chain to InstanceDescriptor::next ONLY (Vulkan layers are instance-level; device layers are
// deprecated). Names are forwarded to Vulkan and only enabled if available; ignored by the
// WebGPU backend. Mirrors GfxNativeLayersDescriptor.
struct NativeLayersDescriptor : public ChainedStruct {
    std::vector<std::string> nativeLayers;
};

// Where a Backend::Remote instance renders; chain to InstanceDescriptor::next. Mirrors GfxRemoteInstanceDescriptor,
// with an empty string for NULL.
struct RemoteInstanceDescriptor : public ChainedStruct {
    std::string address;
    std::string token;
    ImageEncoding frameEncoding = ImageEncoding::Default;
};

// An empty token takes any client. Mirrors GfxRemoteServerDescriptor.
struct RemoteServerDescriptor {
    Backend backend = Backend::Auto;
    std::string address;
    std::string token;
};

// ============================================================================
// Descriptor Structures
// ============================================================================

struct InstanceDescriptor {
    const ChainedStruct* next = nullptr;
    Backend backend = Backend::Auto;
    std::string applicationName = "GfxCpp Application";
    uint32_t applicationVersion = 1;
    std::vector<std::string> enabledExtensions;
};

// Adapter selection:
// - preference != AdapterPreference::Undefined: preference-based selection (adapterIndex is ignored)
// - preference == AdapterPreference::Undefined: select by adapterIndex
// A default-constructed descriptor therefore selects adapter 0.
struct AdapterDescriptor {
    const ChainedStruct* next = nullptr;
    uint32_t adapterIndex = 0; // Index from Instance::enumerateAdapters, used only when preference is Undefined
    AdapterPreference preference = AdapterPreference::Undefined; // Non-Undefined selects by preference instead of index
};

struct QueueFamilyProperties {
    QueueFlags flags = QueueFlags::None;
    uint32_t queueCount = 0;
};

struct QueueInfo {
    uint32_t queueFamilyIndex = 0;
    uint32_t queueIndex = 0;
};

struct QueueRequest {
    uint32_t queueFamilyIndex = 0;
    uint32_t queueIndex = 0;
    float priority = 1.0f;
};

struct DeviceDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::vector<std::string> enabledExtensions;
    std::vector<QueueRequest> queueRequests; // Optional: specify which queues to create
};

struct BufferDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    uint64_t size = 0;
    BufferUsage usage = BufferUsage::None;
    MemoryProperty memoryProperties = MemoryProperty::DeviceLocal;
};

struct BufferImportDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    void* nativeHandle = nullptr; // VkBuffer or WGPUBuffer (cast to void*)
    uint64_t size = 0;
    BufferUsage usage = BufferUsage::None;
};

struct BufferInfo {
    uint64_t size = 0;
    BufferUsage usage = BufferUsage::None;
};

struct TextureInfo {
    TextureType type = TextureType::Texture2D;
    Extent3D size;
    uint32_t arrayLayerCount = 1;
    uint32_t mipLevelCount = 1;
    SampleCount sampleCount = SampleCount::Count1;
    Format format = Format::Undefined;
    TextureUsage usage = TextureUsage::None;
};

struct TextureDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    TextureType type = TextureType::Texture2D;
    Extent3D size;
    uint32_t arrayLayerCount = 1;
    uint32_t mipLevelCount = 1;
    SampleCount sampleCount = SampleCount::Count1;
    Format format = Format::Undefined;
    TextureUsage usage = TextureUsage::None;
};

struct TextureImportDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    void* nativeHandle = nullptr; // VkImage or WGPUTexture (cast to void*)
    TextureType type = TextureType::Texture2D;
    Extent3D size;
    uint32_t arrayLayerCount = 1;
    uint32_t mipLevelCount = 1;
    SampleCount sampleCount = SampleCount::Count1;
    Format format = Format::Undefined;
    TextureUsage usage = TextureUsage::None;
    TextureLayout currentLayout = TextureLayout::Undefined; // Current layout of the imported texture
};

struct TextureViewDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    TextureViewType viewType = TextureViewType::View2D;
    Format format = Format::Undefined;
    uint32_t baseMipLevel = 0;
    uint32_t mipLevelCount = 1;
    uint32_t baseArrayLayer = 0;
    uint32_t arrayLayerCount = 1;
    TextureAspect aspect = TextureAspect::All; // DepthOnly or StencilOnly to sample one aspect of a depth-stencil texture
};

struct SamplerDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    AddressMode addressModeU = AddressMode::ClampToEdge;
    AddressMode addressModeV = AddressMode::ClampToEdge;
    AddressMode addressModeW = AddressMode::ClampToEdge;
    FilterMode magFilter = FilterMode::Nearest;
    FilterMode minFilter = FilterMode::Nearest;
    FilterMode mipmapFilter = FilterMode::Nearest;
    float lodMinClamp = 0.0f;
    float lodMaxClamp = 32.0f;
    CompareFunction compare = CompareFunction::Undefined;
    uint16_t maxAnisotropy = 1;
};

struct ShaderDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    ShaderSourceType sourceType = ShaderSourceType::SPIRV; // Default to SPIR-V for compatibility
    std::vector<uint8_t> code;
    std::string entryPoint = "main";
};

struct BlendComponent {
    BlendOperation operation = BlendOperation::Add;
    BlendFactor srcFactor = BlendFactor::One;
    BlendFactor dstFactor = BlendFactor::Zero;
};

struct BlendState {
    BlendComponent color;
    BlendComponent alpha;
};

// Color write mask flags (can be combined with bitwise OR)
enum class ColorWriteMask : uint32_t {
    None = 0x0,
    Red = 0x1,
    Green = 0x2,
    Blue = 0x4,
    Alpha = 0x8,
    All = Red | Green | Blue | Alpha
};

struct ColorTargetState {
    Format format = Format::Undefined;
    std::optional<BlendState> blend;
    ColorWriteMask writeMask = ColorWriteMask::All;
};

struct VertexAttribute {
    Format format = Format::Undefined;
    uint64_t offset = 0;
    uint32_t shaderLocation = 0;
};

struct VertexBufferLayout {
    uint64_t arrayStride = 0;
    std::vector<VertexAttribute> attributes;
    VertexStepMode stepMode = VertexStepMode::Vertex;
};

struct ConstantEntry {
    uint32_t id = 0;
    std::variant<bool, int32_t, uint32_t, float> value;
};

struct VertexState {
    std::shared_ptr<Shader> module;
    std::string entryPoint = "main";
    std::vector<VertexBufferLayout> buffers;
    std::vector<ConstantEntry> constants;
};

struct FragmentState {
    std::shared_ptr<Shader> module;
    std::string entryPoint = "main";
    std::vector<ColorTargetState> targets;
    std::vector<ConstantEntry> constants;
};

struct PrimitiveState {
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    IndexFormat stripIndexFormat = IndexFormat::Undefined;
    FrontFace frontFace = FrontFace::CounterClockwise;
    CullMode cullMode = CullMode::None;
    PolygonMode polygonMode = PolygonMode::Fill;
};

struct StencilFaceState {
    CompareFunction compare = CompareFunction::Always;
    StencilOperation failOp = StencilOperation::Keep;
    StencilOperation depthFailOp = StencilOperation::Keep;
    StencilOperation passOp = StencilOperation::Keep;
};

struct DepthStencilState {
    Format format = Format::Depth32Float;
    bool depthWriteEnabled = true;
    CompareFunction depthCompare = CompareFunction::Less;
    StencilFaceState stencilFront;
    StencilFaceState stencilBack;
    uint32_t stencilReadMask = 0xFF;
    uint32_t stencilWriteMask = 0xFF;
    int32_t depthBias = 0;
    float depthBiasSlopeScale = 0.0f;
    float depthBiasClamp = 0.0f;
};

struct RenderPipelineDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<RenderPass> renderPass; // Render pass this pipeline will be used with
    VertexState vertex;
    std::optional<FragmentState> fragment;
    PrimitiveState primitive;
    std::optional<DepthStencilState> depthStencil;
    SampleCount sampleCount = SampleCount::Count1;
    std::vector<std::shared_ptr<BindGroupLayout>> bindGroupLayouts; // Bind group layouts used by the pipeline
};

struct ComputeState {
    std::shared_ptr<Shader> module;
    std::string entryPoint = "main";
    std::vector<ConstantEntry> constants;
};

struct ComputePipelineDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    ComputeState compute;
    std::vector<std::shared_ptr<BindGroupLayout>> bindGroupLayouts; // Bind group layouts used by the pipeline
};

struct BindGroupLayoutEntry {
    uint32_t binding = 0;
    ShaderStage visibility = ShaderStage::None;
    uint32_t count = 1; // Number of descriptors (for arrays)

    // Resource type (exactly one should be set)
    struct UniformBufferBinding {
        bool hasDynamicOffset = false;
        uint64_t minBindingSize = 0;
    };

    struct StorageBufferBinding {
        StorageBufferAccess access = StorageBufferAccess::ReadOnly;
        bool hasDynamicOffset = false;
        uint64_t minBindingSize = 0;
    };

    struct SamplerBinding {
        SamplerBindingType type = SamplerBindingType::Filtering;
    };

    struct TextureBinding {
        bool multisampled = false;
        TextureViewType viewDimension = TextureViewType::View2D;
    };

    struct StorageTextureBinding {
        Format format = Format::Undefined;
        StorageTextureAccess access = StorageTextureAccess::WriteOnly;
        TextureViewType viewDimension = TextureViewType::View2D;
    };

    std::variant<UniformBufferBinding, SamplerBinding, TextureBinding, StorageTextureBinding, StorageBufferBinding> resource;
};

struct BindGroupLayoutDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::vector<BindGroupLayoutEntry> entries;
};

// One entry binds a single resource to (binding, arrayElement).
// For array bindings (BindGroupLayoutEntry.count > 1), provide one entry per
// array element with the same binding and arrayElement = 0..count-1.
struct BindGroupEntry {
    uint32_t binding = 0;
    uint32_t arrayElement = 0; // Index within the binding array, 0 for non-array bindings

    // Resource (exactly one should be set)
    std::variant<
        std::shared_ptr<Buffer>,
        std::shared_ptr<Sampler>,
        std::shared_ptr<TextureView>>
        resource;

    // For buffer bindings
    uint64_t offset = 0;
    uint64_t size = WholeSize;
};

struct BindGroupDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<BindGroupLayout> layout;
    std::vector<BindGroupEntry> entries;
};

// Generic surface descriptor - completely windowing-system agnostic
struct SurfaceDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    PlatformWindowHandle windowHandle; // Generic platform handle
};

struct SwapchainDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<Surface> surface;
    Extent2D extent = {};
    Format format = Format::B8G8R8A8Unorm;
    TextureUsage usage = TextureUsage::RenderAttachment;
    PresentMode presentMode = PresentMode::Fifo;
    uint32_t imageCount = 2; // Double buffering by default
};

struct SwapchainInfo {
    Extent2D extent = {};
    Format format = Format::Undefined;
    PresentMode presentMode = PresentMode::Fifo;
    uint32_t imageCount = 0;
};

struct SurfaceInfo {
    uint32_t minImageCount = 0;
    uint32_t maxImageCount = 0;
    Extent2D minExtent = {};
    Extent2D maxExtent = {};
};

struct FenceDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    bool signaled = false; // Initial state - true for signaled, false for unsignaled
};

struct SemaphoreDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    SemaphoreType type = SemaphoreType::Binary;
    uint64_t initialValue = 0; // For timeline semaphores, ignored for binary
};

struct OcclusionQueryDescriptor : public ChainedStruct {
    OcclusionQueryMode mode = OcclusionQueryMode::Boolean;
};

struct QuerySetDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    QueryType type = QueryType::Occlusion;
    uint32_t count = 1; // Number of queries in the set
};

struct CommandEncoderDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<Queue> queue; // nullptr for the device's default queue
};

struct RenderBundleCommandEncoderDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<RenderPass> renderPass;
};

struct DeviceLimits {
    uint64_t minUniformBufferOffsetAlignment = 0;
    uint64_t minStorageBufferOffsetAlignment = 0;
    uint32_t maxUniformBufferBindingSize = 0;
    uint32_t maxStorageBufferBindingSize = 0;
    uint64_t maxBufferSize = 0;
    uint32_t maxTextureDimension1D = 0;
    uint32_t maxTextureDimension2D = 0;
    uint32_t maxTextureDimension3D = 0;
    uint32_t maxTextureArrayLayers = 0;
    uint32_t maxBindGroups = 0; // Max bind group layouts per pipeline
    uint32_t maxColorAttachments = 0; // Max color attachments per render pass
    uint32_t maxVertexAttributes = 0;
    uint32_t maxVertexBuffers = 0; // Max vertex buffer slots
    uint32_t maxVertexBufferArrayStride = 0;
    uint32_t maxSamplerAnisotropy = 0; // Max value for SamplerDescriptor.maxAnisotropy
    uint32_t maxComputeWorkgroupSizeX = 0;
    uint32_t maxComputeWorkgroupSizeY = 0;
    uint32_t maxComputeWorkgroupSizeZ = 0;
    uint32_t maxComputeInvocationsPerWorkgroup = 0; // Max product of workgroup size dimensions
    uint32_t maxComputeWorkgroupsPerDimension = 0; // Max workgroup count per dispatch dimension
    uint32_t maxComputeWorkgroupStorageSize = 0; // Max workgroup-shared memory in bytes
    float timestampPeriod = 0.0f; // Nanoseconds per timestamp-query tick. Multiply a resolved timestamp delta by this to get elapsed time in nanoseconds: ns = (tEnd - tStart) * timestampPeriod.
};

struct AdapterInfo {
    std::string name; // Device name (e.g., "NVIDIA GeForce RTX 4090")
    std::string driverDescription; // Driver description (may be empty for WebGPU)
    uint32_t vendorID = 0; // PCI vendor ID (0x1002=AMD, 0x10DE=NVIDIA, 0x8086=Intel, 0=Unknown)
    uint32_t deviceID = 0; // PCI device ID (0=Unknown)
    AdapterType adapterType = AdapterType::Unknown; // Discrete, Integrated, CPU, or Unknown
    Backend backend = Backend::Auto; // Vulkan or WebGPU
};

struct SubmitDescriptor {
    // Extension chain support (not yet passed to C API)
    const ChainedStruct* next = nullptr;

    std::vector<std::shared_ptr<CommandEncoder>> commandEncoders;

    // Wait semaphores (must be signaled before execution)
    std::vector<std::shared_ptr<Semaphore>> waitSemaphores;
    std::vector<uint64_t> waitValues; // For timeline semaphores, empty for binary
    // Pipeline stage each wait blocks on; one entry per wait semaphore. Required by the Vulkan
    // backend when waitSemaphores is non-empty (ignored by WebGPU).
    std::vector<PipelineStage> waitStages;

    // Signal semaphores (will be signaled after execution)
    std::vector<std::shared_ptr<Semaphore>> signalSemaphores;
    std::vector<uint64_t> signalValues; // For timeline semaphores, empty for binary

    // Optional fence to signal when all commands complete
    std::shared_ptr<Fence> signalFence;
};

struct PresentDescriptor {
    // Extension chain support (not yet passed to C API)
    const ChainedStruct* next = nullptr;

    // Wait semaphores (must be signaled before presentation)
    std::vector<std::shared_ptr<Semaphore>> waitSemaphores;
    std::vector<uint64_t> waitValues; // For timeline semaphores, empty for binary
};

struct MemoryBarrier {
    PipelineStage srcStageMask = PipelineStage::None;
    PipelineStage dstStageMask = PipelineStage::None;
    AccessFlags srcAccessMask = AccessFlags::None;
    AccessFlags dstAccessMask = AccessFlags::None;
};

struct BufferBarrier {
    std::shared_ptr<Buffer> buffer;
    PipelineStage srcStageMask = PipelineStage::None;
    PipelineStage dstStageMask = PipelineStage::None;
    AccessFlags srcAccessMask = AccessFlags::None;
    AccessFlags dstAccessMask = AccessFlags::None;
    uint64_t offset = 0;
    uint64_t size = WholeSize;
    uint32_t srcQueueFamilyIndex = QueueFamilyIgnored;
    uint32_t dstQueueFamilyIndex = QueueFamilyIgnored;
};

struct TextureBarrier {
    std::shared_ptr<Texture> texture;
    TextureLayout oldLayout = TextureLayout::Undefined;
    TextureLayout newLayout = TextureLayout::Undefined;
    PipelineStage srcStageMask = PipelineStage::None;
    PipelineStage dstStageMask = PipelineStage::None;
    AccessFlags srcAccessMask = AccessFlags::None;
    AccessFlags dstAccessMask = AccessFlags::None;
    uint32_t baseMipLevel = 0;
    uint32_t mipLevelCount = 1;
    uint32_t baseArrayLayer = 0;
    uint32_t arrayLayerCount = 1;
    uint32_t srcQueueFamilyIndex = QueueFamilyIgnored;
    uint32_t dstQueueFamilyIndex = QueueFamilyIgnored;
};

// Load/store operations pair
struct LoadStoreOps {
    LoadOp load = LoadOp::Clear;
    StoreOp store = StoreOp::Store;
};

// Render Pass API structures (cached, reusable render pass objects)
struct RenderPassColorAttachmentTarget {
    Format format = Format::Undefined;
    SampleCount sampleCount = SampleCount::Count1;
    LoadStoreOps ops;
    TextureLayout finalLayout = TextureLayout::Undefined;
};

struct RenderPassColorAttachment {
    RenderPassColorAttachmentTarget target;
    std::optional<RenderPassColorAttachmentTarget> resolveTarget;
};

struct RenderPassDepthStencilAttachmentTarget {
    Format format = Format::Undefined;
    SampleCount sampleCount = SampleCount::Count1;
    LoadStoreOps depthOps;
    LoadStoreOps stencilOps;
    TextureLayout finalLayout = TextureLayout::Undefined;
};

struct RenderPassDepthStencilAttachment {
    RenderPassDepthStencilAttachmentTarget target;
    std::optional<RenderPassDepthStencilAttachmentTarget> resolveTarget;
};

// Multiview extension - chain to RenderPassCreateDescriptor.next
// Enables rendering to multiple views (e.g., stereo, multiview VR) in a single pass
// Requires device extension: DEVICE_EXTENSION_MULTIVIEW
struct RenderPassMultiviewDescriptor : public ChainedStruct {
    // View mask - bit N indicates view N is rendered
    // Example: 0x3 = views 0 and 1 (stereo)
    uint32_t viewMask = 0;

    // Correlation masks - views that share similar geometry
    // Example: {0x3} = views 0 and 1 correlate (both eyes see similar scene)
    std::vector<uint32_t> correlationMasks;
};

struct RenderPassCreateDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::vector<RenderPassColorAttachment> colorAttachments;
    std::optional<RenderPassDepthStencilAttachment> depthStencilAttachment;
};

// Framebuffer structures
struct FramebufferColorAttachment {
    std::shared_ptr<TextureView> view;
    std::optional<std::shared_ptr<TextureView>> resolveTarget;
};

struct FramebufferDepthStencilAttachment {
    std::shared_ptr<TextureView> view;
    std::optional<std::shared_ptr<TextureView>> resolveTarget;
};

struct FramebufferDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    std::shared_ptr<RenderPass> renderPass;
    std::vector<FramebufferColorAttachment> colorAttachments;
    std::optional<FramebufferDepthStencilAttachment> depthStencilAttachment;
    Extent2D extent = {};
};

// Render pass begin descriptor (runtime values)
struct RenderPassBeginDescriptor {
    const ChainedStruct* next = nullptr;
    std::shared_ptr<Framebuffer> framebuffer;
    std::vector<Color> colorClearValues;
    float depthClearValue = 1.0f;
    uint32_t stencilClearValue = 0;
    std::shared_ptr<QuerySet> occlusionQuerySet;
};

struct ComputePassBeginDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
};

// Copy/Blit descriptors
struct CopyBufferToBufferDescriptor {
    std::shared_ptr<Buffer> source;
    uint64_t sourceOffset = 0;
    std::shared_ptr<Buffer> destination;
    uint64_t destinationOffset = 0;
    uint64_t size = WholeSize;
};

struct CopyBufferToTextureDescriptor {
    std::shared_ptr<Buffer> source;
    uint64_t sourceOffset = 0;
    uint32_t bytesPerRow = 0; // 0 = the smallest valid stride
    uint32_t rowsPerImage = 0; // 0 = tightly packed
    std::shared_ptr<Texture> destination;
    Origin3D origin = {};
    Extent3D extent = {};
    uint32_t mipLevel = 0;
    uint32_t mipLevelCount = 1;
    uint32_t arrayLayer = 0;
    TextureAspect aspect = TextureAspect::All;
    TextureLayout finalLayout = TextureLayout::Undefined;
};

struct CopyTextureToBufferDescriptor {
    std::shared_ptr<Texture> source;
    Origin3D origin = {};
    uint32_t mipLevel = 0;
    uint32_t mipLevelCount = 1;
    uint32_t arrayLayer = 0;
    TextureAspect aspect = TextureAspect::All;
    std::shared_ptr<Buffer> destination;
    uint64_t destinationOffset = 0;
    uint32_t bytesPerRow = 0; // 0 = the smallest valid stride
    uint32_t rowsPerImage = 0; // 0 = tightly packed
    Extent3D extent = {};
    TextureLayout finalLayout = TextureLayout::Undefined;
};

// Descriptor for Queue::writeTexture (data and dataSize are passed as function arguments)
struct WriteTextureDescriptor {
    std::shared_ptr<Texture> texture;
    Origin3D origin = {};
    Extent3D extent = {};
    uint32_t mipLevel = 0;
    uint32_t arrayLayer = 0;
    TextureAspect aspect = TextureAspect::All;
    uint32_t bytesPerRow = 0; // 0 = tightly packed
    uint32_t rowsPerImage = 0; // 0 = tightly packed
    TextureLayout finalLayout = TextureLayout::Undefined;
};

struct CopyTextureToTextureDescriptor {
    std::shared_ptr<Texture> source;
    Origin3D sourceOrigin = {};
    uint32_t sourceMipLevel = 0;
    uint32_t sourceArrayLayer = 0;
    TextureLayout sourceFinalLayout = TextureLayout::Undefined;
    std::shared_ptr<Texture> destination;
    Origin3D destinationOrigin = {};
    uint32_t destinationMipLevel = 0;
    uint32_t destinationArrayLayer = 0;
    TextureLayout destinationFinalLayout = TextureLayout::Undefined;
    Extent3D extent = {};
    uint32_t mipLevelCount = 1;
};

struct BlitTextureToTextureDescriptor {
    std::shared_ptr<Texture> source;
    Origin3D sourceOrigin = {};
    Extent3D sourceExtent = {};
    uint32_t sourceMipLevel = 0;
    uint32_t sourceArrayLayer = 0;
    TextureLayout sourceFinalLayout = TextureLayout::Undefined;
    std::shared_ptr<Texture> destination;
    Origin3D destinationOrigin = {};
    Extent3D destinationExtent = {};
    uint32_t destinationMipLevel = 0;
    uint32_t destinationArrayLayer = 0;
    TextureLayout destinationFinalLayout = TextureLayout::Undefined;
    FilterMode filter = FilterMode::Nearest;
};

// Device links: see gfx.h
struct BufferToBufferLinkDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    CopyBufferToBufferDescriptor copy;
    std::shared_ptr<Device> sourceDevice;
    std::shared_ptr<Queue> sourceQueue; // A queue of sourceDevice
    std::shared_ptr<Device> destinationDevice;
    std::shared_ptr<Queue> destinationQueue; // A queue of destinationDevice
    BufferEncoding encoding = BufferEncoding::Default;
    uint32_t writesInFlight = 0; // Writes into the destination still running before a transfer waits, 0 = 2
};

struct BufferToTextureLinkDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    CopyBufferToTextureDescriptor copy;
    std::shared_ptr<Device> sourceDevice;
    std::shared_ptr<Queue> sourceQueue; // A queue of sourceDevice
    std::shared_ptr<Device> destinationDevice;
    std::shared_ptr<Queue> destinationQueue; // A queue of destinationDevice
    ImageEncoding encoding = ImageEncoding::Default;
    uint32_t writesInFlight = 0; // Writes into the destination still running before a transfer waits, 0 = 2
};

struct TextureToBufferLinkDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    CopyTextureToBufferDescriptor copy;
    std::shared_ptr<Device> sourceDevice;
    std::shared_ptr<Queue> sourceQueue; // A queue of sourceDevice
    std::shared_ptr<Device> destinationDevice;
    std::shared_ptr<Queue> destinationQueue; // A queue of destinationDevice
    ImageEncoding encoding = ImageEncoding::Default;
    uint32_t writesInFlight = 0; // Writes into the destination still running before a transfer waits, 0 = 2
};

struct TextureToTextureLinkDescriptor {
    const ChainedStruct* next = nullptr;
    std::string label;
    CopyTextureToTextureDescriptor copy;
    std::shared_ptr<Device> sourceDevice;
    std::shared_ptr<Queue> sourceQueue; // A queue of sourceDevice
    std::shared_ptr<Device> destinationDevice;
    std::shared_ptr<Queue> destinationQueue; // A queue of destinationDevice
    ImageEncoding encoding = ImageEncoding::Default;
    uint32_t writesInFlight = 0; // Writes into the destination still running before a transfer waits, 0 = 2
};

struct DeviceLinkTransferDescriptor {
    const ChainedStruct* next = nullptr;

    // Source device, waited on before reading
    std::vector<std::shared_ptr<Semaphore>> waitSemaphores;
    std::vector<uint64_t> waitValues; // For timeline semaphores, empty for binary

    // Destination device, waited on before writing
    std::vector<std::shared_ptr<Semaphore>> destinationWaitSemaphores;
    std::vector<uint64_t> destinationWaitValues; // For timeline semaphores, empty for binary

    // Destination device, signaled once written
    std::vector<std::shared_ptr<Semaphore>> signalSemaphores;
    std::vector<uint64_t> signalValues; // For timeline semaphores, empty for binary
    std::shared_ptr<Fence> signalFence;
};

// Chain to DeviceLinkTransferDescriptor::next to read another resource in place of the link's source. Mirrors
// GfxDeviceLinkSourceDescriptor
struct DeviceLinkSourceDescriptor : public ChainedStruct {
    std::shared_ptr<Buffer> buffer; // For a buffer source
    std::shared_ptr<Texture> texture; // For a texture source
};

// Chain to DeviceLinkTransferDescriptor::next to write another resource in place of the link's destination. Mirrors
// GfxDeviceLinkDestinationDescriptor
struct DeviceLinkDestinationDescriptor : public ChainedStruct {
    std::shared_ptr<Buffer> buffer; // For a buffer destination
    std::shared_ptr<Texture> texture; // For a texture destination
};

struct PipelineBarrierDescriptor {
    const ChainedStruct* next = nullptr;
    std::vector<MemoryBarrier> memoryBarriers = {};
    std::vector<BufferBarrier> bufferBarriers = {};
    std::vector<TextureBarrier> textureBarriers = {};
};

// ============================================================================
// Surface and Swapchain Classes
// ============================================================================

class GFX_CPP_API Surface {
public:
    virtual ~Surface() = default;

    virtual SurfaceInfo getInfo(std::shared_ptr<Adapter> adapter) const = 0;
    virtual std::vector<Format> getSupportedFormats(std::shared_ptr<Adapter> adapter) const = 0;
    virtual std::vector<PresentMode> getSupportedPresentModes(std::shared_ptr<Adapter> adapter) const = 0;
};

class GFX_CPP_API Swapchain {
public:
    virtual ~Swapchain() = default;

    virtual SwapchainInfo getInfo() const = 0;
    virtual std::shared_ptr<TextureView> getCurrentTextureView() const = 0;
    virtual Result acquireNextImage(uint64_t timeout, std::shared_ptr<Semaphore> signalSemaphore, std::shared_ptr<Fence> signalFence, uint32_t* imageIndex) = 0;
    virtual std::shared_ptr<TextureView> getTextureView(uint32_t index) const = 0;
    virtual Result present(const PresentDescriptor& descriptor) = 0;
};

// ============================================================================
// Resource Classes
// ============================================================================

class GFX_CPP_API Buffer {
public:
    virtual ~Buffer() = default;

    virtual BufferInfo getInfo() const = 0;
    virtual void* getNativeHandle() const = 0;
    virtual void* map(uint64_t offset = 0, uint64_t size = WholeSize) = 0;
    // Returns Result::NotReady until the mapping lands (call again to poll).
    virtual Result mapAsync(void*& outPointer, uint64_t offset = 0, uint64_t size = WholeSize) = 0;
    virtual void unmap() = 0;
    virtual void flushMappedRange(uint64_t offset, uint64_t size) = 0;
    virtual void invalidateMappedRange(uint64_t offset, uint64_t size) = 0;

    template <typename T>
    T* map(uint64_t offset = 0)
    {
        return static_cast<T*>(map(offset, sizeof(T)));
    }

    template <typename T>
    void write(const std::vector<T>& data, uint64_t offset = 0)
    {
        if (data.empty()) {
            return; // Nothing to write - valid no-op
        }

        const auto info = getInfo();
        if (!hasFlag(info.usage, BufferUsage::MapWrite)) {
            throw std::runtime_error("Buffer must have MapWrite usage for write() operation");
        }

        const uint64_t writeSize = data.size() * sizeof(T);
        const uint64_t bufferSize = info.size;

        if (offset + writeSize > bufferSize) {
            throw std::runtime_error("Buffer write would exceed buffer capacity: offset=" + std::to_string(offset) + ", writeSize=" + std::to_string(writeSize) + ", bufferSize=" + std::to_string(bufferSize));
        }

        void* ptr = map(offset, writeSize);
        if (!ptr) {
            throw std::runtime_error("Failed to map buffer for writing");
        }

        // Use RAII pattern: unmap even if memcpy throws (though it shouldn't in practice)
        struct ScopedUnmap {
            Buffer* buffer;
            ~ScopedUnmap() { buffer->unmap(); }
        } scopedUnmap{ this };

        std::memcpy(ptr, data.data(), writeSize);
    }
};

class GFX_CPP_API Texture {
public:
    virtual ~Texture() = default;

    virtual TextureInfo getInfo() const = 0;
    virtual void* getNativeHandle() const = 0;
    virtual TextureLayout getLayout() const = 0;
    virtual std::shared_ptr<TextureView> createView(const TextureViewDescriptor& descriptor = {}) const = 0;
};

class GFX_CPP_API TextureView {
public:
    virtual ~TextureView() = default;
};

class GFX_CPP_API Sampler {
public:
    virtual ~Sampler() = default;
};

class GFX_CPP_API Shader {
public:
    virtual ~Shader() = default;
};

class GFX_CPP_API BindGroupLayout {
public:
    virtual ~BindGroupLayout() = default;
};

class GFX_CPP_API BindGroup {
public:
    virtual ~BindGroup() = default;
};

class GFX_CPP_API RenderPipeline {
public:
    virtual ~RenderPipeline() = default;
};

class GFX_CPP_API ComputePipeline {
public:
    virtual ~ComputePipeline() = default;
};

class GFX_CPP_API RenderPass {
public:
    virtual ~RenderPass() = default;
};

class GFX_CPP_API Framebuffer {
public:
    virtual ~Framebuffer() = default;
};

class GFX_CPP_API RenderPassEncoder {
public:
    virtual ~RenderPassEncoder() = default;

    virtual void setPipeline(std::shared_ptr<RenderPipeline> pipeline) = 0;
    virtual void setBindGroup(uint32_t index, std::shared_ptr<BindGroup> bindGroup, const uint32_t* dynamicOffsets = nullptr, uint32_t dynamicOffsetCount = 0) = 0;
    virtual void setVertexBuffer(uint32_t slot, std::shared_ptr<Buffer> buffer, uint64_t offset = 0, uint64_t size = 0) = 0;
    virtual void setIndexBuffer(std::shared_ptr<Buffer> buffer, IndexFormat format, uint64_t offset = 0, uint64_t size = UINT64_MAX) = 0;
    virtual void setViewport(const Viewport& viewport) = 0;
    virtual void setScissorRect(const ScissorRect& scissor) = 0;
    virtual void setBlendConstant(const Color& color) = 0;
    virtual void setStencilReference(uint32_t reference) = 0;
    virtual void draw(uint32_t vertexCount, uint32_t instanceCount = 1, uint32_t firstVertex = 0, uint32_t firstInstance = 0) = 0;
    virtual void drawIndexed(uint32_t indexCount, uint32_t instanceCount = 1, uint32_t firstIndex = 0, int32_t baseVertex = 0, uint32_t firstInstance = 0) = 0;
    virtual void drawIndirect(std::shared_ptr<Buffer> indirectBuffer, uint64_t indirectOffset) = 0;
    virtual void drawIndexedIndirect(std::shared_ptr<Buffer> indirectBuffer, uint64_t indirectOffset) = 0;
    virtual void beginOcclusionQuery(std::shared_ptr<QuerySet> querySet, uint32_t queryIndex) = 0;
    virtual void endOcclusionQuery() = 0;
    virtual void executeBundles(const std::vector<std::shared_ptr<CommandEncoder>>& bundleEncoders) = 0;
};

class GFX_CPP_API ComputePassEncoder {
public:
    virtual ~ComputePassEncoder() = default;

    virtual void setPipeline(std::shared_ptr<ComputePipeline> pipeline) = 0;
    virtual void setBindGroup(uint32_t index, std::shared_ptr<BindGroup> bindGroup, const uint32_t* dynamicOffsets = nullptr, uint32_t dynamicOffsetCount = 0) = 0;
    virtual void dispatch(uint32_t workgroupCountX, uint32_t workgroupCountY = 1, uint32_t workgroupCountZ = 1) = 0;
    virtual void dispatchIndirect(std::shared_ptr<Buffer> indirectBuffer, uint64_t indirectOffset) = 0;
};

class GFX_CPP_API CommandEncoder {
public:
    virtual ~CommandEncoder() = default;

    virtual std::shared_ptr<RenderPassEncoder> beginRenderPass(const RenderPassBeginDescriptor& descriptor) = 0;
    virtual std::shared_ptr<ComputePassEncoder> beginComputePass(const ComputePassBeginDescriptor& descriptor) = 0;
    virtual void copyBufferToBuffer(const CopyBufferToBufferDescriptor& descriptor) = 0;
    virtual void copyBufferToTexture(const CopyBufferToTextureDescriptor& descriptor) = 0;
    virtual void copyTextureToBuffer(const CopyTextureToBufferDescriptor& descriptor) = 0;
    virtual void copyTextureToTexture(const CopyTextureToTextureDescriptor& descriptor) = 0;
    virtual void blitTextureToTexture(const BlitTextureToTextureDescriptor& descriptor) = 0;
    virtual void pipelineBarrier(const PipelineBarrierDescriptor& descriptor) = 0;
    virtual void generateMipmaps(std::shared_ptr<Texture> texture) = 0;
    virtual void generateMipmapsRange(std::shared_ptr<Texture> texture, uint32_t baseMipLevel, uint32_t levelCount) = 0;
    virtual void writeTimestamp(std::shared_ptr<QuerySet> querySet, uint32_t queryIndex) = 0;
    virtual void resetQuerySet(std::shared_ptr<QuerySet> querySet, uint32_t firstQuery, uint32_t queryCount) = 0;
    virtual void resolveQuerySet(std::shared_ptr<QuerySet> querySet, uint32_t firstQuery, uint32_t queryCount, std::shared_ptr<Buffer> destinationBuffer, uint64_t destinationOffset) = 0;
    virtual void end() = 0;
    virtual void begin() = 0;
};

// ============================================================================
// Synchronization Classes
// ============================================================================

class GFX_CPP_API Fence {
public:
    virtual ~Fence() = default;

    virtual FenceStatus getStatus() const = 0;
    virtual Result wait(uint64_t timeoutNanoseconds = UINT64_MAX) = 0;
    virtual void reset() = 0;
};

class GFX_CPP_API Semaphore {
public:
    virtual ~Semaphore() = default;

    virtual SemaphoreType getType() const = 0;
    virtual uint64_t getValue() const = 0;
    virtual void signal(uint64_t value) = 0;
    virtual Result wait(uint64_t value, uint64_t timeoutNanoseconds = UINT64_MAX) = 0;
};

class GFX_CPP_API QuerySet {
public:
    virtual ~QuerySet() = default;

    virtual QueryType getType() const = 0;
    virtual uint32_t getCount() const = 0;
};

class GFX_CPP_API DeviceLink {
public:
    virtual ~DeviceLink() = default;

    virtual Result transfer(const DeviceLinkTransferDescriptor& descriptor = {}) = 0;
};

// Serves Backend::Remote clients in the background; releasing the last reference ends every client's session
class GFX_CPP_API RemoteServer {
public:
    virtual ~RemoteServer() = default;
};

class GFX_CPP_API Queue {
public:
    virtual ~Queue() = default;

    virtual QueueInfo getInfo() const = 0;
    virtual void* getNativeHandle() const = 0;
    virtual Result submit(const SubmitDescriptor& submitDescriptor) = 0;
    virtual void writeBuffer(std::shared_ptr<Buffer> buffer, uint64_t offset, const void* data, uint64_t size) = 0;
    virtual void writeTexture(const WriteTextureDescriptor& descriptor, const void* data, uint64_t dataSize) = 0;
    virtual void waitIdle() = 0;

    template <typename T>
    void writeBuffer(std::shared_ptr<Buffer> buffer, uint64_t offset, const std::vector<T>& data)
    {
        if (data.empty()) {
            return;
        }
        writeBuffer(buffer, offset, data.data(), data.size() * sizeof(T));
    }
};

class GFX_CPP_API Device {
public:
    virtual ~Device() = default;

    virtual void* getNativeHandle() const = 0;
    virtual std::shared_ptr<Queue> getQueue() = 0;
    virtual std::shared_ptr<Queue> getQueueByIndex(uint32_t queueFamilyIndex, uint32_t queueIndex) = 0;
    virtual std::shared_ptr<Swapchain> createSwapchain(const SwapchainDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Buffer> createBuffer(const BufferDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Buffer> importBuffer(const BufferImportDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Texture> createTexture(const TextureDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Texture> importTexture(const TextureImportDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Sampler> createSampler(const SamplerDescriptor& descriptor = {}) = 0;
    virtual std::shared_ptr<Shader> createShader(const ShaderDescriptor& descriptor) = 0;
    virtual std::shared_ptr<BindGroupLayout> createBindGroupLayout(const BindGroupLayoutDescriptor& descriptor) = 0;
    virtual std::shared_ptr<BindGroup> createBindGroup(const BindGroupDescriptor& descriptor) = 0;
    virtual std::shared_ptr<RenderPipeline> createRenderPipeline(const RenderPipelineDescriptor& descriptor) = 0;
    virtual std::shared_ptr<ComputePipeline> createComputePipeline(const ComputePipelineDescriptor& descriptor) = 0;
    virtual std::shared_ptr<RenderPass> createRenderPass(const RenderPassCreateDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Framebuffer> createFramebuffer(const FramebufferDescriptor& descriptor) = 0;
    virtual std::shared_ptr<CommandEncoder> createCommandEncoder(const CommandEncoderDescriptor& descriptor = {}) = 0;
    virtual std::shared_ptr<CommandEncoder> createRenderBundleCommandEncoder(const RenderBundleCommandEncoderDescriptor& descriptor) = 0;
    virtual std::shared_ptr<Fence> createFence(const FenceDescriptor& descriptor = {}) = 0;
    virtual std::shared_ptr<Semaphore> createSemaphore(const SemaphoreDescriptor& descriptor = {}) = 0;
    virtual std::shared_ptr<QuerySet> createQuerySet(const QuerySetDescriptor& descriptor) = 0;
    virtual void waitIdle() = 0;
    virtual DeviceLimits getLimits() const = 0;
    virtual bool supportsShaderFormat(ShaderSourceType format) const = 0;
    virtual bool supportsFormat(Format format) const = 0;
    virtual AccessFlags getAccessFlagsForLayout(TextureLayout layout) const = 0;
};

class GFX_CPP_API Adapter {
public:
    virtual ~Adapter() = default;

    virtual void* getNativeHandle() const = 0;
    virtual std::shared_ptr<Device> createDevice(const DeviceDescriptor& descriptor = {}) = 0;
    virtual AdapterInfo getInfo() const = 0;
    virtual DeviceLimits getLimits() const = 0;
    virtual std::vector<QueueFamilyProperties> enumerateQueueFamilies() const = 0;
    virtual bool getQueueFamilySurfaceSupport(uint32_t queueFamilyIndex, Surface* surface) const = 0;
    virtual std::vector<std::string> enumerateExtensions() const = 0;
};

class GFX_CPP_API Instance {
public:
    virtual ~Instance() = default;

    virtual void* getNativeHandle() const = 0;
    virtual std::shared_ptr<Adapter> requestAdapter(const AdapterDescriptor& descriptor = {}) = 0;
    virtual std::vector<std::shared_ptr<Adapter>> enumerateAdapters() = 0;
    virtual std::shared_ptr<Surface> createSurface(const SurfaceDescriptor& descriptor) = 0;
};

// ============================================================================
// Factory Functions
// ============================================================================

GFX_CPP_API std::shared_ptr<Instance> createInstance(const InstanceDescriptor& descriptor = {});

// Destroy a link before either of its devices
GFX_CPP_API std::shared_ptr<DeviceLink> createBufferToBufferLink(const BufferToBufferLinkDescriptor& descriptor);
GFX_CPP_API std::shared_ptr<DeviceLink> createBufferToTextureLink(const BufferToTextureLinkDescriptor& descriptor);
GFX_CPP_API std::shared_ptr<DeviceLink> createTextureToBufferLink(const TextureToBufferLinkDescriptor& descriptor);
GFX_CPP_API std::shared_ptr<DeviceLink> createTextureToTextureLink(const TextureToTextureLinkDescriptor& descriptor);

// Throws when gfxCreateRemoteServer fails
GFX_CPP_API std::shared_ptr<RemoteServer> createRemoteServer(const RemoteServerDescriptor& descriptor);

// ============================================================================
// Backend Management Functions
// ============================================================================

GFX_CPP_API Result loadBackend(Backend backend);
GFX_CPP_API Result unloadBackend(Backend backend);
GFX_CPP_API Result loadAllBackends();
GFX_CPP_API Result unloadAllBackends();

// ============================================================================
// Utility Functions
// ============================================================================

GFX_CPP_API std::vector<std::string> enumerateInstanceExtensions(Backend backend);
GFX_CPP_API Result setLogCallback(LogCallback callback);
GFX_CPP_API std::tuple<uint32_t, uint32_t, uint32_t> getVersion();

namespace utils {
    GFX_CPP_API uint64_t alignUp(uint64_t value, uint64_t alignment);
    GFX_CPP_API uint64_t alignDown(uint64_t value, uint64_t alignment);
    GFX_CPP_API uint32_t getFormatBytesPerPixel(Format format);
    GFX_CPP_API uint32_t getFormatBlockSize(Format format);
    GFX_CPP_API Extent2D getFormatBlockDimensions(Format format);
    GFX_CPP_API const char* resultToString(Result result);

    template <typename T>
    const T* findInChain(const ChainedStruct* chain)
    {
        while (chain) {
            if (const T* result = dynamic_cast<const T*>(chain)) {
                return result;
            }
            chain = chain->next;
        }
        return nullptr;
    }
} // namespace utils

} // namespace gfx

#endif // GFX_CPP_GFX_HPP