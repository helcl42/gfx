#include <gfx_cpp/gfx.hpp>

#include <gtest/gtest.h>

#include <stdexcept>

namespace {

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
