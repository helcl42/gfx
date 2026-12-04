#include "SyncComponent.h"

#include "validator/Validations.h"

#include "../client/Calls.h"

namespace gfx::backend::remote::component {

// Fence functions
GfxResult SyncComponent::deviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateFence(device, descriptor, outFence);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create<protocol::Command::DeviceCreateFence>(device, descriptor, outFence);
}

GfxResult SyncComponent::fenceDestroy(GfxFence fence) const
{
    GfxResult validationResult = gfx::validator::validateFenceDestroy(fence);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::FenceDestroy>(fence);
}

GfxResult SyncComponent::fenceGetStatus(GfxFence fence, bool* isSignaled) const
{
    GfxResult validationResult = gfx::validator::validateFenceGetStatus(fence, isSignaled);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::FenceGetStatus>(fence, isSignaled);
}

GfxResult SyncComponent::fenceWait(GfxFence fence, uint64_t timeoutNs) const
{
    GfxResult validationResult = gfx::validator::validateFenceWait(fence);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject(fence);
    return client::call<protocol::Command::FenceWait>(object->connection, object->id, timeoutNs);
}

GfxResult SyncComponent::fenceReset(GfxFence fence) const
{
    GfxResult validationResult = gfx::validator::validateFenceReset(fence);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject(fence);
    return client::post<protocol::Command::FenceReset>(object->connection, object->id);
}

// Semaphore functions
GfxResult SyncComponent::deviceCreateSemaphore(GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateSemaphore(m_facts, device, descriptor, outSemaphore);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<protocol::Command::DeviceCreateSemaphore, client::Semaphore>(device, descriptor, outSemaphore);
    if (result == GFX_RESULT_SUCCESS && descriptor) {
        client::toObject<client::Semaphore>(*outSemaphore)->type = descriptor->type;
    }
    return result;
}

GfxResult SyncComponent::semaphoreDestroy(GfxSemaphore semaphore) const
{
    GfxResult validationResult = gfx::validator::validateSemaphoreDestroy(semaphore);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::SemaphoreDestroy>(semaphore);
}

GfxResult SyncComponent::semaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType) const
{
    GfxResult validationResult = gfx::validator::validateSemaphoreGetType(semaphore, outType);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outType = client::toObject<client::Semaphore>(semaphore)->type;
    return GFX_RESULT_SUCCESS;
}

GfxResult SyncComponent::semaphoreSignal(GfxSemaphore semaphore, uint64_t value) const
{
    GfxResult validationResult = gfx::validator::validateSemaphoreSignal(semaphore);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::post<protocol::Command::SemaphoreSignal>(semaphore, value);
}

GfxResult SyncComponent::semaphoreWait(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs) const
{
    GfxResult validationResult = gfx::validator::validateSemaphoreWait(semaphore);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject(semaphore);
    return client::call<protocol::Command::SemaphoreWait>(object->connection, object->id, value, timeoutNs);
}

GfxResult SyncComponent::semaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue) const
{
    GfxResult validationResult = gfx::validator::validateSemaphoreGetValue(semaphore, outValue);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::SemaphoreGetValue>(semaphore, outValue);
}

// Helper functions
GfxAccessFlags SyncComponent::getAccessFlagsForLayout(GfxDevice device, GfxTextureLayout layout) const
{
    if (layout >= protocol::TEXTURE_LAYOUT_COUNT) {
        return GFX_ACCESS_NONE;
    }
    return client::toObject<client::Device>(device)->traits.accessFlags[layout];
}

} // namespace gfx::backend::remote::component
