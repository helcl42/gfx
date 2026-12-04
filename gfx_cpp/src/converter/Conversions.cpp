#include "Conversions.h"

#include "../core/command/CommandEncoder.h"
#include "../core/query/QuerySet.h"
#include "../core/resource/BindGroupLayout.h"
#include "../core/resource/Buffer.h"
#include "../core/resource/Sampler.h"
#include "../core/resource/Texture.h"
#include "../core/resource/TextureView.h"
#include "../core/sync/Fence.h"
#include "../core/sync/Semaphore.h"
#include "../core/system/Device.h"
#include "../core/system/Queue.h"
#include "../core/util/HandleExtractor.h"

#include <stdexcept>

namespace gfx {

GfxBackend cppBackendToCBackend(Backend backend)
{
    return static_cast<GfxBackend>(backend);
}

Backend cBackendToCppBackend(GfxBackend backend)
{
    return static_cast<Backend>(backend);
}

std::vector<std::string> cStringArrayToCppStringVector(const char** strings, uint32_t count)
{
    std::vector<std::string> result;
    result.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (strings[i]) {
            result.emplace_back(strings[i]);
        }
    }
    return result;
}

// Populate a C GfxNativeExtensionsDescriptor + its string storage from the C++ form.
static void fillNativeExtensions(const NativeExtensionsDescriptor& src, std::vector<const char*>& storage, GfxNativeExtensionsDescriptor& out)
{
    storage.clear();
    storage.reserve(src.nativeExtensions.size());
    for (const auto& ext : src.nativeExtensions) {
        storage.push_back(ext.c_str());
    }
    out = {};
    out.sType = GFX_STRUCTURE_TYPE_NATIVE_EXTENSIONS_DESCRIPTOR;
    out.pNext = nullptr;
    out.nativeExtensions = storage.empty() ? nullptr : storage.data();
    out.nativeExtensionCount = static_cast<uint32_t>(storage.size());
}

// Populate a C GfxNativeLayersDescriptor + its string storage from the C++ form.
static void fillNativeLayers(const NativeLayersDescriptor& src, std::vector<const char*>& storage, GfxNativeLayersDescriptor& out)
{
    storage.clear();
    storage.reserve(src.nativeLayers.size());
    for (const auto& layer : src.nativeLayers) {
        storage.push_back(layer.c_str());
    }
    out = {};
    out.sType = GFX_STRUCTURE_TYPE_NATIVE_LAYERS_DESCRIPTOR;
    out.pNext = nullptr;
    out.nativeLayers = storage.empty() ? nullptr : storage.data();
    out.nativeLayerCount = static_cast<uint32_t>(storage.size());
}

// Walk a C++ extension chain; if it contains a NativeExtensionsDescriptor, populate the C
// descriptor + string storage and return it to chain onto pNext (nullptr if none present).
// Used for device creation, where only native extensions are meaningful.
static const GfxNativeExtensionsDescriptor* convertNativeExtensionsChain(
    const ChainedStruct* chain, std::vector<const char*>& storage, GfxNativeExtensionsDescriptor& out)
{
    const auto* nativeExt = utils::findInChain<NativeExtensionsDescriptor>(chain);
    if (!nativeExt) {
        return nullptr;
    }
    fillNativeExtensions(*nativeExt, storage, out);
    return &out;
}

// Populate a C GfxRemoteInstanceDescriptor from the C++ form, pointing at its strings
static void fillRemoteInstance(const RemoteInstanceDescriptor& src, GfxRemoteInstanceDescriptor& out)
{
    out = {};
    out.sType = GFX_STRUCTURE_TYPE_REMOTE_INSTANCE_DESCRIPTOR;
    out.pNext = nullptr;
    out.address = src.address.empty() ? nullptr : src.address.c_str();
    out.token = src.token.empty() ? nullptr : src.token.c_str();
    out.frameEncoding = static_cast<GfxImageEncoding>(src.frameEncoding);
}

// Build the C pNext chain for instance creation, handling NativeExtensionsDescriptor,
// NativeLayersDescriptor (layers are instance-only) and RemoteInstanceDescriptor. Returns the chain
// head (nullptr if none present). Populated C structs live in the caller-owned out-params.
static const void* buildInstancePNextChain(
    const ChainedStruct* chain,
    std::vector<const char*>& extStorage, GfxNativeExtensionsDescriptor& outExt,
    std::vector<const char*>& layerStorage, GfxNativeLayersDescriptor& outLayers,
    GfxRemoteInstanceDescriptor& outRemote)
{
    const void* head = nullptr;
    if (const auto* nativeLayers = utils::findInChain<NativeLayersDescriptor>(chain)) {
        fillNativeLayers(*nativeLayers, layerStorage, outLayers);
        head = &outLayers;
    }
    if (convertNativeExtensionsChain(chain, extStorage, outExt)) {
        outExt.pNext = head;
        head = &outExt;
    }
    if (const auto* remote = utils::findInChain<RemoteInstanceDescriptor>(chain)) {
        fillRemoteInstance(*remote, outRemote);
        outRemote.pNext = head;
        head = &outRemote;
    }
    return head;
}

GfxInstanceDescriptor cppInstanceDescriptorToCDescriptor(const InstanceDescriptor& descriptor, GfxBackend backend, std::vector<const char*>& extensionsStorage, std::vector<const char*>& nativeExtStorage, GfxNativeExtensionsDescriptor& outNativeExt, std::vector<const char*>& nativeLayerStorage, GfxNativeLayersDescriptor& outNativeLayers, GfxRemoteInstanceDescriptor& outRemote)
{
    // Convert enabled extensions
    extensionsStorage.clear();
    extensionsStorage.reserve(descriptor.enabledExtensions.size());
    for (const auto& ext : descriptor.enabledExtensions) {
        extensionsStorage.push_back(ext.c_str());
    }

    GfxInstanceDescriptor cDesc = {};
    cDesc.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
    cDesc.pNext = buildInstancePNextChain(descriptor.next, nativeExtStorage, outNativeExt, nativeLayerStorage, outNativeLayers, outRemote);
    cDesc.backend = backend;
    cDesc.applicationName = descriptor.applicationName.c_str();
    cDesc.applicationVersion = descriptor.applicationVersion;
    cDesc.enabledExtensions = extensionsStorage.empty() ? nullptr : extensionsStorage.data();
    cDesc.enabledExtensionCount = static_cast<uint32_t>(extensionsStorage.size());

    return cDesc;
}

AdapterType cAdapterTypeToCppAdapterType(GfxAdapterType adapterType)
{
    switch (adapterType) {
    case GFX_ADAPTER_TYPE_DISCRETE_GPU:
        return AdapterType::DiscreteGPU;
    case GFX_ADAPTER_TYPE_INTEGRATED_GPU:
        return AdapterType::IntegratedGPU;
    case GFX_ADAPTER_TYPE_CPU:
        return AdapterType::CPU;
    default:
        return AdapterType::Unknown;
    }
}

AdapterInfo cAdapterInfoToCppAdapterInfo(const GfxAdapterInfo& cInfo)
{
    AdapterInfo info;
    info.name = cInfo.name ? cInfo.name : "Unknown";
    info.driverDescription = cInfo.driverDescription ? cInfo.driverDescription : "";
    info.vendorID = cInfo.vendorID;
    info.deviceID = cInfo.deviceID;
    info.adapterType = cAdapterTypeToCppAdapterType(cInfo.adapterType);
    info.backend = cBackendToCppBackend(cInfo.backend);
    return info;
}

GfxFormat cppFormatToCFormat(Format format)
{
    return static_cast<GfxFormat>(format);
}

Format cFormatToCppFormat(GfxFormat format)
{
    return static_cast<Format>(format);
}

GfxTextureLayout cppLayoutToCLayout(TextureLayout layout)
{
    return static_cast<GfxTextureLayout>(layout);
}

TextureLayout cLayoutToCppLayout(GfxTextureLayout layout)
{
    return static_cast<TextureLayout>(layout);
}

GfxTextureAspect cppTextureAspectToCTextureAspect(TextureAspect aspect)
{
    return static_cast<GfxTextureAspect>(aspect);
}

GfxPresentMode cppPresentModeToCPresentMode(PresentMode mode)
{
    return static_cast<GfxPresentMode>(mode);
}

PresentMode cPresentModeToCppPresentMode(GfxPresentMode mode)
{
    return static_cast<PresentMode>(mode);
}

GfxOrigin3D cppOrigin3DToCOrigin3D(const Origin3D& origin)
{
    return { origin.x, origin.y, origin.z };
}

Origin3D cOrigin3DToCppOrigin3D(const GfxOrigin3D& origin)
{
    return { origin.x, origin.y, origin.z };
}

GfxExtent3D cppExtent3DToCExtent3D(const Extent3D& extent)
{
    return { extent.width, extent.height, extent.depth };
}

Extent3D cExtent3DToCppExtent3D(const GfxExtent3D& extent)
{
    return { extent.width, extent.height, extent.depth };
}

GfxViewport cppViewportToCViewport(const Viewport& viewport)
{
    return GfxViewport{
        viewport.x,
        viewport.y,
        viewport.width,
        viewport.height,
        viewport.minDepth,
        viewport.maxDepth
    };
}

GfxScissorRect cppScissorRectToCScissorRect(const ScissorRect& scissor)
{
    return GfxScissorRect{
        { scissor.origin.x, scissor.origin.y },
        { scissor.extent.width, scissor.extent.height }
    };
}

GfxSampleCount cppSampleCountToCCount(SampleCount sampleCount)
{
    return static_cast<GfxSampleCount>(sampleCount);
}

SampleCount cSampleCountToCppCount(GfxSampleCount sampleCount)
{
    return static_cast<SampleCount>(sampleCount);
}

GfxBufferUsageFlags cppBufferUsageToCUsage(BufferUsage usage)
{
    return static_cast<GfxBufferUsageFlags>(static_cast<uint32_t>(usage));
}

BufferUsage cBufferUsageToCppUsage(GfxBufferUsageFlags usage)
{
    return static_cast<BufferUsage>(usage);
}

GfxMemoryPropertyFlags cppMemoryPropertyToCMemoryProperty(MemoryProperty property)
{
    return static_cast<GfxMemoryPropertyFlags>(static_cast<uint32_t>(property));
}

MemoryProperty cMemoryPropertyToCppMemoryProperty(GfxMemoryPropertyFlags property)
{
    return static_cast<MemoryProperty>(property);
}

GfxTextureUsageFlags cppTextureUsageToCUsage(TextureUsage usage)
{
    return static_cast<GfxTextureUsageFlags>(static_cast<uint32_t>(usage));
}

TextureUsage cTextureUsageToCppUsage(GfxTextureUsageFlags usage)
{
    return static_cast<TextureUsage>(usage);
}

GfxFilterMode cppFilterModeToCFilterMode(FilterMode mode)
{
    return static_cast<GfxFilterMode>(mode);
}

GfxIndexFormat cppIndexFormatToCIndexFormat(IndexFormat format)
{
    return static_cast<GfxIndexFormat>(format);
}

GfxVertexStepMode cppVertexStepModeToCVertexStepMode(VertexStepMode mode)
{
    return static_cast<GfxVertexStepMode>(mode);
}

GfxPipelineStageFlags cppPipelineStageToCPipelineStage(PipelineStage stage)
{
    return static_cast<GfxPipelineStageFlags>(stage);
}

GfxAccessFlags cppAccessFlagsToCAccessFlags(AccessFlags flags)
{
    return static_cast<GfxAccessFlags>(flags);
}

AccessFlags cAccessFlagsToCppAccessFlags(GfxAccessFlags flags)
{
    return static_cast<AccessFlags>(flags);
}

DeviceLimits cDeviceLimitsToCppDeviceLimits(const GfxDeviceLimits& cLimits)
{
    DeviceLimits limits;
    limits.minUniformBufferOffsetAlignment = cLimits.minUniformBufferOffsetAlignment;
    limits.minStorageBufferOffsetAlignment = cLimits.minStorageBufferOffsetAlignment;
    limits.maxUniformBufferBindingSize = cLimits.maxUniformBufferBindingSize;
    limits.maxStorageBufferBindingSize = cLimits.maxStorageBufferBindingSize;
    limits.maxBufferSize = cLimits.maxBufferSize;
    limits.maxTextureDimension1D = cLimits.maxTextureDimension1D;
    limits.maxTextureDimension2D = cLimits.maxTextureDimension2D;
    limits.maxTextureDimension3D = cLimits.maxTextureDimension3D;
    limits.maxTextureArrayLayers = cLimits.maxTextureArrayLayers;
    limits.maxBindGroups = cLimits.maxBindGroups;
    limits.maxColorAttachments = cLimits.maxColorAttachments;
    limits.maxVertexAttributes = cLimits.maxVertexAttributes;
    limits.maxVertexBuffers = cLimits.maxVertexBuffers;
    limits.maxVertexBufferArrayStride = cLimits.maxVertexBufferArrayStride;
    limits.maxSamplerAnisotropy = cLimits.maxSamplerAnisotropy;
    limits.maxComputeWorkgroupSizeX = cLimits.maxComputeWorkgroupSizeX;
    limits.maxComputeWorkgroupSizeY = cLimits.maxComputeWorkgroupSizeY;
    limits.maxComputeWorkgroupSizeZ = cLimits.maxComputeWorkgroupSizeZ;
    limits.maxComputeInvocationsPerWorkgroup = cLimits.maxComputeInvocationsPerWorkgroup;
    limits.maxComputeWorkgroupsPerDimension = cLimits.maxComputeWorkgroupsPerDimension;
    limits.maxComputeWorkgroupStorageSize = cLimits.maxComputeWorkgroupStorageSize;
    limits.timestampPeriod = cLimits.timestampPeriod;
    return limits;
}

QueueFamilyProperties cQueueFamilyPropertiesToCppQueueFamilyProperties(const GfxQueueFamilyProperties& props)
{
    QueueFamilyProperties result{};
    result.flags = static_cast<QueueFlags>(props.flags);
    result.queueCount = props.queueCount;
    return result;
}

GfxQueueRequest cppQueueRequestToCQueueRequest(const QueueRequest& req)
{
    GfxQueueRequest cReq{};
    cReq.queueFamilyIndex = req.queueFamilyIndex;
    cReq.queueIndex = req.queueIndex;
    cReq.priority = req.priority;
    return cReq;
}

void convertDeviceDescriptor(const DeviceDescriptor& descriptor, std::vector<const char*>& outExtensions, std::vector<GfxQueueRequest>& outQueueRequests, GfxDeviceDescriptor& outDesc, std::vector<const char*>& nativeExtStorage, GfxNativeExtensionsDescriptor& outNativeExt)
{
    // Convert enabled extensions
    outExtensions.clear();
    outExtensions.reserve(descriptor.enabledExtensions.size());
    for (const auto& ext : descriptor.enabledExtensions) {
        outExtensions.push_back(ext.c_str());
    }

    // Convert queue requests
    outQueueRequests.clear();
    outQueueRequests.reserve(descriptor.queueRequests.size());
    for (const auto& req : descriptor.queueRequests) {
        outQueueRequests.push_back(cppQueueRequestToCQueueRequest(req));
    }

    // Build C descriptor
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    outDesc.pNext = convertNativeExtensionsChain(descriptor.next, nativeExtStorage, outNativeExt);
    outDesc.label = descriptor.label.c_str();
    outDesc.enabledExtensions = outExtensions.empty() ? nullptr : outExtensions.data();
    outDesc.enabledExtensionCount = static_cast<uint32_t>(outExtensions.size());
    outDesc.queueRequests = outQueueRequests.empty() ? nullptr : outQueueRequests.data();
    outDesc.queueRequestCount = static_cast<uint32_t>(outQueueRequests.size());
}

BufferInfo cBufferInfoToCppBufferInfo(const GfxBufferInfo& cInfo)
{
    BufferInfo info;
    info.size = cInfo.size;
    info.usage = cBufferUsageToCppUsage(cInfo.usage);
    return info;
}

TextureInfo cTextureInfoToCppTextureInfo(const GfxTextureInfo& cInfo)
{
    TextureInfo info;
    info.type = cTextureTypeToCppType(cInfo.type);
    info.size = cExtent3DToCppExtent3D(cInfo.size);
    info.arrayLayerCount = cInfo.arrayLayerCount;
    info.mipLevelCount = cInfo.mipLevelCount;
    info.sampleCount = cSampleCountToCppCount(cInfo.sampleCount);
    info.format = cFormatToCppFormat(cInfo.format);
    info.usage = cTextureUsageToCppUsage(cInfo.usage);
    return info;
}

SwapchainInfo cSwapchainInfoToCppSwapchainInfo(const GfxSwapchainInfo& cInfo)
{
    SwapchainInfo info;
    info.extent = { cInfo.extent.width, cInfo.extent.height };
    info.format = cFormatToCppFormat(cInfo.format);
    info.presentMode = cPresentModeToCppPresentMode(cInfo.presentMode);
    info.imageCount = cInfo.imageCount;
    return info;
}

SurfaceInfo cSurfaceInfoToCppSurfaceInfo(const GfxSurfaceInfo& cInfo)
{
    SurfaceInfo info;
    info.minImageCount = cInfo.minImageCount;
    info.maxImageCount = cInfo.maxImageCount;
    info.minExtent = { cInfo.minExtent.width, cInfo.minExtent.height };
    info.maxExtent = { cInfo.maxExtent.width, cInfo.maxExtent.height };
    return info;
}

GfxAddressMode cppAddressModeToCAddressMode(AddressMode mode)
{
    return static_cast<GfxAddressMode>(mode);
}

// The wrapper's indirect command structs must be bit-identical to the C API's -
// applications write them directly into indirect buffers without conversion
static_assert(sizeof(DrawIndirectCommand) == sizeof(GfxDrawIndirectCommand), "DrawIndirectCommand must match GfxDrawIndirectCommand");
static_assert(sizeof(DrawIndexedIndirectCommand) == sizeof(GfxDrawIndexedIndirectCommand), "DrawIndexedIndirectCommand must match GfxDrawIndexedIndirectCommand");
static_assert(sizeof(DispatchIndirectCommand) == sizeof(GfxDispatchIndirectCommand), "DispatchIndirectCommand must match GfxDispatchIndirectCommand");

void convertAdapterDescriptor(const AdapterDescriptor& input, GfxAdapterDescriptor& output)
{
    output.adapterIndex = input.adapterIndex;
    output.preference = cppAdapterPreferenceToCAdapterPreference(input.preference);
}

void convertSubmitDescriptor(const SubmitDescriptor& input, GfxSubmitDescriptor& output, std::vector<GfxCommandEncoder>& encoders, std::vector<GfxSemaphore>& waitSems, std::vector<GfxSemaphore>& signalSems, std::vector<GfxPipelineStageFlags>& waitStages)
{
    // Convert command encoders
    encoders.clear();
    for (auto& encoder : input.commandEncoders) {
        auto impl = std::dynamic_pointer_cast<CommandEncoderImpl>(encoder);
        if (!impl) {
            throw std::runtime_error("Invalid command encoder type");
        }
        encoders.push_back(impl->getHandle());
    }

    // Convert wait semaphores
    waitSems.clear();
    for (auto& sem : input.waitSemaphores) {
        auto impl = std::dynamic_pointer_cast<SemaphoreImpl>(sem);
        if (!impl) {
            throw std::runtime_error("Invalid wait semaphore type");
        }
        waitSems.push_back(impl->getHandle());
    }

    // Convert signal semaphores
    signalSems.clear();
    for (auto& sem : input.signalSemaphores) {
        auto impl = std::dynamic_pointer_cast<SemaphoreImpl>(sem);
        if (!impl) {
            throw std::runtime_error("Invalid signal semaphore type");
        }
        signalSems.push_back(impl->getHandle());
    }

    // Convert wait stages (one per wait semaphore; consumed by the Vulkan backend, ignored by WebGPU)
    waitStages.clear();
    for (auto stage : input.waitStages) {
        waitStages.push_back(cppPipelineStageToCPipelineStage(stage));
    }
    // Guard against an undersized array: the C side reads waitSemaphoreCount entries from waitStages,
    // so a partial list would be an out-of-bounds read. Empty is allowed (left null below).
    if (!waitStages.empty() && waitStages.size() != waitSems.size()) {
        throw std::runtime_error("SubmitDescriptor::waitStages must have one entry per wait semaphore");
    }

    // Populate output descriptor
    output = {};
    output.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    output.pNext = NULL;
    output.commandEncoders = encoders.data();
    output.commandEncoderCount = static_cast<uint32_t>(encoders.size());
    output.waitSemaphores = waitSems.data();
    output.waitSemaphoreCount = static_cast<uint32_t>(waitSems.size());
    output.waitStages = waitStages.empty() ? nullptr : waitStages.data();
    output.signalSemaphores = signalSems.data();
    output.signalSemaphoreCount = static_cast<uint32_t>(signalSems.size());

    // Convert fence if present
    if (input.signalFence) {
        auto fenceImpl = std::dynamic_pointer_cast<FenceImpl>(input.signalFence);
        if (!fenceImpl) {
            throw std::runtime_error("Invalid fence type");
        }
        output.signalFence = fenceImpl->getHandle();
    } else {
        output.signalFence = nullptr;
    }

    // Convert timeline semaphore values (empty vectors for binary semaphores)
    output.waitValues = input.waitValues.empty() ? nullptr : const_cast<uint64_t*>(input.waitValues.data());
    output.signalValues = input.signalValues.empty() ? nullptr : const_cast<uint64_t*>(input.signalValues.data());
}

void convertMemoryBarrier(const MemoryBarrier& input, GfxMemoryBarrier& output)
{
    output = {};
    output.srcStageMask = cppPipelineStageToCPipelineStage(input.srcStageMask);
    output.dstStageMask = cppPipelineStageToCPipelineStage(input.dstStageMask);
    output.srcAccessMask = cppAccessFlagsToCAccessFlags(input.srcAccessMask);
    output.dstAccessMask = cppAccessFlagsToCAccessFlags(input.dstAccessMask);
}

void convertBufferBarrier(const BufferBarrier& input, GfxBufferBarrier& output)
{
    auto bufferImpl = std::dynamic_pointer_cast<BufferImpl>(input.buffer);
    if (!bufferImpl) {
        throw std::runtime_error("Invalid buffer type");
    }

    output = {};
    output.buffer = bufferImpl->getHandle();
    output.srcStageMask = cppPipelineStageToCPipelineStage(input.srcStageMask);
    output.dstStageMask = cppPipelineStageToCPipelineStage(input.dstStageMask);
    output.srcAccessMask = cppAccessFlagsToCAccessFlags(input.srcAccessMask);
    output.dstAccessMask = cppAccessFlagsToCAccessFlags(input.dstAccessMask);
    output.offset = input.offset;
    output.size = input.size;
    output.srcQueueFamilyIndex = input.srcQueueFamilyIndex;
    output.dstQueueFamilyIndex = input.dstQueueFamilyIndex;
}

void convertTextureBarrier(const TextureBarrier& input, GfxTextureBarrier& output)
{
    auto textureImpl = std::dynamic_pointer_cast<TextureImpl>(input.texture);
    if (!textureImpl) {
        throw std::runtime_error("Invalid texture type");
    }

    output = {};
    output.texture = textureImpl->getHandle();
    output.oldLayout = cppLayoutToCLayout(input.oldLayout);
    output.newLayout = cppLayoutToCLayout(input.newLayout);
    output.srcStageMask = cppPipelineStageToCPipelineStage(input.srcStageMask);
    output.dstStageMask = cppPipelineStageToCPipelineStage(input.dstStageMask);

    // Use explicit access masks - user must provide them or they default to NONE
    // Note: Auto-deduction removed - requires device context (use gfx::getAccessFlagsForLayout(device, layout) if needed)
    output.srcAccessMask = cppAccessFlagsToCAccessFlags(input.srcAccessMask);
    output.dstAccessMask = cppAccessFlagsToCAccessFlags(input.dstAccessMask);

    output.baseMipLevel = input.baseMipLevel;
    output.mipLevelCount = input.mipLevelCount;
    output.baseArrayLayer = input.baseArrayLayer;
    output.arrayLayerCount = input.arrayLayerCount;
    output.srcQueueFamilyIndex = input.srcQueueFamilyIndex;
    output.dstQueueFamilyIndex = input.dstQueueFamilyIndex;
}

void convertCopyBufferToBufferDescriptor(const CopyBufferToBufferDescriptor& input, GfxCopyBufferToBufferDescriptor& output)
{
    auto srcImpl = std::dynamic_pointer_cast<BufferImpl>(input.source);
    if (!srcImpl) {
        throw std::runtime_error("Invalid source buffer type");
    }
    auto dstImpl = std::dynamic_pointer_cast<BufferImpl>(input.destination);
    if (!dstImpl) {
        throw std::runtime_error("Invalid destination buffer type");
    }

    output.source = srcImpl->getHandle();
    output.sourceOffset = input.sourceOffset;
    output.destination = dstImpl->getHandle();
    output.destinationOffset = input.destinationOffset;
    output.size = input.size;
}

void convertCopyBufferToTextureDescriptor(const CopyBufferToTextureDescriptor& input, GfxCopyBufferToTextureDescriptor& output)
{
    auto srcImpl = std::dynamic_pointer_cast<BufferImpl>(input.source);
    if (!srcImpl) {
        throw std::runtime_error("Invalid source buffer type");
    }
    auto dstImpl = std::dynamic_pointer_cast<TextureImpl>(input.destination);
    if (!dstImpl) {
        throw std::runtime_error("Invalid destination texture type");
    }

    output.source = srcImpl->getHandle();
    output.sourceOffset = input.sourceOffset;
    output.bytesPerRow = input.bytesPerRow;
    output.rowsPerImage = input.rowsPerImage;
    output.destination = dstImpl->getHandle();
    output.origin = cppOrigin3DToCOrigin3D(input.origin);
    output.extent = cppExtent3DToCExtent3D(input.extent);
    output.mipLevel = input.mipLevel;
    output.mipLevelCount = input.mipLevelCount;
    output.arrayLayer = input.arrayLayer;
    output.aspect = cppTextureAspectToCTextureAspect(input.aspect);
    output.finalLayout = cppLayoutToCLayout(input.finalLayout);
}

void convertCopyTextureToBufferDescriptor(const CopyTextureToBufferDescriptor& input, GfxCopyTextureToBufferDescriptor& output)
{
    auto srcImpl = std::dynamic_pointer_cast<TextureImpl>(input.source);
    if (!srcImpl) {
        throw std::runtime_error("Invalid source texture type");
    }
    auto dstImpl = std::dynamic_pointer_cast<BufferImpl>(input.destination);
    if (!dstImpl) {
        throw std::runtime_error("Invalid destination buffer type");
    }

    output.source = srcImpl->getHandle();
    output.origin = cppOrigin3DToCOrigin3D(input.origin);
    output.mipLevel = input.mipLevel;
    output.mipLevelCount = input.mipLevelCount;
    output.arrayLayer = input.arrayLayer;
    output.aspect = cppTextureAspectToCTextureAspect(input.aspect);
    output.destination = dstImpl->getHandle();
    output.destinationOffset = input.destinationOffset;
    output.bytesPerRow = input.bytesPerRow;
    output.rowsPerImage = input.rowsPerImage;
    output.extent = cppExtent3DToCExtent3D(input.extent);
    output.finalLayout = cppLayoutToCLayout(input.finalLayout);
}

void convertCopyTextureToTextureDescriptor(const CopyTextureToTextureDescriptor& input, GfxCopyTextureToTextureDescriptor& output)
{
    auto srcImpl = std::dynamic_pointer_cast<TextureImpl>(input.source);
    if (!srcImpl) {
        throw std::runtime_error("Invalid source texture type");
    }
    auto dstImpl = std::dynamic_pointer_cast<TextureImpl>(input.destination);
    if (!dstImpl) {
        throw std::runtime_error("Invalid destination texture type");
    }

    output.source = srcImpl->getHandle();
    output.sourceOrigin = cppOrigin3DToCOrigin3D(input.sourceOrigin);
    output.sourceMipLevel = input.sourceMipLevel;
    output.sourceArrayLayer = input.sourceArrayLayer;
    output.sourceFinalLayout = cppLayoutToCLayout(input.sourceFinalLayout);
    output.destination = dstImpl->getHandle();
    output.destinationOrigin = cppOrigin3DToCOrigin3D(input.destinationOrigin);
    output.destinationMipLevel = input.destinationMipLevel;
    output.destinationArrayLayer = input.destinationArrayLayer;
    output.destinationFinalLayout = cppLayoutToCLayout(input.destinationFinalLayout);
    output.extent = cppExtent3DToCExtent3D(input.extent);
    output.mipLevelCount = input.mipLevelCount;
}

namespace {

    // Null handles are left for the C API to reject
    GfxQueue queueHandle(const std::shared_ptr<Queue>& queue)
    {
        if (!queue) {
            return nullptr;
        }
        auto impl = std::dynamic_pointer_cast<QueueImpl>(queue);
        if (!impl) {
            throw std::runtime_error("Invalid queue type");
        }
        return impl->getHandle();
    }

    GfxDevice deviceHandle(const std::shared_ptr<Device>& device)
    {
        if (!device) {
            return nullptr;
        }
        auto impl = std::dynamic_pointer_cast<DeviceImpl>(device);
        if (!impl) {
            throw std::runtime_error("Invalid device type");
        }
        return impl->getHandle();
    }

    template <typename Input, typename Output>
    void convertLinkFields(const Input& input, GfxStructureType type, Output& output)
    {
        output.sType = type;
        output.pNext = nullptr;
        output.label = input.label.c_str();
        output.sourceDevice = deviceHandle(input.sourceDevice);
        output.sourceQueue = queueHandle(input.sourceQueue);
        output.destinationDevice = deviceHandle(input.destinationDevice);
        output.destinationQueue = queueHandle(input.destinationQueue);
        output.encoding = static_cast<decltype(output.encoding)>(input.encoding);
        output.transfersInFlight = input.transfersInFlight;
    }

    void convertSemaphores(const std::vector<std::shared_ptr<Semaphore>>& input, std::vector<GfxSemaphore>& output)
    {
        output.clear();
        for (const auto& semaphore : input) {
            auto impl = std::dynamic_pointer_cast<SemaphoreImpl>(semaphore);
            if (!impl) {
                throw std::runtime_error("Invalid semaphore type");
            }
            output.push_back(impl->getHandle());
        }
    }

} // namespace

void convertBufferToBufferLinkDescriptor(const BufferToBufferLinkDescriptor& input, GfxBufferToBufferLinkDescriptor& output)
{
    output = {};
    convertCopyBufferToBufferDescriptor(input.copy, output.copy);
    convertLinkFields(input, GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR, output);
}

void convertBufferToTextureLinkDescriptor(const BufferToTextureLinkDescriptor& input, GfxBufferToTextureLinkDescriptor& output)
{
    output = {};
    convertCopyBufferToTextureDescriptor(input.copy, output.copy);
    convertLinkFields(input, GFX_STRUCTURE_TYPE_BUFFER_TO_TEXTURE_LINK_DESCRIPTOR, output);
}

void convertTextureToBufferLinkDescriptor(const TextureToBufferLinkDescriptor& input, GfxTextureToBufferLinkDescriptor& output)
{
    output = {};
    convertCopyTextureToBufferDescriptor(input.copy, output.copy);
    convertLinkFields(input, GFX_STRUCTURE_TYPE_TEXTURE_TO_BUFFER_LINK_DESCRIPTOR, output);
}

void convertTextureToTextureLinkDescriptor(const TextureToTextureLinkDescriptor& input, GfxTextureToTextureLinkDescriptor& output)
{
    output = {};
    convertCopyTextureToTextureDescriptor(input.copy, output.copy);
    convertLinkFields(input, GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR, output);
}

void convertRemoteServerDescriptor(const RemoteServerDescriptor& input, GfxRemoteServerDescriptor& output)
{
    output = {};
    output.sType = GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR;
    output.backend = cppBackendToCBackend(input.backend);
    output.address = input.address.c_str();
    output.token = input.token.empty() ? nullptr : input.token.c_str();
}

namespace {

    GfxBuffer bufferHandle(const std::shared_ptr<Buffer>& buffer)
    {
        if (!buffer) {
            return nullptr;
        }
        auto bufferImpl = std::dynamic_pointer_cast<BufferImpl>(buffer);
        if (!bufferImpl) {
            throw std::runtime_error("Invalid buffer type");
        }
        return bufferImpl->getHandle();
    }

    GfxTexture textureHandle(const std::shared_ptr<Texture>& texture)
    {
        if (!texture) {
            return nullptr;
        }
        auto textureImpl = std::dynamic_pointer_cast<TextureImpl>(texture);
        if (!textureImpl) {
            throw std::runtime_error("Invalid texture type");
        }
        return textureImpl->getHandle();
    }

    // Prepended to the transfer's chain
    template <typename Resources, typename CResources>
    void chainLinkResources(const Resources& input, GfxStructureType type, CResources& output, GfxDeviceLinkTransferDescriptor& transfer)
    {
        output = {};
        output.sType = type;
        output.pNext = transfer.pNext;
        output.buffer = bufferHandle(input.buffer);
        output.texture = textureHandle(input.texture);
        transfer.pNext = &output;
    }

} // namespace

void convertDeviceLinkTransferDescriptor(const DeviceLinkTransferDescriptor& input, GfxDeviceLinkTransferDescriptor& output, std::vector<GfxSemaphore>& waitSemaphores, std::vector<GfxSemaphore>& destinationWaitSemaphores, std::vector<GfxSemaphore>& signalSemaphores, GfxDeviceLinkSourceDescriptor& outSource, GfxDeviceLinkDestinationDescriptor& outDestination)
{
    convertSemaphores(input.waitSemaphores, waitSemaphores);
    convertSemaphores(input.destinationWaitSemaphores, destinationWaitSemaphores);
    convertSemaphores(input.signalSemaphores, signalSemaphores);

    output = {};
    output.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_TRANSFER_DESCRIPTOR;
    output.waitSemaphores = waitSemaphores.empty() ? nullptr : waitSemaphores.data();
    output.waitValues = input.waitValues.empty() ? nullptr : input.waitValues.data();
    output.waitSemaphoreCount = static_cast<uint32_t>(waitSemaphores.size());
    output.destinationWaitSemaphores = destinationWaitSemaphores.empty() ? nullptr : destinationWaitSemaphores.data();
    output.destinationWaitValues = input.destinationWaitValues.empty() ? nullptr : input.destinationWaitValues.data();
    output.destinationWaitSemaphoreCount = static_cast<uint32_t>(destinationWaitSemaphores.size());
    output.signalSemaphores = signalSemaphores.empty() ? nullptr : signalSemaphores.data();
    output.signalValues = input.signalValues.empty() ? nullptr : input.signalValues.data();
    output.signalSemaphoreCount = static_cast<uint32_t>(signalSemaphores.size());
    if (input.signalFence) {
        auto fenceImpl = std::dynamic_pointer_cast<FenceImpl>(input.signalFence);
        if (!fenceImpl) {
            throw std::runtime_error("Invalid fence type");
        }
        output.signalFence = fenceImpl->getHandle();
    }
    if (const auto* source = utils::findInChain<DeviceLinkSourceDescriptor>(input.next)) {
        chainLinkResources(*source, GFX_STRUCTURE_TYPE_DEVICE_LINK_SOURCE_DESCRIPTOR, outSource, output);
    }
    if (const auto* destination = utils::findInChain<DeviceLinkDestinationDescriptor>(input.next)) {
        chainLinkResources(*destination, GFX_STRUCTURE_TYPE_DEVICE_LINK_DESTINATION_DESCRIPTOR, outDestination, output);
    }
}

void convertBlitTextureToTextureDescriptor(const BlitTextureToTextureDescriptor& input, GfxBlitTextureToTextureDescriptor& output)
{
    auto srcImpl = std::dynamic_pointer_cast<TextureImpl>(input.source);
    if (!srcImpl) {
        throw std::runtime_error("Invalid source texture type");
    }
    auto dstImpl = std::dynamic_pointer_cast<TextureImpl>(input.destination);
    if (!dstImpl) {
        throw std::runtime_error("Invalid destination texture type");
    }

    output.source = srcImpl->getHandle();
    output.sourceOrigin = cppOrigin3DToCOrigin3D(input.sourceOrigin);
    output.sourceExtent = cppExtent3DToCExtent3D(input.sourceExtent);
    output.sourceMipLevel = input.sourceMipLevel;
    output.sourceArrayLayer = input.sourceArrayLayer;
    output.sourceFinalLayout = cppLayoutToCLayout(input.sourceFinalLayout);
    output.destination = dstImpl->getHandle();
    output.destinationOrigin = cppOrigin3DToCOrigin3D(input.destinationOrigin);
    output.destinationExtent = cppExtent3DToCExtent3D(input.destinationExtent);
    output.destinationMipLevel = input.destinationMipLevel;
    output.destinationArrayLayer = input.destinationArrayLayer;
    output.destinationFinalLayout = cppLayoutToCLayout(input.destinationFinalLayout);
    output.filter = cppFilterModeToCFilterMode(input.filter);
}

void convertPipelineBarrierDescriptor(const PipelineBarrierDescriptor& input, GfxPipelineBarrierDescriptor& output,
    std::vector<GfxMemoryBarrier>& memBarriers, std::vector<GfxBufferBarrier>& bufBarriers, std::vector<GfxTextureBarrier>& texBarriers)
{
    output.sType = GFX_STRUCTURE_TYPE_PIPELINE_BARRIER_DESCRIPTOR;
    output.pNext = nullptr;

    // Convert memory barriers
    memBarriers.clear();
    memBarriers.reserve(input.memoryBarriers.size());
    for (const auto& barrier : input.memoryBarriers) {
        GfxMemoryBarrier gfxBarrier;
        convertMemoryBarrier(barrier, gfxBarrier);
        memBarriers.push_back(gfxBarrier);
    }

    // Convert buffer barriers
    bufBarriers.clear();
    bufBarriers.reserve(input.bufferBarriers.size());
    for (const auto& barrier : input.bufferBarriers) {
        GfxBufferBarrier gfxBarrier;
        convertBufferBarrier(barrier, gfxBarrier);
        bufBarriers.push_back(gfxBarrier);
    }

    // Convert texture barriers
    texBarriers.clear();
    texBarriers.reserve(input.textureBarriers.size());
    for (const auto& barrier : input.textureBarriers) {
        GfxTextureBarrier gfxBarrier;
        convertTextureBarrier(barrier, gfxBarrier);
        texBarriers.push_back(gfxBarrier);
    }

    // Set pointers in output descriptor
    output.memoryBarriers = memBarriers.empty() ? nullptr : memBarriers.data();
    output.memoryBarrierCount = static_cast<uint32_t>(memBarriers.size());
    output.bufferBarriers = bufBarriers.empty() ? nullptr : bufBarriers.data();
    output.bufferBarrierCount = static_cast<uint32_t>(bufBarriers.size());
    output.textureBarriers = texBarriers.empty() ? nullptr : texBarriers.data();
    output.textureBarrierCount = static_cast<uint32_t>(texBarriers.size());
}

GfxShaderSourceType cppShaderSourceTypeToCShaderSourceType(ShaderSourceType type)
{
    return static_cast<GfxShaderSourceType>(type);
}

SemaphoreType cSemaphoreTypeToCppSemaphoreType(GfxSemaphoreType type)
{
    return static_cast<SemaphoreType>(type);
}

GfxSemaphoreType cppSemaphoreTypeToCSemaphoreType(SemaphoreType type)
{
    return static_cast<GfxSemaphoreType>(type);
}

QueryType cQueryTypeToCppQueryType(GfxQueryType type)
{
    return static_cast<QueryType>(type);
}

GfxQueryType cppQueryTypeToCQueryType(QueryType type)
{
    return static_cast<GfxQueryType>(type);
}

GfxOcclusionQueryMode cppOcclusionQueryModeToCOcclusionQueryMode(OcclusionQueryMode mode)
{
    return static_cast<GfxOcclusionQueryMode>(mode);
}

GfxBlendOperation cppBlendOperationToCBlendOperation(BlendOperation op)
{
    return static_cast<GfxBlendOperation>(op);
}

GfxBlendFactor cppBlendFactorToCBlendFactor(BlendFactor factor)
{
    return static_cast<GfxBlendFactor>(factor);
}

GfxColorWriteMaskFlags cppColorWriteMaskToCColorWriteMask(ColorWriteMask mask)
{
    return static_cast<GfxColorWriteMaskFlags>(static_cast<uint32_t>(mask));
}

GfxPrimitiveTopology cppPrimitiveTopologyToCPrimitiveTopology(PrimitiveTopology topology)
{
    return static_cast<GfxPrimitiveTopology>(topology);
}

GfxFrontFace cppFrontFaceToCFrontFace(FrontFace frontFace)
{
    return static_cast<GfxFrontFace>(frontFace);
}

GfxCullMode cppCullModeToCCullMode(CullMode cullMode)
{
    return static_cast<GfxCullMode>(cullMode);
}

GfxPolygonMode cppPolygonModeToCPolygonMode(PolygonMode polygonMode)
{
    return static_cast<GfxPolygonMode>(polygonMode);
}

GfxCompareFunction cppCompareFunctionToCCompareFunction(CompareFunction func)
{
    return static_cast<GfxCompareFunction>(func);
}

GfxStencilOperation cppStencilOperationToCStencilOperation(StencilOperation op)
{
    return static_cast<GfxStencilOperation>(op);
}

GfxLoadOp cppLoadOpToCLoadOp(LoadOp op)
{
    return static_cast<GfxLoadOp>(op);
}

GfxStoreOp cppStoreOpToCStoreOp(StoreOp op)
{
    return static_cast<GfxStoreOp>(op);
}

GfxLoadStoreOps cppLoadStoreOpsToCLoadStoreOps(const LoadStoreOps& ops)
{
    GfxLoadStoreOps result;
    result.loadOp = cppLoadOpToCLoadOp(ops.load);
    result.storeOp = cppStoreOpToCStoreOp(ops.store);
    return result;
}

GfxAdapterPreference cppAdapterPreferenceToCAdapterPreference(AdapterPreference preference)
{
    return static_cast<GfxAdapterPreference>(preference);
}

GfxShaderStageFlags cppShaderStageToCShaderStage(ShaderStage stage)
{
    return static_cast<GfxShaderStageFlags>(static_cast<uint32_t>(stage));
}

GfxTextureType cppTextureTypeToCType(TextureType type)
{
    return static_cast<GfxTextureType>(type);
}

TextureType cTextureTypeToCppType(GfxTextureType type)
{
    return static_cast<TextureType>(type);
}

GfxTextureViewType cppTextureViewTypeToCType(TextureViewType type)
{
    return static_cast<GfxTextureViewType>(type);
}

GfxSamplerBindingType cppSamplerBindingTypeToCType(SamplerBindingType type)
{
    return static_cast<GfxSamplerBindingType>(type);
}

GfxStorageTextureAccess cppStorageTextureAccessToCType(StorageTextureAccess access)
{
    return static_cast<GfxStorageTextureAccess>(access);
}

GfxStorageBufferAccess cppStorageBufferAccessToCType(StorageBufferAccess access)
{
    return static_cast<GfxStorageBufferAccess>(access);
}

GfxWindowingSystem cppWindowingSystemToC(WindowingSystem sys)
{
    return static_cast<GfxWindowingSystem>(sys);
}

Result cResultToCppResult(GfxResult result)
{
    return static_cast<Result>(result);
}

LogLevel cLogLevelToCppLogLevel(GfxLogLevel level)
{
    return static_cast<LogLevel>(level);
}

GfxPlatformWindowHandle cppHandleToCHandle(const PlatformWindowHandle& windowHandle)
{
    GfxPlatformWindowHandle cHandle = {};
    cHandle.windowingSystem = cppWindowingSystemToC(windowHandle.windowingSystem);

    switch (windowHandle.windowingSystem) {
    case WindowingSystem::Win32:
        cHandle.handle.win32.hwnd = windowHandle.handle.win32.hwnd;
        cHandle.handle.win32.hinstance = windowHandle.handle.win32.hinstance;
        break;
    case WindowingSystem::Xlib:
        cHandle.handle.xlib.window = windowHandle.handle.xlib.window;
        cHandle.handle.xlib.display = windowHandle.handle.xlib.display;
        break;
    case WindowingSystem::Wayland:
        cHandle.handle.wayland.surface = windowHandle.handle.wayland.surface;
        cHandle.handle.wayland.display = windowHandle.handle.wayland.display;
        break;
    case WindowingSystem::XCB:
        cHandle.handle.xcb.connection = windowHandle.handle.xcb.connection;
        cHandle.handle.xcb.window = windowHandle.handle.xcb.window;
        break;
    case WindowingSystem::Metal:
        cHandle.handle.metal.layer = windowHandle.handle.metal.layer;
        break;
    case WindowingSystem::Emscripten:
        cHandle.handle.emscripten.canvasSelector = windowHandle.handle.emscripten.canvasSelector;
        break;
    case WindowingSystem::Android:
        cHandle.handle.android.window = windowHandle.handle.android.window;
        break;
    default:
        // Unknown or unsupported platform - leave handles null
        break;
    }

    return cHandle;
}

void convertSurfaceDescriptor(const SurfaceDescriptor& descriptor, GfxSurfaceDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_SURFACE_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.windowHandle = cppHandleToCHandle(descriptor.windowHandle);
}

void convertSwapchainDescriptor(const SwapchainDescriptor& descriptor, GfxSwapchainDescriptor& outDesc, GfxSurface cSurface)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_SWAPCHAIN_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.surface = cSurface;
    outDesc.extent = { descriptor.extent.width, descriptor.extent.height };
    outDesc.format = cppFormatToCFormat(descriptor.format);
    outDesc.usage = cppTextureUsageToCUsage(descriptor.usage);
    outDesc.presentMode = cppPresentModeToCPresentMode(descriptor.presentMode);
    outDesc.imageCount = descriptor.imageCount;
}

void convertBufferDescriptor(const BufferDescriptor& descriptor, GfxBufferDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.size = descriptor.size;
    outDesc.usage = cppBufferUsageToCUsage(descriptor.usage);
    outDesc.memoryProperties = cppMemoryPropertyToCMemoryProperty(descriptor.memoryProperties);
}

void convertBufferImportDescriptor(const BufferImportDescriptor& descriptor, GfxBufferImportDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_IMPORT_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.nativeHandle = descriptor.nativeHandle;
    outDesc.size = descriptor.size;
    outDesc.usage = cppBufferUsageToCUsage(descriptor.usage);
}

void convertTextureDescriptor(const TextureDescriptor& descriptor, GfxTextureDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.type = cppTextureTypeToCType(descriptor.type);
    outDesc.size = cppExtent3DToCExtent3D(descriptor.size);
    outDesc.arrayLayerCount = descriptor.arrayLayerCount;
    outDesc.mipLevelCount = descriptor.mipLevelCount;
    outDesc.sampleCount = cppSampleCountToCCount(descriptor.sampleCount);
    outDesc.format = cppFormatToCFormat(descriptor.format);
    outDesc.usage = cppTextureUsageToCUsage(descriptor.usage);
}

void convertTextureImportDescriptor(const TextureImportDescriptor& descriptor, GfxTextureImportDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_IMPORT_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.nativeHandle = descriptor.nativeHandle;
    outDesc.type = cppTextureTypeToCType(descriptor.type);
    outDesc.size = cppExtent3DToCExtent3D(descriptor.size);
    outDesc.arrayLayerCount = descriptor.arrayLayerCount;
    outDesc.mipLevelCount = descriptor.mipLevelCount;
    outDesc.sampleCount = cppSampleCountToCCount(descriptor.sampleCount);
    outDesc.format = cppFormatToCFormat(descriptor.format);
    outDesc.usage = cppTextureUsageToCUsage(descriptor.usage);
    outDesc.currentLayout = cppLayoutToCLayout(descriptor.currentLayout);
}

void convertTextureViewDescriptor(const TextureViewDescriptor& descriptor, GfxTextureViewDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.viewType = cppTextureViewTypeToCType(descriptor.viewType);
    outDesc.format = cppFormatToCFormat(descriptor.format);
    outDesc.baseMipLevel = descriptor.baseMipLevel;
    outDesc.mipLevelCount = descriptor.mipLevelCount;
    outDesc.baseArrayLayer = descriptor.baseArrayLayer;
    outDesc.arrayLayerCount = descriptor.arrayLayerCount;
    outDesc.aspect = cppTextureAspectToCTextureAspect(descriptor.aspect);
}

void convertSamplerDescriptor(const SamplerDescriptor& descriptor, GfxSamplerDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_SAMPLER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.addressModeU = cppAddressModeToCAddressMode(descriptor.addressModeU);
    outDesc.addressModeV = cppAddressModeToCAddressMode(descriptor.addressModeV);
    outDesc.addressModeW = cppAddressModeToCAddressMode(descriptor.addressModeW);
    outDesc.magFilter = cppFilterModeToCFilterMode(descriptor.magFilter);
    outDesc.minFilter = cppFilterModeToCFilterMode(descriptor.minFilter);
    outDesc.mipmapFilter = cppFilterModeToCFilterMode(descriptor.mipmapFilter);
    outDesc.lodMinClamp = descriptor.lodMinClamp;
    outDesc.lodMaxClamp = descriptor.lodMaxClamp;
    outDesc.maxAnisotropy = descriptor.maxAnisotropy;
    outDesc.compare = cppCompareFunctionToCCompareFunction(descriptor.compare);
}

void convertShaderDescriptor(const ShaderDescriptor& descriptor, GfxShaderDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.sourceType = cppShaderSourceTypeToCShaderSourceType(descriptor.sourceType);
    outDesc.code = descriptor.code.data();
    outDesc.codeSize = descriptor.code.size();
    outDesc.entryPoint = descriptor.entryPoint.c_str();
}

void convertCommandEncoderDescriptor(const CommandEncoderDescriptor& descriptor, GfxCommandEncoderDescriptor& outDesc, GfxQueue cQueue)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.queue = cQueue;
}

void convertRenderBundleCommandEncoderDescriptor(const RenderBundleCommandEncoderDescriptor& descriptor, GfxRenderPass renderPassHandle, GfxRenderBundleEncoderDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.renderPass = renderPassHandle;
}

void convertFenceDescriptor(const FenceDescriptor& descriptor, GfxFenceDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.signaled = descriptor.signaled;
}

void convertSemaphoreDescriptor(const SemaphoreDescriptor& descriptor, GfxSemaphoreDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.type = cppSemaphoreTypeToCSemaphoreType(descriptor.type);
    outDesc.initialValue = descriptor.initialValue;
}

void convertQuerySetDescriptor(const QuerySetDescriptor& descriptor, GfxOcclusionQueryDescriptor& outOcclusionDescriptor, GfxQuerySetDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_QUERY_SET_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.type = cppQueryTypeToCQueryType(descriptor.type);
    outDesc.count = descriptor.count;

    if (const auto* occlusion = utils::findInChain<OcclusionQueryDescriptor>(descriptor.next)) {
        outOcclusionDescriptor = {};
        outOcclusionDescriptor.sType = GFX_STRUCTURE_TYPE_OCCLUSION_QUERY_DESCRIPTOR;
        outOcclusionDescriptor.pNext = nullptr;
        outOcclusionDescriptor.mode = cppOcclusionQueryModeToCOcclusionQueryMode(occlusion->mode);
        outDesc.pNext = &outOcclusionDescriptor;
    }
}

void convertBindGroupLayoutDescriptor(const BindGroupLayoutDescriptor& descriptor, std::vector<GfxBindGroupLayoutEntry>& outEntries, GfxBindGroupLayoutDescriptor& outDesc)
{
    outEntries.resize(descriptor.entries.size());

    for (size_t i = 0; i < descriptor.entries.size(); ++i) {
        const auto& entry = descriptor.entries[i];
        outEntries[i].binding = entry.binding;
        outEntries[i].visibility = cppShaderStageToCShaderStage(entry.visibility);
        outEntries[i].count = entry.count > 0 ? entry.count : 1;

        if (std::holds_alternative<BindGroupLayoutEntry::UniformBufferBinding>(entry.resource)) {
            outEntries[i].type = GFX_BINDING_TYPE_UNIFORM_BUFFER;
            const auto& buffer = std::get<BindGroupLayoutEntry::UniformBufferBinding>(entry.resource);
            outEntries[i].uniformBuffer.hasDynamicOffset = buffer.hasDynamicOffset;
            outEntries[i].uniformBuffer.minBindingSize = buffer.minBindingSize;
        } else if (std::holds_alternative<BindGroupLayoutEntry::SamplerBinding>(entry.resource)) {
            outEntries[i].type = GFX_BINDING_TYPE_SAMPLER;
            const auto& sampler = std::get<BindGroupLayoutEntry::SamplerBinding>(entry.resource);
            outEntries[i].sampler.type = cppSamplerBindingTypeToCType(sampler.type);
        } else if (std::holds_alternative<BindGroupLayoutEntry::TextureBinding>(entry.resource)) {
            outEntries[i].type = GFX_BINDING_TYPE_TEXTURE;
            const auto& texture = std::get<BindGroupLayoutEntry::TextureBinding>(entry.resource);
            outEntries[i].texture.multisampled = texture.multisampled;
            outEntries[i].texture.viewDimension = cppTextureViewTypeToCType(texture.viewDimension);
        } else if (std::holds_alternative<BindGroupLayoutEntry::StorageTextureBinding>(entry.resource)) {
            outEntries[i].type = GFX_BINDING_TYPE_STORAGE_TEXTURE;
            const auto& storageTexture = std::get<BindGroupLayoutEntry::StorageTextureBinding>(entry.resource);
            outEntries[i].storageTexture.format = cppFormatToCFormat(storageTexture.format);
            outEntries[i].storageTexture.access = cppStorageTextureAccessToCType(storageTexture.access);
            outEntries[i].storageTexture.viewDimension = cppTextureViewTypeToCType(storageTexture.viewDimension);
        } else if (std::holds_alternative<BindGroupLayoutEntry::StorageBufferBinding>(entry.resource)) {
            outEntries[i].type = GFX_BINDING_TYPE_STORAGE_BUFFER;
            const auto& storageBuffer = std::get<BindGroupLayoutEntry::StorageBufferBinding>(entry.resource);
            outEntries[i].storageBuffer.access = cppStorageBufferAccessToCType(storageBuffer.access);
            outEntries[i].storageBuffer.hasDynamicOffset = storageBuffer.hasDynamicOffset;
            outEntries[i].storageBuffer.minBindingSize = storageBuffer.minBindingSize;
        }
    }

    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.entries = outEntries.data();
    outDesc.entryCount = static_cast<uint32_t>(outEntries.size());
}

void convertBindGroupDescriptor(const BindGroupDescriptor& descriptor, std::vector<GfxBindGroupEntry>& outEntries, GfxBindGroupDescriptor& outDesc)
{
    outEntries.resize(descriptor.entries.size());

    for (size_t i = 0; i < descriptor.entries.size(); ++i) {
        const auto& entry = descriptor.entries[i];
        outEntries[i].binding = entry.binding;
        outEntries[i].arrayElement = entry.arrayElement;

        if (std::holds_alternative<std::shared_ptr<Buffer>>(entry.resource)) {
            outEntries[i].type = GFX_BIND_GROUP_ENTRY_TYPE_BUFFER;
            auto buffer = std::get<std::shared_ptr<Buffer>>(entry.resource);
            auto bufferImpl = std::dynamic_pointer_cast<BufferImpl>(buffer);
            if (bufferImpl) {
                outEntries[i].resource.buffer.buffer = bufferImpl->getHandle();
                outEntries[i].resource.buffer.offset = entry.offset;
                outEntries[i].resource.buffer.size = entry.size;
            }
        } else if (std::holds_alternative<std::shared_ptr<Sampler>>(entry.resource)) {
            outEntries[i].type = GFX_BIND_GROUP_ENTRY_TYPE_SAMPLER;
            auto sampler = std::get<std::shared_ptr<Sampler>>(entry.resource);
            auto samplerImpl = std::dynamic_pointer_cast<SamplerImpl>(sampler);
            if (samplerImpl) {
                outEntries[i].resource.sampler = samplerImpl->getHandle();
            }
        } else if (std::holds_alternative<std::shared_ptr<TextureView>>(entry.resource)) {
            outEntries[i].type = GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW;
            auto textureView = std::get<std::shared_ptr<TextureView>>(entry.resource);
            auto textureViewImpl = std::dynamic_pointer_cast<TextureViewImpl>(textureView);
            if (textureViewImpl) {
                outEntries[i].resource.textureView = textureViewImpl->getHandle();
            }
        }
    }

    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.entries = outEntries.data();
    outDesc.entryCount = static_cast<uint32_t>(outEntries.size());
}

void convertRenderPassDescriptor(const RenderPassCreateDescriptor& descriptor, std::vector<GfxRenderPassColorAttachment>& outColorAttachments, std::vector<GfxRenderPassColorAttachmentTarget>& outColorTargets, std::vector<GfxRenderPassColorAttachmentTarget>& outColorResolveTargets, GfxRenderPassDepthStencilAttachment& outDepthStencilAttachment, GfxRenderPassDepthStencilAttachmentTarget& outDepthTarget, GfxRenderPassDepthStencilAttachmentTarget& outDepthResolveTarget, GfxRenderPassMultiviewDescriptor& outMultiviewDescriptor, std::vector<uint32_t>& outCorrelationMasks, GfxRenderPassDescriptor& outDesc)
{
    outColorAttachments.clear();
    outColorTargets.clear();
    outColorResolveTargets.clear();
    outCorrelationMasks.clear();

    // Convert color attachments
    for (const auto& attachment : descriptor.colorAttachments) {
        GfxRenderPassColorAttachment cAttachment = {};

        GfxRenderPassColorAttachmentTarget cTarget = {};
        cTarget.format = cppFormatToCFormat(attachment.target.format);
        cTarget.sampleCount = cppSampleCountToCCount(attachment.target.sampleCount);
        cTarget.ops = cppLoadStoreOpsToCLoadStoreOps(attachment.target.ops);
        cTarget.finalLayout = cppLayoutToCLayout(attachment.target.finalLayout);
        outColorTargets.push_back(cTarget);
        cAttachment.target = outColorTargets.back();

        if (attachment.resolveTarget.has_value()) {
            GfxRenderPassColorAttachmentTarget cResolveTarget = {};
            cResolveTarget.format = cppFormatToCFormat(attachment.resolveTarget->format);
            cResolveTarget.sampleCount = cppSampleCountToCCount(attachment.resolveTarget->sampleCount);
            cResolveTarget.ops = cppLoadStoreOpsToCLoadStoreOps(attachment.resolveTarget->ops);
            cResolveTarget.finalLayout = cppLayoutToCLayout(attachment.resolveTarget->finalLayout);
            outColorResolveTargets.push_back(cResolveTarget);
            cAttachment.resolveTarget = &outColorResolveTargets.back();
        } else {
            cAttachment.resolveTarget = nullptr;
        }

        outColorAttachments.push_back(cAttachment);
    }

    // Convert depth/stencil attachment if present
    outDepthStencilAttachment = {};
    outDepthTarget = {};
    outDepthResolveTarget = {};
    const GfxRenderPassDepthStencilAttachment* cDepthStencilPtr = nullptr;

    if (descriptor.depthStencilAttachment.has_value()) {
        outDepthTarget.format = cppFormatToCFormat(descriptor.depthStencilAttachment->target.format);
        outDepthTarget.sampleCount = cppSampleCountToCCount(descriptor.depthStencilAttachment->target.sampleCount);
        outDepthTarget.depthOps = cppLoadStoreOpsToCLoadStoreOps(descriptor.depthStencilAttachment->target.depthOps);
        outDepthTarget.stencilOps = cppLoadStoreOpsToCLoadStoreOps(descriptor.depthStencilAttachment->target.stencilOps);
        outDepthTarget.finalLayout = cppLayoutToCLayout(descriptor.depthStencilAttachment->target.finalLayout);
        outDepthStencilAttachment.target = outDepthTarget;

        if (descriptor.depthStencilAttachment->resolveTarget.has_value()) {
            outDepthResolveTarget.format = cppFormatToCFormat(descriptor.depthStencilAttachment->resolveTarget->format);
            outDepthResolveTarget.sampleCount = cppSampleCountToCCount(descriptor.depthStencilAttachment->resolveTarget->sampleCount);
            outDepthResolveTarget.depthOps = cppLoadStoreOpsToCLoadStoreOps(descriptor.depthStencilAttachment->resolveTarget->depthOps);
            outDepthResolveTarget.stencilOps = cppLoadStoreOpsToCLoadStoreOps(descriptor.depthStencilAttachment->resolveTarget->stencilOps);
            outDepthResolveTarget.finalLayout = cppLayoutToCLayout(descriptor.depthStencilAttachment->resolveTarget->finalLayout);
            outDepthStencilAttachment.resolveTarget = &outDepthResolveTarget;
        } else {
            outDepthStencilAttachment.resolveTarget = nullptr;
        }

        cDepthStencilPtr = &outDepthStencilAttachment;
    }

    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR;
    outDesc.pNext = nullptr;
    outDesc.label = descriptor.label.c_str();
    outDesc.colorAttachments = outColorAttachments.empty() ? nullptr : outColorAttachments.data();
    outDesc.colorAttachmentCount = static_cast<uint32_t>(outColorAttachments.size());
    outDesc.depthStencilAttachment = cDepthStencilPtr;

    if (const auto* multiview = utils::findInChain<RenderPassMultiviewDescriptor>(descriptor.next)) {
        outMultiviewDescriptor = {};
        outMultiviewDescriptor.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR;
        outMultiviewDescriptor.pNext = nullptr;
        outMultiviewDescriptor.viewMask = multiview->viewMask;
        outCorrelationMasks = multiview->correlationMasks;
        outMultiviewDescriptor.correlationMasks = outCorrelationMasks.empty() ? nullptr : outCorrelationMasks.data();
        outMultiviewDescriptor.correlationMaskCount = static_cast<uint32_t>(outCorrelationMasks.size());
        outDesc.pNext = &outMultiviewDescriptor;
    }
}

void convertRenderPassBeginDescriptor(const RenderPassBeginDescriptor& descriptor, GfxRenderPass renderPassHandle, GfxFramebuffer framebufferHandle, std::vector<GfxColor>& outClearValues, GfxRenderPassBeginDescriptor& outDesc)
{
    outClearValues.clear();
    outClearValues.reserve(descriptor.colorClearValues.size());
    for (const auto& color : descriptor.colorClearValues) {
        outClearValues.push_back({ color.r, color.g, color.b, color.a });
    }

    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = nullptr;
    outDesc.renderPass = renderPassHandle;
    outDesc.framebuffer = framebufferHandle;
    outDesc.colorClearValues = outClearValues.empty() ? nullptr : outClearValues.data();
    outDesc.colorClearValueCount = static_cast<uint32_t>(outClearValues.size());
    outDesc.depthClearValue = descriptor.depthClearValue;
    outDesc.stencilClearValue = descriptor.stencilClearValue;
    outDesc.occlusionQuerySet = nullptr;

    if (descriptor.occlusionQuerySet) {
        auto querySetImpl = std::dynamic_pointer_cast<QuerySetImpl>(descriptor.occlusionQuerySet);
        if (!querySetImpl) {
            throw std::runtime_error("Invalid query set type");
        }
        outDesc.occlusionQuerySet = querySetImpl->getHandle();
    }
}

void convertComputePassBeginDescriptor(const ComputePassBeginDescriptor& descriptor, GfxComputePassBeginDescriptor& outDesc)
{
    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_COMPUTE_PASS_BEGIN_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
}

void convertPresentDescriptor(const PresentDescriptor& descriptor, std::vector<GfxSemaphore>& outWaitSemaphores, GfxPresentDescriptor& outDescriptor)
{
    outWaitSemaphores.clear();
    outWaitSemaphores.reserve(descriptor.waitSemaphores.size());

    for (const auto& sem : descriptor.waitSemaphores) {
        outWaitSemaphores.push_back(extractNativeHandle<GfxSemaphore>(sem));
    }

    outDescriptor = {};
    outDescriptor.sType = GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR;
    outDescriptor.pNext = NULL;
    outDescriptor.waitSemaphores = outWaitSemaphores.empty() ? nullptr : outWaitSemaphores.data();
    outDescriptor.waitSemaphoreCount = static_cast<uint32_t>(outWaitSemaphores.size());
}

void convertFramebufferDescriptor(const FramebufferDescriptor& descriptor, GfxRenderPass renderPassHandle, std::vector<GfxFramebufferAttachment>& outColorAttachments, GfxFramebufferAttachment& outDepthStencilAttachment, GfxFramebufferDescriptor& outDesc)
{
    outColorAttachments.clear();

    if (!renderPassHandle) {
        throw std::runtime_error("Invalid render pass handle");
    }

    // Convert color attachments
    for (const auto& attachment : descriptor.colorAttachments) {
        GfxFramebufferAttachment cAttachment = {};

        auto viewImpl = std::dynamic_pointer_cast<TextureViewImpl>(attachment.view);
        if (!viewImpl) {
            throw std::runtime_error("Invalid texture view type");
        }
        cAttachment.view = viewImpl->getHandle();

        if (attachment.resolveTarget.has_value()) {
            auto resolveImpl = std::dynamic_pointer_cast<TextureViewImpl>(*attachment.resolveTarget);
            if (!resolveImpl) {
                throw std::runtime_error("Invalid resolve target texture view type");
            }
            cAttachment.resolveTarget = resolveImpl->getHandle();
        } else {
            cAttachment.resolveTarget = nullptr;
        }

        outColorAttachments.push_back(cAttachment);
    }

    // Convert depth/stencil attachment if present
    outDepthStencilAttachment = { nullptr, nullptr };

    if (descriptor.depthStencilAttachment.has_value()) {
        auto viewImpl = std::dynamic_pointer_cast<TextureViewImpl>(descriptor.depthStencilAttachment->view);
        if (!viewImpl) {
            throw std::runtime_error("Invalid depth/stencil texture view type");
        }
        outDepthStencilAttachment.view = viewImpl->getHandle();

        if (descriptor.depthStencilAttachment->resolveTarget.has_value()) {
            auto resolveImpl = std::dynamic_pointer_cast<TextureViewImpl>(*descriptor.depthStencilAttachment->resolveTarget);
            if (!resolveImpl) {
                throw std::runtime_error("Invalid depth/stencil resolve target texture view type");
            }
            outDepthStencilAttachment.resolveTarget = resolveImpl->getHandle();
        }
    }

    outDesc = {};
    outDesc.sType = GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR;
    outDesc.pNext = NULL;
    outDesc.label = descriptor.label.c_str();
    outDesc.renderPass = renderPassHandle;
    outDesc.colorAttachments = outColorAttachments.empty() ? nullptr : outColorAttachments.data();
    outDesc.colorAttachmentCount = static_cast<uint32_t>(outColorAttachments.size());
    outDesc.depthStencilAttachment = outDepthStencilAttachment;
    outDesc.extent = { descriptor.extent.width, descriptor.extent.height };
}

void convertConstants(const std::vector<ConstantEntry>& input, std::vector<GfxConstantEntry>& out)
{
    out.clear();
    out.reserve(input.size());

    for (const auto& constant : input) {
        GfxConstantEntry cEntry = {};
        cEntry.id = constant.id;

        std::visit([&cEntry](auto&& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, bool>) {
                cEntry.type = GFX_CONSTANT_TYPE_BOOL;
                cEntry.value.b = value;
            } else if constexpr (std::is_same_v<T, int32_t>) {
                cEntry.type = GFX_CONSTANT_TYPE_I32;
                cEntry.value.i32 = value;
            } else if constexpr (std::is_same_v<T, uint32_t>) {
                cEntry.type = GFX_CONSTANT_TYPE_U32;
                cEntry.value.u32 = value;
            } else {
                cEntry.type = GFX_CONSTANT_TYPE_F32;
                cEntry.value.f32 = value;
            }
        },
            constant.value);

        out.push_back(cEntry);
    }
}

void convertVertexState(const VertexState& input, GfxShader vertexShaderHandle, std::vector<std::vector<GfxVertexAttribute>>& outAttributesPerBuffer, std::vector<GfxVertexBufferLayout>& outVertexBuffers, std::vector<GfxConstantEntry>& outConstants, GfxVertexState& out)
{
    outAttributesPerBuffer.clear();
    outVertexBuffers.clear();
    convertConstants(input.constants, outConstants);

    for (const auto& buffer : input.buffers) {
        std::vector<GfxVertexAttribute> cAttributes;
        for (const auto& attr : buffer.attributes) {
            GfxVertexAttribute cAttr = {};
            cAttr.format = cppFormatToCFormat(attr.format);
            cAttr.offset = attr.offset;
            cAttr.shaderLocation = attr.shaderLocation;
            cAttributes.push_back(cAttr);
        }
        outAttributesPerBuffer.push_back(std::move(cAttributes));

        GfxVertexBufferLayout cBuffer = {};
        cBuffer.arrayStride = buffer.arrayStride;
        cBuffer.attributes = outAttributesPerBuffer.back().data();
        cBuffer.attributeCount = static_cast<uint32_t>(outAttributesPerBuffer.back().size());
        cBuffer.stepMode = cppVertexStepModeToCVertexStepMode(buffer.stepMode);
        outVertexBuffers.push_back(cBuffer);
    }

    out = {};
    out.module = vertexShaderHandle;
    out.entryPoint = input.entryPoint.c_str();
    out.buffers = outVertexBuffers.empty() ? nullptr : outVertexBuffers.data();
    out.bufferCount = static_cast<uint32_t>(outVertexBuffers.size());
    out.constants = outConstants.empty() ? nullptr : outConstants.data();
    out.constantCount = static_cast<uint32_t>(outConstants.size());
}

void convertFragmentState(const FragmentState& input, GfxShader fragmentShaderHandle, std::vector<GfxColorTargetState>& outColorTargets, std::vector<GfxBlendState>& outBlendStates, std::vector<GfxConstantEntry>& outConstants, GfxFragmentState& out)
{
    outColorTargets.clear();
    outBlendStates.clear();
    convertConstants(input.constants, outConstants);

    for (const auto& target : input.targets) {
        GfxColorTargetState cTarget = {};
        cTarget.format = cppFormatToCFormat(target.format);
        cTarget.writeMask = cppColorWriteMaskToCColorWriteMask(target.writeMask);

        if (target.blend.has_value()) {
            GfxBlendState cBlend = {};
            cBlend.color.operation = cppBlendOperationToCBlendOperation(target.blend->color.operation);
            cBlend.color.srcFactor = cppBlendFactorToCBlendFactor(target.blend->color.srcFactor);
            cBlend.color.dstFactor = cppBlendFactorToCBlendFactor(target.blend->color.dstFactor);
            cBlend.alpha.operation = cppBlendOperationToCBlendOperation(target.blend->alpha.operation);
            cBlend.alpha.srcFactor = cppBlendFactorToCBlendFactor(target.blend->alpha.srcFactor);
            cBlend.alpha.dstFactor = cppBlendFactorToCBlendFactor(target.blend->alpha.dstFactor);
            outBlendStates.push_back(cBlend);
            cTarget.blend = &outBlendStates.back();
        } else {
            cTarget.blend = nullptr;
        }

        outColorTargets.push_back(cTarget);
    }

    out = {};
    out.module = fragmentShaderHandle;
    out.entryPoint = input.entryPoint.c_str();
    out.targets = outColorTargets.data();
    out.targetCount = static_cast<uint32_t>(outColorTargets.size());
    out.constants = outConstants.empty() ? nullptr : outConstants.data();
    out.constantCount = static_cast<uint32_t>(outConstants.size());
}

void convertPrimitiveState(const PrimitiveState& input, GfxPrimitiveState& out)
{
    out = {};
    out.topology = cppPrimitiveTopologyToCPrimitiveTopology(input.topology);
    out.stripIndexFormat = cppIndexFormatToCIndexFormat(input.stripIndexFormat);
    out.frontFace = cppFrontFaceToCFrontFace(input.frontFace);
    out.cullMode = cppCullModeToCCullMode(input.cullMode);
    out.polygonMode = cppPolygonModeToCPolygonMode(input.polygonMode);
}

void convertDepthStencilState(const DepthStencilState& input, GfxDepthStencilState& out)
{
    out = {};
    out.format = cppFormatToCFormat(input.format);
    out.depthWriteEnabled = input.depthWriteEnabled;
    out.depthCompare = cppCompareFunctionToCCompareFunction(input.depthCompare);

    out.stencilFront.compare = cppCompareFunctionToCCompareFunction(input.stencilFront.compare);
    out.stencilFront.failOp = cppStencilOperationToCStencilOperation(input.stencilFront.failOp);
    out.stencilFront.depthFailOp = cppStencilOperationToCStencilOperation(input.stencilFront.depthFailOp);
    out.stencilFront.passOp = cppStencilOperationToCStencilOperation(input.stencilFront.passOp);

    out.stencilBack.compare = cppCompareFunctionToCCompareFunction(input.stencilBack.compare);
    out.stencilBack.failOp = cppStencilOperationToCStencilOperation(input.stencilBack.failOp);
    out.stencilBack.depthFailOp = cppStencilOperationToCStencilOperation(input.stencilBack.depthFailOp);
    out.stencilBack.passOp = cppStencilOperationToCStencilOperation(input.stencilBack.passOp);

    out.stencilReadMask = input.stencilReadMask;
    out.stencilWriteMask = input.stencilWriteMask;
    out.depthBias = input.depthBias;
    out.depthBiasSlopeScale = input.depthBiasSlopeScale;
    out.depthBiasClamp = input.depthBiasClamp;
}

void convertRenderPipelineDescriptor(const RenderPipelineDescriptor& descriptor, GfxRenderPass renderPassHandle, const GfxVertexState& vertexState, const std::optional<GfxFragmentState>& fragmentState, const GfxPrimitiveState& primitiveState, const std::optional<GfxDepthStencilState>& depthStencilState, std::vector<GfxBindGroupLayout>& outBindGroupLayouts, GfxRenderPipelineDescriptor& out)
{
    outBindGroupLayouts.clear();
    for (const auto& layout : descriptor.bindGroupLayouts) {
        auto layoutImpl = std::dynamic_pointer_cast<BindGroupLayoutImpl>(layout);
        if (layoutImpl) {
            outBindGroupLayouts.push_back(layoutImpl->getHandle());
        }
    }

    out = {};
    out.sType = GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR;
    out.pNext = NULL;
    out.label = descriptor.label.c_str();
    out.renderPass = renderPassHandle;
    out.vertex = const_cast<GfxVertexState*>(&vertexState);
    out.fragment = fragmentState.has_value() ? const_cast<GfxFragmentState*>(&(*fragmentState)) : nullptr;
    out.primitive = const_cast<GfxPrimitiveState*>(&primitiveState);
    out.depthStencil = depthStencilState.has_value() ? const_cast<GfxDepthStencilState*>(&(*depthStencilState)) : nullptr;
    out.sampleCount = cppSampleCountToCCount(descriptor.sampleCount);
    out.bindGroupLayouts = outBindGroupLayouts.empty() ? nullptr : outBindGroupLayouts.data();
    out.bindGroupLayoutCount = static_cast<uint32_t>(outBindGroupLayouts.size());
}

void convertComputeState(const ComputeState& input, GfxShader computeShaderHandle, std::vector<GfxConstantEntry>& outConstants, GfxComputeState& out)
{
    convertConstants(input.constants, outConstants);

    out = {};
    out.module = computeShaderHandle;
    out.entryPoint = input.entryPoint.c_str();
    out.constants = outConstants.empty() ? nullptr : outConstants.data();
    out.constantCount = static_cast<uint32_t>(outConstants.size());
}

void convertComputePipelineDescriptor(const ComputePipelineDescriptor& descriptor, const GfxComputeState& computeState, std::vector<GfxBindGroupLayout>& outBindGroupLayouts, GfxComputePipelineDescriptor& out)
{
    outBindGroupLayouts.clear();
    for (const auto& layout : descriptor.bindGroupLayouts) {
        auto layoutImpl = std::dynamic_pointer_cast<BindGroupLayoutImpl>(layout);
        if (layoutImpl) {
            outBindGroupLayouts.push_back(layoutImpl->getHandle());
        }
    }

    out = {};
    out.sType = GFX_STRUCTURE_TYPE_COMPUTE_PIPELINE_DESCRIPTOR;
    out.pNext = NULL;
    out.label = descriptor.label.c_str();
    out.compute = &computeState;
    out.bindGroupLayouts = outBindGroupLayouts.empty() ? nullptr : outBindGroupLayouts.data();
    out.bindGroupLayoutCount = static_cast<uint32_t>(outBindGroupLayouts.size());
}

PlatformWindowHandle cPlatformWindowHandleWin32ToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Win32;
    cppHandle.handle.win32.hinstance = cHandle.handle.win32.hinstance;
    cppHandle.handle.win32.hwnd = cHandle.handle.win32.hwnd;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleXlibToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Xlib;
    cppHandle.handle.xlib.display = cHandle.handle.xlib.display;
    cppHandle.handle.xlib.window = cHandle.handle.xlib.window;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleWaylandToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Wayland;
    cppHandle.handle.wayland.display = cHandle.handle.wayland.display;
    cppHandle.handle.wayland.surface = cHandle.handle.wayland.surface;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleXCBToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::XCB;
    cppHandle.handle.xcb.connection = cHandle.handle.xcb.connection;
    cppHandle.handle.xcb.window = cHandle.handle.xcb.window;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleMetalToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Metal;
    cppHandle.handle.metal.layer = cHandle.handle.metal.layer;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleEmscriptenToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Emscripten;
    cppHandle.handle.emscripten.canvasSelector = cHandle.handle.emscripten.canvasSelector;
    return cppHandle;
}

PlatformWindowHandle cPlatformWindowHandleAndroidToCpp(const GfxPlatformWindowHandle& cHandle)
{
    PlatformWindowHandle cppHandle = {};
    cppHandle.windowingSystem = WindowingSystem::Android;
    cppHandle.handle.android.window = cHandle.handle.android.window;
    return cppHandle;
}

} // namespace gfx
