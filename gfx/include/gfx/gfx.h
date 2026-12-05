#ifndef GFX_GFX_H
#define GFX_GFX_H

// Language requirements: C99 (designated initializers) or C++11 and later
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ============================================================================
// API Version - Semantic Versioning (https://semver.org/)
// ============================================================================

// MAJOR version: Incompatible API changes
// MINOR version: Added functionality (backwards compatible)
// PATCH version: Bug fixes (backwards compatible)
#define GFX_VERSION_MAJOR 0
#define GFX_VERSION_MINOR 9
#define GFX_VERSION_PATCH 0

// Helper macro to create version number for comparison (Vulkan-style bit packing)
// Bits 31-22: major (10 bits, 0-1023), Bits 21-12: minor (10 bits, 0-1023), Bits 11-0: patch (12 bits, 0-4095)
// Example: #if GFX_VERSION < GFX_MAKE_VERSION(1, 2, 0)
#define GFX_MAKE_VERSION(major, minor, patch) ((((major) + 0u) << 22) | (((minor) + 0u) << 12) | ((patch) + 0u))

// Combined version number for comparison
#define GFX_VERSION GFX_MAKE_VERSION(GFX_VERSION_MAJOR, GFX_VERSION_MINOR, GFX_VERSION_PATCH)

// ============================================================================
// Flag Combination Helpers
// ============================================================================
// Helper macros to combine flag bits safely in both C and C++ (avoids MSVC narrowing warnings)
// Usage: GfxBufferUsageFlags usage = GFX_FLAGS(GFX_BUFFER_USAGE_VERTEX | GFX_BUFFER_USAGE_COPY_DST);

#ifdef __cplusplus
#define GFX_FLAGS(flags) static_cast<uint32_t>(flags)
#else
#define GFX_FLAGS(flags) (flags)
#endif

// ============================================================================
// Common Constants
// ============================================================================

// Infinite-wait timeout for gfxFenceWait / gfxSemaphoreWait.
#define GFX_TIMEOUT_INFINITE UINT64_MAX

// Whole buffer from offset, for sizes/ranges (map, copies, barriers, bindings). Matches VK_WHOLE_SIZE.
#define GFX_WHOLE_SIZE UINT64_MAX

// No queue-family ownership transfer, for barrier src/dstQueueFamilyIndex. Matches VK_QUEUE_FAMILY_IGNORED.
#define GFX_QUEUE_FAMILY_IGNORED 0xFFFFFFFFu

// The longest token a remote server and its clients take, in bytes.
#define GFX_REMOTE_MAX_TOKEN_SIZE 1024u

// ============================================================================
// ERROR HANDLING
// ============================================================================
//
// RETURN CODES:
//
// All GFX functions return GfxResult
//
// Success codes (>= 0):
//   GFX_RESULT_SUCCESS = 0      → Operation completed successfully
//   GFX_RESULT_TIMEOUT = 1      → Operation timed out (not necessarily an error)
//   GFX_RESULT_NOT_READY = 2    → Resource not ready yet (poll again)
//
// Error codes (< 0):
//   GFX_RESULT_ERROR_INVALID_ARGUMENT = -1        → Bad parameter
//   GFX_RESULT_ERROR_NOT_FOUND = -2               → Resource doesn't exist
//   GFX_RESULT_ERROR_OUT_OF_MEMORY = -3           → Allocation failed
//   GFX_RESULT_ERROR_DEVICE_LOST = -4             → GPU crashed or disconnected
//   GFX_RESULT_ERROR_SURFACE_LOST = -5            → Window was destroyed
//   GFX_RESULT_ERROR_OUT_OF_DATE = -6             → Swapchain needs recreation
//   GFX_RESULT_ERROR_BACKEND_NOT_LOADED = -7      → Backend DLL not available
//   GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED = -8   → Feature not available
//   GFX_RESULT_ERROR_UNKNOWN = -9                 → Internal error
//   GFX_RESULT_ERROR_ACCESS_DENIED = -10          → A remote server refused the token
//
// CHECKING ERRORS:
//
// Minimal (production):
//   GfxResult result = gfxDeviceCreateBuffer(device, &desc, &buffer);
//   if (result != GFX_RESULT_SUCCESS) {
//       // Handle error
//   }
//
// Detailed (debugging):
//   GfxResult result = gfxDeviceCreateBuffer(device, &desc, &buffer);
//   if (result != GFX_RESULT_SUCCESS) {
//       fprintf(stderr, "Buffer creation failed: %s\n", gfxResultToString(result));
//       return false;
//   }
//
// RECOVERABLE vs FATAL:
//
// Recoverable errors (retry or fallback possible):
//   GFX_RESULT_TIMEOUT              → Wait longer or skip frame
//   GFX_RESULT_NOT_READY            → Poll again
//   GFX_RESULT_ERROR_OUT_OF_DATE    → Recreate swapchain
//   GFX_RESULT_ERROR_SURFACE_LOST   → Recreate surface
//   GFX_RESULT_ERROR_OUT_OF_MEMORY  → Free resources and retry
//
// Fatal errors (should terminate or restart):
//   GFX_RESULT_ERROR_DEVICE_LOST    → GPU crashed - reset device
//   GFX_RESULT_ERROR_BACKEND_NOT_LOADED → Missing DLL - can't continue
//   GFX_RESULT_ERROR_INVALID_ARGUMENT → Programming error - fix code
//
// COMMON SCENARIOS:
//
// 1. Initialization failure:
//   GfxResult result = gfxCreateInstance(&desc, &instance);
//   if (result == GFX_RESULT_ERROR_BACKEND_NOT_LOADED) {
//       printf("Vulkan/WebGPU not available\n");
//       return EXIT_FAILURE;
//   }
//
// 2. Out of memory:
//   GfxResult result = gfxDeviceCreateBuffer(device, &desc, &buffer);
//   if (result == GFX_RESULT_ERROR_OUT_OF_MEMORY) {
//       // Free some resources
//       gfxTextureDestroy(oldTexture);
//       // Retry with smaller buffer
//       desc.size /= 2;
//       result = gfxDeviceCreateBuffer(device, &desc, &buffer);
//   }
//
// 3. Swapchain out of date:
//   GfxResult result = gfxSwapchainAcquireNextImage(...);
//   if (result == GFX_RESULT_ERROR_OUT_OF_DATE) {
//       gfxSwapchainDestroy(swapchain);
//       // Query new window size
//       gfxDeviceCreateSwapchain(device, &newDesc, &swapchain);
//   }
//
// 4. Device lost (GPU crash):
//   GfxResult result = gfxQueueSubmit(queue, &submitDesc);
//   if (result == GFX_RESULT_ERROR_DEVICE_LOST) {
//       // GPU crashed - need to recreate device
//       cleanupAllResources();
//       gfxDeviceDestroy(device);
//       gfxAdapterCreateDevice(adapter, &deviceDesc, &device);
//       recreateAllResources();
//   }
//
// 5. Fence timeout:
//   GfxResult result = gfxFenceWait(fence, 1000000000); // 1 second
//   if (result == GFX_RESULT_TIMEOUT) {
//       printf("GPU taking longer than expected\n");
//       result = gfxFenceWait(fence, UINT64_MAX); // Wait forever
//   }
//
// VALIDATION:
//
// In debug builds, enable logging to catch issues early:
//   gfxSetLogCallback(myLogFunction, userData);
//   // Library will log warnings for:
//   // - Invalid parameters
//   // - Missing required fields
//   // - Incorrect usage patterns
//   // - Performance warnings
//
// BEST PRACTICES:
//
// 1. Always check return codes for creation functions:
//    ✓ gfxCreateInstance, gfxDeviceCreateBuffer, etc.
//
// 2. Can skip checks for simple setters (but still good to check):
//    ~ gfxRenderPassEncoderSetViewport (unlikely to fail)
//    ~ gfxCommandEncoderEnd (only fails on programming errors)
//
// 3. Always check queue operations:
//    ✓ gfxQueueSubmit (can fail due to device lost)
//    ✓ gfxSwapchainAcquireNextImage (can be out of date)
//
// 4. Use macros for repetitive checking:
//    (Example - use without backslashes in actual code)
//    #define CHECK_RESULT(expr) do {
//        GfxResult _r = (expr);
//        if (_r != GFX_RESULT_SUCCESS) {
//            fprintf(stderr, "%s failed: %s\n", #expr, gfxResultToString(_r));
//            return false;
//        }
//    } while(0)
//
//    CHECK_RESULT(gfxDeviceCreateBuffer(device, &desc, &buffer));

// ============================================================================
// MEMORY OWNERSHIP AND LIFETIME
// ============================================================================
//
// HANDLES (Opaque Pointers):
// - All GfxXxx handles (GfxBuffer, GfxTexture, etc.) are OWNED by the application
// - The library does NOT retain references to handles after a function returns
// - The application MUST call gfxXxxDestroy() to free resources
// - Calling destroy twice on the same handle is UNDEFINED BEHAVIOR
// - Destroying a NULL handle is safe: it is a no-op that returns
//   GFX_RESULT_ERROR_INVALID_ARGUMENT (nothing is destroyed)
//
// STRINGS:
//
// Input Strings (Borrowed):
//   const char* label = "MyBuffer";
//   gfxDeviceCreateBuffer(device, &desc, &buffer);
//   → label string is COPIED internally, application can free immediately after call returns
//   → All const char* parameters in descriptors are borrowed and copied
//   → Lifetime requirement: Valid only during the function call
//
// Output Strings (Library-Owned):
//   GfxAdapterInfo info;
//   gfxAdapterGetInfo(adapter, &info);
//   printf("%s", info.name); // OK
//   → info.name is owned by the ADAPTER object
//   → Remains valid until the owning object is destroyed
//   → Application MUST NOT free these strings
//   → Application MUST copy if needed beyond the owning object's lifetime
//
// ARRAYS IN DESCRIPTORS:
//
// All arrays are BORROWED during function call:
//
//   GfxVertexAttribute attrs[3] = {...};
//   GfxVertexBufferLayout layout = {
//       .attributes = attrs,
//       .attributeCount = 3
//   };
//   gfxDeviceCreateRenderPipeline(device, &pipelineDesc, &pipeline);
//   // attrs can be freed or go out of scope here - array was copied
//
// Extension Chains (pNext):
//   GfxSomeExtension ext = { .sType = GFX_STRUCTURE_TYPE_SOME_EXTENSION };
//   GfxDescriptor desc = { .pNext = &ext };
//   gfxCreateSomething(device, &desc);
//   → Extension chain is TRAVERSED and COPIED during the call
//   → Extension structures can be stack-allocated
//   → Lifetime requirement: Valid only during the function call
//
// COMMAND ENCODERS:
//
//   GfxCommandEncoder encoder;
//   gfxDeviceCreateCommandEncoder(device, &desc, &encoder);
//   gfxCommandEncoderCopyBufferToBuffer(encoder, &copyDesc);
//   gfxCommandEncoderEnd(encoder);
//   gfxQueueSubmit(queue, &submitDesc); // submitDesc contains encoder
//   → Encoder is BORROWED by gfxQueueSubmit (reads commands, doesn't store encoder)
//   → The GPU executes the encoder's command buffer after submit; wait for the
//     submit fence before destroying or re-Begin-ing the encoder
//   → Encoder must remain valid until the GPU has finished executing the submission
//
// RESOURCE DEPENDENCIES:
//
// Pipelines reference other objects:
//   GfxRenderPipeline pipeline = create with shader, renderPass, layout
//   → Pipeline does NOT own shader/renderPass/layout
//   → Application must keep shader/renderPass/layout alive while pipeline exists
//   → Destroying shader before pipeline is UNDEFINED BEHAVIOR
//
// Bind groups reference resources:
//   GfxBindGroup bindGroup = create with buffer/texture/sampler
//   → Bind group does NOT own the buffer/texture/sampler
//   → Resources must outlive the bind group
//   → Using a bind group after destroying its resources is UNDEFINED BEHAVIOR
//
// Framebuffers reference textures:
//   GfxFramebuffer framebuffer = create with texture views
//   → Framebuffer does NOT own the texture views
//   → Texture views must outlive the framebuffer
//
// Texture views reference their texture:
//   GfxTextureView view = create from texture
//   → The texture may be destroyed before its views
//   → A view of a destroyed texture can only be destroyed
//
// GPU SYNCHRONIZATION:
//
//   gfxQueueSubmit(queue, &submitDesc);
//   gfxBufferDestroy(buffer); // DANGER!
//   → Submit is ASYNCHRONOUS - GPU may still be using buffer
//   → Application MUST wait for GPU completion before destroying:
//
//   gfxQueueSubmit(queue, &submitDesc);
//   gfxFenceWait(submitDesc.signalFence, UINT64_MAX);
//   gfxBufferDestroy(buffer); // Now safe
//
// MAPPING LIFETIME:
//
//   void* ptr;
//   if (gfxBufferMap(buffer, 0, size, &ptr) == GFX_RESULT_SUCCESS) { // blocks; MapAsync polls
//       // ptr is valid until unmap
//       memcpy(ptr, data, size);
//       gfxBufferUnmap(buffer);
//   }
//   // ptr is now INVALID - accessing it is undefined behavior
//   → Only one map per buffer at a time
//   → Destroying a mapped buffer is UNDEFINED BEHAVIOR
//
// SUMMARY TABLE:
//
// | Object Type        | Owned By      | Freed By                    | Dependencies      |
// |--------------------|---------------|-----------------------------|--------------------|
// | GfxInstance        | Application   | gfxInstanceDestroy()        | None              |
// | GfxAdapter         | Instance      | gfxInstanceDestroy()        | Instance          |
// | GfxDevice          | Adapter       | gfxDeviceDestroy()          | Adapter           |
// | GfxBuffer          | Device        | gfxBufferDestroy()          | Device            |
// | GfxTexture         | Device        | gfxTextureDestroy()         | Device            |
// | GfxRenderPipeline  | Device        | gfxRenderPipelineDestroy()  | Device, Shader    |
// | GfxBindGroup       | Device        | gfxBindGroupDestroy()       | Device, Resources |
// | Descriptor strings | Application   | Application manages         | N/A               |
// | Info strings       | Parent object | Parent's destroy function   | Parent object     |

// ============================================================================
// THREADING MODEL
// ============================================================================
//
// GENERAL RULES:
// - All GFX functions are thread-safe for operations on DIFFERENT objects
// - Operations on the SAME object from multiple threads require external synchronization
// - Exception: Queue submission has internal synchronization (see below)
//
// DETAILED GUARANTEES:
//
// Instance/Adapter/Device Creation (Thread-Safe):
//   ✓ gfxCreateInstance() - Can be called from any thread
//   ✓ gfxInstanceRequestAdapter() - Can be called concurrently for same instance
//   ✓ gfxAdapterCreateDevice() - Can be called concurrently for same adapter
//
// Resource Creation (Requires External Sync on Same Device):
//   ✗ gfxDeviceCreateBuffer(device, ...)
//   ✗ gfxDeviceCreateTexture(device, ...)
//   ✗ gfxDeviceCreateRenderPipeline(device, ...)
//   → Multiple threads creating resources on the SAME device must synchronize externally
//   → Different devices can be used concurrently without sync
//
// Command Recording (NOT Thread-Safe per Encoder):
//   ✗ GfxCommandEncoder - Each encoder can only be used by ONE thread at a time
//   ✗ GfxRenderPassEncoder - Each encoder can only be used by ONE thread at a time
//   ✗ GfxComputePassEncoder - Each encoder can only be used by ONE thread at a time
//   → Create one encoder per thread if recording commands in parallel
//   → Example: Thread A records to encoderA, Thread B records to encoderB (OK)
//   → Example: Thread A and B both call commands on encoderA (NOT OK - undefined behavior)
//
// Queue Operations (Thread-Safe):
//   ✓ gfxQueueSubmit() - Internal synchronization, safe to call from multiple threads
//   ✓ gfxQueueWriteBuffer() - Internal synchronization
//   ✓ gfxQueueWriteTexture() - Internal synchronization
//   ✓ gfxQueueWaitIdle() / gfxDeviceWaitIdle() - Internal synchronization
//   ✓ gfxSwapchainPresent() - Internal synchronization (shares the queue's mutex)
//   → The implementation uses a per-queue mutex internally for all queue operations
//   → Multiple threads can submit to the same queue simultaneously
//
// Resource Destruction (Requires External Sync):
//   ✗ gfxBufferDestroy(buffer)
//   ✗ gfxTextureDestroy(texture)
//   → Application must ensure no other thread is using the object
//   → Application must ensure GPU has finished using the object (use fences)
//   → Destroying an object while the GPU is using it is undefined behavior
//
// Synchronization Objects (Thread-Safe):
//   ✓ gfxFenceWait() - Can be called from multiple threads on same fence
//   ✓ gfxFenceGetStatus() - Thread-safe query
//   ✓ gfxSemaphoreSignal() - Thread-safe for timeline semaphores
//   ✓ gfxSemaphoreWait() - Thread-safe for timeline semaphores
//
// COMMON PATTERNS:
//
// Pattern 1: Multi-threaded resource loading
//   Thread 1: encoder1 = createEncoder(device); // Externally synchronized
//   Thread 2: encoder2 = createEncoder(device); // Externally synchronized
//   Thread 1: record commands to encoder1
//   Thread 2: record commands to encoder2
//   Main:     submit both encoders to queue (queue handles sync internally)
//
// Pattern 2: Parallel command recording
//   Main:     encoders[N] = create N encoders (with mutex on device)
//   Threads:  Each thread records to its own encoder (no sync needed)
//   Main:     gfxQueueSubmit(queue, encoders, N); (thread-safe)
//
// Pattern 3: Producer-consumer with timeline semaphores
//   Thread A: submit work, signal semaphore value 1
//   Thread B: wait for semaphore value 1, submit dependent work
//   → Both threads can call gfxSemaphoreWait/Signal safely
//
// CALLBACKS:
// - GfxLogCallback may be called from ANY thread, including internal library threads
// - Log callbacks must be thread-safe if they access shared state
// - Log callbacks should not call GFX functions (may deadlock)
//
// BACKEND DIFFERENCES:
// - Vulkan: All thread-safety guarantees are honored
// - WebGPU: Additional internal synchronization may occur (still safe to follow rules above)

// ============================================================================
// DLL Export/Import Macros for Windows
// ============================================================================

#if defined(GFX_STATIC)
#define GFX_API
#elif defined(_WIN32) || defined(__CYGWIN__)
#ifdef GFX_BUILDING_DLL
// Building the DLL - export symbols
#ifdef __GNUC__
#define GFX_API __attribute__((dllexport))
#else
#define GFX_API __declspec(dllexport)
#endif
#else
// Using the DLL - import symbols
#ifdef __GNUC__
#define GFX_API __attribute__((dllimport))
#else
#define GFX_API __declspec(dllimport)
#endif
#endif
#else
// Non-Windows platforms - use visibility attributes for shared libraries
#if defined(__GNUC__) && __GNUC__ >= 4
#define GFX_API __attribute__((visibility("default")))
#else
#define GFX_API
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Core Enumerations
// ============================================================================

typedef enum {
    GFX_BACKEND_VULKAN = 0,
    GFX_BACKEND_WEBGPU = 1,
    // Runs every call on a server's GPU and shows the frames in the local window
    GFX_BACKEND_REMOTE = 2,
    GFX_BACKEND_AUTO = 3,
    GFX_BACKEND_MAX_ENUM = 0x7FFFFFFF
} GfxBackend;

typedef enum {
    GFX_ADAPTER_TYPE_DISCRETE_GPU = 0,
    GFX_ADAPTER_TYPE_INTEGRATED_GPU = 1,
    GFX_ADAPTER_TYPE_CPU = 2,
    GFX_ADAPTER_TYPE_UNKNOWN = 3,
    GFX_ADAPTER_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxAdapterType;

typedef enum {
    GFX_ADAPTER_PREFERENCE_UNDEFINED = 0,
    GFX_ADAPTER_PREFERENCE_LOW_POWER = 1,
    GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE = 2,
    GFX_ADAPTER_PREFERENCE_SOFTWARE = 3,
    GFX_ADAPTER_PREFERENCE_MAX_ENUM = 0x7FFFFFFF
} GfxAdapterPreference;

typedef enum {
    GFX_PRESENT_MODE_IMMEDIATE = 0,
    GFX_PRESENT_MODE_FIFO = 1,
    GFX_PRESENT_MODE_FIFO_RELAXED = 2,
    GFX_PRESENT_MODE_MAILBOX = 3,
    GFX_PRESENT_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxPresentMode;

typedef enum {
    GFX_PRIMITIVE_TOPOLOGY_POINT_LIST = 0,
    GFX_PRIMITIVE_TOPOLOGY_LINE_LIST = 1,
    GFX_PRIMITIVE_TOPOLOGY_LINE_STRIP = 2,
    GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST = 3,
    GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP = 4,
    GFX_PRIMITIVE_TOPOLOGY_MAX_ENUM = 0x7FFFFFFF
} GfxPrimitiveTopology;

typedef enum {
    GFX_FRONT_FACE_COUNTER_CLOCKWISE = 0,
    GFX_FRONT_FACE_CLOCKWISE = 1,
    GFX_FRONT_FACE_MAX_ENUM = 0x7FFFFFFF
} GfxFrontFace;

typedef enum {
    GFX_CULL_MODE_NONE = 0,
    GFX_CULL_MODE_FRONT = 1,
    GFX_CULL_MODE_BACK = 2,
    GFX_CULL_MODE_FRONT_AND_BACK = 3, // Vulkan only - WebGPU pipeline creation fails with GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED
    GFX_CULL_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxCullMode;

typedef enum {
    GFX_LOG_LEVEL_ERROR = 0,
    GFX_LOG_LEVEL_WARNING = 1,
    GFX_LOG_LEVEL_INFO = 2,
    GFX_LOG_LEVEL_DEBUG = 3,
    GFX_LOG_LEVEL_MAX_ENUM = 0x7FFFFFFF
} GfxLogLevel;

// LINE and POINT require GFX_DEVICE_EXTENSION_NON_SOLID_FILL (Vulkan only);
// on WebGPU pipeline creation with a non-FILL mode fails with GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED
typedef enum {
    GFX_POLYGON_MODE_FILL = 0,
    GFX_POLYGON_MODE_LINE = 1,
    GFX_POLYGON_MODE_POINT = 2,
    GFX_POLYGON_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxPolygonMode;

typedef enum {
    GFX_INDEX_FORMAT_UNDEFINED = 0,
    GFX_INDEX_FORMAT_UINT16 = 1,
    GFX_INDEX_FORMAT_UINT32 = 2,
    GFX_INDEX_FORMAT_MAX_ENUM = 0x7FFFFFFF
} GfxIndexFormat;

typedef enum {
    GFX_VERTEX_STEP_MODE_VERTEX = 0,
    GFX_VERTEX_STEP_MODE_INSTANCE = 1,
    GFX_VERTEX_STEP_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxVertexStepMode;

typedef enum {
    GFX_FORMAT_UNDEFINED = 0,
    GFX_FORMAT_R8_UNORM = 1,
    GFX_FORMAT_R8G8_UNORM = 2,
    GFX_FORMAT_R8G8B8A8_UNORM = 3,
    GFX_FORMAT_R8G8B8A8_UNORM_SRGB = 4,
    GFX_FORMAT_B8G8R8A8_UNORM = 5,
    GFX_FORMAT_B8G8R8A8_UNORM_SRGB = 6,
    GFX_FORMAT_R16_FLOAT = 7,
    GFX_FORMAT_R16G16_FLOAT = 8,
    GFX_FORMAT_R16G16B16A16_FLOAT = 9,
    GFX_FORMAT_R32_FLOAT = 10,
    GFX_FORMAT_R32G32_FLOAT = 11,
    GFX_FORMAT_R32G32B32_FLOAT = 12,
    GFX_FORMAT_R32G32B32A32_FLOAT = 13,
    GFX_FORMAT_DEPTH16_UNORM = 14,
    GFX_FORMAT_DEPTH32_FLOAT = 15,
    GFX_FORMAT_STENCIL8 = 16,
    GFX_FORMAT_DEPTH24_PLUS_STENCIL8 = 17,
    GFX_FORMAT_DEPTH32_FLOAT_STENCIL8 = 18,
    GFX_FORMAT_R8_SINT = 19,
    GFX_FORMAT_R8_UINT = 20,
    GFX_FORMAT_R8G8_SINT = 21,
    GFX_FORMAT_R8G8_UINT = 22,
    GFX_FORMAT_R8G8B8A8_SINT = 23,
    GFX_FORMAT_R8G8B8A8_UINT = 24,
    GFX_FORMAT_R16_SINT = 25,
    GFX_FORMAT_R16_UINT = 26,
    GFX_FORMAT_R16G16_SINT = 27,
    GFX_FORMAT_R16G16_UINT = 28,
    GFX_FORMAT_R16G16B16A16_SINT = 29,
    GFX_FORMAT_R16G16B16A16_UINT = 30,
    GFX_FORMAT_R32_SINT = 31,
    GFX_FORMAT_R32_UINT = 32,
    GFX_FORMAT_R32G32_SINT = 33,
    GFX_FORMAT_R32G32_UINT = 34,
    GFX_FORMAT_R32G32B32A32_SINT = 35,
    GFX_FORMAT_R32G32B32A32_UINT = 36,

    // Block-compressed formats, available when the GPU supports them (gfxDeviceSupportsFormat).
    // Use gfxGetFormatBlockSize/gfxGetFormatBlockDimensions for copy size math
    // (gfxGetFormatBytesPerPixel returns 0 for these formats).

    // BC (desktop) - 4x4 blocks
    GFX_FORMAT_BC1_RGBA_UNORM = 37, // 8-byte blocks
    GFX_FORMAT_BC1_RGBA_UNORM_SRGB = 38,
    GFX_FORMAT_BC2_RGBA_UNORM = 39, // 16-byte blocks
    GFX_FORMAT_BC2_RGBA_UNORM_SRGB = 40,
    GFX_FORMAT_BC3_RGBA_UNORM = 41, // 16-byte blocks
    GFX_FORMAT_BC3_RGBA_UNORM_SRGB = 42,
    GFX_FORMAT_BC4_R_UNORM = 43, // 8-byte blocks
    GFX_FORMAT_BC4_R_SNORM = 44,
    GFX_FORMAT_BC5_RG_UNORM = 45, // 16-byte blocks
    GFX_FORMAT_BC5_RG_SNORM = 46,
    GFX_FORMAT_BC6H_RGB_UFLOAT = 47, // 16-byte blocks
    GFX_FORMAT_BC6H_RGB_SFLOAT = 48,
    GFX_FORMAT_BC7_RGBA_UNORM = 49, // 16-byte blocks
    GFX_FORMAT_BC7_RGBA_UNORM_SRGB = 50,

    // ETC2 / EAC (mobile baseline) - 4x4 blocks
    GFX_FORMAT_ETC2_RGB8_UNORM = 51, // 8-byte blocks
    GFX_FORMAT_ETC2_RGB8_UNORM_SRGB = 52,
    GFX_FORMAT_ETC2_RGB8A1_UNORM = 53, // 8-byte blocks
    GFX_FORMAT_ETC2_RGB8A1_UNORM_SRGB = 54,
    GFX_FORMAT_ETC2_RGBA8_UNORM = 55, // 16-byte blocks
    GFX_FORMAT_ETC2_RGBA8_UNORM_SRGB = 56,
    GFX_FORMAT_EAC_R11_UNORM = 57, // 8-byte blocks
    GFX_FORMAT_EAC_R11_SNORM = 58,
    GFX_FORMAT_EAC_RG11_UNORM = 59, // 16-byte blocks
    GFX_FORMAT_EAC_RG11_SNORM = 60,

    // ASTC (modern mobile) - 16-byte blocks, dimensions per format name
    GFX_FORMAT_ASTC_4X4_UNORM = 61,
    GFX_FORMAT_ASTC_4X4_UNORM_SRGB = 62,
    GFX_FORMAT_ASTC_5X4_UNORM = 63,
    GFX_FORMAT_ASTC_5X4_UNORM_SRGB = 64,
    GFX_FORMAT_ASTC_5X5_UNORM = 65,
    GFX_FORMAT_ASTC_5X5_UNORM_SRGB = 66,
    GFX_FORMAT_ASTC_6X5_UNORM = 67,
    GFX_FORMAT_ASTC_6X5_UNORM_SRGB = 68,
    GFX_FORMAT_ASTC_6X6_UNORM = 69,
    GFX_FORMAT_ASTC_6X6_UNORM_SRGB = 70,
    GFX_FORMAT_ASTC_8X5_UNORM = 71,
    GFX_FORMAT_ASTC_8X5_UNORM_SRGB = 72,
    GFX_FORMAT_ASTC_8X6_UNORM = 73,
    GFX_FORMAT_ASTC_8X6_UNORM_SRGB = 74,
    GFX_FORMAT_ASTC_8X8_UNORM = 75,
    GFX_FORMAT_ASTC_8X8_UNORM_SRGB = 76,
    GFX_FORMAT_ASTC_10X5_UNORM = 77,
    GFX_FORMAT_ASTC_10X5_UNORM_SRGB = 78,
    GFX_FORMAT_ASTC_10X6_UNORM = 79,
    GFX_FORMAT_ASTC_10X6_UNORM_SRGB = 80,
    GFX_FORMAT_ASTC_10X8_UNORM = 81,
    GFX_FORMAT_ASTC_10X8_UNORM_SRGB = 82,
    GFX_FORMAT_ASTC_10X10_UNORM = 83,
    GFX_FORMAT_ASTC_10X10_UNORM_SRGB = 84,
    GFX_FORMAT_ASTC_12X10_UNORM = 85,
    GFX_FORMAT_ASTC_12X10_UNORM_SRGB = 86,
    GFX_FORMAT_ASTC_12X12_UNORM = 87,
    GFX_FORMAT_ASTC_12X12_UNORM_SRGB = 88,
    GFX_FORMAT_MAX_ENUM = 0x7FFFFFFF
} GfxFormat;

typedef enum {
    GFX_TEXTURE_TYPE_1D = 0,
    GFX_TEXTURE_TYPE_2D = 1,
    GFX_TEXTURE_TYPE_3D = 2,
    GFX_TEXTURE_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxTextureType;

typedef enum {
    GFX_TEXTURE_VIEW_TYPE_1D = 0,
    GFX_TEXTURE_VIEW_TYPE_2D = 1,
    GFX_TEXTURE_VIEW_TYPE_3D = 2,
    // Cube views need a 2D texture with width == height and 6 layers per cube
    // (layer order +X, -X, +Y, -Y, +Z, -Z)
    GFX_TEXTURE_VIEW_TYPE_CUBE = 3,
    GFX_TEXTURE_VIEW_TYPE_1D_ARRAY = 4,
    GFX_TEXTURE_VIEW_TYPE_2D_ARRAY = 5,
    GFX_TEXTURE_VIEW_TYPE_CUBE_ARRAY = 6,
    GFX_TEXTURE_VIEW_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxTextureViewType;

typedef enum {
    GFX_TEXTURE_SAMPLE_TYPE_FLOAT = 0,
    GFX_TEXTURE_SAMPLE_TYPE_UNFILTERABLE_FLOAT = 1,
    GFX_TEXTURE_SAMPLE_TYPE_DEPTH = 2,
    GFX_TEXTURE_SAMPLE_TYPE_SINT = 3,
    GFX_TEXTURE_SAMPLE_TYPE_UINT = 4,
    GFX_TEXTURE_SAMPLE_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxTextureSampleType;

typedef enum {
    GFX_TEXTURE_ASPECT_ALL = 0, // Color formats, or depth-only/stencil-only formats
    GFX_TEXTURE_ASPECT_DEPTH_ONLY = 1,
    GFX_TEXTURE_ASPECT_STENCIL_ONLY = 2,
    GFX_TEXTURE_ASPECT_MAX_ENUM = 0x7FFFFFFF
} GfxTextureAspect;

typedef enum {
    GFX_TEXTURE_USAGE_NONE = 0,
    GFX_TEXTURE_USAGE_COPY_SRC = 1 << 0,
    GFX_TEXTURE_USAGE_COPY_DST = 1 << 1,
    GFX_TEXTURE_USAGE_TEXTURE_BINDING = 1 << 2,
    GFX_TEXTURE_USAGE_STORAGE_BINDING = 1 << 3,
    GFX_TEXTURE_USAGE_RENDER_ATTACHMENT = 1 << 4,
    GFX_TEXTURE_USAGE_MAX_ENUM = 0x7FFFFFFF
} GfxTextureUsageFlagBits;
typedef uint32_t GfxTextureUsageFlags;

typedef enum {
    GFX_TEXTURE_LAYOUT_UNDEFINED = 0, // Initial layout, contents undefined; not valid as a final layout
    GFX_TEXTURE_LAYOUT_GENERAL = 1, // General purpose, can be used for anything but may be slow
    GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT = 2, // Optimal for color render target
    GFX_TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT = 3, // Optimal for depth/stencil render target
    GFX_TEXTURE_LAYOUT_DEPTH_STENCIL_READ_ONLY = 4, // Optimal for reading depth/stencil
    GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY = 5, // Optimal for sampling in shaders
    GFX_TEXTURE_LAYOUT_TRANSFER_SRC = 6, // Optimal for copy source
    GFX_TEXTURE_LAYOUT_TRANSFER_DST = 7, // Optimal for copy destination
    GFX_TEXTURE_LAYOUT_PRESENT_SRC = 8, // Optimal for presentation
    GFX_TEXTURE_LAYOUT_MAX_ENUM = 0x7FFFFFFF
} GfxTextureLayout;

typedef enum {
    GFX_PIPELINE_STAGE_NONE = 0,
    GFX_PIPELINE_STAGE_TOP_OF_PIPE = 0x00000001,
    GFX_PIPELINE_STAGE_DRAW_INDIRECT = 0x00000002,
    GFX_PIPELINE_STAGE_VERTEX_INPUT = 0x00000004,
    GFX_PIPELINE_STAGE_VERTEX_SHADER = 0x00000008,
    GFX_PIPELINE_STAGE_TESSELLATION_CONTROL_SHADER = 0x00000010,
    GFX_PIPELINE_STAGE_TESSELLATION_EVALUATION_SHADER = 0x00000020,
    GFX_PIPELINE_STAGE_GEOMETRY_SHADER = 0x00000040,
    GFX_PIPELINE_STAGE_FRAGMENT_SHADER = 0x00000080,
    GFX_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS = 0x00000100,
    GFX_PIPELINE_STAGE_LATE_FRAGMENT_TESTS = 0x00000200,
    GFX_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT = 0x00000400,
    GFX_PIPELINE_STAGE_COMPUTE_SHADER = 0x00000800,
    GFX_PIPELINE_STAGE_TRANSFER = 0x00001000,
    GFX_PIPELINE_STAGE_BOTTOM_OF_PIPE = 0x00002000,
    GFX_PIPELINE_STAGE_HOST = 0x00004000, // Host (CPU) access to mapped memory (matches Vulkan)
    GFX_PIPELINE_STAGE_ALL_GRAPHICS = 0x00008000, // All graphics pipeline stages (dedicated bit, matches Vulkan)
    GFX_PIPELINE_STAGE_ALL_COMMANDS = 0x00010000,
    GFX_PIPELINE_STAGE_MAX_ENUM = 0x7FFFFFFF
} GfxPipelineStageFlagBits;
typedef uint32_t GfxPipelineStageFlags;

typedef enum {
    GFX_ACCESS_NONE = 0,
    GFX_ACCESS_INDIRECT_COMMAND_READ = 1 << 0, // 0x01
    GFX_ACCESS_INDEX_READ = 1 << 1, // 0x02
    GFX_ACCESS_VERTEX_ATTRIBUTE_READ = 1 << 2, // 0x04
    GFX_ACCESS_UNIFORM_READ = 1 << 3, // 0x08
    GFX_ACCESS_INPUT_ATTACHMENT_READ = 1 << 4, // 0x10
    GFX_ACCESS_SHADER_READ = 1 << 5, // 0x20
    GFX_ACCESS_SHADER_WRITE = 1 << 6, // 0x40
    GFX_ACCESS_COLOR_ATTACHMENT_READ = 1 << 7, // 0x80
    GFX_ACCESS_COLOR_ATTACHMENT_WRITE = 1 << 8, // 0x100
    GFX_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ = 1 << 9, // 0x200
    GFX_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE = 1 << 10, // 0x400
    GFX_ACCESS_TRANSFER_READ = 1 << 11, // 0x800
    GFX_ACCESS_TRANSFER_WRITE = 1 << 12, // 0x1000
    GFX_ACCESS_HOST_READ = 1 << 13, // 0x2000 - host (CPU) reads of mapped memory (use with GFX_PIPELINE_STAGE_HOST)
    GFX_ACCESS_HOST_WRITE = 1 << 14, // 0x4000 - host (CPU) writes to mapped memory (use with GFX_PIPELINE_STAGE_HOST)
    GFX_ACCESS_MEMORY_READ = 1 << 15, // 0x8000
    GFX_ACCESS_MEMORY_WRITE = 1 << 16, // 0x10000
    GFX_ACCESS_MAX_ENUM = 0x7FFFFFFF
} GfxAccessFlagBits;
typedef uint32_t GfxAccessFlags;

typedef enum {
    GFX_BUFFER_USAGE_NONE = 0,
    GFX_BUFFER_USAGE_MAP_READ = 1 << 0,
    GFX_BUFFER_USAGE_MAP_WRITE = 1 << 1,
    GFX_BUFFER_USAGE_COPY_SRC = 1 << 2,
    GFX_BUFFER_USAGE_COPY_DST = 1 << 3,
    GFX_BUFFER_USAGE_INDEX = 1 << 4,
    GFX_BUFFER_USAGE_VERTEX = 1 << 5,
    GFX_BUFFER_USAGE_UNIFORM = 1 << 6,
    GFX_BUFFER_USAGE_STORAGE = 1 << 7,
    GFX_BUFFER_USAGE_INDIRECT = 1 << 8,
    GFX_BUFFER_USAGE_QUERY_RESOLVE = 1 << 9,
    GFX_BUFFER_USAGE_MAX_ENUM = 0x7FFFFFFF
} GfxBufferUsageFlagBits;
typedef uint32_t GfxBufferUsageFlags;

typedef enum {
    GFX_MEMORY_PROPERTY_DEVICE_LOCAL = 1 << 0,
    GFX_MEMORY_PROPERTY_HOST_VISIBLE = 1 << 1,
    GFX_MEMORY_PROPERTY_HOST_COHERENT = 1 << 2,
    GFX_MEMORY_PROPERTY_HOST_CACHED = 1 << 3,
    GFX_MEMORY_PROPERTY_MAX_ENUM = 0x7FFFFFFF
} GfxMemoryPropertyFlagBits;
typedef uint32_t GfxMemoryPropertyFlags;

typedef enum {
    GFX_SHADER_STAGE_NONE = 0,
    GFX_SHADER_STAGE_VERTEX = 1 << 0,
    GFX_SHADER_STAGE_FRAGMENT = 1 << 1,
    GFX_SHADER_STAGE_COMPUTE = 1 << 2,
    GFX_SHADER_STAGE_MAX_ENUM = 0x7FFFFFFF
} GfxShaderStageFlagBits;
typedef uint32_t GfxShaderStageFlags;

typedef enum {
    GFX_QUEUE_FLAG_NONE = 0,
    GFX_QUEUE_FLAG_GRAPHICS = 1 << 0,
    GFX_QUEUE_FLAG_COMPUTE = 1 << 1,
    GFX_QUEUE_FLAG_TRANSFER = 1 << 2,
    GFX_QUEUE_FLAG_SPARSE_BINDING = 1 << 3,
    GFX_QUEUE_FLAG_MAX_ENUM = 0x7FFFFFFF
} GfxQueueFlagBits;
typedef uint32_t GfxQueueFlags;

typedef enum {
    GFX_FILTER_MODE_NEAREST = 0,
    GFX_FILTER_MODE_LINEAR = 1,
    GFX_FILTER_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxFilterMode;

typedef enum {
    GFX_ADDRESS_MODE_REPEAT = 0,
    GFX_ADDRESS_MODE_MIRROR_REPEAT = 1,
    GFX_ADDRESS_MODE_CLAMP_TO_EDGE = 2,
    GFX_ADDRESS_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxAddressMode;

typedef enum {
    GFX_COMPARE_FUNCTION_UNDEFINED = 0,
    GFX_COMPARE_FUNCTION_NEVER = 1,
    GFX_COMPARE_FUNCTION_LESS = 2,
    GFX_COMPARE_FUNCTION_EQUAL = 3,
    GFX_COMPARE_FUNCTION_LESS_EQUAL = 4,
    GFX_COMPARE_FUNCTION_GREATER = 5,
    GFX_COMPARE_FUNCTION_NOT_EQUAL = 6,
    GFX_COMPARE_FUNCTION_GREATER_EQUAL = 7,
    GFX_COMPARE_FUNCTION_ALWAYS = 8,
    GFX_COMPARE_FUNCTION_MAX_ENUM = 0x7FFFFFFF
} GfxCompareFunction;

typedef enum {
    GFX_BLEND_OPERATION_ADD = 0,
    GFX_BLEND_OPERATION_SUBTRACT = 1,
    GFX_BLEND_OPERATION_REVERSE_SUBTRACT = 2,
    GFX_BLEND_OPERATION_MIN = 3,
    GFX_BLEND_OPERATION_MAX = 4,
    GFX_BLEND_OPERATION_MAX_ENUM = 0x7FFFFFFF
} GfxBlendOperation;

typedef enum {
    GFX_BLEND_FACTOR_ZERO = 0,
    GFX_BLEND_FACTOR_ONE = 1,
    GFX_BLEND_FACTOR_SRC = 2,
    GFX_BLEND_FACTOR_ONE_MINUS_SRC = 3,
    GFX_BLEND_FACTOR_SRC_ALPHA = 4,
    GFX_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA = 5,
    GFX_BLEND_FACTOR_DST = 6,
    GFX_BLEND_FACTOR_ONE_MINUS_DST = 7,
    GFX_BLEND_FACTOR_DST_ALPHA = 8,
    GFX_BLEND_FACTOR_ONE_MINUS_DST_ALPHA = 9,
    GFX_BLEND_FACTOR_SRC_ALPHA_SATURATED = 10,
    GFX_BLEND_FACTOR_CONSTANT = 11,
    GFX_BLEND_FACTOR_ONE_MINUS_CONSTANT = 12,
    GFX_BLEND_FACTOR_MAX_ENUM = 0x7FFFFFFF
} GfxBlendFactor;

typedef enum {
    GFX_STENCIL_OPERATION_KEEP = 0,
    GFX_STENCIL_OPERATION_ZERO = 1,
    GFX_STENCIL_OPERATION_REPLACE = 2,
    GFX_STENCIL_OPERATION_INCREMENT_CLAMP = 3,
    GFX_STENCIL_OPERATION_DECREMENT_CLAMP = 4,
    GFX_STENCIL_OPERATION_INVERT = 5,
    GFX_STENCIL_OPERATION_INCREMENT_WRAP = 6,
    GFX_STENCIL_OPERATION_DECREMENT_WRAP = 7,
    GFX_STENCIL_OPERATION_MAX_ENUM = 0x7FFFFFFF
} GfxStencilOperation;

typedef enum {
    GFX_SAMPLE_COUNT_1 = 1,
    GFX_SAMPLE_COUNT_2 = 2,
    GFX_SAMPLE_COUNT_4 = 4,
    GFX_SAMPLE_COUNT_8 = 8,
    GFX_SAMPLE_COUNT_16 = 16,
    GFX_SAMPLE_COUNT_32 = 32,
    GFX_SAMPLE_COUNT_64 = 64,
    GFX_SAMPLE_COUNT_MAX_ENUM = 0x7FFFFFFF
} GfxSampleCount;

typedef enum {
    GFX_SHADER_SOURCE_WGSL = 0, // WGSL text source (for WebGPU)
    GFX_SHADER_SOURCE_SPIRV = 1, // SPIR-V binary (for Vulkan)
    GFX_SHADER_SOURCE_MAX_ENUM = 0x7FFFFFFF
} GfxShaderSourceType;

// Result codes
typedef enum GfxResult {
    GFX_RESULT_SUCCESS = 0,

    // Operation-specific errors
    GFX_RESULT_TIMEOUT = 1,
    GFX_RESULT_NOT_READY = 2,

    // General errors
    GFX_RESULT_ERROR_INVALID_ARGUMENT = -1,
    GFX_RESULT_ERROR_NOT_FOUND = -2,
    GFX_RESULT_ERROR_OUT_OF_MEMORY = -3,
    GFX_RESULT_ERROR_DEVICE_LOST = -4,
    GFX_RESULT_ERROR_SURFACE_LOST = -5,
    GFX_RESULT_ERROR_OUT_OF_DATE = -6,
    // Backend errors
    GFX_RESULT_ERROR_BACKEND_NOT_LOADED = -7,
    GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED = -8,

    // Unknown/generic
    GFX_RESULT_ERROR_UNKNOWN = -9,

    // Remote errors
    GFX_RESULT_ERROR_ACCESS_DENIED = -10, // A remote server refused the token
    GFX_RESULT_MAX_ENUM = 0x7FFFFFFF
} GfxResult;

typedef enum {
    GFX_LOAD_OP_LOAD = 0, // Load existing contents
    GFX_LOAD_OP_CLEAR = 1, // Clear to specified clear value
    GFX_LOAD_OP_DONT_CARE = 2, // Don't care about initial contents (better performance on tiled GPUs)
    GFX_LOAD_OP_MAX_ENUM = 0x7FFFFFFF
} GfxLoadOp;

typedef enum {
    GFX_STORE_OP_STORE = 0, // Store contents after render pass
    GFX_STORE_OP_DONT_CARE = 1, // Don't care about contents after render pass (better performance for transient attachments)
    GFX_STORE_OP_MAX_ENUM = 0x7FFFFFFF
} GfxStoreOp;

// Color write mask flags (can be combined with bitwise OR)
typedef enum {
    GFX_COLOR_WRITE_MASK_NONE = 0x0,
    GFX_COLOR_WRITE_MASK_RED = 0x1,
    GFX_COLOR_WRITE_MASK_GREEN = 0x2,
    GFX_COLOR_WRITE_MASK_BLUE = 0x4,
    GFX_COLOR_WRITE_MASK_ALPHA = 0x8,
    GFX_COLOR_WRITE_MASK_ALL = GFX_COLOR_WRITE_MASK_RED | GFX_COLOR_WRITE_MASK_GREEN | GFX_COLOR_WRITE_MASK_BLUE | GFX_COLOR_WRITE_MASK_ALPHA,
    GFX_COLOR_WRITE_MASK_MAX_ENUM = 0x7FFFFFFF
} GfxColorWriteMaskFlagBits;
typedef uint32_t GfxColorWriteMaskFlags;

typedef enum {
    GFX_BIND_GROUP_ENTRY_TYPE_BUFFER = 0,
    GFX_BIND_GROUP_ENTRY_TYPE_SAMPLER = 1,
    GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW = 2,
    GFX_BIND_GROUP_ENTRY_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxBindGroupEntryType;

typedef enum {
    GFX_BINDING_TYPE_UNIFORM_BUFFER = 0,
    GFX_BINDING_TYPE_SAMPLER = 1,
    GFX_BINDING_TYPE_TEXTURE = 2,
    GFX_BINDING_TYPE_STORAGE_TEXTURE = 3,
    GFX_BINDING_TYPE_STORAGE_BUFFER = 4,
    GFX_BINDING_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxBindingType;

typedef enum {
    GFX_SEMAPHORE_TYPE_BINARY = 0,
    GFX_SEMAPHORE_TYPE_TIMELINE = 1,
    GFX_SEMAPHORE_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxSemaphoreType;

typedef enum {
    GFX_QUERY_TYPE_OCCLUSION = 0,
    GFX_QUERY_TYPE_TIMESTAMP = 1,
    GFX_QUERY_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxQueryType;

typedef enum {
    GFX_OCCLUSION_QUERY_MODE_BOOLEAN = 0, // 0 or non-zero only — portable across all backends
    GFX_OCCLUSION_QUERY_MODE_PRECISE = 1, // exact sample count — Vulkan only, requires GFX_DEVICE_EXTENSION_OCCLUSION_QUERY_PRECISE
    GFX_OCCLUSION_QUERY_MODE_MAX_ENUM = 0x7FFFFFFF
} GfxOcclusionQueryMode;

typedef enum {
    GFX_STORAGE_TEXTURE_ACCESS_WRITE_ONLY = 0,
    GFX_STORAGE_TEXTURE_ACCESS_READ_ONLY = 1,
    GFX_STORAGE_TEXTURE_ACCESS_READ_WRITE = 2,
    GFX_STORAGE_TEXTURE_ACCESS_MAX_ENUM = 0x7FFFFFFF
} GfxStorageTextureAccess;

typedef enum {
    GFX_STORAGE_BUFFER_ACCESS_READ_ONLY = 0,
    GFX_STORAGE_BUFFER_ACCESS_READ_WRITE = 1,
    GFX_STORAGE_BUFFER_ACCESS_MAX_ENUM = 0x7FFFFFFF
} GfxStorageBufferAccess;

typedef enum {
    GFX_SAMPLER_BINDING_TYPE_FILTERING = 0,
    GFX_SAMPLER_BINDING_TYPE_NON_FILTERING = 1,
    GFX_SAMPLER_BINDING_TYPE_COMPARISON = 2,
    GFX_SAMPLER_BINDING_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxSamplerBindingType;

// Structure types for extensibility (Vulkan-style)
typedef enum {
    GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR = 1,
    GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR = 2,
    GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR = 3,
    GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR = 4,
    GFX_STRUCTURE_TYPE_BUFFER_IMPORT_DESCRIPTOR = 5,
    GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR = 6,
    GFX_STRUCTURE_TYPE_TEXTURE_IMPORT_DESCRIPTOR = 7,
    GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR = 8,
    GFX_STRUCTURE_TYPE_SAMPLER_DESCRIPTOR = 9,
    GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR = 10,
    GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR = 11,
    GFX_STRUCTURE_TYPE_COMPUTE_PIPELINE_DESCRIPTOR = 12,
    GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR = 13,
    GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR = 14,
    GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR = 15,
    GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR = 16,
    GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR = 17,
    GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR = 18,
    GFX_STRUCTURE_TYPE_QUERY_SET_DESCRIPTOR = 19,
    GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR = 20,
    GFX_STRUCTURE_TYPE_SURFACE_DESCRIPTOR = 21,
    GFX_STRUCTURE_TYPE_SWAPCHAIN_DESCRIPTOR = 22,
    GFX_STRUCTURE_TYPE_PIPELINE_BARRIER_DESCRIPTOR = 23,
    GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR = 24,
    GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR = 25,
    GFX_STRUCTURE_TYPE_COMPUTE_PASS_BEGIN_DESCRIPTOR = 26,
    GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR = 27,
    GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR = 28,
    GFX_STRUCTURE_TYPE_OCCLUSION_QUERY_DESCRIPTOR = 29,
    GFX_STRUCTURE_TYPE_NATIVE_EXTENSIONS_DESCRIPTOR = 30,
    GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR = 31,
    GFX_STRUCTURE_TYPE_NATIVE_LAYERS_DESCRIPTOR = 32,
    GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR = 33,
    GFX_STRUCTURE_TYPE_BUFFER_TO_TEXTURE_LINK_DESCRIPTOR = 34,
    GFX_STRUCTURE_TYPE_TEXTURE_TO_BUFFER_LINK_DESCRIPTOR = 35,
    GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR = 36,
    GFX_STRUCTURE_TYPE_DEVICE_LINK_TRANSFER_DESCRIPTOR = 37,
    GFX_STRUCTURE_TYPE_REMOTE_INSTANCE_DESCRIPTOR = 38,
    GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR = 39,
    GFX_STRUCTURE_TYPE_DEVICE_LINK_SOURCE_DESCRIPTOR = 40,
    GFX_STRUCTURE_TYPE_DEVICE_LINK_DESTINATION_DESCRIPTOR = 41,
    GFX_STRUCTURE_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxStructureType;

// ============================================================================
// Extension Chain Base Structure
// ============================================================================

// Base header for all structures in pNext chains
// All extensible structures must start with these two fields
typedef struct GfxChainHeader {
    GfxStructureType sType;
    const void* pNext;
} GfxChainHeader;

// ============================================================================
// Extension Names (String Constants)
// ============================================================================

// Instance extensions
#define GFX_INSTANCE_EXTENSION_SURFACE "gfx_surface"
#define GFX_INSTANCE_EXTENSION_DEBUG "gfx_debug"
#define GFX_INSTANCE_EXTENSION_XR_COMPATIBLE "gfx_xr_compatible"

// Device extensions
#define GFX_DEVICE_EXTENSION_SWAPCHAIN "gfx_swapchain"
#define GFX_DEVICE_EXTENSION_TIMELINE_SEMAPHORE "gfx_timeline_semaphore"
#define GFX_DEVICE_EXTENSION_MULTIVIEW "gfx_multiview"
#define GFX_DEVICE_EXTENSION_OCCLUSION_QUERY_PRECISE "gfx_occlusion_query_precise"
#define GFX_DEVICE_EXTENSION_TIMESTAMP_QUERY "gfx_timestamp_query"
#define GFX_DEVICE_EXTENSION_NON_SOLID_FILL "gfx_non_solid_fill"
#define GFX_DEVICE_EXTENSION_DEPTH_STENCIL_RESOLVE "gfx_depth_stencil_resolve"

// ============================================================================
// Forward Declarations (Opaque Handles)
// ============================================================================

typedef struct GfxInstance_T* GfxInstance;
typedef struct GfxAdapter_T* GfxAdapter;
typedef struct GfxDevice_T* GfxDevice;
typedef struct GfxQueue_T* GfxQueue;
typedef struct GfxBuffer_T* GfxBuffer;
typedef struct GfxTexture_T* GfxTexture;
typedef struct GfxTextureView_T* GfxTextureView;
typedef struct GfxSampler_T* GfxSampler;
typedef struct GfxShader_T* GfxShader;
typedef struct GfxRenderPipeline_T* GfxRenderPipeline;
typedef struct GfxComputePipeline_T* GfxComputePipeline;
typedef struct GfxCommandEncoder_T* GfxCommandEncoder;
typedef struct GfxRenderPassEncoder_T* GfxRenderPassEncoder;
typedef struct GfxComputePassEncoder_T* GfxComputePassEncoder;
typedef struct GfxBindGroup_T* GfxBindGroup;
typedef struct GfxBindGroupLayout_T* GfxBindGroupLayout;
typedef struct GfxSurface_T* GfxSurface;
typedef struct GfxSwapchain_T* GfxSwapchain;
typedef struct GfxFence_T* GfxFence;
typedef struct GfxSemaphore_T* GfxSemaphore;
typedef struct GfxRenderPass_T* GfxRenderPass;
typedef struct GfxFramebuffer_T* GfxFramebuffer;
typedef struct GfxQuerySet_T* GfxQuerySet;
typedef struct GfxDeviceLink_T* GfxDeviceLink;
typedef struct GfxRemoteServer_T* GfxRemoteServer;

// ============================================================================
// Callback Function Types
// ============================================================================

typedef void (*GfxLogCallback)(GfxLogLevel level, const char* message, void* userData);

// ============================================================================
// Core Structures
// ============================================================================

typedef struct {
    float r;
    float g;
    float b;
    float a;
} GfxColor;

typedef struct {
    uint32_t width;
    uint32_t height;
} GfxExtent2D;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t depth;
} GfxExtent3D;

typedef struct {
    int32_t x;
    int32_t y;
} GfxOrigin2D;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
} GfxOrigin3D;

typedef struct {
    float x;
    float y;
    float width;
    float height;
    float minDepth;
    float maxDepth;
} GfxViewport;

typedef struct {
    GfxOrigin2D origin;
    GfxExtent2D extent;
} GfxScissorRect;

// Indirect command buffer layouts. Indirect buffers passed to the DrawIndirect /
// DrawIndexedIndirect / DispatchIndirect functions must contain one of these structs
// (tightly packed, identical on both backends) at the given offset.
typedef struct {
    uint32_t vertexCount;
    uint32_t instanceCount;
    uint32_t firstVertex;
    uint32_t firstInstance;
} GfxDrawIndirectCommand;

typedef struct {
    uint32_t indexCount;
    uint32_t instanceCount;
    uint32_t firstIndex;
    int32_t baseVertex;
    uint32_t firstInstance;
} GfxDrawIndexedIndirectCommand;

typedef struct {
    uint32_t workgroupCountX;
    uint32_t workgroupCountY;
    uint32_t workgroupCountZ;
} GfxDispatchIndirectCommand;

typedef struct {
    GfxPipelineStageFlags srcStageMask;
    GfxPipelineStageFlags dstStageMask;
    GfxAccessFlags srcAccessMask;
    GfxAccessFlags dstAccessMask;
} GfxMemoryBarrier;

typedef struct {
    GfxBuffer buffer;
    GfxPipelineStageFlags srcStageMask;
    GfxPipelineStageFlags dstStageMask;
    GfxAccessFlags srcAccessMask;
    GfxAccessFlags dstAccessMask;
    uint64_t offset;
    uint64_t size;
    uint32_t srcQueueFamilyIndex;
    uint32_t dstQueueFamilyIndex;
} GfxBufferBarrier;

typedef struct {
    GfxTexture texture;
    GfxTextureLayout oldLayout;
    GfxTextureLayout newLayout;
    GfxPipelineStageFlags srcStageMask;
    GfxPipelineStageFlags dstStageMask;
    GfxAccessFlags srcAccessMask;
    GfxAccessFlags dstAccessMask;
    uint32_t baseMipLevel;
    uint32_t mipLevelCount;
    uint32_t baseArrayLayer;
    uint32_t arrayLayerCount;
    uint32_t srcQueueFamilyIndex;
    uint32_t dstQueueFamilyIndex;
} GfxTextureBarrier;

// Simple load/store operations (clear values specified separately)
typedef struct {
    GfxLoadOp loadOp;
    GfxStoreOp storeOp;
} GfxLoadStoreOps;

// Color attachment target for render pass (main or resolve)
typedef struct {
    GfxFormat format;
    GfxSampleCount sampleCount;
    GfxLoadStoreOps ops;
    GfxTextureLayout finalLayout;
} GfxRenderPassColorAttachmentTarget;

// Color attachment description for render pass
typedef struct {
    GfxRenderPassColorAttachmentTarget target;
    const GfxRenderPassColorAttachmentTarget* resolveTarget; // NULL if no resolve needed
} GfxRenderPassColorAttachment;

// Depth/stencil attachment target for render pass (main or resolve)
typedef struct {
    GfxFormat format;
    GfxSampleCount sampleCount;
    GfxLoadStoreOps depthOps;
    GfxLoadStoreOps stencilOps;
    GfxTextureLayout finalLayout;
} GfxRenderPassDepthStencilAttachmentTarget;

// Depth/stencil attachment description for render pass
typedef struct {
    GfxRenderPassDepthStencilAttachmentTarget target;
    const GfxRenderPassDepthStencilAttachmentTarget* resolveTarget; // NULL if no resolve needed; requires GFX_DEVICE_EXTENSION_DEPTH_STENCIL_RESOLVE, resolves sample 0
} GfxRenderPassDepthStencilAttachment;

// Render pass descriptor: defines attachment formats and load/store operations (cached, reusable)
typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;

    // Color attachments
    const GfxRenderPassColorAttachment* colorAttachments;
    uint32_t colorAttachmentCount;

    // Depth/stencil attachment (optional)
    const GfxRenderPassDepthStencilAttachment* depthStencilAttachment; // NULL if not used
} GfxRenderPassDescriptor;

// Multiview rendering extension - allows rendering to multiple views in a single render pass
// Chain this to GfxRenderPassDescriptor.pNext to enable multiview
// Requires GFX_DEVICE_EXTENSION_MULTIVIEW to be enabled on device
// Example: For stereo rendering, set viewMask = 0x3 (views 0 and 1)
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR
    const void* pNext;

    // View mask - bit N set means view N is rendered
    // Example: 0x3 (binary 11) = render to view 0 and view 1 (stereo)
    // Example: 0x7 (binary 111) = render to views 0, 1, and 2
    uint32_t viewMask;

    // Correlation masks - groups of views that can be optimized together
    // Views in the same correlation mask share similar geometry/data
    // Example: For stereo, both eyes correlate: correlationMasks[0] = 0x3
    const uint32_t* correlationMasks;
    uint32_t correlationMaskCount;
} GfxRenderPassMultiviewDescriptor;

// Framebuffer attachment with optional resolve target
typedef struct {
    GfxTextureView view;
    GfxTextureView resolveTarget; // NULL if no resolve needed
} GfxFramebufferAttachment;

// Framebuffer descriptor: binds actual image views to a render pass
typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxRenderPass renderPass; // The render pass this framebuffer is compatible with

    // Color attachments with optional resolve targets
    const GfxFramebufferAttachment* colorAttachments;
    uint32_t colorAttachmentCount;

    // Depth/stencil attachment with optional resolve target (use {NULL, NULL} if not used)
    GfxFramebufferAttachment depthStencilAttachment;

    GfxExtent2D extent; // Framebuffer dimensions
} GfxFramebufferDescriptor;

// Render pass begin descriptor: used to BEGIN a render pass (with clear values)
typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxRenderPass renderPass; // The render pass to begin
    GfxFramebuffer framebuffer; // The framebuffer to render into

    // Clear values (per-frame data)
    const GfxColor* colorClearValues; // Array of clear colors (used when loadOp = CLEAR)
    uint32_t colorClearValueCount; // Color attachments beyond this count clear to (0, 0, 0, 0)
    float depthClearValue; // Used when depth loadOp = CLEAR
    uint32_t stencilClearValue; // Used when stencil loadOp = CLEAR

    // Optional: query set used for occlusion queries in this render pass
    // Required by WebGPU when calling gfxRenderPassEncoderBeginOcclusionQuery.
    GfxQuerySet occlusionQuerySet;

    // Optional: timestamp query set for measuring GPU render pass duration.
    // Timestamps are written at begin (index 0) and end (index 1) of the pass.
    // On WebGPU this uses WGPURenderPassTimestampWrites; on Vulkan vkCmdWriteTimestamp.
    GfxQuerySet timestampQuerySet;
} GfxRenderPassBeginDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
} GfxComputePassBeginDescriptor;

// Render bundle encoder descriptor: describes the render pass compatibility for pre-recorded bundles
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR
    const void* pNext;
    const char* label;
    GfxRenderPass renderPass; // The compatible render pass (sampleCount is derived from this)
} GfxRenderBundleEncoderDescriptor;

// Copy/Blit descriptors
typedef struct {
    GfxBuffer source;
    uint64_t sourceOffset;
    GfxBuffer destination;
    uint64_t destinationOffset;
    uint64_t size;
} GfxCopyBufferToBufferDescriptor;

// Buffer data layout for buffer<->texture copies:
// - bytesPerRow: row stride in the buffer, a multiple of 256 (as in WebGPU); 0 = the smallest valid
//   stride (unlike gfxQueueWriteTexture, where 0 is tightly packed)
// - rowsPerImage: rows per image slice in the buffer, 0 = tightly packed (= extent.height)
// Extent semantics:
// - 3D textures: extent.depth = number of depth slices to copy (origin.z = first slice)
// - 1D/2D textures: extent.depth = number of array layers to copy (arrayLayer = first layer)
// Mip levels:
// - mipLevelCount levels from mipLevel, at least 1
// - Several levels are copied whole: origin 0 and extent the size of mipLevel, any array layers;
//   they follow each other in the buffer in the default layout, so bytesPerRow and rowsPerImage are 0
// Depth and stencil (as in WebGPU; gfxQueueWriteTexture counts as a copy into the texture):
// - Stencil goes both ways; depth goes both ways for DEPTH16_UNORM, only out of the texture for
//   DEPTH32_FLOAT and DEPTH32_FLOAT_STENCIL8, and not at all for DEPTH24_PLUS_STENCIL8
typedef struct {
    GfxBuffer source;
    uint64_t sourceOffset;
    uint32_t bytesPerRow; // 0 = the smallest valid stride
    uint32_t rowsPerImage; // 0 = tightly packed
    GfxTexture destination;
    GfxOrigin3D origin;
    GfxExtent3D extent;
    uint32_t mipLevel;
    uint32_t mipLevelCount;
    uint32_t arrayLayer;
    GfxTextureAspect aspect; // Must be DEPTH_ONLY or STENCIL_ONLY for combined depth-stencil formats
    GfxTextureLayout finalLayout;
} GfxCopyBufferToTextureDescriptor;

typedef struct {
    GfxTexture source;
    GfxOrigin3D origin;
    uint32_t mipLevel;
    uint32_t mipLevelCount;
    uint32_t arrayLayer;
    GfxTextureAspect aspect; // Must be DEPTH_ONLY or STENCIL_ONLY for combined depth-stencil formats
    GfxBuffer destination;
    uint64_t destinationOffset;
    uint32_t bytesPerRow; // 0 = the smallest valid stride
    uint32_t rowsPerImage; // 0 = tightly packed
    GfxExtent3D extent;
    GfxTextureLayout finalLayout;
} GfxCopyTextureToBufferDescriptor;

typedef struct {
    GfxTexture source;
    GfxOrigin3D sourceOrigin;
    uint32_t sourceMipLevel;
    uint32_t sourceArrayLayer;
    GfxTextureLayout sourceFinalLayout;
    GfxTexture destination;
    GfxOrigin3D destinationOrigin;
    uint32_t destinationMipLevel;
    uint32_t destinationArrayLayer;
    GfxTextureLayout destinationFinalLayout;
    GfxExtent3D extent;
    uint32_t mipLevelCount; // At least 1; several levels are copied whole, as for buffer<->texture copies
} GfxCopyTextureToTextureDescriptor;

// The source needs COPY_SRC and TEXTURE_BINDING usage, the destination COPY_DST and RENDER_ATTACHMENT:
// Vulkan blits with transfer commands, WebGPU samples the source in a render pass
typedef struct {
    GfxTexture source;
    GfxOrigin3D sourceOrigin;
    GfxExtent3D sourceExtent;
    uint32_t sourceMipLevel;
    uint32_t sourceArrayLayer;
    GfxTextureLayout sourceFinalLayout;
    GfxTexture destination;
    GfxOrigin3D destinationOrigin;
    GfxExtent3D destinationExtent;
    uint32_t destinationMipLevel;
    uint32_t destinationArrayLayer;
    GfxTextureLayout destinationFinalLayout;
    GfxFilterMode filter;
} GfxBlitTextureToTextureDescriptor;

typedef struct {
    GfxTexture texture;
    GfxOrigin3D origin;
    GfxExtent3D extent;
    uint32_t mipLevel;
    uint32_t arrayLayer;
    GfxTextureAspect aspect; // Must be DEPTH_ONLY or STENCIL_ONLY for combined depth-stencil formats
    uint32_t bytesPerRow; // 0 = tightly packed
    uint32_t rowsPerImage; // 0 = tightly packed
    GfxTextureLayout finalLayout;
} GfxWriteTextureDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const GfxMemoryBarrier* memoryBarriers;
    uint32_t memoryBarrierCount;
    const GfxBufferBarrier* bufferBarriers;
    uint32_t bufferBarrierCount;
    const GfxTextureBarrier* textureBarriers;
    uint32_t textureBarrierCount;
} GfxPipelineBarrierDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    GfxBackend backend;
    const char* applicationName;
    uint32_t applicationVersion;
    const char** enabledExtensions;
    uint32_t enabledExtensionCount;
} GfxInstanceDescriptor;

// Adapter selection:
// - preference != GFX_ADAPTER_PREFERENCE_UNDEFINED: preference-based selection (adapterIndex is ignored)
// - preference == GFX_ADAPTER_PREFERENCE_UNDEFINED: select by adapterIndex
//   (out-of-range indices fail with GFX_RESULT_ERROR_NOT_FOUND)
// A zero-initialized descriptor therefore selects adapter 0.
typedef struct {
    GfxStructureType sType;
    const void* pNext;
    uint32_t adapterIndex; // Index from gfxInstanceEnumerateAdapters, used only when preference is UNDEFINED
    GfxAdapterPreference preference; // Non-UNDEFINED selects by preference instead of index
} GfxAdapterDescriptor;

// Adapter information
typedef struct {
    const char* name;
    const char* driverDescription;
    uint32_t vendorID;
    uint32_t deviceID;
    GfxAdapterType adapterType;
    GfxBackend backend;
} GfxAdapterInfo;

// Texture information
typedef struct {
    GfxTextureType type;
    GfxExtent3D size;
    uint32_t arrayLayerCount;
    uint32_t mipLevelCount;
    GfxSampleCount sampleCount;
    GfxFormat format;
    GfxTextureUsageFlags usage;
} GfxTextureInfo;

// Buffer information
typedef struct {
    uint64_t size;
    GfxBufferUsageFlags usage;
    GfxMemoryPropertyFlags memoryProperties;
} GfxBufferInfo;

// Surface information
typedef struct {
    uint32_t minImageCount;
    uint32_t maxImageCount;
    GfxExtent2D minExtent;
    GfxExtent2D maxExtent;
} GfxSurfaceInfo;

// Swapchain information
typedef struct {
    GfxExtent2D extent;
    GfxFormat format;
    uint32_t imageCount;
    GfxPresentMode presentMode;
} GfxSwapchainInfo;

// Device limits
typedef struct {
    uint32_t minUniformBufferOffsetAlignment;
    uint32_t minStorageBufferOffsetAlignment;
    uint32_t maxUniformBufferBindingSize;
    uint32_t maxStorageBufferBindingSize;
    uint64_t maxBufferSize;
    uint32_t maxTextureDimension1D;
    uint32_t maxTextureDimension2D;
    uint32_t maxTextureDimension3D;
    uint32_t maxTextureArrayLayers;
    uint32_t maxBindGroups; // Max bind group layouts per pipeline
    uint32_t maxColorAttachments; // Max color attachments per render pass
    uint32_t maxVertexAttributes;
    uint32_t maxVertexBuffers; // Max vertex buffer slots
    uint32_t maxVertexBufferArrayStride;
    uint32_t maxSamplerAnisotropy; // Max value for GfxSamplerDescriptor.maxAnisotropy
    uint32_t maxComputeWorkgroupSizeX;
    uint32_t maxComputeWorkgroupSizeY;
    uint32_t maxComputeWorkgroupSizeZ;
    uint32_t maxComputeInvocationsPerWorkgroup; // Max product of workgroup size dimensions
    uint32_t maxComputeWorkgroupsPerDimension; // Max workgroup count per dispatch dimension
    uint32_t maxComputeWorkgroupStorageSize; // Max workgroup-shared memory in bytes
    float timestampPeriod; // Nanoseconds per timestamp-query tick. Multiply a resolved timestamp delta by this to get elapsed time in nanoseconds: ns = (tEnd - tStart) * timestampPeriod.
} GfxDeviceLimits;

// Queue family properties
typedef struct {
    GfxQueueFlags flags;
    uint32_t queueCount;
} GfxQueueFamilyProperties;

// Queue request for device creation
typedef struct {
    uint32_t queueFamilyIndex;
    uint32_t queueIndex;
    float priority;
} GfxQueueRequest;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    const GfxQueueRequest* queueRequests; // Optional: explicit queue requests (NULL for automatic default queue)
    uint32_t queueRequestCount; // Number of queue requests (0 if queueRequests is NULL)
    const char** enabledExtensions;
    uint32_t enabledExtensionCount;
} GfxDeviceDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    uint64_t size;
    GfxBufferUsageFlags usage;
    GfxMemoryPropertyFlags memoryProperties;
} GfxBufferDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    void* nativeHandle; // VkBuffer or WGPUBuffer (cast to void*)
    uint64_t size;
    GfxBufferUsageFlags usage;
} GfxBufferImportDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxTextureType type;
    GfxExtent3D size;
    uint32_t arrayLayerCount;
    uint32_t mipLevelCount;
    GfxSampleCount sampleCount;
    GfxFormat format;
    GfxTextureUsageFlags usage;
} GfxTextureDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    void* nativeHandle; // VkImage or WGPUTexture (cast to void*)
    GfxTextureType type;
    GfxExtent3D size;
    uint32_t arrayLayerCount;
    uint32_t mipLevelCount;
    GfxSampleCount sampleCount;
    GfxFormat format;
    GfxTextureUsageFlags usage;
    GfxTextureLayout currentLayout; // Current layout of the imported texture
} GfxTextureImportDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxTextureViewType viewType;
    GfxFormat format;
    uint32_t baseMipLevel;
    uint32_t mipLevelCount;
    uint32_t baseArrayLayer;
    uint32_t arrayLayerCount;
    GfxTextureAspect aspect; // DEPTH_ONLY or STENCIL_ONLY to sample one aspect of a depth-stencil texture
} GfxTextureViewDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxAddressMode addressModeU;
    GfxAddressMode addressModeV;
    GfxAddressMode addressModeW;
    GfxFilterMode magFilter;
    GfxFilterMode minFilter;
    GfxFilterMode mipmapFilter;
    float lodMinClamp;
    float lodMaxClamp;
    GfxCompareFunction compare; // GFX_COMPARE_FUNCTION_UNDEFINED if not used
    uint16_t maxAnisotropy;
} GfxSamplerDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxShaderSourceType sourceType; // Explicitly specify WGSL or SPIR-V
    const void* code; // Shader code - WGSL source (const char*) or SPIR-V binary (uint32_t*)
    size_t codeSize; // Size in bytes - for SPIR-V: byte count, for WGSL: strlen or 0 for null-terminated
    const char* entryPoint;
} GfxShaderDescriptor;

typedef enum {
    GFX_CONSTANT_TYPE_BOOL = 0,
    GFX_CONSTANT_TYPE_I32 = 1,
    GFX_CONSTANT_TYPE_U32 = 2,
    GFX_CONSTANT_TYPE_F32 = 3,
    GFX_CONSTANT_TYPE_MAX_ENUM = 0x7FFFFFFF
} GfxConstantType;

typedef union {
    bool b;
    int32_t i32;
    uint32_t u32;
    float f32;
} GfxConstantValue;

typedef struct {
    uint32_t id;
    GfxConstantType type; // Selects the active GfxConstantValue member
    GfxConstantValue value;
} GfxConstantEntry;

typedef struct {
    GfxBlendOperation operation;
    GfxBlendFactor srcFactor;
    GfxBlendFactor dstFactor;
} GfxBlendComponent;

typedef struct {
    GfxBlendComponent color;
    GfxBlendComponent alpha;
} GfxBlendState;

typedef struct {
    GfxFormat format;
    const GfxBlendState* blend; // NULL if not used
    GfxColorWriteMaskFlags writeMask; // Combination of GFX_COLOR_WRITE_MASK_* flags
} GfxColorTargetState;

typedef struct {
    GfxFormat format;
    uint64_t offset;
    uint32_t shaderLocation;
} GfxVertexAttribute;

typedef struct {
    uint64_t arrayStride;
    const GfxVertexAttribute* attributes;
    uint32_t attributeCount;
    GfxVertexStepMode stepMode;
} GfxVertexBufferLayout;

typedef struct {
    GfxShader module;
    const char* entryPoint;
    const GfxVertexBufferLayout* buffers;
    uint32_t bufferCount;
    const GfxConstantEntry* constants; // NULL if not used
    uint32_t constantCount;
} GfxVertexState;

typedef struct {
    GfxShader module;
    const char* entryPoint;
    const GfxColorTargetState* targets;
    uint32_t targetCount;
    const GfxConstantEntry* constants; // NULL if not used
    uint32_t constantCount;
} GfxFragmentState;

typedef struct {
    GfxShader module;
    const char* entryPoint;
    const GfxConstantEntry* constants; // NULL if not used
    uint32_t constantCount;
} GfxComputeState;

typedef struct {
    GfxPrimitiveTopology topology;
    GfxIndexFormat stripIndexFormat; // GFX_INDEX_FORMAT_UNDEFINED if not used
    GfxFrontFace frontFace;
    GfxCullMode cullMode;
    GfxPolygonMode polygonMode;
} GfxPrimitiveState;

typedef struct {
    GfxCompareFunction compare;
    GfxStencilOperation failOp;
    GfxStencilOperation depthFailOp;
    GfxStencilOperation passOp;
} GfxStencilFaceState;

typedef struct {
    GfxFormat format;
    bool depthWriteEnabled;
    GfxCompareFunction depthCompare;
    GfxStencilFaceState stencilFront;
    GfxStencilFaceState stencilBack;
    uint32_t stencilReadMask;
    uint32_t stencilWriteMask;
    int32_t depthBias;
    float depthBiasSlopeScale;
    float depthBiasClamp;
} GfxDepthStencilState;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxRenderPass renderPass; // Render pass this pipeline will be used with
    const GfxVertexState* vertex;
    const GfxFragmentState* fragment; // NULL if not used
    const GfxPrimitiveState* primitive;
    const GfxDepthStencilState* depthStencil; // NULL if not used
    GfxSampleCount sampleCount;
    // Bind group layouts for the pipeline
    const GfxBindGroupLayout* bindGroupLayouts;
    uint32_t bindGroupLayoutCount;
} GfxRenderPipelineDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    const GfxComputeState* compute;
    // Bind group layouts for the pipeline
    const GfxBindGroupLayout* bindGroupLayouts;
    uint32_t bindGroupLayoutCount;
} GfxComputePipelineDescriptor;

typedef struct {
    uint32_t binding;
    GfxShaderStageFlags visibility;
    GfxBindingType type; // Explicitly specify the binding type
    uint32_t count; // Number of descriptors for array bindings (0 or 1 = single). Bind elements via GfxBindGroupEntry.arrayElement.

    // Resource type - use type field to determine which is valid
    struct {
        bool hasDynamicOffset;
        uint64_t minBindingSize;
    } uniformBuffer;

    struct {
        bool hasDynamicOffset;
        uint64_t minBindingSize;
        GfxStorageBufferAccess access;
    } storageBuffer;

    struct {
        GfxSamplerBindingType type;
    } sampler;

    struct {
        GfxTextureSampleType sampleType;
        GfxTextureViewType viewDimension;
        bool multisampled;
    } texture;

    struct {
        GfxFormat format;
        GfxTextureViewType viewDimension;
        GfxStorageTextureAccess access;
    } storageTexture;
} GfxBindGroupLayoutEntry;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    const GfxBindGroupLayoutEntry* entries;
    uint32_t entryCount;
} GfxBindGroupLayoutDescriptor;

// One entry binds a single resource to (binding, arrayElement).
// For array bindings (GfxBindGroupLayoutEntry.count > 1), provide one entry per
// array element with the same binding and arrayElement = 0..count-1.
typedef struct {
    uint32_t binding;
    uint32_t arrayElement; // Index within the binding array, 0 for non-array bindings
    GfxBindGroupEntryType type;
    union {
        struct {
            GfxBuffer buffer;
            uint64_t offset;
            uint64_t size;
        } buffer;
        GfxSampler sampler;
        GfxTextureView textureView;
    } resource;
} GfxBindGroupEntry;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxBindGroupLayout layout;
    const GfxBindGroupEntry* entries;
    uint32_t entryCount;
} GfxBindGroupDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    bool signaled; // Initial state - true for signaled, false for unsignaled
} GfxFenceDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxSemaphoreType type;
    uint64_t initialValue; // For timeline semaphores, ignored for binary
} GfxSemaphoreDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxQueryType type;
    uint32_t count; // Number of queries in the set
} GfxQuerySetDescriptor;

// Optional extension for GfxQuerySetDescriptor (type == GFX_QUERY_TYPE_OCCLUSION only).
// Chain to GfxQuerySetDescriptor.pNext to request precise sample counting.
// Requires GFX_DEVICE_EXTENSION_OCCLUSION_QUERY_PRECISE to be enabled on the device.
// Example:
//   GfxOcclusionQueryDescriptor occlusionDesc = {
//       .sType = GFX_STRUCTURE_TYPE_OCCLUSION_QUERY_DESCRIPTOR,
//       .pNext = NULL,
//       .mode  = GFX_OCCLUSION_QUERY_MODE_PRECISE
//   };
//   GfxQuerySetDescriptor desc = { ..., .pNext = &occlusionDesc };
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_OCCLUSION_QUERY_DESCRIPTOR
    const void* pNext;
    GfxOcclusionQueryMode mode;
} GfxOcclusionQueryDescriptor;

// Queue information returned by gfxQueueGetInfo
typedef struct {
    uint32_t queueFamilyIndex;
    uint32_t queueIndex;
} GfxQueueInfo;

// Native (backend-specific) extensions to pass through to the underlying API.
// Chain to GfxInstanceDescriptor.pNext or GfxDeviceDescriptor.pNext.
// These extension names are passed directly to Vulkan without translation.
// Ignored by the WebGPU backend.
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_NATIVE_EXTENSIONS_DESCRIPTOR
    const void* pNext;
    const char** nativeExtensions;
    uint32_t nativeExtensionCount;
} GfxNativeExtensionsDescriptor;

// Native (backend-specific) instance layers to pass through to the underlying API.
// Chain to GfxInstanceDescriptor.pNext ONLY (Vulkan layers are instance-level; device layers
// are deprecated and ignored by the loader). Names are passed directly to Vulkan without
// translation and are only enabled if available. Ignored by the WebGPU backend.
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_NATIVE_LAYERS_DESCRIPTOR
    const void* pNext;
    const char** nativeLayers;
    uint32_t nativeLayerCount;
} GfxNativeLayersDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxQueue queue; // NULL for the device's default queue
} GfxCommandEncoderDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const GfxCommandEncoder* commandEncoders;
    uint32_t commandEncoderCount;

    // Wait semaphores (must be signaled before execution)
    const GfxSemaphore* waitSemaphores;
    const uint64_t* waitValues; // For timeline semaphores, NULL for binary
    const GfxPipelineStageFlags* waitStages; // Pipeline stage(s) each wait blocks on; one per wait semaphore
    uint32_t waitSemaphoreCount;

    // Signal semaphores (will be signaled after execution)
    const GfxSemaphore* signalSemaphores;
    const uint64_t* signalValues; // For timeline semaphores, NULL for binary
    uint32_t signalSemaphoreCount;

    // Optional fence to signal when all commands complete
    GfxFence signalFence;
} GfxSubmitDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const GfxSemaphore* waitSemaphores;
    uint32_t waitSemaphoreCount;
} GfxPresentDescriptor;

// ============================================================================
// Device Links
// ============================================================================

// A device link repeats one copy between two devices, which may use different backends:
// - Each transfer copies the source's current contents; one destination per link
// - Remote <-> local links travel encoded as encoding says; other links go through host memory as raw bytes
// - GFX_IMAGE_ENCODING_JPEG takes one 2D region of one level and layer of an 8-bit RGBA or BGRA texture; a remote <->
//   local link of anything else fails with GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED
// - Texture-to-texture: one single-sampled format that buffer copies carry both ways (of depth and stencil,
//   DEPTH16_UNORM and STENCIL8)
// - Buffer ranges are whole multiples of 4 bytes
typedef enum {
    GFX_BUFFER_ENCODING_DEFAULT = 0, // DELTA_LZ4 where it is built, RAW otherwise
    GFX_BUFFER_ENCODING_RAW = 1, // Uncompressed
    GFX_BUFFER_ENCODING_DELTA_LZ4 = 2, // Lossless, compresses the change since the previous transfer
    GFX_BUFFER_ENCODING_MAX_ENUM = 0x7FFFFFFF
} GfxBufferEncoding;

typedef enum {
    GFX_IMAGE_ENCODING_DEFAULT = 0, // DELTA_LZ4 where it is built, RAW otherwise
    GFX_IMAGE_ENCODING_RAW = 1, // Uncompressed
    GFX_IMAGE_ENCODING_DELTA_LZ4 = 2, // Lossless, compresses the change since the previous image
    GFX_IMAGE_ENCODING_JPEG = 3, // Lossy, each image on its own, far smaller once the picture moves; 8-bit RGBA and BGRA only
    GFX_IMAGE_ENCODING_MAX_ENUM = 0x7FFFFFFF
} GfxImageEncoding;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxCopyBufferToBufferDescriptor copy;
    GfxDevice sourceDevice;
    GfxQueue sourceQueue; // A queue of sourceDevice
    GfxDevice destinationDevice;
    GfxQueue destinationQueue; // A queue of destinationDevice
    GfxBufferEncoding encoding;
    uint32_t writesInFlight; // Writes into the destination still running before a transfer waits, 0 = 2
} GfxBufferToBufferLinkDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxCopyBufferToTextureDescriptor copy;
    GfxDevice sourceDevice;
    GfxQueue sourceQueue; // A queue of sourceDevice
    GfxDevice destinationDevice;
    GfxQueue destinationQueue; // A queue of destinationDevice
    GfxImageEncoding encoding;
    uint32_t writesInFlight; // Writes into the destination still running before a transfer waits, 0 = 2
} GfxBufferToTextureLinkDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxCopyTextureToBufferDescriptor copy;
    GfxDevice sourceDevice;
    GfxQueue sourceQueue; // A queue of sourceDevice
    GfxDevice destinationDevice;
    GfxQueue destinationQueue; // A queue of destinationDevice
    GfxImageEncoding encoding;
    uint32_t writesInFlight; // Writes into the destination still running before a transfer waits, 0 = 2
} GfxTextureToBufferLinkDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxCopyTextureToTextureDescriptor copy;
    GfxDevice sourceDevice;
    GfxQueue sourceQueue; // A queue of sourceDevice
    GfxDevice destinationDevice;
    GfxQueue destinationQueue; // A queue of destinationDevice
    GfxImageEncoding encoding;
    uint32_t writesInFlight; // Writes into the destination still running before a transfer waits, 0 = 2
} GfxTextureToTextureLinkDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;

    // Source device, waited on before reading
    const GfxSemaphore* waitSemaphores;
    const uint64_t* waitValues; // For timeline semaphores, NULL for binary
    uint32_t waitSemaphoreCount;

    // Destination device, waited on before writing
    const GfxSemaphore* destinationWaitSemaphores;
    const uint64_t* destinationWaitValues; // For timeline semaphores, NULL for binary
    uint32_t destinationWaitSemaphoreCount;

    // Destination device, signaled once written
    const GfxSemaphore* signalSemaphores;
    const uint64_t* signalValues; // For timeline semaphores, NULL for binary
    uint32_t signalSemaphoreCount;
    GfxFence signalFence;
} GfxDeviceLinkTransferDescriptor;

// Chain to GfxDeviceLinkTransferDescriptor.pNext to read another resource of sourceDevice in place of the link's source,
// at the link's region: a buffer that holds the link's range (offset plus size), or a texture that matches the link's
// in type, format, extent, array layers, mip levels and sample count. The link's own source is not read then
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_DEVICE_LINK_SOURCE_DESCRIPTOR
    const void* pNext;
    GfxBuffer buffer; // For a buffer source
    GfxTexture texture; // For a texture source
} GfxDeviceLinkSourceDescriptor;

// Chain to GfxDeviceLinkTransferDescriptor.pNext to write another resource of destinationDevice in place of the link's
// destination, by the rules of GfxDeviceLinkSourceDescriptor. The link's own destination is not written then
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_DEVICE_LINK_DESTINATION_DESCRIPTOR
    const void* pNext;
    GfxBuffer buffer; // For a buffer destination
    GfxTexture texture; // For a texture destination
} GfxDeviceLinkDestinationDescriptor;

// ============================================================================
// Remote Rendering
// ============================================================================

// Where a GFX_BACKEND_REMOTE instance renders; chain to GfxInstanceDescriptor.pNext. Without an address the server
// runs in this process, which a browser cannot do. GFX_REMOTE, GFX_REMOTE_TOKEN and GFX_REMOTE_ENCODING override the
// fields. gfxCreateInstance fails with GFX_RESULT_ERROR_NOT_FOUND when no server answers within five seconds,
// GFX_RESULT_ERROR_ACCESS_DENIED when it refuses the token and GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED when it was
// built from another gfx. Calls fail with GFX_RESULT_ERROR_DEVICE_LOST once the connection ends.
typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_REMOTE_INSTANCE_DESCRIPTOR
    const void* pNext;
    const char* address; // "host:port", "tcp://host:port", "ws://host:port" or "loopback://name" in this process
    const char* token; // The server's token; NULL or empty for a server without one
    GfxImageEncoding frameEncoding; // How the swapchains' frames travel from the server
} GfxRemoteInstanceDescriptor;

typedef struct {
    GfxStructureType sType; // Must be GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR
    const void* pNext;
    GfxBackend backend; // Runs the clients' calls: VULKAN, WEBGPU, or AUTO for Vulkan where it is built, WebGPU otherwise
    const char* address; // "host:port", "tcp://host:port", "ws://host:port" or "loopback://name" for this process only;
                         // host 127.0.0.1 serves this machine only
    const char* token; // Clients must present it; NULL or empty takes any client
} GfxRemoteServerDescriptor;

// ============================================================================
// Platform Specific
// ============================================================================

// Common windowing system enum for all platforms
typedef enum {
    GFX_WINDOWING_SYSTEM_WIN32 = 0,
    GFX_WINDOWING_SYSTEM_XLIB = 1,
    GFX_WINDOWING_SYSTEM_WAYLAND = 2,
    GFX_WINDOWING_SYSTEM_XCB = 3,
    GFX_WINDOWING_SYSTEM_METAL = 4,
    GFX_WINDOWING_SYSTEM_EMSCRIPTEN = 5,
    GFX_WINDOWING_SYSTEM_ANDROID = 6,
    GFX_WINDOWING_SYSTEM_MAX_ENUM = 0x7FFFFFFF
} GfxWindowingSystem;

// Common platform window handle struct with union for all windowing systems
typedef struct GfxWin32Handle {
    void* hinstance; // HINSTANCE - Application instance
    void* hwnd; // HWND - Window handle
} GfxWin32Handle;

typedef struct GfxXlibHandle {
    void* display; // Display*
    unsigned long window; // Window
} GfxXlibHandle;

typedef struct GfxWaylandHandle {
    void* display; // wl_display*
    void* surface; // wl_surface*
} GfxWaylandHandle;

typedef struct GfxXcbHandle {
    void* connection; // xcb_connection_t*
    uint32_t window; // xcb_window_t
} GfxXcbHandle;

typedef struct GfxMetalHandle {
    void* layer; // CAMetalLayer*
} GfxMetalHandle;

typedef struct GfxEmscriptenHandle {
    const char* canvasSelector; // CSS selector for canvas element (e.g., "#canvas")
} GfxEmscriptenHandle;

typedef struct GfxAndroidHandle {
    void* window;
} GfxAndroidHandle;

typedef struct {
    GfxWindowingSystem windowingSystem;
    union {
        GfxWin32Handle win32;
        GfxXlibHandle xlib;
        GfxXcbHandle xcb;
        GfxWaylandHandle wayland;
        GfxMetalHandle metal;
        GfxEmscriptenHandle emscripten;
        GfxAndroidHandle android;
    } handle;
} GfxPlatformWindowHandle;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxPlatformWindowHandle windowHandle;
} GfxSurfaceDescriptor;

typedef struct {
    GfxStructureType sType;
    const void* pNext;
    const char* label;
    GfxSurface surface;
    GfxExtent2D extent;
    GfxFormat format;
    GfxTextureUsageFlags usage;
    GfxPresentMode presentMode;
    uint32_t imageCount;
} GfxSwapchainDescriptor;

// ============================================================================
// API Functions
// ============================================================================
//
// PARAMETER CONVENTIONS:
// - Input-only descriptor pointers are marked 'const'
// - Output parameters use 'out' prefix (e.g., outInstance, outAdapter)
// - Boolean output parameters use 'is' or 'outSupported' prefix
// - Array + count parameters follow Vulkan style: pass NULL to query count
//
// THREAD SAFETY:
// See the THREADING MODEL section at the top of this header for the full contract. In short:
// - Queue operations (submit, write, present, wait idle) are internally synchronized
// - Command encoder recording is NOT thread-safe (use one encoder per thread)
// - Other operations on the SAME object require external synchronization
//

// Version query function - Returns the runtime library version
// This allows checking if the compiled version matches the linked version
GFX_API GfxResult gfxGetVersion(uint32_t* major, uint32_t* minor, uint32_t* patch);

// Backend loading/unloading functions
// These should be called before creating any instances
// Call gfxLoadBackend or gfxLoadAllBackends at application startup
// Call gfxUnloadBackend or gfxUnloadAllBackends at application shutdown
GFX_API GfxResult gfxLoadBackend(GfxBackend backend);
GFX_API GfxResult gfxUnloadBackend(GfxBackend backend);
GFX_API GfxResult gfxLoadAllBackends(void);
GFX_API GfxResult gfxUnloadAllBackends(void);

// Serves GFX_BACKEND_REMOTE clients in the background, each on its own thread, until destroyed. Fails with
// GFX_RESULT_ERROR_UNKNOWN when it cannot listen at the address and GFX_RESULT_ERROR_BACKEND_NOT_LOADED when this
// build lacks the remote backend or the one asked for. The token travels unencrypted: serve only trusted networks.
GFX_API GfxResult gfxCreateRemoteServer(const GfxRemoteServerDescriptor* descriptor, GfxRemoteServer* outServer);
// Stops listening and ends every client's session, waiting for each
GFX_API GfxResult gfxRemoteServerDestroy(GfxRemoteServer server);

// Extension enumeration functions
// Vulkan-style enumeration: call with extensionNames=NULL to get count, then call again with allocated array
// Returned strings are owned by the library and remain valid for its lifetime
GFX_API GfxResult gfxEnumerateInstanceExtensions(GfxBackend backend, uint32_t* extensionCount, const char** extensionNames);

// Instance functions
GFX_API GfxResult gfxCreateInstance(const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance);
GFX_API GfxResult gfxInstanceDestroy(GfxInstance instance);
GFX_API GfxResult gfxInstanceGetNativeHandle(GfxInstance instance, void** outHandle);
GFX_API GfxResult gfxInstanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter);
// Vulkan-style enumeration: call with adapters=NULL to get count, then call again with allocated array
GFX_API GfxResult gfxInstanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount, GfxAdapter* adapters);

// Adapter functions
GFX_API GfxResult gfxAdapterCreateDevice(GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice);
GFX_API GfxResult gfxAdapterGetNativeHandle(GfxAdapter adapter, void** outHandle);
GFX_API GfxResult gfxAdapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo);
GFX_API GfxResult gfxAdapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits);
// Vulkan-style enumeration: call with queueFamilies=NULL to get count, then call again with allocated array
GFX_API GfxResult gfxAdapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount, GfxQueueFamilyProperties* queueFamilies);
GFX_API GfxResult gfxAdapterGetQueueFamilySurfaceSupport(GfxAdapter adapter, uint32_t queueFamilyIndex, GfxSurface surface, bool* outSupported);
// Vulkan-style enumeration: call with extensionNames=NULL to get count, then call again with allocated array
// Returned strings are owned by the library and remain valid for its lifetime
GFX_API GfxResult gfxAdapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount, const char** extensionNames);

// Device functions
GFX_API GfxResult gfxDeviceDestroy(GfxDevice device);
GFX_API GfxResult gfxDeviceGetNativeHandle(GfxDevice device, void** outHandle);
GFX_API GfxResult gfxDeviceGetQueue(GfxDevice device, GfxQueue* outQueue);
GFX_API GfxResult gfxDeviceGetQueueByIndex(GfxDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueue* outQueue);
GFX_API GfxResult gfxDeviceWaitIdle(GfxDevice device);
GFX_API GfxResult gfxDeviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits);
GFX_API GfxResult gfxDeviceSupportsShaderFormat(GfxDevice device, GfxShaderSourceType format, bool* outSupported);
// Whether the device can create textures of the format
GFX_API GfxResult gfxDeviceSupportsFormat(GfxDevice device, GfxFormat format, bool* outSupported);
// Helper to deduce access flags from texture layout
// Vulkan: Returns explicit access flags based on layout
// WebGPU: Returns GFX_ACCESS_NONE (implicit synchronization)
GFX_API GfxAccessFlags gfxDeviceGetAccessFlagsForLayout(GfxDevice device, GfxTextureLayout layout);

// Queue functions
GFX_API GfxResult gfxQueueSubmit(GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor);
GFX_API GfxResult gfxQueueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo);
GFX_API GfxResult gfxQueueGetNativeHandle(GfxQueue queue, void** outHandle);
// Vulkan writes host-visible buffers immediately from the CPU: the GPU must not be using the buffer.
GFX_API GfxResult gfxQueueWriteBuffer(GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size);
GFX_API GfxResult gfxQueueWriteTexture(GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize);
GFX_API GfxResult gfxQueueWaitIdle(GfxQueue queue);

// Surface functions
GFX_API GfxResult gfxInstanceCreateSurface(GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface);
GFX_API GfxResult gfxSurfaceDestroy(GfxSurface surface);
GFX_API GfxResult gfxSurfaceGetInfo(GfxSurface surface, GfxAdapter adapter, GfxSurfaceInfo* outInfo);
// Vulkan-style enumeration: call with formats=NULL to get count, then call again with allocated array
GFX_API GfxResult gfxSurfaceEnumerateSupportedFormats(GfxSurface surface, GfxAdapter adapter, uint32_t* formatCount, GfxFormat* formats);
// Vulkan-style enumeration: call with presentModes=NULL to get count, then call again with allocated array
GFX_API GfxResult gfxSurfaceEnumerateSupportedPresentModes(GfxSurface surface, GfxAdapter adapter, uint32_t* presentModeCount, GfxPresentMode* presentModes);

// Swapchain functions
GFX_API GfxResult gfxDeviceCreateSwapchain(GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain);
GFX_API GfxResult gfxSwapchainDestroy(GfxSwapchain swapchain);
GFX_API GfxResult gfxSwapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo);
GFX_API GfxResult gfxSwapchainAcquireNextImage(GfxSwapchain swapchain, uint64_t timeoutNs, GfxSemaphore imageAvailableSemaphore, GfxFence fence, uint32_t* outImageIndex);
GFX_API GfxResult gfxSwapchainGetTextureView(GfxSwapchain swapchain, uint32_t imageIndex, GfxTextureView* outView);
GFX_API GfxResult gfxSwapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView);
GFX_API GfxResult gfxSwapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor);

// Buffer functions
GFX_API GfxResult gfxDeviceCreateBuffer(GfxDevice device, const GfxBufferDescriptor* descriptor, GfxBuffer* outBuffer);
GFX_API GfxResult gfxDeviceImportBuffer(GfxDevice device, const GfxBufferImportDescriptor* descriptor, GfxBuffer* outBuffer);
GFX_API GfxResult gfxBufferDestroy(GfxBuffer buffer);
GFX_API GfxResult gfxBufferGetInfo(GfxBuffer buffer, GfxBufferInfo* outInfo);
GFX_API GfxResult gfxBufferGetNativeHandle(GfxBuffer buffer, void** outHandle);
GFX_API GfxResult gfxBufferMap(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer);
// Returns GFX_RESULT_NOT_READY until the mapping lands (call again to poll).
GFX_API GfxResult gfxBufferMapAsync(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer);
GFX_API GfxResult gfxBufferUnmap(GfxBuffer buffer);
GFX_API GfxResult gfxBufferFlushMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size);
GFX_API GfxResult gfxBufferInvalidateMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size);

// Texture functions
GFX_API GfxResult gfxDeviceCreateTexture(GfxDevice device, const GfxTextureDescriptor* descriptor, GfxTexture* outTexture);
GFX_API GfxResult gfxDeviceImportTexture(GfxDevice device, const GfxTextureImportDescriptor* descriptor, GfxTexture* outTexture);
GFX_API GfxResult gfxTextureDestroy(GfxTexture texture);
GFX_API GfxResult gfxTextureGetInfo(GfxTexture texture, GfxTextureInfo* outInfo);
GFX_API GfxResult gfxTextureGetNativeHandle(GfxTexture texture, void** outHandle);
GFX_API GfxResult gfxTextureGetLayout(GfxTexture texture, GfxTextureLayout* outLayout);
GFX_API GfxResult gfxTextureCreateView(GfxTexture texture, const GfxTextureViewDescriptor* descriptor, GfxTextureView* outView);

// TextureView functions
GFX_API GfxResult gfxTextureViewDestroy(GfxTextureView textureView);

// Sampler functions
GFX_API GfxResult gfxDeviceCreateSampler(GfxDevice device, const GfxSamplerDescriptor* descriptor, GfxSampler* outSampler);
GFX_API GfxResult gfxSamplerDestroy(GfxSampler sampler);

// Shader functions
GFX_API GfxResult gfxDeviceCreateShader(GfxDevice device, const GfxShaderDescriptor* descriptor, GfxShader* outShader);
GFX_API GfxResult gfxShaderDestroy(GfxShader shader);

// BindGroupLayout functions
GFX_API GfxResult gfxDeviceCreateBindGroupLayout(GfxDevice device, const GfxBindGroupLayoutDescriptor* descriptor, GfxBindGroupLayout* outLayout);
GFX_API GfxResult gfxBindGroupLayoutDestroy(GfxBindGroupLayout bindGroupLayout);

// BindGroup functions
GFX_API GfxResult gfxDeviceCreateBindGroup(GfxDevice device, const GfxBindGroupDescriptor* descriptor, GfxBindGroup* outBindGroup);
GFX_API GfxResult gfxBindGroupDestroy(GfxBindGroup bindGroup);

// RenderPipeline functions
GFX_API GfxResult gfxDeviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline);
GFX_API GfxResult gfxRenderPipelineDestroy(GfxRenderPipeline renderPipeline);

// ComputePipeline functions
GFX_API GfxResult gfxDeviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline);
GFX_API GfxResult gfxComputePipelineDestroy(GfxComputePipeline computePipeline);

// RenderPass functions
GFX_API GfxResult gfxDeviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass);
GFX_API GfxResult gfxRenderPassDestroy(GfxRenderPass renderPass);

// Framebuffer functions
GFX_API GfxResult gfxDeviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer);
GFX_API GfxResult gfxFramebufferDestroy(GfxFramebuffer framebuffer);

// CommandEncoder functions
//
// LIFECYCLE:
//   create -> (Begin) -> [record commands] -> End -> submit -> wait (fence) -> Begin -> [record] -> End -> submit -> ...
//   (Begin) after create is optional - a new encoder is already recording
// - A newly created encoder is immediately ready to record (no Begin needed;
//   calling Begin on a fresh encoder is allowed and simply restarts the empty recording)
// - gfxCommandEncoderEnd finishes recording; required before submitting the encoder
// - Each ended recording may be submitted AT MOST ONCE (one-time-submit semantics);
//   re-record via Begin to submit again
// - gfxCommandEncoderBegin RESETS the encoder (discarding any recorded commands) and starts
//   a fresh recording - use it to reuse an encoder for the next frame/batch (there is no
//   separate reset operation; Begin fills that role, like D3D12's command list Reset)
// - Before Begin or Destroy, the GPU must have finished executing the encoder's previous
//   submission (wait on the submit fence); resetting or destroying an encoder whose
//   commands are still executing is undefined behavior
//
// RENDER BUNDLE ENCODERS (gfxDeviceCreateRenderBundleCommandEncoder) differ:
// - Recording starts at gfxCommandEncoderBeginRenderPass, which supplies the compatible
//   render pass (creation alone is not ready to record)
// - The begin descriptor's framebuffer and clear values are ignored for bundles
// - Record draw commands via the returned GfxRenderPassEncoder, then End it and End the
//   encoder; execute the bundle in another render pass via gfxRenderPassEncoderExecuteBundles
// - Dynamic state (viewport, scissor, blend constant, stencil reference) cannot be set
//   inside a bundle - it is inherited from the enclosing render pass
GFX_API GfxResult gfxDeviceCreateCommandEncoder(GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder);
GFX_API GfxResult gfxDeviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder);
GFX_API GfxResult gfxCommandEncoderDestroy(GfxCommandEncoder commandEncoder);
GFX_API GfxResult gfxCommandEncoderBeginRenderPass(GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass);
GFX_API GfxResult gfxCommandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass);
GFX_API GfxResult gfxCommandEncoderCopyBufferToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor);
GFX_API GfxResult gfxCommandEncoderCopyBufferToTexture(GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor);
GFX_API GfxResult gfxCommandEncoderCopyTextureToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor);
GFX_API GfxResult gfxCommandEncoderCopyTextureToTexture(GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor);
GFX_API GfxResult gfxCommandEncoderBlitTextureToTexture(GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor);
GFX_API GfxResult gfxCommandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor);
// The texture needs the usage of both a blit source and destination (see GfxBlitTextureToTextureDescriptor)
GFX_API GfxResult gfxCommandEncoderGenerateMipmaps(GfxCommandEncoder commandEncoder, GfxTexture texture);
GFX_API GfxResult gfxCommandEncoderGenerateMipmapsRange(GfxCommandEncoder commandEncoder, GfxTexture texture, uint32_t baseMipLevel, uint32_t levelCount);
GFX_API GfxResult gfxCommandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t queryIndex);
GFX_API GfxResult gfxCommandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount);
GFX_API GfxResult gfxCommandEncoderResolveQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount, GfxBuffer destinationBuffer, uint64_t destinationOffset);
// Finishes recording; must be called before submitting the encoder
GFX_API GfxResult gfxCommandEncoderEnd(GfxCommandEncoder commandEncoder);
// Resets the encoder (discards recorded commands) and starts a fresh recording.
// Only valid once the GPU has finished executing the encoder's previous submission.
GFX_API GfxResult gfxCommandEncoderBegin(GfxCommandEncoder commandEncoder);

// RenderPassEncoder functions
GFX_API GfxResult gfxRenderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline);
GFX_API GfxResult gfxRenderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount);
GFX_API GfxResult gfxRenderPassEncoderSetVertexBuffer(GfxRenderPassEncoder renderPassEncoder, uint32_t slot, GfxBuffer buffer, uint64_t offset, uint64_t size);
GFX_API GfxResult gfxRenderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer, GfxIndexFormat format, uint64_t offset, uint64_t size);
GFX_API GfxResult gfxRenderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport);
GFX_API GfxResult gfxRenderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor);
GFX_API GfxResult gfxRenderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color);
GFX_API GfxResult gfxRenderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder, uint32_t reference);
GFX_API GfxResult gfxRenderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance);
GFX_API GfxResult gfxRenderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex, uint32_t firstInstance);
// indirectBuffer must contain a GfxDrawIndirectCommand at indirectOffset (one draw per call)
GFX_API GfxResult gfxRenderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset);
// indirectBuffer must contain a GfxDrawIndexedIndirectCommand at indirectOffset (one draw per call)
GFX_API GfxResult gfxRenderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset);
GFX_API GfxResult gfxRenderPassEncoderBeginOcclusionQuery(GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet, uint32_t queryIndex);
GFX_API GfxResult gfxRenderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder);
GFX_API GfxResult gfxRenderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder);
GFX_API GfxResult gfxRenderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount);

// ComputePassEncoder functions
GFX_API GfxResult gfxComputePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline);
GFX_API GfxResult gfxComputePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount);
GFX_API GfxResult gfxComputePassEncoderDispatch(GfxComputePassEncoder computePassEncoder, uint32_t workgroupCountX, uint32_t workgroupCountY, uint32_t workgroupCountZ);
// indirectBuffer must contain a GfxDispatchIndirectCommand at indirectOffset
GFX_API GfxResult gfxComputePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset);
GFX_API GfxResult gfxComputePassEncoderEnd(GfxComputePassEncoder computePassEncoder);

// Fence functions
GFX_API GfxResult gfxDeviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence);
GFX_API GfxResult gfxFenceDestroy(GfxFence fence);
GFX_API GfxResult gfxFenceGetStatus(GfxFence fence, bool* isSignaled);
GFX_API GfxResult gfxFenceWait(GfxFence fence, uint64_t timeoutNs);
GFX_API GfxResult gfxFenceReset(GfxFence fence);

// Semaphore functions
GFX_API GfxResult gfxDeviceCreateSemaphore(GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore);
GFX_API GfxResult gfxSemaphoreDestroy(GfxSemaphore semaphore);
GFX_API GfxResult gfxSemaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType);
GFX_API GfxResult gfxSemaphoreSignal(GfxSemaphore semaphore, uint64_t value);
GFX_API GfxResult gfxSemaphoreWait(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs);
GFX_API GfxResult gfxSemaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue);

// QuerySet functions
GFX_API GfxResult gfxDeviceCreateQuerySet(GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet);
GFX_API GfxResult gfxQuerySetDestroy(GfxQuerySet querySet);

// Device link functions
// Destroy a link before either of its devices
GFX_API GfxResult gfxCreateBufferToBufferLink(const GfxBufferToBufferLinkDescriptor* descriptor, GfxDeviceLink* outLink);
GFX_API GfxResult gfxCreateBufferToTextureLink(const GfxBufferToTextureLinkDescriptor* descriptor, GfxDeviceLink* outLink);
GFX_API GfxResult gfxCreateTextureToBufferLink(const GfxTextureToBufferLinkDescriptor* descriptor, GfxDeviceLink* outLink);
GFX_API GfxResult gfxCreateTextureToTextureLink(const GfxTextureToTextureLinkDescriptor* descriptor, GfxDeviceLink* outLink);
// Waits for transfers in flight
GFX_API GfxResult gfxDeviceLinkDestroy(GfxDeviceLink link);
// descriptor may be NULL
GFX_API GfxResult gfxDeviceLinkTransfer(GfxDeviceLink link, const GfxDeviceLinkTransferDescriptor* descriptor);

// ============================================================================
// Utility Functions
// ============================================================================

// Logging function
// Set a callback to receive log messages from the library
// Pass NULL to callback to disable logging
GFX_API GfxResult gfxSetLogCallback(GfxLogCallback callback, void* userData);

// Error handling
// Convert a GfxResult code to a human-readable string
// Returns a static string that does not need to be freed
// Example: "GFX_RESULT_SUCCESS", "GFX_RESULT_ERROR_OUT_OF_MEMORY"
GFX_API const char* gfxResultToString(GfxResult result);

// Alignment helper functions
// Use these to align buffer offsets/sizes to device requirements:
// Example: uint64_t alignedOffset = gfxAlignUp(offset, limits.minUniformBufferOffsetAlignment);
GFX_API uint64_t gfxAlignUp(uint64_t value, uint64_t alignment);
GFX_API uint64_t gfxAlignDown(uint64_t value, uint64_t alignment);

// Format helper functions
// Get the size in bytes of a single pixel/texel for a given format
// Returns 0 for block-compressed formats - use gfxGetFormatBlockSize instead
GFX_API uint32_t gfxGetFormatBytesPerPixel(GfxFormat format);

// Get the size in bytes of one block for a given format
// (equals bytes-per-pixel for uncompressed formats, which are 1x1 blocks)
GFX_API uint32_t gfxGetFormatBlockSize(GfxFormat format);

// Get the block dimensions in texels for a given format (1x1 for uncompressed formats)
// Copy regions for compressed formats must be aligned to these dimensions
GFX_API void gfxGetFormatBlockDimensions(GfxFormat format, uint32_t* outWidth, uint32_t* outHeight);

// Cross-platform helpers available on all platforms
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromXlib(void* display, unsigned long window);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromWayland(void* display, void* surface);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromXCB(void* connection, uint32_t window);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromWin32(void* hinstance, void* hwnd);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromEmscripten(const char* canvasSelector);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromAndroid(void* window);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromMetalLayer(void* metalLayer);
GFX_API GfxPlatformWindowHandle gfxPlatformWindowHandleFromCocoaWindow(void* nsWindow);

#ifdef __cplusplus
}
#endif

#endif // GFX_GFX_H