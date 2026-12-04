#include <backend/remote/protocol/Handshake.h>
#include <backend/remote/transport/Loopback.h>
#include <backend/remote/transport/Transport.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

namespace {

// What greetServer sends first: four magic bytes, then the fingerprint
void sendHello(gfx::backend::remote::transport::Transport& transport, const char* magic, uint64_t fingerprint)
{
    uint8_t hello[4 + sizeof(fingerprint)];
    std::memcpy(hello, magic, 4);
    std::memcpy(hello + 4, &fingerprint, sizeof(fingerprint));
    ASSERT_TRUE(transport.send(hello, sizeof(hello)));
}

struct Greetings {
    gfx::backend::remote::protocol::Greeting client;
    gfx::backend::remote::protocol::Greeting server;
    GfxBackend serverBackend;
};

Greetings greet(const std::string& clientToken, const std::string& serverToken)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    Greetings greetings{};
    std::thread thread([&, &server = server] { greetings.server = gfx::backend::remote::protocol::greetClient(*server, serverToken, GFX_BACKEND_WEBGPU); });
    greetings.client = gfx::backend::remote::protocol::greetServer(*client, clientToken, greetings.serverBackend);
    thread.join();
    return greetings;
}

TEST(RemoteHandshakeTest, AcceptsAClientOfTheSameBuild)
{
    const Greetings greetings = greet({}, {});
    EXPECT_EQ(greetings.client, gfx::backend::remote::protocol::Greeting::Accepted);
    EXPECT_EQ(greetings.server, gfx::backend::remote::protocol::Greeting::Accepted);
    EXPECT_EQ(greetings.serverBackend, GFX_BACKEND_WEBGPU);
}

TEST(RemoteHandshakeTest, AcceptsAClientWithTheServersToken)
{
    const Greetings greetings = greet("secret", "secret");
    EXPECT_EQ(greetings.client, gfx::backend::remote::protocol::Greeting::Accepted);
    EXPECT_EQ(greetings.server, gfx::backend::remote::protocol::Greeting::Accepted);
}

TEST(RemoteHandshakeTest, RefusesAClientWithoutTheServersToken)
{
    for (const char* token : { "guess", "secre", "secrets", "" }) {
        const Greetings greetings = greet(token, "secret");
        EXPECT_EQ(greetings.client, gfx::backend::remote::protocol::Greeting::Unauthorized) << token;
        EXPECT_EQ(greetings.server, gfx::backend::remote::protocol::Greeting::Unauthorized) << token;
    }
}

TEST(RemoteHandshakeTest, AServerWithoutATokenTakesAnyClient)
{
    const Greetings greetings = greet("anything", {});
    EXPECT_EQ(greetings.client, gfx::backend::remote::protocol::Greeting::Accepted);
    EXPECT_EQ(greetings.server, gfx::backend::remote::protocol::Greeting::Accepted);
}

TEST(RemoteHandshakeTest, RefusesAnotherLayoutBeforeItsToken)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    sendHello(*client, "GFXR", gfx::backend::remote::protocol::layoutFingerprint() ^ 1);
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, "secret", GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Refused);
    uint8_t answer = 1;
    ASSERT_TRUE(client->receive(&answer, sizeof(answer)));
    EXPECT_EQ(answer, 0);
}

TEST(RemoteHandshakeTest, RefusesAnotherProtocol)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    sendHello(*client, "HTTP", gfx::backend::remote::protocol::layoutFingerprint());
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, {}, GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Refused);
}

TEST(RemoteHandshakeTest, TheClientLearnsOfTheRefusal)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    const uint8_t refused = 0;
    ASSERT_TRUE(server->send(&refused, sizeof(refused)));
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Refused);
}

TEST(RemoteHandshakeTest, AClosedStreamIsLost)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    client->close();
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, {}, GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Lost);
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Lost);
}

} // namespace
