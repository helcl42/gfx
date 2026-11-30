#include <backend/remote/protocol/Handshake.h>
#include <backend/remote/protocol/Wire.h>
#include <backend/remote/server/Server.h>
#include <backend/remote/transport/Loopback.h>
#include <backend/remote/transport/Transport.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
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

    const uint32_t size = 0;
    const uint16_t command = 0xFFFF;
    const uint32_t request = 7;
    uint8_t header[gfx::backend::remote::protocol::COMMAND_HEADER_SIZE];
    std::memcpy(header, &size, sizeof(size));
    std::memcpy(header + sizeof(size), &command, sizeof(command));
    std::memcpy(header + sizeof(size) + sizeof(command), &request, sizeof(request));
    ASSERT_TRUE(client->send(header, sizeof(header)));

    uint8_t reply[gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE + sizeof(uint32_t) + sizeof(GfxResult)];
    ASSERT_TRUE(client->receive(reply, sizeof(reply)));
    gfx::backend::remote::protocol::MessageKind kind{};
    uint32_t answered = 0;
    GfxResult result{};
    std::memcpy(&kind, reply + sizeof(uint32_t), sizeof(kind));
    std::memcpy(&answered, reply + gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE, sizeof(answered));
    std::memcpy(&result, reply + gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE + sizeof(answered), sizeof(result));
    EXPECT_EQ(kind, gfx::backend::remote::protocol::MessageKind::Reply);
    EXPECT_EQ(answered, request);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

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

    uint8_t header[gfx::backend::remote::protocol::MESSAGE_HEADER_SIZE];
    ASSERT_TRUE(client->receive(header, sizeof(header)));
    uint32_t size = 0;
    gfx::backend::remote::protocol::MessageKind kind{};
    std::memcpy(&size, header, sizeof(size));
    std::memcpy(&kind, header + sizeof(size), sizeof(kind));
    EXPECT_EQ(kind, gfx::backend::remote::protocol::MessageKind::Log);

    std::vector<uint8_t> payload(size);
    ASSERT_GT(size, sizeof(GfxLogLevel));
    ASSERT_TRUE(client->receive(payload.data(), size));
    GfxLogLevel level{};
    std::memcpy(&level, payload.data(), sizeof(level));
    const std::string message(payload.begin() + sizeof(level), payload.end());
    EXPECT_EQ(level, GFX_LOG_LEVEL_ERROR);
    EXPECT_NE(message.find("loading the backend failed"), std::string::npos);

    client->close();
    session.join();
}

} // namespace
