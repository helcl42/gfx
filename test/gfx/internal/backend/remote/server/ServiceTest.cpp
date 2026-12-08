#include <backend/remote/protocol/Handshake.h>
#include <backend/remote/server/Service.h>
#include <backend/remote/transport/TransportFactory.h>

#include <gfx/gfx.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

// The one this machine runs: GFX_REMOTE_BACKEND tells it where Vulkan has no driver, as on the Windows CI
GfxBackend serverBackend()
{
    const char* name = std::getenv("GFX_REMOTE_BACKEND");
    return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_AUTO;
}

// Reads whatever the server still sent, until the stream ends
void readToTheEnd(gfx::backend::remote::transport::ITransport& stream)
{
    uint8_t byte = 0;
    while (stream.receive(&byte, sizeof(byte))) {
    }
}

TEST(RemoteServiceTest, RefusesAClientWithoutItsToken)
{
    const auto service = gfx::backend::remote::server::Service::start(GFX_BACKEND_MAX_ENUM, "127.0.0.1:47384", "secret");
    ASSERT_NE(service, nullptr);
    const auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47384");
    ASSERT_NE(client, nullptr);
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, "guess", serverBackend), gfx::backend::remote::protocol::Greeting::Unauthorized);
}

TEST(RemoteServiceTest, StoppingEndsEverySession)
{
    auto service = gfx::backend::remote::server::Service::start(GFX_BACKEND_MAX_ENUM, "127.0.0.1:47385", {});
    ASSERT_NE(service, nullptr);
    const auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47385");
    ASSERT_NE(client, nullptr);
    GfxBackend serverBackend{};
    ASSERT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);
    service.reset();
    readToTheEnd(*client);
}

TEST(RemoteServiceTest, ServesALoopbackAddressInThisProcess)
{
    const auto service = gfx::backend::remote::server::Service::start(GFX_BACKEND_MAX_ENUM, "loopback://service", {});
    ASSERT_NE(service, nullptr);
    const auto client = gfx::backend::remote::transport::openTransport("loopback://service");
    ASSERT_NE(client, nullptr);
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);
}

// The WebSocket upgrade waits on the client's own thread
TEST(RemoteServiceTest, ASilentClientHoldsUpNoOne)
{
    auto service = gfx::backend::remote::server::Service::start(GFX_BACKEND_MAX_ENUM, "ws://127.0.0.1:47386", {});
    ASSERT_NE(service, nullptr);
    const auto silent = gfx::backend::remote::transport::openTransport("tcp://127.0.0.1:47386");
    ASSERT_NE(silent, nullptr);
    const auto client = gfx::backend::remote::transport::openTransport("ws://127.0.0.1:47386");
    ASSERT_NE(client, nullptr);
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);
    service.reset();
    readToTheEnd(*silent);
}

TEST(RemoteServiceTest, DropsAClientThatNeverGreets)
{
    const auto service = gfx::backend::remote::server::Service::start(GFX_BACKEND_MAX_ENUM, "127.0.0.1:47395", {});
    ASSERT_NE(service, nullptr);
    const auto start = std::chrono::steady_clock::now();
    // Its own deadline ends the wait should the server keep it
    const auto silent = gfx::backend::remote::transport::openTransport("127.0.0.1:47395", start + 2 * gfx::backend::remote::protocol::HANDSHAKE_TIMEOUT);
    ASSERT_NE(silent, nullptr);
    readToTheEnd(*silent);
    EXPECT_LT(std::chrono::steady_clock::now() - start, gfx::backend::remote::protocol::HANDSHAKE_TIMEOUT + std::chrono::seconds(2));
}

// Instances that a GfxRemoteInstanceDescriptor points at a server
class RemoteInstanceTest : public testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(gfxLoadBackend(GFX_BACKEND_REMOTE), GFX_RESULT_SUCCESS);
    }

    void TearDown() override
    {
        if (instance) {
            gfxInstanceDestroy(instance);
        }
        gfxUnloadBackend(GFX_BACKEND_REMOTE);
    }

    GfxResult connect(const char* address, const char* token, GfxImageEncoding frameEncoding = GFX_IMAGE_ENCODING_DEFAULT)
    {
        const GfxRemoteInstanceDescriptor remote = {
            .sType = GFX_STRUCTURE_TYPE_REMOTE_INSTANCE_DESCRIPTOR,
            .address = address,
            .token = token,
            .frameEncoding = frameEncoding,
        };
        const GfxInstanceDescriptor descriptor = {
            .sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR,
            .pNext = &remote,
            .backend = GFX_BACKEND_REMOTE,
        };
        return gfxCreateInstance(&descriptor, &instance);
    }

    GfxInstance instance = nullptr;
};

TEST_F(RemoteInstanceTest, ConnectsOnlyWithTheServersToken)
{
    const GfxRemoteServerDescriptor serverDescriptor = {
        .sType = GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR,
        .backend = serverBackend(),
        .address = "127.0.0.1:47387",
        .token = "secret",
    };
    GfxRemoteServer server = nullptr;
    ASSERT_EQ(gfxCreateRemoteServer(&serverDescriptor, &server), GFX_RESULT_SUCCESS);

    EXPECT_EQ(connect("127.0.0.1:47387", "guess"), GFX_RESULT_ERROR_ACCESS_DENIED);
    EXPECT_EQ(connect("127.0.0.1:47387", nullptr), GFX_RESULT_ERROR_ACCESS_DENIED);
    EXPECT_EQ(connect("127.0.0.1:47387", "secret"), GFX_RESULT_SUCCESS);

    gfxInstanceDestroy(instance);
    instance = nullptr;
    EXPECT_EQ(gfxRemoteServerDestroy(server), GFX_RESULT_SUCCESS);
}

TEST_F(RemoteInstanceTest, NoServerAtTheAddressIsNotFound)
{
    EXPECT_EQ(connect("127.0.0.1:47389", nullptr), GFX_RESULT_ERROR_NOT_FOUND);
}

// Its connections wait in the backlog, never answered
TEST_F(RemoteInstanceTest, ASilentServerIsNotFound)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47390");
    ASSERT_NE(listener, nullptr);
    EXPECT_EQ(connect("127.0.0.1:47390", nullptr), GFX_RESULT_ERROR_NOT_FOUND);
}

// Both fail before connecting, so no server is needed
TEST_F(RemoteInstanceTest, RejectsInvalidSettings)
{
    const std::string longToken(GFX_REMOTE_MAX_TOKEN_SIZE + 1, 't');
    EXPECT_EQ(connect("127.0.0.1:47389", longToken.c_str()), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(connect("127.0.0.1:47389", nullptr, static_cast<GfxImageEncoding>(99)), GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST(RemoteServiceTest, AServerNeedsAnAddressAShortTokenAndARealBackend)
{
    GfxRemoteServer server = nullptr;
    GfxRemoteServerDescriptor descriptor = {
        .sType = GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR,
        .backend = GFX_BACKEND_REMOTE,
        .address = "127.0.0.1:47388",
    };
    EXPECT_EQ(gfxCreateRemoteServer(&descriptor, &server), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    descriptor.backend = GFX_BACKEND_VULKAN;
    descriptor.address = nullptr;
    EXPECT_EQ(gfxCreateRemoteServer(&descriptor, &server), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    const std::string longToken(GFX_REMOTE_MAX_TOKEN_SIZE + 1, 't');
    descriptor.address = "127.0.0.1:47388";
    descriptor.token = longToken.c_str();
    EXPECT_EQ(gfxCreateRemoteServer(&descriptor, &server), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxRemoteServerDestroy(nullptr), GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

} // namespace
