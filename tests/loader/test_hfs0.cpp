#include <gtest/gtest.h>
#include "loader/hfs0.h"
#include "common/log.h"
#include <cstring>

using namespace aethernx;

static struct Hfs0LogInit { Hfs0LogInit() { log::init(); } } g_log_init;

static std::vector<u8> buildTestHfs0() {
    u32 file_count = 1;
    u32 str_table_size = 12;  // "test.nca\0" padded to 4-byte alignment
    u32 header_size = 0x10 + file_count * 0x40;
    std::vector<u8> data(header_size + str_table_size + 16, 0);
    u8* p = data.data();
    std::memcpy(p, "HFS0", 4);
    std::memcpy(p + 4, &file_count, 4);
    std::memcpy(p + 8, &str_table_size, 4);
    u64 off = 0, sz = 16; u32 so = 0, hr = 16;
    std::memcpy(p + 0x10, &off, 8);
    std::memcpy(p + 0x18, &sz, 8);
    std::memcpy(p + 0x20, &so, 4);
    std::memcpy(p + 0x24, &hr, 4);
    std::memcpy(p + header_size, "test.nca", 9);
    std::memset(p + header_size + str_table_size, 0xAA, 16);
    return data;
}

TEST(Hfs0Test, ParseHeader) {
    auto data = buildTestHfs0();
    Hfs0 hfs0;
    ASSERT_TRUE(hfs0.parse(data.data(), data.size()));
    EXPECT_EQ(hfs0.fileCount(), 1u);
}

TEST(Hfs0Test, FileName) {
    auto data = buildTestHfs0();
    Hfs0 hfs0; hfs0.parse(data.data(), data.size());
    EXPECT_EQ(hfs0.fileName(0), "test.nca");
}

TEST(Hfs0Test, FileData) {
    auto data = buildTestHfs0();
    Hfs0 hfs0; hfs0.parse(data.data(), data.size());
    auto [ptr, size] = hfs0.fileData(0);
    ASSERT_NE(ptr, nullptr); EXPECT_EQ(size, 16u);
    EXPECT_EQ(ptr[0], 0xAA);
}

TEST(Hfs0Test, InvalidMagic) {
    std::vector<u8> bad(128, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    Hfs0 hfs0;
    EXPECT_FALSE(hfs0.parse(bad.data(), bad.size()));
}
