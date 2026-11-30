#include <gfx_cpp/gfx.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace {

// The one this machine runs: GFX_REMOTE_BACKEND tells it where Vulkan has no driver, as on the Windows CI
gfx::Backend serverBackend()
{
    const char* name = std::getenv("GFX_REMOTE_BACKEND");
    return name && std::strcmp(name, "webgpu") == 0 ? gfx::Backend::WebGPU : gfx::Backend::Auto;
}

// Kept out of the batched remote run's "*Remote*" filter, which would serve the same port twice at once
class GfxCppServerTest : public testing::Test {
protected:
    void SetUp() override
    {
        if (!gfx::isSuccess(gfx::loadBackend(gfx::Backend::Remote))) {
            GTEST_SKIP() << "Built without the remote backend";
        }
    }

    void TearDown() override
    {
        gfx::unloadBackend(gfx::Backend::Remote);
    }
};

TEST_F(GfxCppServerTest, AnInstanceConnectsWithTheServersToken)
{
    gfx::RemoteServerDescriptor serverDescriptor;
    serverDescriptor.backend = serverBackend();
    serverDescriptor.address = "127.0.0.1:47391";
    serverDescriptor.token = "secret";
    const auto server = gfx::createRemoteServer(serverDescriptor);
    ASSERT_NE(server, nullptr);

    gfx::RemoteInstanceDescriptor remote;
    remote.address = "127.0.0.1:47391";
    remote.token = "secret";
    const gfx::InstanceDescriptor descriptor{ .next = &remote, .backend = gfx::Backend::Remote };
    EXPECT_NE(gfx::createInstance(descriptor), nullptr);

    remote.token = "guess";
    EXPECT_THROW(gfx::createInstance(descriptor), std::runtime_error);
}

TEST_F(GfxCppServerTest, AServerWithoutAnAddressThrows)
{
    EXPECT_THROW(gfx::createRemoteServer({}), std::runtime_error);
}

} // namespace
