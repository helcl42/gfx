#include <backend/remote/codec/FrameCodec.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

namespace {

class RemoteFrameCodecTest : public testing::TestWithParam<gfx::backend::remote::codec::FrameEncoding> {
protected:
    void SetUp() override
    {
        layout = gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM);
        encoder = gfx::backend::remote::codec::createFrameEncoder(GetParam(), layout);
        decoder = gfx::backend::remote::codec::createFrameDecoder(GetParam(), layout);
        if (!encoder || !decoder) {
            GTEST_SKIP() << "This build lacks the encoding";
        }
        shown.resize(layout.size);
    }

    std::vector<uint8_t> frame(uint8_t seed) const
    {
        std::vector<uint8_t> pixels(layout.size);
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
    const gfx::backend::remote::codec::FrameLayout layout = gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM);
    const auto encoder = gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::DeltaLz4, layout);
    if (!encoder) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_LZ4";
    }
    std::vector<uint8_t> pixels(layout.size);
    for (size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = static_cast<uint8_t>(i * 5);
    }
    encoder->encode(pixels.data());
    EXPECT_LT(encoder->encode(pixels.data()).size(), pixels.size() / 50);
}

// A smooth picture, as rendered frames mostly are; alpha zero, to show it decodes opaque
std::vector<uint8_t> gradient(const gfx::backend::remote::codec::FrameLayout& layout)
{
    std::vector<uint8_t> pixels(layout.size);
    for (uint32_t y = 0; y < layout.height; ++y) {
        for (uint32_t x = 0; x < layout.width; ++x) {
            uint8_t* pixel = &pixels[size_t{ y } * layout.bytesPerRow + size_t{ x } * 4];
            pixel[0] = static_cast<uint8_t>(x * 4);
            pixel[1] = static_cast<uint8_t>(y * 8);
            pixel[2] = 128;
            pixel[3] = 0;
        }
    }
    return pixels;
}

TEST(RemoteJpegTest, AFrameArrivesCloseAndOpaque)
{
    for (const GfxFormat format : { GFX_FORMAT_R8G8B8A8_UNORM, GFX_FORMAT_B8G8R8A8_UNORM_SRGB }) {
        const gfx::backend::remote::codec::FrameLayout layout = gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, format);
        const auto encoder = gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout);
        const auto decoder = gfx::backend::remote::codec::createFrameDecoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout);
        if (!encoder || !decoder) {
            GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
        }
        const std::vector<uint8_t> pixels = gradient(layout);
        const auto encoded = encoder->encode(pixels.data());
        EXPECT_LT(encoded.size(), size_t{ layout.width } * layout.height);

        std::vector<uint8_t> shown(pixels.size());
        ASSERT_TRUE(decoder->decode(encoded.data(), encoded.size(), shown.data()));
        int largestError = 0;
        bool opaque = true;
        for (uint32_t y = 0; y < layout.height; ++y) {
            for (uint32_t x = 0; x < layout.width; ++x) {
                const size_t pixel = size_t{ y } * layout.bytesPerRow + size_t{ x } * 4;
                for (size_t channel = 0; channel < 3; ++channel) {
                    largestError = std::max(largestError, std::abs(shown[pixel + channel] - pixels[pixel + channel]));
                }
                opaque = opaque && shown[pixel + 3] == 255;
            }
        }
        EXPECT_LE(largestError, 8) << "format " << format;
        EXPECT_TRUE(opaque) << "format " << format;
    }
}

TEST(RemoteJpegTest, OnlyEightBitColorImagesAreCarried)
{
    const gfx::backend::remote::codec::FrameLayout layout = gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R16G16B16A16_FLOAT);
    EXPECT_EQ(gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout), nullptr);
    EXPECT_EQ(gfx::backend::remote::codec::createFrameDecoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout), nullptr);
    const gfx::backend::remote::codec::FrameLayout noImage{ 4096, 0, 0, 0, GFX_FORMAT_UNDEFINED };
    EXPECT_EQ(gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, noImage), nullptr);
    EXPECT_NE(gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Raw, noImage), nullptr);
}

TEST(RemoteJpegTest, BytesThatDoNotDecodeAreRefused)
{
    const gfx::backend::remote::codec::FrameLayout small = gfx::backend::remote::codec::swapchainLayout({ 32, 32 }, GFX_FORMAT_R8G8B8A8_UNORM);
    const gfx::backend::remote::codec::FrameLayout large = gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM);
    const auto encoder = gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, small);
    const auto decoder = gfx::backend::remote::codec::createFrameDecoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, large);
    if (!encoder || !decoder) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
    }
    std::vector<uint8_t> shown(large.size);
    const std::vector<uint8_t> pixels = gradient(small);
    const auto encoded = encoder->encode(pixels.data());
    EXPECT_FALSE(decoder->decode(encoded.data(), encoded.size(), shown.data()));
    const uint8_t garbage[] = { 0xFF, 0xD8, 0x13, 0x37 };
    EXPECT_FALSE(decoder->decode(garbage, sizeof(garbage), shown.data()));
}

// As a link stages it: every row padded for the copy but the last
TEST(RemoteJpegTest, AnImageWithAnUnpaddedLastRowArrives)
{
    const gfx::backend::remote::codec::FrameLayout layout{ 512 * 31 + 400, 100, 32, 512, GFX_FORMAT_R8G8B8A8_UNORM };
    const auto encoder = gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout);
    const auto decoder = gfx::backend::remote::codec::createFrameDecoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout);
    if (!encoder || !decoder) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
    }
    const std::vector<uint8_t> pixels = gradient(layout);
    const auto encoded = encoder->encode(pixels.data());
    std::vector<uint8_t> shown(layout.size);
    ASSERT_TRUE(decoder->decode(encoded.data(), encoded.size(), shown.data()));
    for (size_t channel = 1; channel <= 3; ++channel) {
        EXPECT_LE(std::abs(shown[shown.size() - 1 - channel] - pixels[pixels.size() - 1 - channel]), 8) << "channel " << channel;
    }
    EXPECT_EQ(shown.back(), 255);
}

TEST(RemoteJpegTest, RowsBeyondTheBytesAreRefused)
{
    gfx::backend::remote::codec::FrameLayout layout{ 512 * 31 + 400, 100, 32, 512, GFX_FORMAT_R8G8B8A8_UNORM };
    if (!gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout)) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
    }
    --layout.size;
    EXPECT_EQ(gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout), nullptr);
    EXPECT_EQ(gfx::backend::remote::codec::createFrameDecoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, layout), nullptr);
}

TEST(RemoteFrameEncodingTest, NamesPickAnEncoding)
{
    gfx::backend::remote::codec::FrameEncoding encoding{};
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding("raw", encoding));
    EXPECT_EQ(encoding, gfx::backend::remote::codec::FrameEncoding::Raw);
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding(nullptr, encoding));
    EXPECT_NE(gfx::backend::remote::codec::createFrameEncoder(encoding, gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM)), nullptr);
    EXPECT_FALSE(gfx::backend::remote::codec::toFrameEncoding("h264", encoding));
}

TEST(RemoteFrameEncodingTest, JpegIsNamedJpeg)
{
    if (!gfx::backend::remote::codec::createFrameEncoder(gfx::backend::remote::codec::FrameEncoding::Jpeg, gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM))) {
        GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
    }
    gfx::backend::remote::codec::FrameEncoding encoding{};
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding("jpeg", encoding));
    EXPECT_EQ(encoding, gfx::backend::remote::codec::FrameEncoding::Jpeg);
}

// Each public encoding maps to its own; only the ones this build has
TEST(RemoteFrameEncodingTest, FrameEncodingsPickAnEncoding)
{
    gfx::backend::remote::codec::FrameEncoding encoding{};
    gfx::backend::remote::codec::FrameEncoding fallback{};
    ASSERT_TRUE(gfx::backend::remote::codec::toFrameEncoding(nullptr, fallback));
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding(GFX_FRAME_ENCODING_DEFAULT, encoding));
    EXPECT_EQ(encoding, fallback);
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding(GFX_FRAME_ENCODING_RAW, encoding));
    EXPECT_EQ(encoding, gfx::backend::remote::codec::FrameEncoding::Raw);
    for (const auto [frameEncoding, expected] : { std::pair{ GFX_FRAME_ENCODING_DELTA_LZ4, gfx::backend::remote::codec::FrameEncoding::DeltaLz4 },
             std::pair{ GFX_FRAME_ENCODING_JPEG, gfx::backend::remote::codec::FrameEncoding::Jpeg } }) {
        const bool built = gfx::backend::remote::codec::createFrameEncoder(expected, gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM)) != nullptr;
        EXPECT_EQ(gfx::backend::remote::codec::toFrameEncoding(frameEncoding, encoding), built);
        if (built) {
            EXPECT_EQ(encoding, expected);
        }
    }
    EXPECT_FALSE(gfx::backend::remote::codec::toFrameEncoding(GFX_FRAME_ENCODING_MAX_ENUM, encoding));
}

TEST(RemoteFrameEncodingTest, LinkEncodingsPickAnEncoding)
{
    gfx::backend::remote::codec::FrameEncoding encoding{};
    gfx::backend::remote::codec::FrameEncoding fallback{};
    ASSERT_TRUE(gfx::backend::remote::codec::toFrameEncoding(nullptr, fallback));
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding(GFX_LINK_ENCODING_DEFAULT, encoding));
    EXPECT_EQ(encoding, fallback);
    EXPECT_TRUE(gfx::backend::remote::codec::toFrameEncoding(GFX_LINK_ENCODING_RAW, encoding));
    EXPECT_EQ(encoding, gfx::backend::remote::codec::FrameEncoding::Raw);
    for (const auto [linkEncoding, expected] : { std::pair{ GFX_LINK_ENCODING_DELTA_LZ4, gfx::backend::remote::codec::FrameEncoding::DeltaLz4 },
             std::pair{ GFX_LINK_ENCODING_JPEG, gfx::backend::remote::codec::FrameEncoding::Jpeg } }) {
        const bool built = gfx::backend::remote::codec::createFrameEncoder(expected, gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM)) != nullptr;
        EXPECT_EQ(gfx::backend::remote::codec::toFrameEncoding(linkEncoding, encoding), built);
        if (built) {
            EXPECT_EQ(encoding, expected);
        }
    }
    EXPECT_FALSE(gfx::backend::remote::codec::toFrameEncoding(GFX_LINK_ENCODING_MAX_ENUM, encoding));
}

TEST(RemoteFrameEncodingTest, SwapchainRowsArePaddedForTheCopy)
{
    EXPECT_EQ(gfx::backend::remote::codec::swapchainLayout({ 64, 32 }, GFX_FORMAT_R8G8B8A8_UNORM).bytesPerRow, 256u);
    const gfx::backend::remote::codec::FrameLayout layout = gfx::backend::remote::codec::swapchainLayout({ 100, 32 }, GFX_FORMAT_R8G8B8A8_UNORM);
    EXPECT_EQ(layout.bytesPerRow, 512u);
    EXPECT_EQ(layout.size, 512u * 32);
}

} // namespace
