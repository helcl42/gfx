#include "Client.h"
#include "LocalBackend.h"

#include "common/Logger.h"
#include "util/Utils.h"

#include "../codec/Encoding.h"
#include "../protocol/Handshake.h"
#include "../transport/TransportFactory.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

namespace gfx::backend::remote::client {

namespace {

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

    GfxResult greet(transport::ITransport& stream, const char* serverName, const std::string& token, GfxBackend& serverBackend)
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

    bool isSynchronous(bool inProcess)
    {
        const char* value = std::getenv("GFX_REMOTE_SYNC");
        return value ? std::strcmp(value, "0") != 0 : inProcess;
    }

    // A stream to the server at address that finished the handshake; on failure the stream closes again
    GfxResult openStream(const std::string& address, const std::string& token, std::unique_ptr<transport::ITransport>& outStream, GfxBackend& outServerBackend)
    {
        auto stream = transport::openTransport(address, std::chrono::steady_clock::now() + protocol::HANDSHAKE_TIMEOUT);
        if (!stream) {
            common::Logger::instance().logError("remote: cannot connect to {}", address);
            return GFX_RESULT_ERROR_NOT_FOUND;
        }
        const GfxResult greeted = greet(*stream, address.c_str(), token, outServerBackend);
        if (greeted != GFX_RESULT_SUCCESS) {
            return greeted;
        }
        stream->setDeadline(transport::NO_DEADLINE);
        common::Logger::instance().logInfo("remote: connected to {}", address);
        outStream = std::move(stream);
        return GFX_RESULT_SUCCESS;
    }

    // A new address for the next in-process server
    std::string nextInProcessAddress()
    {
        static std::atomic<uint64_t> served{};
        return "loopback://in-process-" + std::to_string(++served);
    }

    // Starts a server at address in this process, as an app starts one
    GfxResult serveInProcess(const std::string& address, GfxRemoteServer& outServer)
    {
        const GfxRemoteServerDescriptor descriptor{
            .sType = GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR,
            .pNext = nullptr,
            .backend = localBackend("GFX_REMOTE_BACKEND"),
            .address = address.c_str(),
            .token = nullptr,
        };
        const GfxResult started = gfxCreateRemoteServer(&descriptor, &outServer);
        if (started != GFX_RESULT_SUCCESS) {
            common::Logger::instance().logError("remote: cannot serve in this process ({}); name a server in GfxRemoteInstanceDescriptor or GFX_REMOTE", gfxResultToString(started));
        }
        return started;
    }

} // namespace

Client::Client(std::unique_ptr<wire::Connection> connection, GfxRemoteServer server)
    : m_connection(std::move(connection))
    , m_server(server)
{
}

// The connection closes first, which ends the session of a server started in this process
Client::~Client()
{
    m_connection.reset();
    if (m_server) {
        gfxRemoteServerDestroy(m_server);
    }
}

GfxResult Client::connect(const GfxInstanceDescriptor* descriptor, std::unique_ptr<Client>& outClient)
{
    Settings settings{};
    const GfxResult read = readSettings(descriptor, settings);
    if (read != GFX_RESULT_SUCCESS) {
        return read;
    }
    std::string address = settings.address ? settings.address : "loopback";
    GfxRemoteServer server = nullptr;
    if (address == "loopback") {
        address = nextInProcessAddress();
        const GfxResult served = serveInProcess(address, server);
        if (served != GFX_RESULT_SUCCESS) {
            return served;
        }
    }
    std::unique_ptr<transport::ITransport> stream;
    GfxBackend serverBackend{};
    const GfxResult opened = openStream(address, settings.token, stream, serverBackend);
    if (opened != GFX_RESULT_SUCCESS) {
        if (server) {
            gfxRemoteServerDestroy(server);
        }
        return opened;
    }
    const bool inProcess = transport::parseAddress(address).scheme == "loopback";
    outClient.reset(new Client(std::make_unique<wire::Connection>(std::move(stream), serverBackend, settings.frameEncoding, isSynchronous(inProcess)), server));
    return GFX_RESULT_SUCCESS;
}

wire::Connection& Client::connection()
{
    return *m_connection;
}

} // namespace gfx::backend::remote::client
