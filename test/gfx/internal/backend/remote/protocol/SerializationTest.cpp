#include <backend/remote/client/wire/ArgumentWriter.h>
#include <backend/remote/protocol/Signatures.h>
#include <backend/remote/server/wire/ArgumentReader.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <variant>

namespace {

// Sends an argument as the client does and reads it as the server does
class RemoteSerializationTest : public testing::Test {
protected:
    template <typename T>
    T roundTrip(T sent)
    {
        gfx::backend::remote::client::wire::ArgumentWriter clientArchive(writer);
        gfx::backend::remote::protocol::argument(clientArchive, sent);
        gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
        gfx::backend::remote::server::wire::ArgumentReader serverArchive(reader, arena, objects);
        T received{};
        gfx::backend::remote::protocol::argument(serverArchive, received);
        EXPECT_TRUE(reader.ok());
        EXPECT_EQ(reader.remaining(), 0u);
        EXPECT_FALSE(serverArchive.unknown());
        return received;
    }

    gfx::backend::remote::protocol::Writer writer;
    gfx::backend::remote::protocol::Arena arena;
    gfx::backend::remote::server::objects::ObjectTable objects;
};

TEST_F(RemoteSerializationTest, PlainFieldsAndTheLabelArrive)
{
    GfxBufferDescriptor descriptor{};
    descriptor.label = "vertices";
    descriptor.size = 1024;
    descriptor.usage = GFX_BUFFER_USAGE_VERTEX | GFX_BUFFER_USAGE_COPY_DST;
    descriptor.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;

    const GfxBufferDescriptor decoded = roundTrip(descriptor);
    EXPECT_STREQ(decoded.label, "vertices");
    EXPECT_NE(decoded.label, descriptor.label);
    EXPECT_EQ(decoded.size, 1024u);
    EXPECT_EQ(decoded.usage, descriptor.usage);
    EXPECT_EQ(decoded.memoryProperties, descriptor.memoryProperties);
}

TEST_F(RemoteSerializationTest, NestedArraysAndOptionalsArrive)
{
    const GfxVertexAttribute attributes[] = { { GFX_FORMAT_R32G32B32_FLOAT, 0, 0 }, { GFX_FORMAT_R32G32_FLOAT, 12, 1 } };
    GfxVertexBufferLayout layout{};
    layout.arrayStride = 20;
    layout.attributes = attributes;
    layout.attributeCount = 2;
    GfxVertexState vertex{};
    vertex.entryPoint = "vs_main";
    vertex.buffers = &layout;
    vertex.bufferCount = 1;
    GfxBlendState blend{};
    blend.color = { GFX_BLEND_OPERATION_ADD, GFX_BLEND_FACTOR_SRC_ALPHA, GFX_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA };
    const GfxColorTargetState targets[] = { { GFX_FORMAT_B8G8R8A8_UNORM, &blend, GFX_COLOR_WRITE_MASK_ALL }, { GFX_FORMAT_R8G8B8A8_UNORM, nullptr, GFX_COLOR_WRITE_MASK_ALL } };
    GfxFragmentState fragment{};
    fragment.entryPoint = "fs_main";
    fragment.targets = targets;
    fragment.targetCount = 2;
    GfxRenderPipelineDescriptor descriptor{};
    descriptor.vertex = &vertex;
    descriptor.fragment = &fragment;

    const GfxRenderPipelineDescriptor decoded = roundTrip(descriptor);
    ASSERT_NE(decoded.vertex, nullptr);
    EXPECT_STREQ(decoded.vertex->entryPoint, "vs_main");
    ASSERT_EQ(decoded.vertex->bufferCount, 1u);
    EXPECT_EQ(decoded.vertex->buffers[0].arrayStride, 20u);
    ASSERT_EQ(decoded.vertex->buffers[0].attributeCount, 2u);
    EXPECT_EQ(decoded.vertex->buffers[0].attributes[1].offset, 12u);
    EXPECT_EQ(decoded.vertex->buffers[0].attributes[1].shaderLocation, 1u);
    ASSERT_NE(decoded.fragment, nullptr);
    EXPECT_STREQ(decoded.fragment->entryPoint, "fs_main");
    ASSERT_EQ(decoded.fragment->targetCount, 2u);
    ASSERT_NE(decoded.fragment->targets[0].blend, nullptr);
    EXPECT_EQ(decoded.fragment->targets[0].blend->color.dstFactor, GFX_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
    EXPECT_EQ(decoded.fragment->targets[1].blend, nullptr);
    EXPECT_EQ(decoded.primitive, nullptr);
    EXPECT_EQ(decoded.depthStencil, nullptr);
}

TEST_F(RemoteSerializationTest, ANullArrayKeepsItsCount)
{
    GfxSubmitDescriptor descriptor{};
    descriptor.commandEncoderCount = 2;

    const GfxSubmitDescriptor decoded = roundTrip(descriptor);
    EXPECT_EQ(decoded.commandEncoders, nullptr);
    EXPECT_EQ(decoded.commandEncoderCount, 2u);
}

TEST_F(RemoteSerializationTest, ACountBeyondTheMessageFailsTheReader)
{
    writer.value(true);
    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    gfx::backend::remote::server::wire::ArgumentReader serverArchive(reader, arena, objects);
    const uint32_t* items = nullptr;
    uint32_t count = 1000;
    serverArchive.values(items, count);
    EXPECT_FALSE(reader.ok());
    EXPECT_EQ(items, nullptr);
    EXPECT_EQ(count, 0u);
}

TEST_F(RemoteSerializationTest, KnownExtensionsArriveAndOthersAreDropped)
{
    GfxBufferDescriptor unknown{};
    unknown.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    GfxRenderPassMultiviewDescriptor multiview{};
    multiview.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR;
    multiview.pNext = &unknown;
    multiview.viewMask = 0x3;
    GfxRenderPassDescriptor descriptor{};
    descriptor.pNext = &multiview;

    const GfxRenderPassDescriptor decoded = roundTrip(descriptor);
    ASSERT_NE(decoded.pNext, nullptr);
    const auto* extension = static_cast<const GfxRenderPassMultiviewDescriptor*>(decoded.pNext);
    EXPECT_EQ(extension->sType, GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR);
    EXPECT_EQ(extension->viewMask, 0x3u);
    EXPECT_EQ(extension->pNext, nullptr);
}

TEST_F(RemoteSerializationTest, AWgslSourceOfSizeZeroArrivesWithItsLength)
{
    const char* source = "@compute @workgroup_size(1) fn main() {}";
    GfxShaderDescriptor descriptor{};
    descriptor.sourceType = GFX_SHADER_SOURCE_WGSL;
    descriptor.code = source;
    descriptor.entryPoint = "main";

    const GfxShaderDescriptor decoded = roundTrip(descriptor);
    EXPECT_EQ(decoded.codeSize, std::strlen(source));
    EXPECT_EQ(std::string(static_cast<const char*>(decoded.code), decoded.codeSize), source);
    EXPECT_STREQ(decoded.entryPoint, "main");
}

TEST_F(RemoteSerializationTest, AnAbsentDescriptorStaysAbsent)
{
    EXPECT_EQ(roundTrip(static_cast<const GfxBufferDescriptor*>(nullptr)), nullptr);
    EXPECT_EQ(writer.size(), sizeof(bool));
}

TEST_F(RemoteSerializationTest, ATruncatedMessageFailsTheReader)
{
    GfxShaderDescriptor descriptor{};
    descriptor.label = "a label long enough to be cut";
    descriptor.entryPoint = "main";
    const GfxShaderDescriptor* sent = &descriptor;
    gfx::backend::remote::client::wire::ArgumentWriter clientArchive(writer);
    gfx::backend::remote::protocol::argument(clientArchive, sent);

    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size() / 2);
    gfx::backend::remote::server::wire::ArgumentReader serverArchive(reader, arena, objects);
    const GfxShaderDescriptor* received = nullptr;
    gfx::backend::remote::protocol::argument(serverArchive, received);
    EXPECT_FALSE(reader.ok());
}

TEST_F(RemoteSerializationTest, AListArrivesWithItsCount)
{
    const uint32_t offsets[] = { 256, 512 };

    const auto received = roundTrip(gfx::backend::remote::protocol::List<uint32_t>{ offsets, 2 });
    ASSERT_EQ(received.count, 2u);
    ASSERT_NE(received.items, nullptr);
    EXPECT_EQ(received.items[1], 512u);
}

TEST_F(RemoteSerializationTest, BytesArriveAsTheyWereSent)
{
    const char text[] = "pixels";

    const auto received = roundTrip(gfx::backend::remote::protocol::Bytes{ text, sizeof(text) });
    ASSERT_EQ(received.size, sizeof(text));
    ASSERT_NE(received.data, nullptr);
    EXPECT_STREQ(static_cast<const char*>(received.data), text);
}

TEST_F(RemoteSerializationTest, ARegionArrivesAsItsAlternative)
{
    gfx::link::TextureRegion region{};
    region.extent = { 256, 64, 1 };
    region.bytesPerRow = 1024;

    const gfx::link::Region received = roundTrip(gfx::link::Region(region));
    ASSERT_TRUE(std::holds_alternative<gfx::link::TextureRegion>(received));
    EXPECT_EQ(std::get<gfx::link::TextureRegion>(received).extent.height, 64u);
    EXPECT_EQ(std::get<gfx::link::TextureRegion>(received).bytesPerRow, 1024u);
}

TEST_F(RemoteSerializationTest, AnUnknownAlternativeFailsTheReader)
{
    writer.value(uint8_t{ 7 });
    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    gfx::backend::remote::server::wire::ArgumentReader serverArchive(reader, arena, objects);
    gfx::link::Region region;
    gfx::backend::remote::protocol::argument(serverArchive, region);
    EXPECT_FALSE(reader.ok());
}

TEST_F(RemoteSerializationTest, AnAdapterDescriptionArrives)
{
    gfx::backend::remote::protocol::AdapterDescription sent{};
    sent.name = "GPU";
    sent.vendorID = 0x10de;
    sent.queueFamilies = { { GFX_QUEUE_FLAG_GRAPHICS, 2 } };
    sent.extensions = { "first", "second" };
    writer.value(sent);

    gfx::backend::remote::protocol::Reader reader(writer.data(), writer.size());
    const auto received = reader.value<gfx::backend::remote::protocol::AdapterDescription>();
    EXPECT_TRUE(reader.ok());
    EXPECT_EQ(reader.remaining(), 0u);
    EXPECT_EQ(received.name, "GPU");
    EXPECT_EQ(received.vendorID, 0x10deu);
    ASSERT_EQ(received.queueFamilies.size(), 1u);
    EXPECT_EQ(received.queueFamilies[0].queueCount, 2u);
    EXPECT_EQ(received.extensions, sent.extensions);
}

} // namespace
