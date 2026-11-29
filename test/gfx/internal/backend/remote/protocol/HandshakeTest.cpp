#include <backend/remote/protocol/Handshake.h>
#include <backend/remote/transport/Loopback.h>
#include <backend/remote/transport/Transport.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <thread>

namespace {

// What greetServer sends: four magic bytes, then the fingerprint
void sendHello(gfx::backend::remote::transport::Transport& transport, const char* magic, uint64_t fingerprint)
{
    uint8_t hello[4 + sizeof(fingerprint)];
    std::memcpy(hello, magic, 4);
    std::memcpy(hello + 4, &fingerprint, sizeof(fingerprint));
    ASSERT_TRUE(transport.send(hello, sizeof(hello)));
}

TEST(RemoteHandshakeTest, AcceptsAClientOfTheSameBuild)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    gfx::backend::remote::protocol::Greeting served{};
    std::thread thread([&, &server = server] { served = gfx::backend::remote::protocol::greetClient(*server, GFX_BACKEND_WEBGPU); });
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);
    thread.join();
    EXPECT_EQ(served, gfx::backend::remote::protocol::Greeting::Accepted);
    EXPECT_EQ(serverBackend, GFX_BACKEND_WEBGPU);
}

TEST(RemoteHandshakeTest, RefusesAnotherLayout)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    sendHello(*client, "GFXR", gfx::backend::remote::protocol::layoutFingerprint() ^ 1);
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Refused);
    uint8_t accepted = 1;
    ASSERT_TRUE(client->receive(&accepted, sizeof(accepted)));
    EXPECT_EQ(accepted, 0);
}

TEST(RemoteHandshakeTest, RefusesAnotherProtocol)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    sendHello(*client, "HTTP", gfx::backend::remote::protocol::layoutFingerprint());
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Refused);
}

TEST(RemoteHandshakeTest, TheClientLearnsOfTheRefusal)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    const uint8_t refused = 0;
    ASSERT_TRUE(server->send(&refused, sizeof(refused)));
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, serverBackend), gfx::backend::remote::protocol::Greeting::Refused);
}

TEST(RemoteHandshakeTest, AClosedStreamIsLost)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    client->close();
    EXPECT_EQ(gfx::backend::remote::protocol::greetClient(*server, GFX_BACKEND_VULKAN), gfx::backend::remote::protocol::Greeting::Lost);
    GfxBackend serverBackend{};
    EXPECT_EQ(gfx::backend::remote::protocol::greetServer(*client, serverBackend), gfx::backend::remote::protocol::Greeting::Lost);
}

} // namespace
