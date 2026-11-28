#include "CommandEncoder.h"

#include "../resource/Buffer.h"
#include "../resource/Texture.h"
#include "../system/Device.h"
#include "../system/Queue.h"
#include "../util/Utils.h"

#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace gfx::backend::vulkan::core {

namespace {

    VkCommandPool createCommandPool(VkDevice device, uint32_t queueFamilyIndex)
    {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamilyIndex;

        VkCommandPool pool = VK_NULL_HANDLE;
        VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &pool);
        if (result != VK_SUCCESS) {
            throw std::runtime_error("Failed to create command pool");
        }
        return pool;
    }

    void destroyCommandPool(VkDevice device, VkCommandPool& pool)
    {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device, pool, nullptr);
            pool = VK_NULL_HANDLE;
        }
    }

    VkCommandBuffer allocateCommandBuffer(VkDevice device, VkCommandPool pool, VkCommandBufferLevel level)
    {
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = pool;
        allocInfo.level = level;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer buffer = VK_NULL_HANDLE;
        VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &buffer);
        if (result != VK_SUCCESS) {
            destroyCommandPool(device, pool);
            throw std::runtime_error("Failed to allocate command buffer");
        }
        return buffer;
    }

    struct CopyLevelRegion {
        VkOffset3D origin;
        VkExtent3D extent;
    };

    // One level copies the given region; several copy whole levels (extent.depth stays the layer count)
    CopyLevelRegion getCopyLevelRegion(const Texture* texture, VkOffset3D origin, VkExtent3D extent, uint32_t mipLevel, uint32_t mipLevelCount)
    {
        if (mipLevelCount == 1) {
            return { origin, extent };
        }
        const VkExtent3D size = texture->getSize();
        const bool is3D = texture->getImageType() == VK_IMAGE_TYPE_3D;
        return {
            { 0, 0, 0 },
            { std::max(size.width >> mipLevel, 1u), std::max(size.height >> mipLevel, 1u), is3D ? std::max(size.depth >> mipLevel, 1u) : extent.depth },
        };
    }

    // One copy per level, the levels one after another in the buffer; bytesPerRow = 0 takes the smallest
    // stride that holds the packed row and is a multiple of both 256 and the texel size
    std::vector<VkBufferImageCopy> getBufferImageCopies(const Texture* texture, uint64_t bufferOffset, VkOffset3D origin, VkExtent3D extent, uint32_t mipLevel, uint32_t mipLevelCount, uint32_t arrayLayer, uint32_t bytesPerRow, uint32_t rowsPerImage, VkImageAspectFlags aspectMask)
    {
        const bool is3D = texture->getImageType() == VK_IMAGE_TYPE_3D;
        const uint32_t texelSize = getAspectTexelSize(texture->getFormat(), aspectMask); // block size for compressed formats
        uint32_t blockWidth = 1;
        uint32_t blockHeight = 1;
        getVkFormatBlockDimensions(texture->getFormat(), &blockWidth, &blockHeight);
        const uint32_t rowAlignment = texelSize == 0 ? 256 : std::lcm(256u, texelSize);

        std::vector<VkBufferImageCopy> copies(mipLevelCount);
        for (uint32_t level = 0; level < mipLevelCount; ++level) {
            const CopyLevelRegion region = getCopyLevelRegion(texture, origin, extent, mipLevel + level, mipLevelCount);
            const uint32_t packedBytesPerRow = ((region.extent.width + blockWidth - 1) / blockWidth) * texelSize;
            const uint32_t rowPitch = bytesPerRow != 0 ? bytesPerRow : (packedBytesPerRow + rowAlignment - 1) / rowAlignment * rowAlignment;

            VkBufferImageCopy& copy = copies[level];
            copy.bufferOffset = bufferOffset;
            // bufferRowLength is in texels: blocks per row (bytesPerRow / blockBytes) x texels per block
            copy.bufferRowLength = texelSize == 0 ? 0 : (rowPitch / texelSize) * blockWidth;
            copy.bufferImageHeight = rowsPerImage;
            copy.imageSubresource.aspectMask = aspectMask;
            copy.imageSubresource.mipLevel = mipLevel + level;
            copy.imageSubresource.baseArrayLayer = is3D ? 0 : arrayLayer;
            copy.imageSubresource.layerCount = is3D ? 1 : region.extent.depth;
            copy.imageOffset = { region.origin.x, region.origin.y, is3D ? region.origin.z : 0 };
            copy.imageExtent = { region.extent.width, region.extent.height, is3D ? region.extent.depth : 1 };

            const uint32_t rowCount = (region.extent.height + blockHeight - 1) / blockHeight;
            bufferOffset += uint64_t{ rowPitch } * rowCount * region.extent.depth;
        }
        return copies;
    }

} // anonymous namespace

CommandEncoder::CommandEncoder(Device* device, uint32_t queueFamily)
    : m_device(device)
    , m_queueFamily(queueFamily)
    , m_commandPool(createCommandPool(device->handle(), queueFamily))
    , m_commandBuffer(allocateCommandBuffer(device->handle(), m_commandPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY))
{
}

// A bundle only records commands for replay, so it needs no Vulkan command buffer
CommandEncoder::CommandEncoder(Device* device)
    : m_device(device)
    , m_isBundleEncoder(true)
{
}

CommandEncoder::~CommandEncoder()
{
    destroyCommandPool(m_device->handle(), m_commandPool);
}

VkCommandBuffer CommandEncoder::handle() const
{
    return m_commandBuffer;
}

VkDevice CommandEncoder::device() const
{
    return m_device->handle();
}

Device* CommandEncoder::getDevice() const
{
    return m_device;
}

uint32_t CommandEncoder::queueFamily() const
{
    return m_queueFamily;
}

bool CommandEncoder::isBundleEncoder() const
{
    return m_isBundleEncoder;
}

void CommandEncoder::begin()
{
    if (!m_isRecording) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        vkBeginCommandBuffer(m_commandBuffer, &beginInfo);
        m_isRecording = true;
    }
}

void CommandEncoder::beginBundle()
{
    m_bundleCommands.clear();
}

void CommandEncoder::end()
{
    if (m_isRecording) {
        vkEndCommandBuffer(m_commandBuffer);
        m_isRecording = false;
    }
}

void CommandEncoder::reset()
{
    if (m_isBundleEncoder) {
        beginBundle();
        return;
    }

    // Reset the command pool (this implicitly resets all command buffers)
    vkResetCommandPool(m_device->handle(), m_commandPool, 0);

    // Mark as not recording since the command buffer was reset
    m_isRecording = false;

    // Begin recording again
    begin();
}

void CommandEncoder::recordBundleCommand(std::function<void(VkCommandBuffer)> command)
{
    m_bundleCommands.push_back(std::move(command));
}

void CommandEncoder::replayBundle(VkCommandBuffer commandBuffer) const
{
    for (const auto& command : m_bundleCommands) {
        command(commandBuffer);
    }
}

void CommandEncoder::pipelineBarrier(const MemoryBarrier* memoryBarriers, uint32_t memoryBarrierCount, const BufferBarrier* bufferBarriers, uint32_t bufferBarrierCount, const TextureBarrier* textureBarriers, uint32_t textureBarrierCount)
{
    if (memoryBarrierCount == 0 && bufferBarrierCount == 0 && textureBarrierCount == 0) {
        return;
    }

    std::vector<VkMemoryBarrier> memBarriers;
    memBarriers.reserve(memoryBarrierCount);

    std::vector<VkBufferMemoryBarrier> bufferMemoryBarriers;
    bufferMemoryBarriers.reserve(bufferBarrierCount);

    std::vector<VkImageMemoryBarrier> imageBarriers;
    imageBarriers.reserve(textureBarrierCount);

    // Combine pipeline stages from all barriers
    VkPipelineStageFlags srcStage = 0;
    VkPipelineStageFlags dstStage = 0;

    // Process memory barriers
    for (uint32_t i = 0; i < memoryBarrierCount; ++i) {
        const auto& barrier = memoryBarriers[i];

        VkMemoryBarrier vkBarrier{};
        vkBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        vkBarrier.srcAccessMask = barrier.srcAccessMask;
        vkBarrier.dstAccessMask = barrier.dstAccessMask;

        memBarriers.push_back(vkBarrier);

        srcStage |= barrier.srcStageMask;
        dstStage |= barrier.dstStageMask;
    }

    // Process buffer barriers
    for (uint32_t i = 0; i < bufferBarrierCount; ++i) {
        const auto& barrier = bufferBarriers[i];

        const bool bufferQfot = barrier.srcQueueFamilyIndex != barrier.dstQueueFamilyIndex
            && barrier.srcQueueFamilyIndex != VK_QUEUE_FAMILY_IGNORED
            && barrier.dstQueueFamilyIndex != VK_QUEUE_FAMILY_IGNORED;

        VkBufferMemoryBarrier vkBarrier{};
        vkBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        vkBarrier.buffer = barrier.buffer->handle();
        vkBarrier.offset = barrier.offset;
        vkBarrier.size = barrier.size;
        vkBarrier.srcAccessMask = barrier.srcAccessMask;
        vkBarrier.dstAccessMask = barrier.dstAccessMask;
        vkBarrier.srcQueueFamilyIndex = bufferQfot ? barrier.srcQueueFamilyIndex : VK_QUEUE_FAMILY_IGNORED;
        vkBarrier.dstQueueFamilyIndex = bufferQfot ? barrier.dstQueueFamilyIndex : VK_QUEUE_FAMILY_IGNORED;

        bufferMemoryBarriers.push_back(vkBarrier);

        srcStage |= barrier.srcStageMask;
        dstStage |= barrier.dstStageMask;
    }

    // Process texture barriers
    for (uint32_t i = 0; i < textureBarrierCount; ++i) {
        const auto& barrier = textureBarriers[i];

        VkImageMemoryBarrier vkBarrier{};
        vkBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        vkBarrier.image = barrier.texture->handle();
        vkBarrier.subresourceRange.aspectMask = getImageAspectMask(barrier.texture->getFormat());
        vkBarrier.subresourceRange.baseMipLevel = barrier.baseMipLevel;
        vkBarrier.subresourceRange.levelCount = barrier.mipLevelCount;
        vkBarrier.subresourceRange.baseArrayLayer = barrier.baseArrayLayer;
        vkBarrier.subresourceRange.layerCount = barrier.arrayLayerCount;

        vkBarrier.oldLayout = barrier.oldLayout;
        vkBarrier.newLayout = barrier.newLayout;
        vkBarrier.srcAccessMask = barrier.srcAccessMask;
        vkBarrier.dstAccessMask = barrier.dstAccessMask;

        // Ownership transfer only when BOTH indices name concrete families and differ (see buffer barrier).
        const bool imageQfot = barrier.srcQueueFamilyIndex != barrier.dstQueueFamilyIndex
            && barrier.srcQueueFamilyIndex != VK_QUEUE_FAMILY_IGNORED
            && barrier.dstQueueFamilyIndex != VK_QUEUE_FAMILY_IGNORED;
        vkBarrier.srcQueueFamilyIndex = imageQfot ? barrier.srcQueueFamilyIndex : VK_QUEUE_FAMILY_IGNORED;
        vkBarrier.dstQueueFamilyIndex = imageQfot ? barrier.dstQueueFamilyIndex : VK_QUEUE_FAMILY_IGNORED;

        imageBarriers.push_back(vkBarrier);

        srcStage |= barrier.srcStageMask;
        dstStage |= barrier.dstStageMask;

        // Update tracked layout
        barrier.texture->setLayout(barrier.newLayout);
    }

    // Without synchronization2 a NONE stage must be given as the start or the end of the pipeline
    if (srcStage == 0) {
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    }
    if (dstStage == 0) {
        dstStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    }

    vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, static_cast<uint32_t>(memBarriers.size()), memBarriers.empty() ? nullptr : memBarriers.data(), static_cast<uint32_t>(bufferMemoryBarriers.size()), bufferMemoryBarriers.empty() ? nullptr : bufferMemoryBarriers.data(), static_cast<uint32_t>(imageBarriers.size()), imageBarriers.empty() ? nullptr : imageBarriers.data());
}

void CommandEncoder::copyBufferToBuffer(Buffer* source, uint64_t sourceOffset, Buffer* destination, uint64_t destinationOffset, uint64_t size)
{
    VkBufferCopy copyRegion{};
    copyRegion.srcOffset = sourceOffset;
    copyRegion.dstOffset = destinationOffset;
    // vkCmdCopyBuffer has no whole-size sentinel, so resolve GFX_WHOLE_SIZE to the rest of the source.
    copyRegion.size = (size == VK_WHOLE_SIZE) ? (source->getInfo().size - sourceOffset) : size;

    vkCmdCopyBuffer(m_commandBuffer, source->handle(), destination->handle(), 1, &copyRegion);
}

void CommandEncoder::copyBufferToTexture(Buffer* source, uint64_t sourceOffset, Texture* destination, VkOffset3D origin, VkExtent3D extent, uint32_t mipLevel, uint32_t mipLevelCount, uint32_t arrayLayer, uint32_t bytesPerRow, uint32_t rowsPerImage, VkImageAspectFlags aspectMask, VkImageLayout finalLayout)
{
    // For 3D textures extent.depth is the number of depth slices; for 1D/2D textures
    // it is the number of array layers to copy starting at arrayLayer
    const uint32_t layerCount = destination->getImageType() == VK_IMAGE_TYPE_3D ? 1 : extent.depth;

    // A full-subresource copy overwrites all prior contents, so transition from UNDEFINED — always valid,
    // and correct per array layer (the single tracked layout is wrong for individually-filled layers).
    // Partial copies must preserve untouched texels, so they keep using the tracked layout.
    // Several levels are copied whole, so the first level decides for all of them.
    if (destination->isFullSubresource(origin, extent, mipLevel, aspectMask)) {
        destination->transitionLayout(this, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipLevel, mipLevelCount, arrayLayer, layerCount);
    } else {
        destination->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipLevel, mipLevelCount, arrayLayer, layerCount);
    }

    const auto copies = getBufferImageCopies(destination, sourceOffset, origin, extent, mipLevel, mipLevelCount, arrayLayer, bytesPerRow, rowsPerImage, aspectMask);
    vkCmdCopyBufferToImage(m_commandBuffer, source->handle(), destination->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(copies.size()), copies.data());

    destination->transitionLayout(this, finalLayout, mipLevel, mipLevelCount, arrayLayer, layerCount);
}

void CommandEncoder::copyTextureToBuffer(Texture* source, VkOffset3D origin, uint32_t mipLevel, uint32_t mipLevelCount, uint32_t arrayLayer, Buffer* destination, uint64_t destinationOffset, VkExtent3D extent, uint32_t bytesPerRow, uint32_t rowsPerImage, VkImageAspectFlags aspectMask, VkImageLayout finalLayout)
{
    // For 3D textures extent.depth is the number of depth slices; for 1D/2D textures
    // it is the number of array layers to copy starting at arrayLayer
    const uint32_t layerCount = source->getImageType() == VK_IMAGE_TYPE_3D ? 1 : extent.depth;

    source->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mipLevel, mipLevelCount, arrayLayer, layerCount);

    const auto copies = getBufferImageCopies(source, destinationOffset, origin, extent, mipLevel, mipLevelCount, arrayLayer, bytesPerRow, rowsPerImage, aspectMask);
    vkCmdCopyImageToBuffer(m_commandBuffer, source->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination->handle(), static_cast<uint32_t>(copies.size()), copies.data());

    source->transitionLayout(this, finalLayout, mipLevel, mipLevelCount, arrayLayer, layerCount);
}

void CommandEncoder::copyTextureToTexture(Texture* source, VkOffset3D sourceOrigin, uint32_t sourceMipLevel, uint32_t sourceArrayLayer, VkImageLayout srcFinalLayout, Texture* destination, VkOffset3D destinationOrigin, uint32_t destinationMipLevel, uint32_t destinationArrayLayer, VkImageLayout dstFinalLayout, VkExtent3D extent, uint32_t mipLevelCount)
{
    const bool is3D = source->getImageType() == VK_IMAGE_TYPE_3D;
    const uint32_t layerCount = is3D ? 1 : extent.depth;

    source->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sourceMipLevel, mipLevelCount, sourceArrayLayer, layerCount);
    destination->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, destinationMipLevel, mipLevelCount, destinationArrayLayer, layerCount);

    std::vector<VkImageCopy> copies(mipLevelCount);
    for (uint32_t level = 0; level < mipLevelCount; ++level) {
        const CopyLevelRegion sourceRegion = getCopyLevelRegion(source, sourceOrigin, extent, sourceMipLevel + level, mipLevelCount);
        const CopyLevelRegion destinationRegion = getCopyLevelRegion(destination, destinationOrigin, extent, destinationMipLevel + level, mipLevelCount);

        VkImageCopy& copy = copies[level];
        copy.srcSubresource.aspectMask = getImageAspectMask(source->getFormat());
        copy.srcSubresource.mipLevel = sourceMipLevel + level;
        copy.srcSubresource.baseArrayLayer = is3D ? 0 : sourceArrayLayer;
        copy.srcSubresource.layerCount = layerCount;
        copy.srcOffset = { sourceRegion.origin.x, sourceRegion.origin.y, is3D ? sourceRegion.origin.z : 0 };
        copy.dstSubresource.aspectMask = getImageAspectMask(destination->getFormat());
        copy.dstSubresource.mipLevel = destinationMipLevel + level;
        copy.dstSubresource.baseArrayLayer = is3D ? 0 : destinationArrayLayer;
        copy.dstSubresource.layerCount = layerCount;
        copy.dstOffset = { destinationRegion.origin.x, destinationRegion.origin.y, is3D ? destinationRegion.origin.z : 0 };
        copy.extent = { sourceRegion.extent.width, sourceRegion.extent.height, is3D ? sourceRegion.extent.depth : 1 };
    }
    vkCmdCopyImage(m_commandBuffer, source->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(copies.size()), copies.data());

    source->transitionLayout(this, srcFinalLayout, sourceMipLevel, mipLevelCount, sourceArrayLayer, layerCount);
    destination->transitionLayout(this, dstFinalLayout, destinationMipLevel, mipLevelCount, destinationArrayLayer, layerCount);
}

void CommandEncoder::blitTextureToTexture(Texture* source, VkOffset3D sourceOrigin, VkExtent3D sourceExtent, uint32_t sourceMipLevel, uint32_t sourceArrayLayer, VkImageLayout srcFinalLayout, Texture* destination, VkOffset3D destinationOrigin, VkExtent3D destinationExtent, uint32_t destinationMipLevel, uint32_t destinationArrayLayer, VkImageLayout dstFinalLayout, VkFilter filter)
{
    VkExtent3D srcSize = source->getSize();
    bool is3DTexture = (srcSize.depth > 1);

    uint32_t layerCount = is3DTexture ? 1 : sourceExtent.depth;
    uint32_t srcDepth = is3DTexture ? sourceExtent.depth : 1;
    uint32_t dstDepth = is3DTexture ? destinationExtent.depth : 1;

    // Transition images to transfer layouts
    source->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sourceMipLevel, 1, sourceArrayLayer, layerCount);
    destination->transitionLayout(this, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, destinationMipLevel, 1, destinationArrayLayer, layerCount);

    // Blit image to image with scaling and filtering
    VkImageBlit region{};
    region.srcSubresource.aspectMask = getImageAspectMask(source->getFormat());
    region.srcSubresource.mipLevel = sourceMipLevel;
    region.srcSubresource.baseArrayLayer = is3DTexture ? 0 : sourceArrayLayer;
    region.srcSubresource.layerCount = layerCount;
    region.srcOffsets[0] = { sourceOrigin.x, sourceOrigin.y, is3DTexture ? sourceOrigin.z : 0 };
    region.srcOffsets[1] = { static_cast<int32_t>(sourceOrigin.x + sourceExtent.width), static_cast<int32_t>(sourceOrigin.y + sourceExtent.height), is3DTexture ? static_cast<int32_t>(sourceOrigin.z + srcDepth) : 1 };
    region.dstSubresource.aspectMask = getImageAspectMask(destination->getFormat());
    region.dstSubresource.mipLevel = destinationMipLevel;
    region.dstSubresource.baseArrayLayer = is3DTexture ? 0 : destinationArrayLayer;
    region.dstSubresource.layerCount = layerCount;
    region.dstOffsets[0] = { destinationOrigin.x, destinationOrigin.y, is3DTexture ? destinationOrigin.z : 0 };
    region.dstOffsets[1] = { static_cast<int32_t>(destinationOrigin.x + destinationExtent.width), static_cast<int32_t>(destinationOrigin.y + destinationExtent.height), is3DTexture ? static_cast<int32_t>(destinationOrigin.z + dstDepth) : 1 };

    vkCmdBlitImage(m_commandBuffer, source->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, filter);

    // Transition images to final layouts
    source->transitionLayout(this, srcFinalLayout, sourceMipLevel, 1, sourceArrayLayer, layerCount);
    destination->transitionLayout(this, dstFinalLayout, destinationMipLevel, 1, destinationArrayLayer, layerCount);
}

void CommandEncoder::writeTimestamp(VkQueryPool queryPool, uint32_t queryIndex)
{
    vkCmdWriteTimestamp(m_commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, queryIndex);
}

void CommandEncoder::resetQuerySet(VkQueryPool queryPool, uint32_t firstQuery, uint32_t queryCount)
{
    vkCmdResetQueryPool(m_commandBuffer, queryPool, firstQuery, queryCount);
}

void CommandEncoder::resolveQuerySet(VkQueryPool queryPool, uint32_t firstQuery, uint32_t queryCount, VkBuffer buffer, uint64_t destinationOffset)
{
    // Make the queries' results available to the copy via an explicit execution dependency rather than
    // VK_QUERY_RESULT_WAIT_BIT. Recording the copy after the query commands orders it after them but does
    // not guarantee their results are available; a waiting copy would be correct but, empirically, makes
    // MoltenVK resolve occlusion results within the render-pass scope, splitting the Metal render encoder
    // mid-pass and tripping store-action validation. This barrier runs after the render pass, so it
    // synchronizes the queries with the copy without any in-pass split.
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

    vkCmdCopyQueryPoolResults(m_commandBuffer, queryPool, firstQuery, queryCount, buffer, destinationOffset, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
}

} // namespace gfx::backend::vulkan::core