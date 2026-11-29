#ifndef GFX_BACKEND_REMOTE_COMPONENT_SYNC_COMPONENT_H
#define GFX_BACKEND_REMOTE_COMPONENT_SYNC_COMPONENT_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::backend::remote::component {

class SyncComponent {
public:
    // Fence functions
    GfxResult deviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence) const;
    GfxResult fenceDestroy(GfxFence fence) const;
    GfxResult fenceGetStatus(GfxFence fence, bool* isSignaled) const;
    GfxResult fenceWait(GfxFence fence, uint64_t timeoutNs) const;
    GfxResult fenceReset(GfxFence fence) const;

    // Semaphore functions
    GfxResult deviceCreateSemaphore(GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore) const;
    GfxResult semaphoreDestroy(GfxSemaphore semaphore) const;
    GfxResult semaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType) const;
    GfxResult semaphoreSignal(GfxSemaphore semaphore, uint64_t value) const;
    GfxResult semaphoreWait(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs) const;
    GfxResult semaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue) const;

    // Helper functions
    GfxAccessFlags getAccessFlagsForLayout(GfxDevice device, GfxTextureLayout layout) const;

private:
    Facts m_facts;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_COMPONENT_SYNC_COMPONENT_H
