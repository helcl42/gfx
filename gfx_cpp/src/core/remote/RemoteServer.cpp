#include "RemoteServer.h"

namespace gfx {

RemoteServerImpl::RemoteServerImpl(GfxRemoteServer h)
    : m_handle(h)
{
}

RemoteServerImpl::~RemoteServerImpl()
{
    if (m_handle) {
        gfxRemoteServerDestroy(m_handle);
    }
}

} // namespace gfx
