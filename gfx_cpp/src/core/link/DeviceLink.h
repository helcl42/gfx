#ifndef GFX_CPP_DEVICE_LINK_H
#define GFX_CPP_DEVICE_LINK_H

#include <gfx_cpp/gfx.hpp>

#include <gfx/gfx.h>

namespace gfx {

class DeviceLinkImpl : public DeviceLink {
public:
    explicit DeviceLinkImpl(GfxDeviceLink h);
    ~DeviceLinkImpl() override;

    Result transfer(const DeviceLinkTransferDescriptor& descriptor = {}) override;

private:
    GfxDeviceLink m_handle;
};

} // namespace gfx

#endif // GFX_CPP_DEVICE_LINK_H
