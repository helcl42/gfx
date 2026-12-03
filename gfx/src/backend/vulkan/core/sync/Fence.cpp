#include "Fence.h"

#include "../system/Device.h"

#include "common/Timeout.h"

#include <chrono>
#include <stdexcept>

namespace gfx::backend::vulkan::core {

Fence::Fence(Device* device, const FenceCreateInfo& createInfo)
    : m_device(device)
    , m_submitted(createInfo.signaled)
{
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

    // If signaled = true, create fence in signaled state
    if (createInfo.signaled) {
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    }

    VkResult result = vkCreateFence(m_device->handle(), &fenceInfo, nullptr, &m_fence);
    if (result != VK_SUCCESS) {
        throw std::runtime_error("Failed to create fence");
    }
}

Fence::~Fence()
{
    if (m_fence != VK_NULL_HANDLE) {
        vkDestroyFence(m_device->handle(), m_fence, nullptr);
    }
}

VkFence Fence::handle() const { return m_fence; }

VkResult Fence::getStatus(bool* isSignaled) const
{
    if (!isSignaled) {
        return VK_ERROR_UNKNOWN;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_submitted) {
        *isSignaled = false;
        return VK_SUCCESS;
    }
    VkResult result = vkGetFenceStatus(m_device->handle(), m_fence);
    if (result == VK_SUCCESS) {
        *isSignaled = true;
        return VK_SUCCESS;
    } else if (result == VK_NOT_READY) {
        *isSignaled = false;
        return VK_SUCCESS;
    } else {
        return result;
    }
}

VkResult Fence::wait(uint64_t timeoutNs) const
{
    const auto start = std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> lock(m_mutex);
    // Wait for the submission first, which another thread may still make
    if (!gfx::common::waitFor(m_changed, lock, timeoutNs, [this] { return m_submitted; })) {
        return VK_TIMEOUT;
    }

    // Unlock so other threads can query and wait on the fence meanwhile
    lock.unlock();
    return vkWaitForFences(m_device->handle(), 1, &m_fence, VK_TRUE, gfx::common::remainingNs(start, timeoutNs));
}

void Fence::reset()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    vkResetFences(m_device->handle(), 1, &m_fence);
    m_submitted = false;
}

void Fence::markSubmitted()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_submitted = true;
    m_changed.notify_all();
}

} // namespace gfx::backend::vulkan::core