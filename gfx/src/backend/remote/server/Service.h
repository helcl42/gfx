#ifndef GFX_BACKEND_REMOTE_SERVER_SERVICE_H
#define GFX_BACKEND_REMOTE_SERVER_SERVICE_H

#include "../transport/IListener.h"
#include "../transport/ITransport.h"

#include <gfx/gfx.h>

#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace gfx::backend::remote::server {

// Serves each client that connects to an address on its own thread, until destroyed
class Service {
public:
    // Null when it cannot listen at address; token is the one clients must present, empty takes any client
    static std::unique_ptr<Service> start(GfxBackend backend, const std::string& address, std::string token);

    // Stops listening and ends every client's session, waiting for each
    ~Service();

    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;

private:
    struct Session {
        std::thread thread;
        // Closed to end the session; null once the session is done with it
        transport::ITransport* transport;
        bool ended;
    };

    Service(std::unique_ptr<transport::IListener> listener, GfxBackend backend, std::string token);

    void acceptClients();
    void startSession(std::unique_ptr<transport::ITransport> stream);
    // Joins the sessions whose clients left
    void reapSessions();

    const std::unique_ptr<transport::IListener> m_listener;
    const GfxBackend m_backend;
    const std::string m_token;
    std::atomic<bool> m_stopping{};
    // Guards the sessions' transport and ended
    std::mutex m_mutex;
    std::list<Session> m_sessions;
    // Last, so it starts once the rest is ready
    std::thread m_acceptor;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_SERVICE_H
