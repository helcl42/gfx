#include "SyncComponent.h"

#include "backend/remote/client/Calls.h"

namespace gfx::backend::remote::component {

// Fence functions
GfxResult SyncComponent::deviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence) const
{
    return client::create(protocol::Command::DeviceCreateFence, device, descriptor, outFence);
}

GfxResult SyncComponent::fenceDestroy(GfxFence fence) const
{
    return client::destroy(protocol::Command::FenceDestroy, fence);
}

GfxResult SyncComponent::fenceGetStatus(GfxFence fence, bool* isSignaled) const
{
    return client::query(protocol::Command::FenceGetStatus, fence, isSignaled);
}

GfxResult SyncComponent::fenceWait(GfxFence fence, uint64_t timeoutNs) const
{
    return client::call(protocol::Command::FenceWait, fence, timeoutNs);
}

GfxResult SyncComponent::fenceReset(GfxFence fence) const
{
    return client::send(protocol::Command::FenceReset, fence);
}

// Semaphore functions
GfxResult SyncComponent::deviceCreateSemaphore(GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore) const
{
    const GfxResult result = client::create<client::Semaphore>(protocol::Command::DeviceCreateSemaphore, device, descriptor, outSemaphore);
    if (result == GFX_RESULT_SUCCESS && descriptor) {
        client::toObject<client::Semaphore>(*outSemaphore)->type = descriptor->type;
    }
    return result;
}

GfxResult SyncComponent::semaphoreDestroy(GfxSemaphore semaphore) const
{
    return client::destroy(protocol::Command::SemaphoreDestroy, semaphore);
}

GfxResult SyncComponent::semaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType) const
{
    *outType = client::toObject<client::Semaphore>(semaphore)->type;
    return GFX_RESULT_SUCCESS;
}

GfxResult SyncComponent::semaphoreSignal(GfxSemaphore semaphore, uint64_t value) const
{
    return client::send(protocol::Command::SemaphoreSignal, semaphore, value);
}

GfxResult SyncComponent::semaphoreWait(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs) const
{
    return client::call(protocol::Command::SemaphoreWait, semaphore, value, timeoutNs);
}

GfxResult SyncComponent::semaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue) const
{
    return client::query(protocol::Command::SemaphoreGetValue, semaphore, outValue);
}

// Helper functions
GfxAccessFlags SyncComponent::getAccessFlagsForLayout(GfxDevice device, GfxTextureLayout layout) const
{
    if (layout >= protocol::TEXTURE_LAYOUT_COUNT) {
        return GFX_ACCESS_NONE;
    }
    return client::toObject<client::Device>(device)->accessFlags[layout];
}

} // namespace gfx::backend::remote::component
