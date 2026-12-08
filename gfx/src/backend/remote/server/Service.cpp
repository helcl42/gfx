#include "Service.h"

#include "session/Server.h"

#include "../transport/TransportFactory.h"

#include "common/Logger.h"

#include <chrono>
#include <iterator>
#include <utility>

namespace gfx::backend::remote::server {

namespace {

    // How often the accepting thread joins the sessions whose clients left
    constexpr std::chrono::milliseconds ACCEPT_TIMEOUT{ 100 };

} // namespace

std::unique_ptr<Service> Service::start(GfxBackend backend, const std::string& address, std::string token)
{
    auto listener = transport::openListener(address);
    if (!listener) {
        common::Logger::instance().logError("remote server: cannot listen on {}", address);
        return nullptr;
    }
    common::Logger::instance().logInfo("remote server: listening on {}", address);
    return std::unique_ptr<Service>(new Service(std::move(listener), backend, std::move(token)));
}

Service::Service(std::unique_ptr<transport::IListener> listener, GfxBackend backend, std::string token)
    : m_listener(std::move(listener))
    , m_backend(backend)
    , m_token(std::move(token))
    , m_acceptor([this] { acceptClients(); })
{
}

Service::~Service()
{
    m_stopping = true;
    m_listener->wake();
    m_acceptor.join();
    {
        std::scoped_lock lock(m_mutex);
        for (Session& session : m_sessions) {
            if (session.transport) {
                session.transport->close();
            }
        }
    }
    for (Session& session : m_sessions) {
        session.thread.join();
    }
}

void Service::acceptClients()
{
    while (!m_stopping) {
        if (auto stream = m_listener->accept(ACCEPT_TIMEOUT)) {
            common::Logger::instance().logInfo("remote server: a client connected");
            startSession(std::move(stream));
        }
        reapSessions();
    }
}

void Service::startSession(std::unique_ptr<transport::ITransport> stream)
{
    std::scoped_lock lock(m_mutex);
    Session& session = m_sessions.emplace_back(Session{ {}, stream.get(), false });
    session.thread = std::thread([this, &session, stream = std::move(stream)]() mutable {
        session::Server server(std::move(stream), m_backend, m_token);
        server.run();
        common::Logger::instance().logInfo("remote server: a client disconnected");
        std::scoped_lock lock(m_mutex);
        session.transport = nullptr;
        session.ended = true;
    });
}

void Service::reapSessions()
{
    std::list<Session> ended;
    {
        std::scoped_lock lock(m_mutex);
        for (auto session = m_sessions.begin(); session != m_sessions.end();) {
            const auto next = std::next(session);
            if (session->ended) {
                ended.splice(ended.end(), m_sessions, session);
            }
            session = next;
        }
    }
    for (Session& session : ended) {
        session.thread.join();
    }
}

} // namespace gfx::backend::remote::server
