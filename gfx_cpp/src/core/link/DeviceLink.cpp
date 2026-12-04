#include "DeviceLink.h"

#include "../../converter/Conversions.h"

#include <vector>

namespace gfx {

DeviceLinkImpl::DeviceLinkImpl(GfxDeviceLink h)
    : m_handle(h)
{
}

DeviceLinkImpl::~DeviceLinkImpl()
{
    if (m_handle) {
        gfxDeviceLinkDestroy(m_handle);
    }
}

Result DeviceLinkImpl::transfer(const DeviceLinkTransferDescriptor& descriptor)
{
    std::vector<GfxSemaphore> waitSemaphores;
    std::vector<GfxSemaphore> destinationWaitSemaphores;
    std::vector<GfxSemaphore> signalSemaphores;
    GfxDeviceLinkTransferDescriptor cDescriptor{};
    GfxDeviceLinkSourceDescriptor source{};
    GfxDeviceLinkDestinationDescriptor destination{};
    convertDeviceLinkTransferDescriptor(descriptor, cDescriptor, waitSemaphores, destinationWaitSemaphores, signalSemaphores, source, destination);
    return cResultToCppResult(gfxDeviceLinkTransfer(m_handle, &cDescriptor));
}

} // namespace gfx
