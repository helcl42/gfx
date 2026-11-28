#include <backend/remote/transport/Loopback.h>
#include <backend/remote/transport/Transport.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

namespace {

TEST(RemoteLoopbackTest, DeliversBytesInOrder)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    ASSERT_TRUE(client->send("abc", 3));
    ASSERT_TRUE(client->send("def", 3));
    char received[7]{};
    ASSERT_TRUE(server->receive(received, 6));
    EXPECT_STREQ(received, "abcdef");
}

TEST(RemoteLoopbackTest, ReadableOnceBytesArrive)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    EXPECT_FALSE(server->readable(std::chrono::milliseconds(1)));
    ASSERT_TRUE(client->send("x", 1));
    EXPECT_TRUE(server->readable(std::chrono::milliseconds(1)));
}

TEST(RemoteLoopbackTest, CloseEndsTheStreamForBothEnds)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    client->close();
    EXPECT_TRUE(server->readable(std::chrono::milliseconds(1)));
    char byte = 0;
    EXPECT_FALSE(server->receive(&byte, 1));
    EXPECT_FALSE(client->send("x", 1));
}

TEST(RemoteLoopbackTest, CloseWakesABlockedReceive)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    bool received = true;
    std::thread reader([&, &server = server] {
        char byte = 0;
        received = server->receive(&byte, 1);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    client->close();
    reader.join();
    EXPECT_FALSE(received);
}

TEST(RemoteAddressTest, AnAddressWithoutASchemeIsTcp)
{
    const auto address = gfx::backend::remote::transport::parseAddress("127.0.0.1:7380");
    EXPECT_EQ(address.scheme, "tcp");
    EXPECT_EQ(address.location, "127.0.0.1:7380");
}

TEST(RemoteAddressTest, TheSchemeComesBeforeTheSeparator)
{
    const auto address = gfx::backend::remote::transport::parseAddress("unix:///run/gfx.sock");
    EXPECT_EQ(address.scheme, "unix");
    EXPECT_EQ(address.location, "/run/gfx.sock");
}

TEST(RemoteAddressTest, AnUnknownSchemeHasNoTransport)
{
    EXPECT_EQ(gfx::backend::remote::transport::openTransport("pigeon://loft"), nullptr);
    EXPECT_EQ(gfx::backend::remote::transport::openListener("pigeon://loft"), nullptr);
}

TEST(RemoteTcpTest, CarriesBytesBothWays)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47380");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::Transport> server;
    std::thread accepting([&] { server = listener->accept(); });
    const auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47380");
    accepting.join();
    ASSERT_NE(client, nullptr);
    ASSERT_NE(server, nullptr);

    ASSERT_TRUE(client->send("ping", 4));
    EXPECT_TRUE(server->readable(std::chrono::milliseconds(1000)));
    char received[5]{};
    ASSERT_TRUE(server->receive(received, 4));
    EXPECT_STREQ(received, "ping");
    ASSERT_TRUE(server->send("pong", 4));
    ASSERT_TRUE(client->receive(received, 4));
    EXPECT_STREQ(received, "pong");

    client->close();
    EXPECT_FALSE(server->receive(received, 1));
}

} // namespace
