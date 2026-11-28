#include <backend/remote/codec/FrameCodec.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace {

class RemoteFrameCodecTest : public testing::TestWithParam<gfx::backend::remote::codec::FrameEncoding> {
protected:
    void SetUp() override
    {
        layout = { 64, 32, gfx::backend::remote::codec::frameBytesPerRow(64, GFX_FORMAT_R8G8B8A8_UNORM), GFX_FORMAT_R8G8B8A8_UNORM };
        encoder = gfx::backend::remote::codec::createFrameEncoder(GetParam(), layout);
        decoder = gfx::backend::remote::codec::createFrameDecoder(GetParam(), layout);
        if (!encoder || !decoder) {
            GTEST_SKIP() << "This build lacks the encoding";
        }
        shown.resize(size_t{ layout.bytesPerRow } * layout.height);
    }

    std::vector<uint8_t> frame(uint8_t seed) const
    {
        std::vector<uint8_t> pixels(size_t{ layout.bytesPerRow } * layout.height);
        for (size_t i = 0; i < pixels.size(); ++i) {
            pixels[i] = static_cast<uint8_t>(i * seed + seed);
        }
        return pixels;
    }

    gfx::backend::remote::codec::FrameLayout layout{};
    std::unique_ptr<gfx::backend::remote::codec::FrameEncoder> encoder;
    std::unique_ptr<gfx::backend::remote::codec::FrameDecoder> decoder;
    std::vector<uint8_t> shown;
};

TEST_P(RemoteFrameCodecTest, EveryFrameOfASequenceArrivesIntact)
{
    for (const uint8_t seed : { 3, 3, 7, 1, 7 }) {
        const std::vector<uint8_t> pixels = frame(seed);
        const auto encoded = encoder->encode(pixels.data());
        ASSERT_TRUE(decoder->decode(encoded.data(), encoded.size(), shown.data()));
        EXPECT_EQ(shown, pixels);
    }
}

TEST_P(RemoteFrameCodecTest, BytesThatDoNotDecodeAreRefused)
{
    const uint8_t garbage[] = { 0xFF, 0x00, 0x13, 0x37 };
    EXPECT_FALSE(decoder->decode(garbage, sizeof(garbage), shown.data()));
}

INSTANTIATE_TEST_SUITE_P(Encodings, RemoteFrameCodecTest,
    testing::Values(gfx::backend::remote::codec::FrameEncoding::Raw, gfx::backend::remote::codec::FrameEncoding::DeltaLz4),
    [](const testing::TestParamInfo<gfx::backend::remote::codec::FrameEncoding>& info) {
        return info.param == gfx::backend::remote::codec::FrameEncoding::Raw ? "Raw" : "DeltaLz4";
    });

TEST(RemoteDeltaLz4Test, AnUnchangedFrameCostsAlmostNothing)
{
    const gfx::backend::remote::codec::FrameLayout layout{ 64, 32, 256, GFX_FORMAT_R8G8B8A8_UNORM };
    const auto encoder = gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::DeltaLz4, layout);
    if (!encoder) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_LZ4";
    }
    std::vector<uint8_t> pixels(size_t{ layout.bytesPerRow } * layout.height);
    for (size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = static_cast<uint8_t>(i * 5);
    }
    encoder->encode(pixels.data());
    EXPECT_LT(encoder->encode(pixels.data()).size(), pixels.size() / 50);
}

TEST(RemoteFrameEncodingTest, NamesPickAnEncoding)
{
    gfx::backend::remote::codec::FrameEncoding encoding{};
    EXPECT_TRUE(gfx::backend::remote::codec::parseFrameEncoding("raw", encoding));
    EXPECT_EQ(encoding, gfx::backend::remote::codec::FrameEncoding::Raw);
    EXPECT_TRUE(gfx::backend::remote::codec::parseFrameEncoding(nullptr, encoding));
    EXPECT_NE(gfx::backend::remote::codec::createFrameEncoder(encoding, { 64, 32, 256, GFX_FORMAT_R8G8B8A8_UNORM }), nullptr);
    EXPECT_FALSE(gfx::backend::remote::codec::parseFrameEncoding("h264", encoding));
}

TEST(RemoteFrameEncodingTest, RowsArePaddedForTheCopy)
{
    EXPECT_EQ(gfx::backend::remote::codec::frameBytesPerRow(64, GFX_FORMAT_R8G8B8A8_UNORM), 256u);
    EXPECT_EQ(gfx::backend::remote::codec::frameBytesPerRow(100, GFX_FORMAT_R8G8B8A8_UNORM), 512u);
}

} // namespace
