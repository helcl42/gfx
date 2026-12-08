#ifndef GFX_BACKEND_REMOTE_CLIENT_CLIENT_H
#define GFX_BACKEND_REMOTE_CLIENT_CLIENT_H

#include "wire/Connection.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::backend::remote::client {

// A session with a server: one it connects to, or one it runs in this process
class Client {
public:
    // The server the descriptor's GfxRemoteInstanceDescriptor names, each field overridden by its environment variable.
    // Without an address, or with "loopback", it starts one in this process, on the backend GFX_REMOTE_BACKEND picks.
    // GFX_REMOTE_SYNC=1 makes every call wait for the server's result, =0 batches; in-process defaults to 1, a remote
    // server to 0
    static GfxResult connect(const GfxInstanceDescriptor* descriptor, std::unique_ptr<Client>& outClient);
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    wire::Connection& connection();

private:
    Client(std::unique_ptr<wire::Connection> connection, GfxRemoteServer server);

    std::unique_ptr<wire::Connection> m_connection;
    // The server this client started in this process; null for any other
    GfxRemoteServer m_server;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_CLIENT_H
