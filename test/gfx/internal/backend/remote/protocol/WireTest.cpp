#include <backend/remote/protocol/Wire.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

namespace {

template <typename T>
gfx::backend::remote::protocol::Writer written(const T& value)
{
    gfx::backend::remote::protocol::Writer writer;
    writer.value(value);
    return writer;
}

// No padding or pointers on the wire
TEST(RemoteWireTest, AStructTakesOnlyItsPlainFields)
{
    GfxBufferDescriptor buffer{};
    buffer.label = "padded after sType";
    EXPECT_EQ(written(buffer).size(), sizeof(GfxStructureType) + sizeof(uint64_t) + sizeof(GfxBufferUsageFlags) + sizeof(GfxMemoryPropertyFlags));

    GfxCopyBufferToBufferDescriptor copy{};
    copy.source = reinterpret_cast<GfxBuffer>(uintptr_t{ 0x10 });
    copy.sourceOffset = 1;
    copy.destinationOffset = 2;
    copy.size = 3;
    const auto writer = written(copy);
    EXPECT_EQ(writer.size(), 3 * sizeof(uint64_t));

    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    GfxCopyBufferToBufferDescriptor decoded{};
    decoded.destination = reinterpret_cast<GfxBuffer>(uintptr_t{ 0x20 });
    reader.value(decoded);
    EXPECT_TRUE(reader.ok());
    EXPECT_EQ(decoded.source, nullptr);
    EXPECT_EQ(decoded.destination, nullptr);
    EXPECT_EQ(decoded.sourceOffset, 1u);
    EXPECT_EQ(decoded.destinationOffset, 2u);
    EXPECT_EQ(decoded.size, 3u);
}

// size_t is 4 bytes on 32-bit WebAssembly and 8 on 64-bit desktops
TEST(RemoteWireTest, SizeTTakesEightBytes)
{
    const auto writer = written(size_t{ 5 });
    EXPECT_EQ(writer.size(), 8u);
    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    EXPECT_EQ(reader.value<size_t>(), 5u);
}

TEST(RemoteWireTest, ABindGroupEntryTakesItsBufferRangeOnlyForABuffer)
{
    GfxBindGroupEntry buffer{};
    buffer.binding = 1;
    buffer.type = GFX_BIND_GROUP_ENTRY_TYPE_BUFFER;
    buffer.resource.buffer.offset = 256;
    buffer.resource.buffer.size = 64;
    const auto writer = written(buffer);
    EXPECT_EQ(writer.size(), 2 * sizeof(uint32_t) + sizeof(GfxBindGroupEntryType) + 2 * sizeof(uint64_t));
    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    const auto decoded = reader.value<GfxBindGroupEntry>();
    EXPECT_EQ(decoded.binding, 1u);
    EXPECT_EQ(decoded.resource.buffer.offset, 256u);
    EXPECT_EQ(decoded.resource.buffer.size, 64u);

    GfxBindGroupEntry sampler{};
    sampler.type = GFX_BIND_GROUP_ENTRY_TYPE_SAMPLER;
    EXPECT_EQ(written(sampler).size(), 2 * sizeof(uint32_t) + sizeof(GfxBindGroupEntryType));
}

} // namespace
