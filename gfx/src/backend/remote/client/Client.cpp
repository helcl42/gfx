#include "Client.h"

#include "common/Logger.h"
#include "util/Utils.h"

#include "../codec/Codec.h"
#include "../protocol/Handshake.h"
#include "../transport/Transport.h"
#ifdef GFX_REMOTE_SERVER
#include "../server/Server.h"
#include "../transport/Loopback.h"
#endif

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

namespace gfx::backend::remote::client {

namespace {

#ifdef GFX_REMOTE_SERVER
    GfxBackend loopbackBackend()
    {
        const char* name = std::getenv("GFX_REMOTE_BACKEND");
        return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_VULKAN;
    }
#endif

    // What an instance connects to: its GfxRemoteInstanceDescriptor, each field overridden by its environment variable
    struct Settings {
        const char* address;
        std::string token;
        codec::Encoding frameEncoding;
    };

    GfxResult readSettings(const GfxInstanceDescriptor* descriptor, Settings& settings)
    {
        const GfxRemoteInstanceDescriptor* remote = util::findRemoteInstance(descriptor);
        settings.address = remote ? remote->address : nullptr;
        if (const char* address = std::getenv("GFX_REMOTE")) {
            settings.address = address;
        }
        settings.token = remote && remote->token ? remote->token : "";
        if (const char* token = std::getenv("GFX_REMOTE_TOKEN")) {
            settings.token = token;
        }
        if (settings.token.size() > GFX_REMOTE_MAX_TOKEN_SIZE) {
            common::Logger::instance().logError("remote: the token is longer than {} bytes", GFX_REMOTE_MAX_TOKEN_SIZE);
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (const char* name = std::getenv("GFX_REMOTE_ENCODING")) {
            if (!codec::toEncoding(name, settings.frameEncoding)) {
                common::Logger::instance().logError("remote: this build has no frame encoding called {}", name);
                return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
            }
            return GFX_RESULT_SUCCESS;
        }
        const GfxImageEncoding frameEncoding = remote ? remote->frameEncoding : GFX_IMAGE_ENCODING_DEFAULT;
        if (frameEncoding < GFX_IMAGE_ENCODING_DEFAULT || frameEncoding > GFX_IMAGE_ENCODING_JPEG) {
            common::Logger::instance().logError("remote: there is no frame encoding {}", static_cast<int>(frameEncoding));
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (!codec::toEncoding(frameEncoding, settings.frameEncoding)) {
            common::Logger::instance().logError("remote: this build lacks frame encoding {}", static_cast<int>(frameEncoding));
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
        return GFX_RESULT_SUCCESS;
    }

    GfxResult greet(transport::Transport& stream, const char* serverName, const std::string& token, GfxBackend& serverBackend)
    {
        switch (protocol::greetServer(stream, token, serverBackend)) {
        case protocol::Greeting::Accepted:
            return GFX_RESULT_SUCCESS;
        case protocol::Greeting::Refused:
            common::Logger::instance().logError("remote: {} runs another protocol version or struct layout", serverName);
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        case protocol::Greeting::Unauthorized:
            common::Logger::instance().logError("remote: {} refused the token", serverName);
            return GFX_RESULT_ERROR_ACCESS_DENIED;
        case protocol::Greeting::Lost:
            break;
        }
        common::Logger::instance().logError("remote: {} did not finish the handshake", serverName);
        return GFX_RESULT_ERROR_NOT_FOUND;
    }

    bool isSynchronous(bool loopback)
    {
        const char* value = std::getenv("GFX_REMOTE_SYNC");
        return value ? std::strcmp(value, "0") != 0 : loopback;
    }

} // namespace

Client::Client(std::unique_ptr<Connection> connection, std::thread server)
    : m_connection(std::move(connection))
    , m_server(std::move(server))
{
}

// The connection closes first, which ends an in-process server's session
Client::~Client()
{
    m_connection.reset();
    if (m_server.joinable()) {
        m_server.join();
    }
}

GfxResult Client::connect(const GfxInstanceDescriptor* descriptor, std::unique_ptr<Client>& outClient)
{
    Settings settings{};
    const GfxResult read = readSettings(descriptor, settings);
    if (read != GFX_RESULT_SUCCESS) {
        return read;
    }
    GfxBackend serverBackend{};
    if (settings.address && std::strcmp(settings.address, "loopback") != 0) {
        auto stream = transport::openTransport(settings.address, std::chrono::steady_clock::now() + protocol::HANDSHAKE_TIMEOUT);
        if (!stream) {
            common::Logger::instance().logError("remote: cannot connect to {}", settings.address);
            return GFX_RESULT_ERROR_NOT_FOUND;
        }
        const GfxResult greeted = greet(*stream, settings.address, settings.token, serverBackend);
        if (greeted != GFX_RESULT_SUCCESS) {
            return greeted;
        }
        stream->setDeadline(transport::NO_DEADLINE);
        common::Logger::instance().logInfo("remote: connected to {}", settings.address);
        outClient.reset(new Client(std::make_unique<Connection>(std::move(stream), serverBackend, settings.frameEncoding, isSynchronous(false)), std::thread()));
        return GFX_RESULT_SUCCESS;
    }

#ifdef GFX_REMOTE_SERVER
    auto [clientEnd, serverEnd] = transport::createLoopback();
    std::thread thread([stream = std::move(serverEnd), backend = loopbackBackend()]() mutable {
        server::Server(std::move(stream), backend, {}).run();
    });
    const GfxResult greeted = greet(*clientEnd, "the loopback server", {}, serverBackend);
    if (greeted != GFX_RESULT_SUCCESS) {
        clientEnd->close();
        thread.join();
        return greeted;
    }
    outClient.reset(new Client(std::make_unique<Connection>(std::move(clientEnd), serverBackend, settings.frameEncoding, isSynchronous(true)), std::move(thread)));
    return GFX_RESULT_SUCCESS;
#else
    common::Logger::instance().logError("remote: a browser needs the server's address, from GfxRemoteInstanceDescriptor or GFX_REMOTE");
    return GFX_RESULT_ERROR_INVALID_ARGUMENT;
#endif
}

Connection& Client::connection()
{
    return *m_connection;
}

} // namespace gfx::backend::remote::client
