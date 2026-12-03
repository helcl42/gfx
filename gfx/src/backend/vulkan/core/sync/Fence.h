#ifndef GFX_VULKAN_FENCE_H
#define GFX_VULKAN_FENCE_H

#include "../CoreTypes.h"

#include <condition_variable>
#include <mutex>

namespace gfx::backend::vulkan::core {

class Device;

// Vulkan forbids using a fence while another thread submits it, so waits and status queries hold off until then
class Fence {
public:
    Fence(const Fence&) = delete;
    Fence& operator=(const Fence&) = delete;

    Fence(Device* device, const FenceCreateInfo& createInfo);
    ~Fence();

    VkFence handle() const;
    VkResult getStatus(bool* isSignaled) const;
    VkResult wait(uint64_t timeoutNs) const;
    void reset();
    // After a submit or an acquire has handed the fence to Vulkan
    void markSubmitted();

private:
    VkFence m_fence = VK_NULL_HANDLE;
    Device* m_device = nullptr;
    // Created signaled, or handed to Vulkan since the last reset
    bool m_submitted = false;
    mutable std::mutex m_mutex;
    // Notified on a submission
    mutable std::condition_variable m_changed;
};

} // namespace gfx::backend::vulkan::core

#endif // GFX_VULKAN_FENCE_H