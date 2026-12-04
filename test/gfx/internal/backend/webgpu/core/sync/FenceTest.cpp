#include <backend/webgpu/core/sync/Fence.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>

namespace {

class WebGPUFenceTest : public testing::Test {
protected:
    void SetUp() override {}
};

TEST_F(WebGPUFenceTest, CreateFence_Unsignaled)
{
    auto fence = std::make_unique<gfx::backend::webgpu::core::Fence>(false);
    EXPECT_FALSE(fence->isSignaled());
}

TEST_F(WebGPUFenceTest, CreateFence_Signaled)
{
    auto fence = std::make_unique<gfx::backend::webgpu::core::Fence>(true);
    EXPECT_TRUE(fence->isSignaled());
}

TEST_F(WebGPUFenceTest, SetSignaled_ToTrue)
{
    auto fence = std::make_unique<gfx::backend::webgpu::core::Fence>(false);
    EXPECT_FALSE(fence->isSignaled());

    fence->signal();
    EXPECT_TRUE(fence->isSignaled());
}

TEST_F(WebGPUFenceTest, SetSignaled_ToFalse)
{
    auto fence = std::make_unique<gfx::backend::webgpu::core::Fence>(true);
    EXPECT_TRUE(fence->isSignaled());

    fence->reset();
    EXPECT_FALSE(fence->isSignaled());
}

TEST_F(WebGPUFenceTest, MultipleFences_IndependentState)
{
    auto fence1 = std::make_unique<gfx::backend::webgpu::core::Fence>(false);
    auto fence2 = std::make_unique<gfx::backend::webgpu::core::Fence>(true);

    EXPECT_FALSE(fence1->isSignaled());
    EXPECT_TRUE(fence2->isSignaled());

    fence1->signal();
    EXPECT_TRUE(fence1->isSignaled());
    EXPECT_TRUE(fence2->isSignaled());
}

TEST_F(WebGPUFenceTest, Destructor_CleansUpResources)
{
    {
        auto fence = std::make_unique<gfx::backend::webgpu::core::Fence>(true);
        EXPECT_TRUE(fence->isSignaled());
    }

    // If we reach here without crashing, cleanup succeeded
    SUCCEED();
}

TEST_F(WebGPUFenceTest, Wait_LastsItsTimeoutUnsignaled)
{
    gfx::backend::webgpu::core::Fence fence(false);
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(fence.wait(20'000'000));
    EXPECT_GE(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(20));
}

TEST_F(WebGPUFenceTest, Wait_EndsOnceAnotherThreadSignals)
{
    gfx::backend::webgpu::core::Fence fence(false);
    std::thread signaler([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        fence.signal();
    });
    EXPECT_TRUE(fence.wait(5'000'000'000)); // Fails rather than hangs
    signaler.join();
}

TEST_F(WebGPUFenceTest, Wait_TakesATimeoutPastTheClockAsInfinite)
{
    gfx::backend::webgpu::core::Fence fence(false);
    std::thread signaler([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        fence.signal();
    });
    EXPECT_TRUE(fence.wait(UINT64_MAX - 1));
    signaler.join();
}

} // anonymous namespace
