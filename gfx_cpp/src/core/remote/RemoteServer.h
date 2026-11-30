#ifndef GFX_CPP_REMOTE_SERVER_H
#define GFX_CPP_REMOTE_SERVER_H

#include <gfx_cpp/gfx.hpp>

#include <gfx/gfx.h>

namespace gfx {

class RemoteServerImpl : public RemoteServer {
public:
    explicit RemoteServerImpl(GfxRemoteServer h);
    ~RemoteServerImpl() override;

private:
    GfxRemoteServer m_handle;
};

} // namespace gfx

#endif // GFX_CPP_REMOTE_SERVER_H
