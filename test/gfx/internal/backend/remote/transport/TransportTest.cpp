#include "../common/CommonTest.h"

#include <backend/remote/transport/TransportFactory.h>
#include <backend/remote/transport/websocket/WebSocket.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr std::chrono::seconds ACCEPT_TIMEOUT{ 10 };

TEST(RemoteLoopbackTest, DeliversBytesInOrder)
{
    auto [client, server] = connectThroughLoopback();
    ASSERT_TRUE(client->send("abc", 3));
    ASSERT_TRUE(client->send("def", 3));
    char received[7]{};
    ASSERT_TRUE(server->receive(received, 6));
    EXPECT_STREQ(received, "abcdef");
}

TEST(RemoteLoopbackTest, ReadableOnceBytesArrive)
{
    auto [client, server] = connectThroughLoopback();
    EXPECT_FALSE(server->readable(std::chrono::milliseconds(1)));
    ASSERT_TRUE(client->send("x", 1));
    EXPECT_TRUE(server->readable(std::chrono::milliseconds(1)));
}

TEST(RemoteLoopbackTest, CloseEndsTheStreamForBothEnds)
{
    auto [client, server] = connectThroughLoopback();
    client->close();
    EXPECT_TRUE(server->readable(std::chrono::milliseconds(1)));
    char byte = 0;
    EXPECT_FALSE(server->receive(&byte, 1));
    EXPECT_FALSE(client->send("x", 1));
}

TEST(RemoteLoopbackTest, CloseWakesABlockedReceive)
{
    auto [client, server] = connectThroughLoopback();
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

TEST(RemoteLoopbackTest, ANameNoListenerHoldsRefusesTheClient)
{
    EXPECT_EQ(gfx::backend::remote::transport::openTransport("loopback://nobody"), nullptr);
}

TEST(RemoteLoopbackTest, OneListenerHoldsAName)
{
    const auto listener = gfx::backend::remote::transport::openListener("loopback://held");
    ASSERT_NE(listener, nullptr);
    EXPECT_EQ(gfx::backend::remote::transport::openListener("loopback://held"), nullptr);
    const auto client = gfx::backend::remote::transport::openTransport("loopback://held");
    ASSERT_NE(client, nullptr);
    EXPECT_NE(listener->accept(ACCEPT_TIMEOUT), nullptr);
}

TEST(RemoteLoopbackTest, ADestroyedListenerReleasesItsName)
{
    auto listener = gfx::backend::remote::transport::openListener("loopback://released");
    ASSERT_NE(listener, nullptr);
    listener.reset();
    EXPECT_EQ(gfx::backend::remote::transport::openTransport("loopback://released"), nullptr);
    EXPECT_NE(gfx::backend::remote::transport::openListener("loopback://released"), nullptr);
}

TEST(RemoteLoopbackTest, AClientNotYetAcceptedEndsWithTheListener)
{
    auto listener = gfx::backend::remote::transport::openListener("loopback://unaccepted");
    const auto client = gfx::backend::remote::transport::openTransport("loopback://unaccepted");
    ASSERT_NE(client, nullptr);
    listener.reset();
    char byte = 0;
    EXPECT_FALSE(client->receive(&byte, 1));
}

TEST(RemoteLoopbackTest, AWakeEndsAWaitingAccept)
{
    const auto listener = gfx::backend::remote::transport::openListener("loopback://woken");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> accepted;
    std::thread accepting([&] { accepted = listener->accept(gfx::backend::remote::transport::NO_TIMEOUT); });
    listener->wake();
    accepting.join();
    EXPECT_EQ(accepted, nullptr);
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

TEST(RemoteTcpTest, AWakeEndsAWaitingAccept)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47396");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> accepted;
    std::thread accepting([&] { accepted = listener->accept(gfx::backend::remote::transport::NO_TIMEOUT); });
    listener->wake();
    accepting.join();
    EXPECT_EQ(accepted, nullptr);
}

TEST(RemoteTcpTest, CarriesBytesBothWays)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47380");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> server;
    std::thread accepting([&] { server = listener->accept(ACCEPT_TIMEOUT); });
    const auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47380");
    accepting.join();
    ASSERT_NE(client, nullptr);
    ASSERT_NE(server, nullptr);
    ASSERT_TRUE(server->open());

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

TEST(RemoteTcpTest, AnAcceptWithoutAClientEndsAtItsTimeout)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47383");
    ASSERT_NE(listener, nullptr);
    EXPECT_EQ(listener->accept(std::chrono::milliseconds(10)), nullptr);
}

// openTransport's deadline stays on the stream until cleared
TEST(RemoteTcpTest, AReceiveFailsAtTheDeadlineUntilItIsCleared)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47392");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> server;
    std::thread accepting([&] { server = listener->accept(ACCEPT_TIMEOUT); });
    const auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47392", std::chrono::steady_clock::now() + std::chrono::milliseconds(200));
    accepting.join();
    ASSERT_NE(client, nullptr);
    ASSERT_NE(server, nullptr);
    char byte = 0;
    EXPECT_FALSE(client->receive(&byte, 1));

    client->setDeadline(gfx::backend::remote::transport::NO_DEADLINE);
    std::thread sending([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        server->send("x", 1);
    });
    EXPECT_TRUE(client->receive(&byte, 1));
    sending.join();
}

// Once the backlog of a listener that accepts no one is full, a connection waits for its deadline
TEST(RemoteTcpTest, AConnectEndsAtItsDeadline)
{
    const auto listener = gfx::backend::remote::transport::openListener("tcp://127.0.0.1:47393");
    ASSERT_NE(listener, nullptr);
    std::vector<std::unique_ptr<gfx::backend::remote::transport::ITransport>> waiting;
    for (;;) {
        const auto start = std::chrono::steady_clock::now();
        auto client = gfx::backend::remote::transport::openTransport("127.0.0.1:47393", start + std::chrono::milliseconds(100));
        if (!client) {
            EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1));
            break;
        }
        waiting.push_back(std::move(client));
        ASSERT_LT(waiting.size(), 64u);
    }
}

TEST(RemoteWebSocketTest, TheAcceptAnswersTheRfcExample)
{
    EXPECT_EQ(gfx::backend::remote::transport::websocket::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
}

// Sizes for each of the three length fields
TEST(RemoteWebSocketTest, CarriesBytesBothWays)
{
    const auto listener = gfx::backend::remote::transport::openListener("ws://127.0.0.1:47381");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> server;
    bool opened = false;
    std::thread accepting([&] {
        server = listener->accept(ACCEPT_TIMEOUT);
        opened = server && server->open();
    });
    const auto client = gfx::backend::remote::transport::openTransport("ws://127.0.0.1:47381/remote");
    accepting.join();
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(opened);

    for (const size_t size : { size_t{ 4 }, size_t{ 300 }, size_t{ 100000 } }) {
        std::vector<uint8_t> sent(size);
        for (size_t i = 0; i < size; ++i) {
            sent[i] = static_cast<uint8_t>(i * 7);
        }
        ASSERT_TRUE(client->send(sent.data(), sent.size()));
        EXPECT_TRUE(server->readable(std::chrono::milliseconds(1000)));
        std::vector<uint8_t> received(size);
        // Three bytes stop inside the 4-byte mask key: the second read unmasks from the key's last byte
        ASSERT_TRUE(server->receive(received.data(), 3));
        ASSERT_TRUE(server->receive(received.data() + 3, received.size() - 3));
        EXPECT_EQ(received, sent) << size;
        ASSERT_TRUE(server->send(sent.data(), sent.size()));
        ASSERT_TRUE(client->receive(received.data(), received.size()));
        EXPECT_EQ(received, sent) << size;
    }

    client->close();
    char byte = 0;
    EXPECT_FALSE(server->receive(&byte, 1));
}

TEST(RemoteWebSocketTest, ARequestWithoutAKeyIsRefused)
{
    const auto listener = gfx::backend::remote::transport::openListener("ws://127.0.0.1:47382");
    ASSERT_NE(listener, nullptr);
    bool opened = true;
    std::thread accepting([&] {
        const auto server = listener->accept(ACCEPT_TIMEOUT);
        opened = server && server->open();
    });

    const auto plain = gfx::backend::remote::transport::openTransport("tcp://127.0.0.1:47382");
    ASSERT_NE(plain, nullptr);
    const std::string request = "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    ASSERT_TRUE(plain->send(request.data(), request.size()));
    char status[12]{};
    ASSERT_TRUE(plain->receive(status, sizeof(status) - 1));
    EXPECT_STREQ(status, "HTTP/1.1 40");
    accepting.join();
    EXPECT_FALSE(opened);
}

// Only the bytes asked for are read, never the size a frame claims
TEST(RemoteWebSocketTest, AFrameClaimingMoreThanArrivesEndsTheReceive)
{
    const auto listener = gfx::backend::remote::transport::openListener("ws://127.0.0.1:47398");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> server;
    bool opened = false;
    std::thread accepting([&] {
        server = listener->accept(ACCEPT_TIMEOUT);
        opened = server && server->open();
    });
    const auto plain = gfx::backend::remote::transport::openTransport("tcp://127.0.0.1:47398");
    ASSERT_NE(plain, nullptr);
    const std::string request = "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    ASSERT_TRUE(plain->send(request.data(), request.size()));
    accepting.join();
    ASSERT_TRUE(opened);

    // A masked binary frame claiming 2^62 bytes, of which one comes
    const uint8_t frame[] = { 0x82, 0xFF, 0x40, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 'x' };
    ASSERT_TRUE(plain->send(frame, sizeof(frame)));
    plain->close();
    char bytes[8];
    EXPECT_FALSE(server->receive(bytes, sizeof(bytes)));
}

TEST(RemoteWebSocketTest, AnUpgradeThatNeverComesEndsAtTheDeadline)
{
    const auto listener = gfx::backend::remote::transport::openListener("ws://127.0.0.1:47394");
    ASSERT_NE(listener, nullptr);
    const auto silent = gfx::backend::remote::transport::openTransport("tcp://127.0.0.1:47394");
    ASSERT_NE(silent, nullptr);
    const auto server = listener->accept(ACCEPT_TIMEOUT);
    ASSERT_NE(server, nullptr);
    server->setDeadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
    EXPECT_FALSE(server->open());
}

// The client never reads, so the sends fill both ends' buffers until one waits
TEST(RemoteWebSocketTest, CloseDoesNotWaitForAStuckSend)
{
    const auto listener = gfx::backend::remote::transport::openListener("ws://127.0.0.1:47397");
    ASSERT_NE(listener, nullptr);
    std::unique_ptr<gfx::backend::remote::transport::ITransport> server;
    bool opened = false;
    std::thread accepting([&] {
        server = listener->accept(ACCEPT_TIMEOUT);
        opened = server && server->open();
    });
    const auto client = gfx::backend::remote::transport::openTransport("ws://127.0.0.1:47397");
    accepting.join();
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(opened);

    const std::vector<uint8_t> frame(32 << 20);
    bool sent = true;
    std::thread sending([&] {
        for (int frames = 0; frames < 4 && sent; ++frames) {
            sent = server->send(frame.data(), frame.size());
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    std::atomic<bool> closed{};
    std::thread closing([&] {
        server->close();
        closed = true;
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!closed && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_TRUE(closed);

    // Lets a close that waited finish too
    std::vector<uint8_t> chunk(64 << 10);
    while (client->receive(chunk.data(), chunk.size())) {
    }
    closing.join();
    sending.join();
    EXPECT_FALSE(sent);
}

} // namespace
