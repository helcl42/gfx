#ifndef GFX_BACKEND_REMOTE_CLIENT_CLIENT_H
#define GFX_BACKEND_REMOTE_CLIENT_CLIENT_H

#include "Connection.h"

#include <gfx/gfx.h>

#include <memory>
#include <thread>

namespace gfx::backend::remote::client {

// A session with a server: one it connects to, or one it runs in this process
class Client {
public:
    // The server the descriptor's GfxRemoteInstanceDescriptor names, each field overridden by its environment variable.
    // Without an address, or with "loopback", the server runs in this process on the backend GFX_REMOTE_BACKEND picks.
    // GFX_REMOTE_SYNC=1 makes every call wait for the server's result, =0 batches; in-process defaults to 1, a remote
    // server to 0
    static GfxResult connect(const GfxInstanceDescriptor* descriptor, std::unique_ptr<Client>& outClient);
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    Connection& connection();

private:
    Client(std::unique_ptr<Connection> connection, std::thread server);

    std::unique_ptr<Connection> m_connection;
    // Serves the other end in this process; empty for a remote server
    std::thread m_server;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_CLIENT_H
