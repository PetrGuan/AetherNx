#include <gtest/gtest.h>
#include "loader/nso.h"
#include "common/log.h"
#include <cstring>
#include <lz4.h>

using namespace aethernx;

static struct NsoLogInit { NsoLogInit() { log::init(); } } g_log_init;

static std::vector<u8> buildTestNso() {
    // .text: 64 bytes of ARM64 NOP (0xD503201F)
    std::vector<u8> text_plain(64);
    for (int i = 0; i < 64; i += 4) {
        text_plain[i] = 0x1F; text_plain[i+1] = 0x20;
        text_plain[i+2] = 0x03; text_plain[i+3] = 0xD5;
    }
    int max_comp = LZ4_compressBound(64);
    std::vector<u8> text_comp(max_comp);
    int comp_size = LZ4_compress_default(
        reinterpret_cast<const char*>(text_plain.data()),
        reinterpret_cast<char*>(text_comp.data()), 64, max_comp);
    text_comp.resize(comp_size);

    std::vector<u8> nso(0x100 + comp_size, 0);
    u8* h = nso.data();
    std::memcpy(h, "NSO0", 4);
    u32 flags = 0x01; std::memcpy(h + 0x0C, &flags, 4);
    u32 tfo = 0x100; std::memcpy(h + 0x10, &tfo, 4);
    u32 tmo = 0; std::memcpy(h + 0x14, &tmo, 4);
    u32 tds = 64; std::memcpy(h + 0x18, &tds, 4);
    u32 tcs = static_cast<u32>(comp_size); std::memcpy(h + 0x60, &tcs, 4);
    std::memcpy(nso.data() + 0x100, text_comp.data(), comp_size);
    return nso;
}

TEST(NsoTest, ParseHeader) {
    auto data = buildTestNso();
    NsoLoader nso;
    ASSERT_TRUE(nso.load(data.data(), data.size()));
    EXPECT_EQ(nso.textDecompressedSize(), 64u);
}

TEST(NsoTest, DecompressText) {
    auto data = buildTestNso();
    NsoLoader nso; nso.load(data.data(), data.size());
    const auto& text = nso.textSegment();
    ASSERT_EQ(text.size(), 64u);
    for (int i = 0; i < 64; i += 4) {
        EXPECT_EQ(text[i], 0x1F); EXPECT_EQ(text[i+1], 0x20);
        EXPECT_EQ(text[i+2], 0x03); EXPECT_EQ(text[i+3], 0xD5);
    }
}

TEST(NsoTest, InvalidMagic) {
    std::vector<u8> bad(0x100, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    NsoLoader nso;
    EXPECT_FALSE(nso.load(bad.data(), bad.size()));
}
