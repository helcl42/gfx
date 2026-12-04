#include "link/Staging.h"

#include "util/Utils.h"

#include <vector>

namespace gfx::link {

uint64_t stagingSize(uint64_t size)
{
    return gfx::util::alignUp(size, 4);
}

GfxResult createStaging(GfxDevice device, uint64_t size, GfxBufferUsageFlags usage, GfxMemoryPropertyFlags memoryProperties, GfxBuffer& outBuffer)
{
    GfxBufferDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    descriptor.label = "device link staging";
    descriptor.size = stagingSize(size);
    descriptor.usage = usage;
    descriptor.memoryProperties = memoryProperties;
    return gfxDeviceCreateBuffer(device, &descriptor, &outBuffer);
}

GfxResult createEncoder(const Side& side, GfxCommandEncoder& outEncoder)
{
    GfxCommandEncoderDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    descriptor.label = "device link";
    descriptor.queue = side.queue;
    return gfxDeviceCreateCommandEncoder(side.device, &descriptor, &outEncoder);
}

GfxResult createFence(GfxDevice device, GfxFence& outFence)
{
    GfxFenceDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    return gfxDeviceCreateFence(device, &descriptor, &outFence);
}

GfxResult submit(GfxQueue queue, GfxCommandEncoder encoder, const Semaphores& waits, const Semaphores& signals, GfxFence fence)
{
    const std::vector<GfxPipelineStageFlags> waitStages(waits.count, GFX_PIPELINE_STAGE_TRANSFER);
    GfxSubmitDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    descriptor.commandEncoders = encoder ? &encoder : nullptr;
    descriptor.commandEncoderCount = encoder ? 1u : 0u;
    descriptor.waitSemaphores = waits.semaphores;
    descriptor.waitValues = waits.values;
    descriptor.waitStages = waitStages.data();
    descriptor.waitSemaphoreCount = waits.count;
    descriptor.signalSemaphores = signals.semaphores;
    descriptor.signalValues = signals.values;
    descriptor.signalSemaphoreCount = signals.count;
    descriptor.signalFence = fence;
    return gfxQueueSubmit(queue, &descriptor);
}

GfxResult waitAndReset(GfxFence fence)
{
    const GfxResult result = gfxFenceWait(fence, GFX_TIMEOUT_INFINITE);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return gfxFenceReset(fence);
}

} // namespace gfx::link
