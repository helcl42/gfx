#include <backend/remote/Handshake.h>
#include <backend/remote/Server.h>
#include <backend/remote/Transport.h>
#include <backend/remote/Wire.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <thread>

namespace {

TEST(RemoteServerTest, AnswersAndEndsTheSessionOnAMalformedCommand)
{
    auto [client, server] = gfx::backend::remote::createLoopback();
    std::thread session([transport = std::move(server)]() mutable {
        gfx::backend::remote::Server(std::move(transport), GFX_BACKEND_VULKAN).run();
    });
    ASSERT_EQ(gfx::backend::remote::greetServer(*client), gfx::backend::remote::Greeting::Accepted);

    const uint32_t size = 0;
    const uint16_t command = 0xFFFF;
    const uint32_t request = 7;
    uint8_t header[gfx::backend::remote::COMMAND_HEADER_SIZE];
    std::memcpy(header, &size, sizeof(size));
    std::memcpy(header + sizeof(size), &command, sizeof(command));
    std::memcpy(header + sizeof(size) + sizeof(command), &request, sizeof(request));
    ASSERT_TRUE(client->send(header, sizeof(header)));

    uint8_t reply[gfx::backend::remote::MESSAGE_HEADER_SIZE + sizeof(uint32_t) + sizeof(GfxResult)];
    ASSERT_TRUE(client->receive(reply, sizeof(reply)));
    gfx::backend::remote::MessageKind kind{};
    uint32_t answered = 0;
    GfxResult result{};
    std::memcpy(&kind, reply + sizeof(uint32_t), sizeof(kind));
    std::memcpy(&answered, reply + gfx::backend::remote::MESSAGE_HEADER_SIZE, sizeof(answered));
    std::memcpy(&result, reply + gfx::backend::remote::MESSAGE_HEADER_SIZE + sizeof(answered), sizeof(result));
    EXPECT_EQ(kind, gfx::backend::remote::MessageKind::Reply);
    EXPECT_EQ(answered, request);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    uint8_t byte = 0;
    EXPECT_FALSE(client->receive(&byte, sizeof(byte)));
    session.join();
}

} // namespace
