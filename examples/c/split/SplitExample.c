#include <gfx/gfx.h>

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#else
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#elif defined(__linux__)
#define GLFW_EXPOSE_NATIVE_WAYLAND
#elif defined(__APPLE__)
#define GLFW_EXPOSE_NATIVE_COCOA
#endif
#include <GLFW/glfw3native.h>
#endif

// Split rendering: a remote GPU draws the scene into an image, a device link brings the image over each frame, and
// the local GPU composes it with a vignette and presents it. Each transfer waits for the remote frame, so the window
// always shows the image just rendered.

#define LOG_INFO(...)                  \
    do {                               \
        printf("[INFO] " __VA_ARGS__); \
        printf("\n");                  \
    } while (0)
#define LOG_ERROR(...)                           \
    do {                                         \
        fprintf(stderr, "[ERROR] " __VA_ARGS__); \
        fprintf(stderr, "\n");                   \
    } while (0)

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

#define WINDOW_WIDTH 800
#define WINDOW_HEIGHT 600
#define FRAMES_IN_FLIGHT 2
#define COLOR_FORMAT GFX_FORMAT_B8G8R8A8_UNORM_SRGB
// The image the link carries, in a format buffer copies carry both ways
#define IMAGE_FORMAT GFX_FORMAT_R8G8B8A8_UNORM
#define DEPTH_FORMAT GFX_FORMAT_DEPTH32_FLOAT

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    float m[16];
} Mat4;

typedef struct {
    Vec3 position;
    Vec3 color;
} Vertex;

typedef struct {
    Mat4 model;
    Mat4 view;
    Mat4 projection;
} SceneUniforms;

typedef struct {
    float targetSize[2];
    float vignette;
    float padding;
} CompositeUniforms;

typedef struct {
    GfxBackend backend; // The local backend, which composes and presents
    const char* remoteAddress; // The remote GPU's server; NULL serves in this process
    const char* remoteToken; // The remote server's token; NULL for a server without one
    GfxImageEncoding encoding; // How the image travels
    bool vsync;
    bool validation; // Validation layers (GFX_INSTANCE_EXTENSION_DEBUG) on both GPUs
} Settings;

// Draws the scene into its image. One encoder, semaphore and image suffice: a transfer returns once the remote GPU
// is done with them
typedef struct {
    GfxInstance instance;
    GfxAdapter adapter;
    GfxAdapterInfo adapterInfo;
    GfxDevice device;
    GfxQueue queue;
    GfxBuffer vertexBuffer;
    GfxBuffer indexBuffer;
    GfxBuffer uniformBuffer;
    GfxBindGroupLayout bindGroupLayout;
    GfxBindGroup bindGroup;
    GfxShader vertexShader;
    GfxShader fragmentShader;
    GfxRenderPass renderPass;
    GfxRenderPipeline pipeline;
    GfxCommandEncoder encoder;
    GfxSemaphore rendered;
    GfxTexture image;
    GfxTextureView imageView;
    GfxTexture depth;
    GfxTextureView depthView;
    GfxFramebuffer framebuffer;
} Remote;

typedef struct {
    GfxCommandEncoder encoder;
    GfxSemaphore imageAvailable;
    GfxFence inFlight;
    GfxBuffer uniformBuffer;
    GfxBindGroup bindGroup;
} Frame;

// Composes the image the link brings and presents it
typedef struct {
    GfxInstance instance;
    GfxAdapter adapter;
    GfxDevice device;
    GfxQueue queue;
    GfxSurface surface;
    GfxShader vertexShader;
    GfxShader fragmentShader;
    GfxSampler sampler;
    GfxBindGroupLayout bindGroupLayout;
    GfxRenderPass renderPass;
    GfxRenderPipeline pipeline;
    GfxSemaphore imageArrived;
    GfxTexture image;
    GfxTextureView imageView;
    GfxSwapchain swapchain;
    GfxSwapchainInfo swapchainInfo;
    GfxFramebuffer* framebuffers;
    GfxSemaphore* renderFinished; // One per swapchain image
    Frame frames[FRAMES_IN_FLIGHT];
    uint32_t currentFrame;
} Local;

typedef struct {
    GLFWwindow* window;
    uint32_t windowWidth;
    uint32_t windowHeight;
    // The size the images and the swapchain were made for
    uint32_t width;
    uint32_t height;
    Remote remote;
    Local local;
    GfxDeviceLink link;
    Settings settings;
    float elapsedTime;
    float lastFrameTime;
    uint32_t fpsFrameCount;
    float fpsTimeAccumulator;
} SplitApp;

static const Vertex CUBE_VERTICES[] = {
    { { -1.0f, -1.0f, 1.0f }, { 1.0f, 0.0f, 0.0f } },
    { { 1.0f, -1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f } },
    { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f } },
    { { -1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 0.0f } },
    { { -1.0f, -1.0f, -1.0f }, { 1.0f, 0.0f, 1.0f } },
    { { 1.0f, -1.0f, -1.0f }, { 0.0f, 1.0f, 1.0f } },
    { { 1.0f, 1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, 1.0f, -1.0f }, { 0.5f, 0.5f, 0.5f } },
};

static const uint16_t CUBE_INDICES[] = {
    0,
    1,
    2,
    2,
    3,
    0, // Front
    5,
    4,
    7,
    7,
    6,
    5, // Back
    4,
    0,
    3,
    3,
    7,
    4, // Left
    1,
    5,
    6,
    6,
    2,
    1, // Right
    3,
    2,
    6,
    6,
    7,
    3, // Top
    4,
    5,
    1,
    1,
    0,
    4, // Bottom
};

// Private function declarations
static bool createShader(GfxDevice device, const char* name, GfxShader* outShader);
static bool createImage(GfxDevice device, const char* label, GfxFormat format, GfxTextureUsageFlags usage, uint32_t width, uint32_t height, GfxTexture* outTexture, GfxTextureView* outView);
static void destroyImage(GfxTexture* texture, GfxTextureView* view);
static bool createWindow(SplitApp* app);
static void destroyWindow(SplitApp* app);
static bool createRemote(SplitApp* app);
static void destroyRemote(SplitApp* app);
static bool createLocal(SplitApp* app);
static void destroyLocal(SplitApp* app);
static bool createLocalPipeline(SplitApp* app);
static bool createSizeDependentResources(SplitApp* app, uint32_t width, uint32_t height);
static void destroySizeDependentResources(SplitApp* app);
static bool createSwapchain(SplitApp* app, uint32_t width, uint32_t height);
static void destroySwapchain(SplitApp* app);
static bool createSceneTarget(SplitApp* app, uint32_t width, uint32_t height);
static void destroySceneTarget(SplitApp* app);
static bool createLink(SplitApp* app, uint32_t width, uint32_t height);
static void destroyLink(SplitApp* app);
static bool createCompositeBindGroups(SplitApp* app);
static void destroyCompositeBindGroups(SplitApp* app);
static GfxPlatformWindowHandle getPlatformWindowHandle(SplitApp* app);

// Matrix/Vector math function declarations
static void matrixIdentity(Mat4* matrix);
static void matrixMultiply(Mat4* result, const Mat4* a, const Mat4* b);
static void matrixRotateX(Mat4* matrix, float angle);
static void matrixRotateY(Mat4* matrix, float angle);
static void matrixPerspective(Mat4* matrix, float fov, float aspect, float nearPlane, float farPlane, GfxBackend backend);
static void matrixLookAt(Mat4* matrix, const Vec3* eye, const Vec3* center, const Vec3* up);
static bool vectorNormalize(Vec3* v);

// The public functions called from main
static bool init(SplitApp* app);
static void cleanup(SplitApp* app);
static bool renderScene(SplitApp* app);
static bool render(SplitApp* app);
static bool handleResize(SplitApp* app);
static void updateFps(SplitApp* app, float deltaTime);

static void logCallback(GfxLogLevel level, const char* message, void* userData)
{
    (void)userData;
    if (level == GFX_LOG_LEVEL_ERROR) {
        LOG_ERROR("%s", message);
    } else if (level != GFX_LOG_LEVEL_DEBUG) {
        LOG_INFO("%s", message);
    }
}

static const char* backendName(GfxBackend backend)
{
    switch (backend) {
    case GFX_BACKEND_VULKAN:
        return "Vulkan";
    case GFX_BACKEND_WEBGPU:
        return "WebGPU";
    case GFX_BACKEND_REMOTE:
        return "Remote";
    default:
        return "Unknown";
    }
}

// ============================================================================
// Math
// ============================================================================

static void matrixIdentity(Mat4* matrix)
{
    memset(matrix->m, 0, sizeof(matrix->m));
    matrix->m[0] = matrix->m[5] = matrix->m[10] = matrix->m[15] = 1.0f;
}

static void matrixMultiply(Mat4* result, const Mat4* a, const Mat4* b)
{
    float temp[16];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            temp[i * 4 + j] = 0.0f;
            for (int k = 0; k < 4; ++k) {
                temp[i * 4 + j] += a->m[i * 4 + k] * b->m[k * 4 + j];
            }
        }
    }
    memcpy(result->m, temp, sizeof(temp));
}

static void matrixRotateX(Mat4* matrix, float angle)
{
    matrixIdentity(matrix);
    matrix->m[5] = cosf(angle);
    matrix->m[6] = -sinf(angle);
    matrix->m[9] = sinf(angle);
    matrix->m[10] = cosf(angle);
}

static void matrixRotateY(Mat4* matrix, float angle)
{
    matrixIdentity(matrix);
    matrix->m[0] = cosf(angle);
    matrix->m[2] = sinf(angle);
    matrix->m[8] = -sinf(angle);
    matrix->m[10] = cosf(angle);
}

// The backend that renders decides the clip space: Vulkan's Y points down
static void matrixPerspective(Mat4* matrix, float fov, float aspect, float nearPlane, float farPlane, GfxBackend backend)
{
    const float f = 1.0f / tanf(fov / 2.0f);
    memset(matrix->m, 0, sizeof(matrix->m));
    matrix->m[0] = f / aspect;
    matrix->m[5] = backend == GFX_BACKEND_VULKAN ? -f : f;
    matrix->m[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    matrix->m[11] = -1.0f;
    matrix->m[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
}

static bool vectorNormalize(Vec3* v)
{
    const float length = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    if (length < 1e-6f) {
        return false;
    }
    v->x /= length;
    v->y /= length;
    v->z /= length;
    return true;
}

static void matrixLookAt(Mat4* matrix, const Vec3* eye, const Vec3* center, const Vec3* up)
{
    Vec3 forward = { center->x - eye->x, center->y - eye->y, center->z - eye->z };
    Vec3 right;
    if (!vectorNormalize(&forward)) {
        matrixIdentity(matrix);
        return;
    }
    right = (Vec3){ forward.y * up->z - forward.z * up->y, forward.z * up->x - forward.x * up->z, forward.x * up->y - forward.y * up->x };
    if (!vectorNormalize(&right)) {
        matrixIdentity(matrix);
        return;
    }
    const Vec3 upward = { right.y * forward.z - right.z * forward.y, right.z * forward.x - right.x * forward.z, right.x * forward.y - right.y * forward.x };

    matrixIdentity(matrix);
    matrix->m[0] = right.x;
    matrix->m[1] = upward.x;
    matrix->m[2] = -forward.x;
    matrix->m[4] = right.y;
    matrix->m[5] = upward.y;
    matrix->m[6] = -forward.y;
    matrix->m[8] = right.z;
    matrix->m[9] = upward.z;
    matrix->m[10] = -forward.z;
    matrix->m[12] = -(right.x * eye->x + right.y * eye->y + right.z * eye->z);
    matrix->m[13] = -(upward.x * eye->x + upward.y * eye->y + upward.z * eye->z);
    matrix->m[14] = forward.x * eye->x + forward.y * eye->y + forward.z * eye->z;
}

// ============================================================================
// Shared helpers
// ============================================================================

// The whole file and a terminating zero, which WGSL text needs and SPIR-V ignores
static void* loadFile(const char* path, size_t* outSize)
{
    FILE* file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char* data = size >= 0 ? (char*)malloc((size_t)size + 1) : NULL;
    if (!data || fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    data[size] = '\0';
    *outSize = (size_t)size;
    return data;
}

// SPIR-V where the device takes it, WGSL otherwise; a remote device takes what its server's backend does
static bool createShader(GfxDevice device, const char* name, GfxShader* outShader)
{
    const struct {
        GfxShaderSourceType sourceType;
        const char* extension;
    } formats[] = {
        { GFX_SHADER_SOURCE_SPIRV, "spv" },
        { GFX_SHADER_SOURCE_WGSL, "wgsl" },
    };
    for (size_t i = 0; i < ARRAY_SIZE(formats); ++i) {
        bool supported = false;
        if (gfxDeviceSupportsShaderFormat(device, formats[i].sourceType, &supported) != GFX_RESULT_SUCCESS || !supported) {
            continue;
        }
        char path[256];
        snprintf(path, sizeof(path), "shaders/%s.%s", name, formats[i].extension);
        size_t size = 0;
        void* code = loadFile(path, &size);
        if (!code) {
            continue;
        }
        const GfxShaderDescriptor shaderDesc = {
            .sType = GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR,
            .label = name,
            .sourceType = formats[i].sourceType,
            .code = code,
            .codeSize = size,
            .entryPoint = "main"
        };
        const GfxResult result = gfxDeviceCreateShader(device, &shaderDesc, outShader);
        free(code);
        if (result == GFX_RESULT_SUCCESS) {
            return true;
        }
    }
    LOG_ERROR("Failed to create shader %s", name);
    return false;
}

static bool createImage(GfxDevice device, const char* label, GfxFormat format, GfxTextureUsageFlags usage, uint32_t width, uint32_t height, GfxTexture* outTexture, GfxTextureView* outView)
{
    const GfxTextureDescriptor textureDesc = {
        .sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR,
        .label = label,
        .type = GFX_TEXTURE_TYPE_2D,
        .size = { width, height, 1 },
        .arrayLayerCount = 1,
        .mipLevelCount = 1,
        .sampleCount = GFX_SAMPLE_COUNT_1,
        .format = format,
        .usage = usage
    };
    if (gfxDeviceCreateTexture(device, &textureDesc, outTexture) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create %s", label);
        return false;
    }
    const GfxTextureViewDescriptor viewDesc = {
        .sType = GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR,
        .label = label,
        .viewType = GFX_TEXTURE_VIEW_TYPE_2D,
        .format = format,
        .mipLevelCount = 1,
        .arrayLayerCount = 1
    };
    if (gfxTextureCreateView(*outTexture, &viewDesc, outView) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the view of %s", label);
        return false;
    }
    return true;
}

static void destroyImage(GfxTexture* texture, GfxTextureView* view)
{
    if (*view) {
        gfxTextureViewDestroy(*view);
        *view = NULL;
    }
    if (*texture) {
        gfxTextureDestroy(*texture);
        *texture = NULL;
    }
}

// ============================================================================
// Window
// ============================================================================

static void errorCallback(int error, const char* description)
{
    LOG_ERROR("GLFW Error %d: %s", error, description);
}

static void framebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    SplitApp* app = (SplitApp*)glfwGetWindowUserPointer(window);
    app->windowWidth = (uint32_t)width;
    app->windowHeight = (uint32_t)height;
}

static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    (void)scancode;
    (void)mods;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

static bool createWindow(SplitApp* app)
{
    glfwSetErrorCallback(errorCallback);
    if (!glfwInit()) {
        LOG_ERROR("Failed to initialize GLFW");
        return false;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
#if defined(__EMSCRIPTEN__)
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
#endif

    char title[128];
    snprintf(title, sizeof(title), "Split Example - Remote + %s", backendName(app->settings.backend));
    app->window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, title, NULL, NULL);
    if (!app->window) {
        LOG_ERROR("Failed to create GLFW window");
        return false;
    }
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(app->window, &width, &height);
    app->windowWidth = (uint32_t)width;
    app->windowHeight = (uint32_t)height;
    glfwSetWindowUserPointer(app->window, app);
    glfwSetFramebufferSizeCallback(app->window, framebufferSizeCallback);
    glfwSetKeyCallback(app->window, keyCallback);
    return true;
}

static void destroyWindow(SplitApp* app)
{
    if (app->window) {
        glfwDestroyWindow(app->window);
        app->window = NULL;
    }
    glfwTerminate();
}

static GfxPlatformWindowHandle getPlatformWindowHandle(SplitApp* app)
{
    GfxPlatformWindowHandle handle = { 0 };
#if defined(__EMSCRIPTEN__)
    handle = gfxPlatformWindowHandleFromEmscripten("#canvas");
#elif defined(_WIN32)
    handle = gfxPlatformWindowHandleFromWin32(GetModuleHandle(NULL), glfwGetWin32Window(app->window));
#elif defined(__linux__)
    handle = gfxPlatformWindowHandleFromWayland(glfwGetWaylandDisplay(), glfwGetWaylandWindow(app->window));
#elif defined(__APPLE__)
    handle = gfxPlatformWindowHandleFromCocoaWindow(glfwGetCocoaWindow(app->window));
#endif
    return handle;
}

// ============================================================================
// Remote: draws the scene
// ============================================================================

static bool createRemote(SplitApp* app)
{
    Remote* remote = &app->remote;
    if (gfxLoadBackend(GFX_BACKEND_REMOTE) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to load the remote backend");
        return false;
    }

    const char* instanceExtensions[] = { GFX_INSTANCE_EXTENSION_DEBUG };
    const GfxRemoteInstanceDescriptor remoteDesc = {
        .sType = GFX_STRUCTURE_TYPE_REMOTE_INSTANCE_DESCRIPTOR,
        .address = app->settings.remoteAddress,
        .token = app->settings.remoteToken
    };
    const GfxInstanceDescriptor instanceDesc = {
        .sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR,
        .pNext = &remoteDesc,
        .backend = GFX_BACKEND_REMOTE,
        .applicationName = "Split Example (C)",
        .applicationVersion = 1,
        .enabledExtensions = instanceExtensions,
        .enabledExtensionCount = app->settings.validation ? ARRAY_SIZE(instanceExtensions) : 0
    };
    if (gfxCreateInstance(&instanceDesc, &remote->instance) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the remote instance");
        return false;
    }

    const GfxAdapterDescriptor adapterDesc = {
        .sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR,
        .preference = GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE
    };
    if (gfxInstanceRequestAdapter(remote->instance, &adapterDesc, &remote->adapter) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to get a remote adapter");
        return false;
    }

    const GfxDeviceDescriptor deviceDesc = {
        .sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR,
        .label = "Remote Device"
    };
    if (gfxAdapterCreateDevice(remote->adapter, &deviceDesc, &remote->device) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the remote device");
        return false;
    }
    if (gfxDeviceGetQueue(remote->device, &remote->queue) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to get the remote queue");
        return false;
    }
    gfxAdapterGetInfo(remote->adapter, &remote->adapterInfo);
    LOG_INFO("Remote GPU: %s (%s)", remote->adapterInfo.name, backendName(remote->adapterInfo.backend));

    const GfxBufferDescriptor vertexBufferDesc = {
        .sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR,
        .label = "Cube Vertices",
        .size = sizeof(CUBE_VERTICES),
        .usage = GFX_BUFFER_USAGE_VERTEX | GFX_BUFFER_USAGE_COPY_DST,
        .memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL
    };
    if (gfxDeviceCreateBuffer(remote->device, &vertexBufferDesc, &remote->vertexBuffer) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the vertex buffer");
        return false;
    }
    const GfxBufferDescriptor indexBufferDesc = {
        .sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR,
        .label = "Cube Indices",
        .size = sizeof(CUBE_INDICES),
        .usage = GFX_BUFFER_USAGE_INDEX | GFX_BUFFER_USAGE_COPY_DST,
        .memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL
    };
    if (gfxDeviceCreateBuffer(remote->device, &indexBufferDesc, &remote->indexBuffer) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the index buffer");
        return false;
    }
    const GfxBufferDescriptor uniformBufferDesc = {
        .sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR,
        .label = "Scene Uniforms",
        .size = sizeof(SceneUniforms),
        .usage = GFX_BUFFER_USAGE_UNIFORM | GFX_BUFFER_USAGE_COPY_DST,
        .memoryProperties = GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT
    };
    if (gfxDeviceCreateBuffer(remote->device, &uniformBufferDesc, &remote->uniformBuffer) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene uniform buffer");
        return false;
    }
    gfxQueueWriteBuffer(remote->queue, remote->vertexBuffer, 0, CUBE_VERTICES, sizeof(CUBE_VERTICES));
    gfxQueueWriteBuffer(remote->queue, remote->indexBuffer, 0, CUBE_INDICES, sizeof(CUBE_INDICES));

    const GfxBindGroupLayoutEntry layoutEntry = {
        .binding = 0,
        .visibility = GFX_SHADER_STAGE_VERTEX,
        .type = GFX_BINDING_TYPE_UNIFORM_BUFFER,
        .count = 1,
        .uniformBuffer = { .hasDynamicOffset = false, .minBindingSize = sizeof(SceneUniforms) }
    };
    const GfxBindGroupLayoutDescriptor layoutDesc = {
        .sType = GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR,
        .label = "Scene Layout",
        .entries = &layoutEntry,
        .entryCount = 1
    };
    if (gfxDeviceCreateBindGroupLayout(remote->device, &layoutDesc, &remote->bindGroupLayout) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene bind group layout");
        return false;
    }
    const GfxBindGroupEntry groupEntry = {
        .binding = 0,
        .type = GFX_BIND_GROUP_ENTRY_TYPE_BUFFER,
        .resource = { .buffer = { .buffer = remote->uniformBuffer, .offset = 0, .size = sizeof(SceneUniforms) } }
    };
    const GfxBindGroupDescriptor groupDesc = {
        .sType = GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR,
        .label = "Scene Bind Group",
        .layout = remote->bindGroupLayout,
        .entries = &groupEntry,
        .entryCount = 1
    };
    if (gfxDeviceCreateBindGroup(remote->device, &groupDesc, &remote->bindGroup) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene bind group");
        return false;
    }

    if (!createShader(remote->device, "cube.vert", &remote->vertexShader) || !createShader(remote->device, "cube.frag", &remote->fragmentShader)) {
        return false;
    }

    const GfxRenderPassColorAttachment colorAttachment = {
        .target = {
            .format = IMAGE_FORMAT,
            .sampleCount = GFX_SAMPLE_COUNT_1,
            .ops = { .loadOp = GFX_LOAD_OP_CLEAR, .storeOp = GFX_STORE_OP_STORE },
            .finalLayout = GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT }
    };
    const GfxRenderPassDepthStencilAttachment depthAttachment = {
        .target = {
            .format = DEPTH_FORMAT,
            .sampleCount = GFX_SAMPLE_COUNT_1,
            .depthOps = { .loadOp = GFX_LOAD_OP_CLEAR, .storeOp = GFX_STORE_OP_DONT_CARE },
            .stencilOps = { .loadOp = GFX_LOAD_OP_DONT_CARE, .storeOp = GFX_STORE_OP_DONT_CARE },
            .finalLayout = GFX_TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT }
    };
    const GfxRenderPassDescriptor renderPassDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR,
        .label = "Scene Pass",
        .colorAttachments = &colorAttachment,
        .colorAttachmentCount = 1,
        .depthStencilAttachment = &depthAttachment
    };
    if (gfxDeviceCreateRenderPass(remote->device, &renderPassDesc, &remote->renderPass) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene render pass");
        return false;
    }

    const GfxVertexAttribute attributes[] = {
        { .format = GFX_FORMAT_R32G32B32_FLOAT, .offset = offsetof(Vertex, position), .shaderLocation = 0 },
        { .format = GFX_FORMAT_R32G32B32_FLOAT, .offset = offsetof(Vertex, color), .shaderLocation = 1 },
    };
    const GfxVertexBufferLayout vertexBufferLayout = {
        .arrayStride = sizeof(Vertex),
        .attributes = attributes,
        .attributeCount = ARRAY_SIZE(attributes),
        .stepMode = GFX_VERTEX_STEP_MODE_VERTEX
    };
    const GfxVertexState vertexState = {
        .module = remote->vertexShader,
        .entryPoint = "main",
        .buffers = &vertexBufferLayout,
        .bufferCount = 1
    };
    const GfxColorTargetState colorTarget = { .format = IMAGE_FORMAT, .writeMask = GFX_COLOR_WRITE_MASK_ALL };
    const GfxFragmentState fragmentState = {
        .module = remote->fragmentShader,
        .entryPoint = "main",
        .targets = &colorTarget,
        .targetCount = 1
    };
    const GfxPrimitiveState primitiveState = {
        .topology = GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .frontFace = GFX_FRONT_FACE_COUNTER_CLOCKWISE,
        .cullMode = GFX_CULL_MODE_BACK,
        .polygonMode = GFX_POLYGON_MODE_FILL
    };
    const GfxStencilFaceState keep = {
        .compare = GFX_COMPARE_FUNCTION_ALWAYS,
        .failOp = GFX_STENCIL_OPERATION_KEEP,
        .depthFailOp = GFX_STENCIL_OPERATION_KEEP,
        .passOp = GFX_STENCIL_OPERATION_KEEP
    };
    const GfxDepthStencilState depthStencilState = {
        .format = DEPTH_FORMAT,
        .depthWriteEnabled = true,
        .depthCompare = GFX_COMPARE_FUNCTION_LESS,
        .stencilFront = keep,
        .stencilBack = keep,
        .stencilReadMask = 0xFF,
        .stencilWriteMask = 0xFF
    };
    const GfxRenderPipelineDescriptor pipelineDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR,
        .label = "Scene Pipeline",
        .renderPass = remote->renderPass,
        .vertex = &vertexState,
        .fragment = &fragmentState,
        .primitive = &primitiveState,
        .depthStencil = &depthStencilState,
        .sampleCount = GFX_SAMPLE_COUNT_1,
        .bindGroupLayouts = &remote->bindGroupLayout,
        .bindGroupLayoutCount = 1
    };
    if (gfxDeviceCreateRenderPipeline(remote->device, &pipelineDesc, &remote->pipeline) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene pipeline");
        return false;
    }

    const GfxCommandEncoderDescriptor encoderDesc = { .sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR, .label = "Scene Encoder" };
    if (gfxDeviceCreateCommandEncoder(remote->device, &encoderDesc, &remote->encoder) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene encoder");
        return false;
    }
    const GfxSemaphoreDescriptor semaphoreDesc = { .sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR, .label = "Scene Rendered", .type = GFX_SEMAPHORE_TYPE_BINARY };
    if (gfxDeviceCreateSemaphore(remote->device, &semaphoreDesc, &remote->rendered) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene semaphore");
        return false;
    }
    return true;
}

static void destroyRemote(SplitApp* app)
{
    Remote* remote = &app->remote;
    if (remote->rendered) {
        gfxSemaphoreDestroy(remote->rendered);
    }
    if (remote->encoder) {
        gfxCommandEncoderDestroy(remote->encoder);
    }
    if (remote->pipeline) {
        gfxRenderPipelineDestroy(remote->pipeline);
    }
    if (remote->renderPass) {
        gfxRenderPassDestroy(remote->renderPass);
    }
    if (remote->fragmentShader) {
        gfxShaderDestroy(remote->fragmentShader);
    }
    if (remote->vertexShader) {
        gfxShaderDestroy(remote->vertexShader);
    }
    if (remote->bindGroup) {
        gfxBindGroupDestroy(remote->bindGroup);
    }
    if (remote->bindGroupLayout) {
        gfxBindGroupLayoutDestroy(remote->bindGroupLayout);
    }
    if (remote->uniformBuffer) {
        gfxBufferDestroy(remote->uniformBuffer);
    }
    if (remote->indexBuffer) {
        gfxBufferDestroy(remote->indexBuffer);
    }
    if (remote->vertexBuffer) {
        gfxBufferDestroy(remote->vertexBuffer);
    }
    if (remote->device) {
        gfxDeviceDestroy(remote->device);
    }
    if (remote->instance) {
        gfxInstanceDestroy(remote->instance);
    }
    memset(remote, 0, sizeof(*remote));
    gfxUnloadBackend(GFX_BACKEND_REMOTE);
}

// ============================================================================
// Local: composes and presents
// ============================================================================

static bool createLocal(SplitApp* app)
{
    Local* local = &app->local;
    if (gfxLoadBackend(app->settings.backend) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to load the %s backend", backendName(app->settings.backend));
        return false;
    }

    const char* instanceExtensions[] = { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
    const GfxInstanceDescriptor instanceDesc = {
        .sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR,
        .backend = app->settings.backend,
        .applicationName = "Split Example (C)",
        .applicationVersion = 1,
        .enabledExtensions = instanceExtensions,
        .enabledExtensionCount = app->settings.validation ? ARRAY_SIZE(instanceExtensions) : 1
    };
    if (gfxCreateInstance(&instanceDesc, &local->instance) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the local instance");
        return false;
    }

    const GfxAdapterDescriptor adapterDesc = {
        .sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR,
        .preference = GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE
    };
    if (gfxInstanceRequestAdapter(local->instance, &adapterDesc, &local->adapter) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to get a local adapter");
        return false;
    }

    const char* deviceExtensions[] = { GFX_DEVICE_EXTENSION_SWAPCHAIN };
    const GfxDeviceDescriptor deviceDesc = {
        .sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR,
        .label = "Local Device",
        .enabledExtensions = deviceExtensions,
        .enabledExtensionCount = ARRAY_SIZE(deviceExtensions)
    };
    if (gfxAdapterCreateDevice(local->adapter, &deviceDesc, &local->device) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the local device");
        return false;
    }
    if (gfxDeviceGetQueue(local->device, &local->queue) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to get the local queue");
        return false;
    }
    GfxAdapterInfo adapterInfo;
    gfxAdapterGetInfo(local->adapter, &adapterInfo);
    LOG_INFO("Local GPU: %s (%s)", adapterInfo.name, backendName(adapterInfo.backend));

    const GfxSurfaceDescriptor surfaceDesc = {
        .sType = GFX_STRUCTURE_TYPE_SURFACE_DESCRIPTOR,
        .label = "Window",
        .windowHandle = getPlatformWindowHandle(app)
    };
    if (gfxInstanceCreateSurface(local->instance, &surfaceDesc, &local->surface) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the surface");
        return false;
    }

    if (!createShader(local->device, "composite.vert", &local->vertexShader) || !createShader(local->device, "composite.frag", &local->fragmentShader)) {
        return false;
    }

    const GfxSamplerDescriptor samplerDesc = {
        .sType = GFX_STRUCTURE_TYPE_SAMPLER_DESCRIPTOR,
        .label = "Image Sampler",
        .addressModeU = GFX_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = GFX_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = GFX_ADDRESS_MODE_CLAMP_TO_EDGE,
        .magFilter = GFX_FILTER_MODE_LINEAR,
        .minFilter = GFX_FILTER_MODE_LINEAR,
        .maxAnisotropy = 1
    };
    if (gfxDeviceCreateSampler(local->device, &samplerDesc, &local->sampler) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the sampler");
        return false;
    }

    const GfxBindGroupLayoutEntry layoutEntries[] = {
        { .binding = 0,
            .visibility = GFX_SHADER_STAGE_FRAGMENT,
            .type = GFX_BINDING_TYPE_SAMPLER,
            .count = 1,
            .sampler = { .type = GFX_SAMPLER_BINDING_TYPE_FILTERING } },
        { .binding = 1,
            .visibility = GFX_SHADER_STAGE_FRAGMENT,
            .type = GFX_BINDING_TYPE_TEXTURE,
            .count = 1,
            .texture = { .sampleType = GFX_TEXTURE_SAMPLE_TYPE_FLOAT, .viewDimension = GFX_TEXTURE_VIEW_TYPE_2D, .multisampled = false } },
        { .binding = 2,
            .visibility = GFX_SHADER_STAGE_FRAGMENT,
            .type = GFX_BINDING_TYPE_UNIFORM_BUFFER,
            .count = 1,
            .uniformBuffer = { .hasDynamicOffset = false, .minBindingSize = sizeof(CompositeUniforms) } },
    };
    const GfxBindGroupLayoutDescriptor layoutDesc = {
        .sType = GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR,
        .label = "Composite Layout",
        .entries = layoutEntries,
        .entryCount = ARRAY_SIZE(layoutEntries)
    };
    if (gfxDeviceCreateBindGroupLayout(local->device, &layoutDesc, &local->bindGroupLayout) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the composite bind group layout");
        return false;
    }

    const GfxSemaphoreDescriptor semaphoreDesc = { .sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR, .type = GFX_SEMAPHORE_TYPE_BINARY };
    if (gfxDeviceCreateSemaphore(local->device, &semaphoreDesc, &local->imageArrived) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the image semaphore");
        return false;
    }
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        Frame* frame = &local->frames[i];
        const GfxCommandEncoderDescriptor encoderDesc = { .sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR, .label = "Composite Encoder" };
        if (gfxDeviceCreateCommandEncoder(local->device, &encoderDesc, &frame->encoder) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the encoder of frame %u", i);
            return false;
        }
        if (gfxDeviceCreateSemaphore(local->device, &semaphoreDesc, &frame->imageAvailable) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the image semaphore of frame %u", i);
            return false;
        }
        const GfxFenceDescriptor fenceDesc = { .sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR, .signaled = true };
        if (gfxDeviceCreateFence(local->device, &fenceDesc, &frame->inFlight) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the fence of frame %u", i);
            return false;
        }
        const GfxBufferDescriptor uniformBufferDesc = {
            .sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR,
            .label = "Composite Uniforms",
            .size = sizeof(CompositeUniforms),
            .usage = GFX_BUFFER_USAGE_UNIFORM | GFX_BUFFER_USAGE_COPY_DST,
            .memoryProperties = GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT
        };
        if (gfxDeviceCreateBuffer(local->device, &uniformBufferDesc, &frame->uniformBuffer) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the uniform buffer of frame %u", i);
            return false;
        }
    }
    return true;
}

// The render pass and pipeline follow the swapchain's format, known once the first swapchain exists
static bool createLocalPipeline(SplitApp* app)
{
    Local* local = &app->local;
    const GfxRenderPassColorAttachment colorAttachment = {
        .target = {
            .format = local->swapchainInfo.format,
            .sampleCount = GFX_SAMPLE_COUNT_1,
            .ops = { .loadOp = GFX_LOAD_OP_CLEAR, .storeOp = GFX_STORE_OP_STORE },
            .finalLayout = GFX_TEXTURE_LAYOUT_PRESENT_SRC }
    };
    const GfxRenderPassDescriptor renderPassDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR,
        .label = "Composite Pass",
        .colorAttachments = &colorAttachment,
        .colorAttachmentCount = 1
    };
    if (gfxDeviceCreateRenderPass(local->device, &renderPassDesc, &local->renderPass) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the composite render pass");
        return false;
    }

    const GfxVertexState vertexState = { .module = local->vertexShader, .entryPoint = "main" };
    const GfxColorTargetState colorTarget = { .format = local->swapchainInfo.format, .writeMask = GFX_COLOR_WRITE_MASK_ALL };
    const GfxFragmentState fragmentState = {
        .module = local->fragmentShader,
        .entryPoint = "main",
        .targets = &colorTarget,
        .targetCount = 1
    };
    const GfxPrimitiveState primitiveState = {
        .topology = GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .frontFace = GFX_FRONT_FACE_COUNTER_CLOCKWISE,
        .cullMode = GFX_CULL_MODE_NONE,
        .polygonMode = GFX_POLYGON_MODE_FILL
    };
    const GfxRenderPipelineDescriptor pipelineDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR,
        .label = "Composite Pipeline",
        .renderPass = local->renderPass,
        .vertex = &vertexState,
        .fragment = &fragmentState,
        .primitive = &primitiveState,
        .sampleCount = GFX_SAMPLE_COUNT_1,
        .bindGroupLayouts = &local->bindGroupLayout,
        .bindGroupLayoutCount = 1
    };
    if (gfxDeviceCreateRenderPipeline(local->device, &pipelineDesc, &local->pipeline) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the composite pipeline");
        return false;
    }
    return true;
}

static void destroyLocal(SplitApp* app)
{
    Local* local = &app->local;
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        Frame* frame = &local->frames[i];
        if (frame->uniformBuffer) {
            gfxBufferDestroy(frame->uniformBuffer);
        }
        if (frame->inFlight) {
            gfxFenceDestroy(frame->inFlight);
        }
        if (frame->imageAvailable) {
            gfxSemaphoreDestroy(frame->imageAvailable);
        }
        if (frame->encoder) {
            gfxCommandEncoderDestroy(frame->encoder);
        }
    }
    if (local->imageArrived) {
        gfxSemaphoreDestroy(local->imageArrived);
    }
    if (local->pipeline) {
        gfxRenderPipelineDestroy(local->pipeline);
    }
    if (local->renderPass) {
        gfxRenderPassDestroy(local->renderPass);
    }
    if (local->bindGroupLayout) {
        gfxBindGroupLayoutDestroy(local->bindGroupLayout);
    }
    if (local->sampler) {
        gfxSamplerDestroy(local->sampler);
    }
    if (local->fragmentShader) {
        gfxShaderDestroy(local->fragmentShader);
    }
    if (local->vertexShader) {
        gfxShaderDestroy(local->vertexShader);
    }
    if (local->surface) {
        gfxSurfaceDestroy(local->surface);
    }
    if (local->device) {
        gfxDeviceDestroy(local->device);
    }
    if (local->instance) {
        gfxInstanceDestroy(local->instance);
    }
    memset(local, 0, sizeof(*local));
    gfxUnloadBackend(app->settings.backend);
}

// ============================================================================
// What depends on the window's size: both images, the link and the swapchain
// ============================================================================

static bool createSwapchain(SplitApp* app, uint32_t width, uint32_t height)
{
    Local* local = &app->local;
    GfxSurfaceInfo surfaceInfo;
    if (gfxSurfaceGetInfo(local->surface, local->adapter, &surfaceInfo) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to get the surface info");
        return false;
    }
    const GfxSwapchainDescriptor swapchainDesc = {
        .sType = GFX_STRUCTURE_TYPE_SWAPCHAIN_DESCRIPTOR,
        .surface = local->surface,
        .extent = { width, height },
        .format = COLOR_FORMAT,
        .usage = GFX_TEXTURE_USAGE_RENDER_ATTACHMENT,
        .presentMode = app->settings.vsync ? GFX_PRESENT_MODE_FIFO : GFX_PRESENT_MODE_IMMEDIATE,
        .imageCount = surfaceInfo.minImageCount
    };
    if (gfxDeviceCreateSwapchain(local->device, &swapchainDesc, &local->swapchain) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the swapchain");
        return false;
    }
    gfxSwapchainGetInfo(local->swapchain, &local->swapchainInfo);
    if (!local->pipeline && !createLocalPipeline(app)) {
        return false;
    }

    const uint32_t imageCount = local->swapchainInfo.imageCount;
    local->framebuffers = (GfxFramebuffer*)calloc(imageCount, sizeof(GfxFramebuffer));
    local->renderFinished = (GfxSemaphore*)calloc(imageCount, sizeof(GfxSemaphore));
    if (!local->framebuffers || !local->renderFinished) {
        LOG_ERROR("Failed to allocate the swapchain's framebuffers");
        return false;
    }
    const GfxSemaphoreDescriptor semaphoreDesc = { .sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR, .type = GFX_SEMAPHORE_TYPE_BINARY };
    for (uint32_t i = 0; i < imageCount; ++i) {
        GfxTextureView backbuffer = NULL;
        if (gfxSwapchainGetTextureView(local->swapchain, i, &backbuffer) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to get swapchain image %u", i);
            return false;
        }
        const GfxFramebufferAttachment colorAttachment = { .view = backbuffer };
        const GfxFramebufferDescriptor framebufferDesc = {
            .sType = GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR,
            .label = "Composite Framebuffer",
            .renderPass = local->renderPass,
            .colorAttachments = &colorAttachment,
            .colorAttachmentCount = 1,
            .extent = local->swapchainInfo.extent
        };
        if (gfxDeviceCreateFramebuffer(local->device, &framebufferDesc, &local->framebuffers[i]) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the framebuffer of swapchain image %u", i);
            return false;
        }
        if (gfxDeviceCreateSemaphore(local->device, &semaphoreDesc, &local->renderFinished[i]) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the semaphore of swapchain image %u", i);
            return false;
        }
    }
    return true;
}

static void destroySwapchain(SplitApp* app)
{
    Local* local = &app->local;
    for (uint32_t i = 0; i < local->swapchainInfo.imageCount; ++i) {
        if (local->framebuffers && local->framebuffers[i]) {
            gfxFramebufferDestroy(local->framebuffers[i]);
        }
        if (local->renderFinished && local->renderFinished[i]) {
            gfxSemaphoreDestroy(local->renderFinished[i]);
        }
    }
    free(local->framebuffers);
    free(local->renderFinished);
    local->framebuffers = NULL;
    local->renderFinished = NULL;
    if (local->swapchain) {
        gfxSwapchainDestroy(local->swapchain);
        local->swapchain = NULL;
    }
    local->swapchainInfo.imageCount = 0;
}

// What the remote scene renders into
static bool createSceneTarget(SplitApp* app, uint32_t width, uint32_t height)
{
    Remote* remote = &app->remote;
    if (!createImage(remote->device, "Remote Image", IMAGE_FORMAT, GFX_TEXTURE_USAGE_RENDER_ATTACHMENT | GFX_TEXTURE_USAGE_COPY_SRC, width, height, &remote->image, &remote->imageView)) {
        return false;
    }
    if (!createImage(remote->device, "Remote Depth", DEPTH_FORMAT, GFX_TEXTURE_USAGE_RENDER_ATTACHMENT, width, height, &remote->depth, &remote->depthView)) {
        return false;
    }
    const GfxFramebufferAttachment colorAttachment = { .view = remote->imageView };
    const GfxFramebufferDescriptor framebufferDesc = {
        .sType = GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR,
        .label = "Scene Framebuffer",
        .renderPass = remote->renderPass,
        .colorAttachments = &colorAttachment,
        .colorAttachmentCount = 1,
        .depthStencilAttachment = { .view = remote->depthView },
        .extent = { width, height }
    };
    if (gfxDeviceCreateFramebuffer(remote->device, &framebufferDesc, &remote->framebuffer) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to create the scene framebuffer");
        return false;
    }
    return true;
}

static void destroySceneTarget(SplitApp* app)
{
    Remote* remote = &app->remote;
    if (remote->framebuffer) {
        gfxFramebufferDestroy(remote->framebuffer);
        remote->framebuffer = NULL;
    }
    destroyImage(&remote->depth, &remote->depthView);
    destroyImage(&remote->image, &remote->imageView);
}

// The local image, which each transfer of the link fills from the remote one, ready to sample
static bool createLink(SplitApp* app, uint32_t width, uint32_t height)
{
    Remote* remote = &app->remote;
    Local* local = &app->local;
    if (!createImage(local->device, "Local Image", IMAGE_FORMAT, GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING, width, height, &local->image, &local->imageView)) {
        return false;
    }
    const GfxTextureToTextureLinkDescriptor linkDesc = {
        .sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR,
        .label = "Remote To Local",
        .copy = {
            .source = remote->image,
            .sourceFinalLayout = GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT,
            .destination = local->image,
            .destinationFinalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY,
            .extent = { width, height, 1 },
            .mipLevelCount = 1 },
        .sourceDevice = remote->device,
        .sourceQueue = remote->queue,
        .destinationDevice = local->device,
        .destinationQueue = local->queue,
        .encoding = app->settings.encoding
    };
    if (gfxCreateTextureToTextureLink(&linkDesc, &app->link) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to link the remote image to the local one");
        return false;
    }
    return true;
}

static void destroyLink(SplitApp* app)
{
    if (app->link) {
        gfxDeviceLinkDestroy(app->link);
        app->link = NULL;
    }
    destroyImage(&app->local.image, &app->local.imageView);
}

static bool createCompositeBindGroups(SplitApp* app)
{
    Local* local = &app->local;
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        Frame* frame = &local->frames[i];
        const GfxBindGroupEntry entries[] = {
            { .binding = 0, .type = GFX_BIND_GROUP_ENTRY_TYPE_SAMPLER, .resource = { .sampler = local->sampler } },
            { .binding = 1, .type = GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW, .resource = { .textureView = local->imageView } },
            { .binding = 2,
                .type = GFX_BIND_GROUP_ENTRY_TYPE_BUFFER,
                .resource = { .buffer = { .buffer = frame->uniformBuffer, .offset = 0, .size = sizeof(CompositeUniforms) } } },
        };
        const GfxBindGroupDescriptor groupDesc = {
            .sType = GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR,
            .label = "Composite Bind Group",
            .layout = local->bindGroupLayout,
            .entries = entries,
            .entryCount = ARRAY_SIZE(entries)
        };
        if (gfxDeviceCreateBindGroup(local->device, &groupDesc, &frame->bindGroup) != GFX_RESULT_SUCCESS) {
            LOG_ERROR("Failed to create the composite bind group");
            return false;
        }
    }
    return true;
}

static void destroyCompositeBindGroups(SplitApp* app)
{
    Local* local = &app->local;
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        if (local->frames[i].bindGroup) {
            gfxBindGroupDestroy(local->frames[i].bindGroup);
            local->frames[i].bindGroup = NULL;
        }
    }
}

static bool createSizeDependentResources(SplitApp* app, uint32_t width, uint32_t height)
{
    app->width = width;
    app->height = height;

    if (!createSceneTarget(app, width, height)) {
        return false;
    }

    if (!createLink(app, width, height)) {
        return false;
    }

    if (!createSwapchain(app, width, height)) {
        return false;
    }

    if (!createCompositeBindGroups(app)) {
        return false;
    }

    app->local.currentFrame = 0;
    return true;
}

static void destroySizeDependentResources(SplitApp* app)
{
    destroyCompositeBindGroups(app);
    destroySwapchain(app);
    // The link first: it copies between the images
    destroyLink(app);
    destroySceneTarget(app);
}

// ============================================================================
// Frame
// ============================================================================

static bool renderScene(SplitApp* app)
{
    Remote* remote = &app->remote;
    SceneUniforms uniforms;
    Mat4 rotationX;
    Mat4 rotationY;
    matrixRotateX(&rotationX, app->elapsedTime * 0.7f);
    matrixRotateY(&rotationY, app->elapsedTime);
    matrixMultiply(&uniforms.model, &rotationY, &rotationX);
    const Vec3 eye = { 0.0f, 0.0f, 6.0f };
    const Vec3 center = { 0.0f, 0.0f, 0.0f };
    const Vec3 up = { 0.0f, 1.0f, 0.0f };
    matrixLookAt(&uniforms.view, &eye, &center, &up);
    matrixPerspective(&uniforms.projection, 45.0f * (float)M_PI / 180.0f, (float)app->width / (float)app->height, 0.1f, 100.0f, remote->adapterInfo.backend);
    gfxQueueWriteBuffer(remote->queue, remote->uniformBuffer, 0, &uniforms, sizeof(uniforms));

    gfxCommandEncoderBegin(remote->encoder);
    const GfxColor clearColor = { 0.10f, 0.12f, 0.18f, 1.0f };
    const GfxRenderPassBeginDescriptor beginDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR,
        .label = "Scene",
        .renderPass = remote->renderPass,
        .framebuffer = remote->framebuffer,
        .colorClearValues = &clearColor,
        .colorClearValueCount = 1,
        .depthClearValue = 1.0f
    };
    GfxRenderPassEncoder pass = NULL;
    if (gfxCommandEncoderBeginRenderPass(remote->encoder, &beginDesc, &pass) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to begin the scene pass");
        return false;
    }
    const GfxViewport viewport = { 0.0f, 0.0f, (float)app->width, (float)app->height, 0.0f, 1.0f };
    const GfxScissorRect scissor = { { 0, 0 }, { app->width, app->height } };
    gfxRenderPassEncoderSetPipeline(pass, remote->pipeline);
    gfxRenderPassEncoderSetBindGroup(pass, 0, remote->bindGroup, NULL, 0);
    gfxRenderPassEncoderSetViewport(pass, &viewport);
    gfxRenderPassEncoderSetScissorRect(pass, &scissor);
    gfxRenderPassEncoderSetVertexBuffer(pass, 0, remote->vertexBuffer, 0, sizeof(CUBE_VERTICES));
    gfxRenderPassEncoderSetIndexBuffer(pass, remote->indexBuffer, GFX_INDEX_FORMAT_UINT16, 0, sizeof(CUBE_INDICES));
    gfxRenderPassEncoderDrawIndexed(pass, ARRAY_SIZE(CUBE_INDICES), 1, 0, 0, 0);
    if (gfxRenderPassEncoderEnd(pass) != GFX_RESULT_SUCCESS || gfxCommandEncoderEnd(remote->encoder) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to record the scene");
        return false;
    }

    const GfxSubmitDescriptor submitDesc = {
        .sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR,
        .commandEncoders = &remote->encoder,
        .commandEncoderCount = 1,
        .signalSemaphores = &remote->rendered,
        .signalSemaphoreCount = 1
    };
    if (gfxQueueSubmit(remote->queue, &submitDesc) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to submit the scene");
        return false;
    }
    return true;
}

// False once a frame cannot be shown, such as when the server goes away
static bool render(SplitApp* app)
{
    Local* local = &app->local;
    Frame* frame = &local->frames[local->currentFrame];
    gfxFenceWait(frame->inFlight, GFX_TIMEOUT_INFINITE);

    if (!renderScene(app)) {
        return false;
    }
    // Waits until the remote frame arrives, so the composition shows the image just rendered
    const GfxDeviceLinkTransferDescriptor transferDesc = {
        .sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_TRANSFER_DESCRIPTOR,
        .waitSemaphores = &app->remote.rendered,
        .waitSemaphoreCount = 1,
        .signalSemaphores = &local->imageArrived,
        .signalSemaphoreCount = 1
    };
    const GfxResult transferred = gfxDeviceLinkTransfer(app->link, &transferDesc);
    if (transferred != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to bring the remote image over: %s", gfxResultToString(transferred));
        return false;
    }

    // Only now: a browser takes the swapchain image back while the transfer waits
    uint32_t imageIndex = 0;
    if (gfxSwapchainAcquireNextImage(local->swapchain, GFX_TIMEOUT_INFINITE, frame->imageAvailable, NULL, &imageIndex) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to acquire a swapchain image");
        return false;
    }
    gfxFenceReset(frame->inFlight);

    const CompositeUniforms uniforms = {
        .targetSize = { (float)local->swapchainInfo.extent.width, (float)local->swapchainInfo.extent.height },
        .vignette = 0.6f + 0.4f * sinf(app->elapsedTime * 1.5f)
    };
    gfxQueueWriteBuffer(local->queue, frame->uniformBuffer, 0, &uniforms, sizeof(uniforms));

    gfxCommandEncoderBegin(frame->encoder);
    const GfxColor clearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    const GfxRenderPassBeginDescriptor beginDesc = {
        .sType = GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR,
        .label = "Composite",
        .renderPass = local->renderPass,
        .framebuffer = local->framebuffers[imageIndex],
        .colorClearValues = &clearColor,
        .colorClearValueCount = 1
    };
    GfxRenderPassEncoder pass = NULL;
    if (gfxCommandEncoderBeginRenderPass(frame->encoder, &beginDesc, &pass) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to begin the composite pass");
        return false;
    }
    const GfxExtent2D extent = local->swapchainInfo.extent;
    const GfxViewport viewport = { 0.0f, 0.0f, (float)extent.width, (float)extent.height, 0.0f, 1.0f };
    const GfxScissorRect scissor = { { 0, 0 }, extent };
    gfxRenderPassEncoderSetPipeline(pass, local->pipeline);
    gfxRenderPassEncoderSetBindGroup(pass, 0, frame->bindGroup, NULL, 0);
    gfxRenderPassEncoderSetViewport(pass, &viewport);
    gfxRenderPassEncoderSetScissorRect(pass, &scissor);
    gfxRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    if (gfxRenderPassEncoderEnd(pass) != GFX_RESULT_SUCCESS || gfxCommandEncoderEnd(frame->encoder) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to record the composition");
        return false;
    }

    const GfxSemaphore waitSemaphores[] = { frame->imageAvailable, local->imageArrived };
    const GfxPipelineStageFlags waitStages[] = { GFX_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT, GFX_PIPELINE_STAGE_FRAGMENT_SHADER };
    const GfxSubmitDescriptor submitDesc = {
        .sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR,
        .commandEncoders = &frame->encoder,
        .commandEncoderCount = 1,
        .waitSemaphores = waitSemaphores,
        .waitStages = waitStages,
        .waitSemaphoreCount = ARRAY_SIZE(waitSemaphores),
        .signalSemaphores = &local->renderFinished[imageIndex],
        .signalSemaphoreCount = 1,
        .signalFence = frame->inFlight
    };
    if (gfxQueueSubmit(local->queue, &submitDesc) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to submit the composition");
        return false;
    }
    const GfxPresentDescriptor presentDesc = {
        .sType = GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR,
        .waitSemaphores = &local->renderFinished[imageIndex],
        .waitSemaphoreCount = 1
    };
    if (gfxSwapchainPresent(local->swapchain, &presentDesc) != GFX_RESULT_SUCCESS) {
        LOG_ERROR("Failed to present");
        return false;
    }
    local->currentFrame = (local->currentFrame + 1) % FRAMES_IN_FLIGHT;
    return true;
}

// Handle window resize
static bool handleResize(SplitApp* app)
{
    LOG_INFO("Resizing to %ux%u", app->windowWidth, app->windowHeight);

    // Wait for all in-flight frames to complete
    gfxDeviceWaitIdle(app->local.device);
    gfxDeviceWaitIdle(app->remote.device);

    destroySizeDependentResources(app);
    if (!createSizeDependentResources(app, app->windowWidth, app->windowHeight)) {
        LOG_ERROR("Failed to recreate size-dependent resources after resize");
        return false;
    }
    return true;
}

static void updateFps(SplitApp* app, float deltaTime)
{
    app->fpsFrameCount++;
    app->fpsTimeAccumulator += deltaTime;
    if (app->fpsTimeAccumulator >= 1.0f) {
        LOG_INFO("FPS: %.1f (%.2f ms per frame)", (float)app->fpsFrameCount / app->fpsTimeAccumulator, 1000.0f * app->fpsTimeAccumulator / (float)app->fpsFrameCount);
        app->fpsFrameCount = 0;
        app->fpsTimeAccumulator = 0.0f;
    }
}

static bool init(SplitApp* app)
{
    gfxSetLogCallback(logCallback, NULL);

    // Initialize in order of dependencies

    // 1. Create window
    if (!createWindow(app)) {
        LOG_ERROR("Failed to create window");
        return false;
    }

    // 2. Create the remote side (device, scene geometry, pipeline)
    if (!createRemote(app)) {
        LOG_ERROR("Failed to create the remote side");
        return false;
    }

    // 3. Create the local side (device, surface, compositing resources)
    if (!createLocal(app)) {
        LOG_ERROR("Failed to create the local side");
        return false;
    }

    // 4. Create size-dependent resources (both images, the link, the swapchain)
    if (!createSizeDependentResources(app, app->windowWidth, app->windowHeight)) {
        LOG_ERROR("Failed to create size-dependent resources");
        return false;
    }

    app->lastFrameTime = (float)glfwGetTime();
    return true;
}

static void cleanup(SplitApp* app)
{
    // Wait for both devices to finish all GPU work before cleanup
    if (app->local.device) {
        gfxDeviceWaitIdle(app->local.device);
    }
    if (app->remote.device) {
        gfxDeviceWaitIdle(app->remote.device);
    }

    // 4. Destroy size-dependent resources (both images, the link, the swapchain)
    destroySizeDependentResources(app);

    // 3. Destroy the local side
    destroyLocal(app);

    // 2. Destroy the remote side
    destroyRemote(app);

    // 1. Destroy window
    destroyWindow(app);
}

// ============================================================================
// Arguments
// ============================================================================

static bool parseBackend(const char* backendStr, GfxBackend* outBackend)
{
    if (strcmp(backendStr, "vulkan") == 0) {
        *outBackend = GFX_BACKEND_VULKAN;
        return true;
    } else if (strcmp(backendStr, "webgpu") == 0) {
        *outBackend = GFX_BACKEND_WEBGPU;
        return true;
    } else {
        LOG_ERROR("Unknown backend: %s", backendStr);
        LOG_ERROR("Valid values: vulkan, webgpu");
        return false;
    }
}

static bool parseEncoding(const char* encodingStr, GfxImageEncoding* outEncoding)
{
    if (strcmp(encodingStr, "raw") == 0) {
        *outEncoding = GFX_IMAGE_ENCODING_RAW;
        return true;
    } else if (strcmp(encodingStr, "delta-lz4") == 0) {
        *outEncoding = GFX_IMAGE_ENCODING_DELTA_LZ4;
        return true;
    } else if (strcmp(encodingStr, "jpeg") == 0) {
        *outEncoding = GFX_IMAGE_ENCODING_JPEG;
        return true;
    } else {
        LOG_ERROR("Unknown encoding: %s", encodingStr);
        LOG_ERROR("Valid values: raw, delta-lz4, jpeg");
        return false;
    }
}

static void printHelp(const char* programName)
{
    LOG_INFO("Usage: %s [options]", programName);
    LOG_INFO("Draws the scene on a remote GPU and composes it on this one.");
    LOG_INFO("Options:");
    LOG_INFO("  --backend [vulkan|webgpu]   The local backend, which composes and presents");
    LOG_INFO("  --remote <address>          The remote GPU's server: host:port, tcp://host:port or ws://host:port;");
    LOG_INFO("                              without it, a server in this process");
    LOG_INFO("  --token <token>             The remote server's token");
    LOG_INFO("  --encoding [raw|delta-lz4|jpeg]  How the image travels");
    LOG_INFO("  --vsync [0|1]               VSync: 0=off, 1=on");
    LOG_INFO("  --validation [0|1]          Validation: 0=off, 1=on");
    LOG_INFO("  --help                      Show this help message");
}

static bool parseArguments(int argc, char** argv, Settings* settings)
{
#if defined(__EMSCRIPTEN__)
    settings->backend = GFX_BACKEND_WEBGPU;
#else
    settings->backend = GFX_BACKEND_VULKAN;
#endif
    settings->remoteAddress = NULL;
    settings->remoteToken = NULL;
    settings->encoding = GFX_IMAGE_ENCODING_DEFAULT;
    settings->vsync = true;
    settings->validation = true;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc) {
            i++;
            if (!parseBackend(argv[i], &settings->backend)) {
                return false;
            }
        } else if (strcmp(argv[i], "--remote") == 0 && i + 1 < argc) {
            i++;
            settings->remoteAddress = argv[i];
        } else if (strcmp(argv[i], "--token") == 0 && i + 1 < argc) {
            i++;
            settings->remoteToken = argv[i];
        } else if (strcmp(argv[i], "--encoding") == 0 && i + 1 < argc) {
            i++;
            if (!parseEncoding(argv[i], &settings->encoding)) {
                return false;
            }
        } else if (strcmp(argv[i], "--vsync") == 0 && i + 1 < argc) {
            i++;
            settings->vsync = atoi(argv[i]) != 0;
        } else if (strcmp(argv[i], "--validation") == 0 && i + 1 < argc) {
            i++;
            settings->validation = atoi(argv[i]) != 0;
        } else if (strcmp(argv[i], "--help") == 0) {
            printHelp(argv[0]);
            return false;
        } else {
            LOG_ERROR("Unknown argument: %s", argv[i]);
            return false;
        }
    }
#if defined(__EMSCRIPTEN__)
    if (!settings->remoteAddress) {
        LOG_ERROR("A browser cannot serve the remote GPU itself: add ?remote=ws://host:port to the page's address");
        return false;
    }
#endif
    return true;
}

static bool mainLoopIteration(SplitApp* app)
{
    if (glfwWindowShouldClose(app->window)) {
        return false;
    }
    glfwPollEvents();
    // A minimized window has no size to render at
    if (app->windowWidth == 0 || app->windowHeight == 0) {
        glfwWaitEvents();
        return true;
    }
    if ((app->windowWidth != app->width || app->windowHeight != app->height) && !handleResize(app)) {
        return false;
    }
    const float now = (float)glfwGetTime();
    const float deltaTime = now - app->lastFrameTime;
    app->lastFrameTime = now;
    app->elapsedTime += deltaTime;
    if (!render(app)) {
        return false;
    }
    updateFps(app, deltaTime);
    return true;
}

#if defined(__EMSCRIPTEN__)
static void emscriptenMainLoop(void* userData)
{
    SplitApp* app = (SplitApp*)userData;
    if (!mainLoopIteration(app)) {
        emscripten_cancel_main_loop();
        cleanup(app);
    }
}
#endif

int main(int argc, char** argv)
{
    LOG_INFO("=== Split Rendering Example (C) ===");

    SplitApp app = { 0 };
    if (!parseArguments(argc, argv, &app.settings)) {
        return 0;
    }
    if (!init(&app)) {
        cleanup(&app);
        return -1;
    }
    LOG_INFO("Press ESC to exit");

#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop_arg(emscriptenMainLoop, &app, 0, 1);
#else
    while (mainLoopIteration(&app)) {
    }
    cleanup(&app);
#endif
    return 0;
}
