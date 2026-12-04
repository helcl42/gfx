#include <common/Timeout.h>

#include <gtest/gtest.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace {

TEST(TimeoutTest, DeadlineAfter_PastTheClockIsInfinite)
{
    EXPECT_EQ(gfx::common::deadlineAfter(UINT64_MAX), std::chrono::steady_clock::time_point::max());
    EXPECT_EQ(gfx::common::deadlineAfter(UINT64_MAX - 1), std::chrono::steady_clock::time_point::max());
}

TEST(TimeoutTest, DeadlineAfter_ZeroIsNow)
{
    const auto before = std::chrono::steady_clock::now();
    const auto deadline = gfx::common::deadlineAfter(0);
    EXPECT_GE(deadline, before);
    EXPECT_LE(deadline, std::chrono::steady_clock::now());
}

TEST(TimeoutTest, RemainingNs_InfiniteStaysAndSpentIsZero)
{
    const auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(gfx::common::remainingNs(start, UINT64_MAX), UINT64_MAX);
    EXPECT_EQ(gfx::common::remainingNs(start - std::chrono::seconds(1), 1'000), 0u);
}

TEST(TimeoutTest, WaitFor_EndsOnceReadyOrAtTheTimeout)
{
    std::mutex mutex;
    std::condition_variable condition;
    std::unique_lock<std::mutex> lock(mutex);
    EXPECT_TRUE(gfx::common::waitFor(condition, lock, UINT64_MAX - 1, [] { return true; }));
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(gfx::common::waitFor(condition, lock, 20'000'000, [] { return false; }));
    EXPECT_GE(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(20));
}

} // namespace
