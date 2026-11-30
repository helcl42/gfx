#include <backend/remote/protocol/Handshake.h>
#include <backend/remote/protocol/Wire.h>
#include <backend/remote/server/Server.h>
#include <backend/remote/transport/Loopback.h>
#include <backend/remote/transport/Transport.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

TEST(RemoteServerTest, AnswersAndEndsTheSessionOnAMalformedCommand)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    std::thread session([transport = std::move(server)]() mutable {
        gfx::backend::remote::server::Server(std::move(transport), GFX_BACKEND_VULKAN, {}).run();
    });
    GfxBackend serverBackend{};
    ASSERT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);

    const uint32_t request = 7;
    gfx::backend::remote::protocol::Writer command;
    command.value(gfx::backend::remote::protocol::CommandHeader{ 0, static_cast<gfx::backend::remote::protocol::Command>(0xFFFF), request });
    ASSERT_TRUE(client->send(command.data(), command.size()));

    uint8_t reply[gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE + sizeof(uint32_t) + sizeof(GfxResult)];
    ASSERT_TRUE(client->receive(reply, sizeof(reply)));
    gfx::backend::remote::protocol::Reader reader(reply, sizeof(reply));
    EXPECT_EQ(reader.value<gfx::backend::remote::protocol::MessageHeader>().kind, gfx::backend::remote::protocol::MessageKind::Reply);
    const auto answer = reader.value<gfx::backend::remote::protocol::ReplyHeader>();
    EXPECT_EQ(answer.request, request);
    EXPECT_EQ(answer.result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    uint8_t byte = 0;
    EXPECT_FALSE(client->receive(&byte, sizeof(byte)));
    session.join();
}

TEST(RemoteServerTest, SendsWhatItLogsToTheClient)
{
    auto [client, server] = gfx::backend::remote::transport::createLoopback();
    std::thread session([transport = std::move(server)]() mutable {
        gfx::backend::remote::server::Server(std::move(transport), GFX_BACKEND_MAX_ENUM, {}).run();
    });
    GfxBackend serverBackend{};
    ASSERT_EQ(gfx::backend::remote::protocol::greetServer(*client, {}, serverBackend), gfx::backend::remote::protocol::Greeting::Accepted);

    uint8_t bytes[gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE];
    ASSERT_TRUE(client->receive(bytes, sizeof(bytes)));
    const auto header = gfx::backend::remote::protocol::Reader(bytes, sizeof(bytes)).value<gfx::backend::remote::protocol::MessageHeader>();
    EXPECT_EQ(header.kind, gfx::backend::remote::protocol::MessageKind::Log);

    std::vector<uint8_t> payload(header.size);
    ASSERT_GT(header.size, sizeof(GfxLogLevel));
    ASSERT_TRUE(client->receive(payload.data(), header.size));
    gfx::backend::remote::protocol::Reader reader(payload.data(), payload.size());
    const auto log = reader.value<gfx::backend::remote::protocol::LogHeader>();
    const size_t length = reader.remaining();
    const std::string message(reinterpret_cast<const char*>(reader.view(length)), length);
    EXPECT_EQ(log.level, GFX_LOG_LEVEL_ERROR);
    EXPECT_NE(message.find("loading the backend failed"), std::string::npos);

    client->close();
    session.join();
}

} // namespace
