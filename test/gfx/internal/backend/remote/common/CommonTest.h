#ifndef GFX_TEST_INTERNAL_BACKEND_REMOTE_COMMON_TEST_H
#define GFX_TEST_INTERNAL_BACKEND_REMOTE_COMMON_TEST_H

#include <backend/remote/transport/TransportFactory.h>

#include <chrono>
#include <memory>
#include <utility>

// The client's and the server's end of a stream, which meet at a loopback listener as any client and server do
inline std::pair<std::unique_ptr<gfx::backend::remote::transport::ITransport>, std::unique_ptr<gfx::backend::remote::transport::ITransport>> connectThroughLoopback()
{
    const auto listener = gfx::backend::remote::transport::openListener("loopback://test");
    auto client = gfx::backend::remote::transport::openTransport("loopback://test");
    auto server = listener->accept(std::chrono::seconds(1));
    return { std::move(client), std::move(server) };
}

#endif // GFX_TEST_INTERNAL_BACKEND_REMOTE_COMMON_TEST_H
