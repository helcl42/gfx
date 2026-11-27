#include <backend/remote/Handshake.h>
#include <backend/remote/Transport.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <thread>

namespace {

// What greetServer sends: four magic bytes, then the fingerprint
void sendHello(gfx::backend::remote::Transport& transport, const char* magic, uint64_t fingerprint)
{
    uint8_t hello[4 + sizeof(fingerprint)];
    std::memcpy(hello, magic, 4);
    std::memcpy(hello + 4, &fingerprint, sizeof(fingerprint));
    ASSERT_TRUE(transport.send(hello, sizeof(hello)));
}

TEST(RemoteHandshakeTest, AcceptsAClientOfTheSameBuild)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    gfx::backend::remote::Greeting served{};
    std::thread thread([&, &server = server] { served = gfx::backend::remote::greetClient(*server); });
    EXPECT_EQ(gfx::backend::remote::greetServer(*client), gfx::backend::remote::Greeting::Accepted);
    thread.join();
    EXPECT_EQ(served, gfx::backend::remote::Greeting::Accepted);
}

TEST(RemoteHandshakeTest, RefusesAnotherLayout)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    sendHello(*client, "GFXR", gfx::backend::remote::layoutFingerprint() ^ 1);
    EXPECT_EQ(gfx::backend::remote::greetClient(*server), gfx::backend::remote::Greeting::Refused);
    uint8_t accepted = 1;
    ASSERT_TRUE(client->receive(&accepted, sizeof(accepted)));
    EXPECT_EQ(accepted, 0);
}

TEST(RemoteHandshakeTest, RefusesAnotherProtocol)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    sendHello(*client, "HTTP", gfx::backend::remote::layoutFingerprint());
    EXPECT_EQ(gfx::backend::remote::greetClient(*server), gfx::backend::remote::Greeting::Refused);
}

TEST(RemoteHandshakeTest, TheClientLearnsOfTheRefusal)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    const uint8_t refused = 0;
    ASSERT_TRUE(server->send(&refused, sizeof(refused)));
    EXPECT_EQ(gfx::backend::remote::greetServer(*client), gfx::backend::remote::Greeting::Refused);
}

TEST(RemoteHandshakeTest, AClosedStreamIsLost)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    client->close();
    EXPECT_EQ(gfx::backend::remote::greetClient(*server), gfx::backend::remote::Greeting::Lost);
    EXPECT_EQ(gfx::backend::remote::greetServer(*client), gfx::backend::remote::Greeting::Lost);
}

} // namespace
