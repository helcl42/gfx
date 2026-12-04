#include <backend/remote/server/ObjectTable.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

// An instance (1), its adapter (2), a device of the adapter (3) and a buffer of the device (4);
// the adapter belongs to the instance, so the table never releases it on its own
class RemoteObjectTableTest : public testing::Test {
protected:
    void SetUp() override
    {
        own(1, 0);
        objects.put(2, 1, &object);
        own(3, 2);
        own(4, 3);
    }

    void own(uint64_t id, uint64_t parent)
    {
        objects.put(id, parent, &object, [this, id] { released.push_back(id); });
    }

    gfx::backend::remote::server::ObjectTable objects;
    std::vector<uint64_t> released;
    int object{};
};

TEST_F(RemoteObjectTableTest, ReleasesNewestFirst)
{
    EXPECT_EQ(objects.releaseAll(), 3u);
    EXPECT_EQ(released, (std::vector<uint64_t>{ 4, 3, 1 }));
}

TEST_F(RemoteObjectTableTest, ReleasesNothingTheClientDestroyed)
{
    objects.erase(4);
    objects.releaseAll();
    EXPECT_EQ(released, (std::vector<uint64_t>{ 3, 1 }));
}

TEST_F(RemoteObjectTableTest, LeavesTheObjectsOfADestroyedParent)
{
    objects.erase(3);
    EXPECT_EQ(objects.releaseAll(), 1u);
    EXPECT_EQ(released, std::vector<uint64_t>{ 1 });
}

TEST_F(RemoteObjectTableTest, AttachedFollowsTheParentsUpToTheInstance)
{
    EXPECT_TRUE(objects.attached(4));
    objects.erase(1);
    EXPECT_FALSE(objects.attached(4));
    EXPECT_FALSE(objects.attached(2));
}

TEST_F(RemoteObjectTableTest, TellsWhetherAnObjectHasDescendants)
{
    EXPECT_TRUE(objects.hasDescendants(1));
    EXPECT_TRUE(objects.hasDescendants(3));
    EXPECT_FALSE(objects.hasDescendants(4));
    objects.erase(4);
    EXPECT_FALSE(objects.hasDescendants(3));
    objects.erase(3);
    EXPECT_FALSE(objects.hasDescendants(1));
}

// A texture (5) of the device, with a view (6) that outlives it
TEST_F(RemoteObjectTableTest, OrphansMoveToTheirGrandparentWhichStillOutlivesThem)
{
    own(5, 3);
    own(6, 5);
    objects.erase(4);
    objects.orphanChildren(5);
    EXPECT_FALSE(objects.hasDescendants(5));
    objects.erase(5);
    EXPECT_TRUE(objects.hasDescendants(3));
    objects.releaseAll();
    EXPECT_EQ(released, (std::vector<uint64_t>{ 6, 3, 1 }));
}

// The same texture (5) and view (6)
TEST_F(RemoteObjectTableTest, AnOrphanCanOnlyBeTaken)
{
    own(5, 3);
    own(6, 5);
    objects.orphanChildren(5);
    EXPECT_EQ(objects.get<int*>(6), nullptr);
    EXPECT_EQ(objects.take<int*>(6), &object);
    EXPECT_EQ(objects.take<int*>(6), nullptr);
}

TEST_F(RemoteObjectTableTest, IsEmptyAfterReleasing)
{
    objects.releaseAll();
    EXPECT_EQ(objects.get<int*>(1), nullptr);
    EXPECT_EQ(objects.releaseAll(), 0u);
}

} // namespace
