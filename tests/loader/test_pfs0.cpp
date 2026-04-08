#include <gtest/gtest.h>
#include "loader/pfs0.h"
#include "common/log.h"
#include <cstring>

using namespace aethernx;

static struct Pfs0LogInit { Pfs0LogInit() { log::init(); } } g_log_init;

static std::vector<u8> buildTestPfs0() {
    const char* str_table = "hello.txt\0world.bin\0";
    u32 str_table_size = 20;
    u32 file_count = 2;
    u32 header_size = 0x10 + file_count * 0x18;
    std::vector<u8> data(header_size + str_table_size + 5 + 8, 0);
    u8* p = data.data();
    std::memcpy(p, "PFS0", 4);
    std::memcpy(p + 4, &file_count, 4);
    std::memcpy(p + 8, &str_table_size, 4);
    u64 off0 = 0, sz0 = 5; u32 so0 = 0;
    std::memcpy(p + 0x10, &off0, 8); std::memcpy(p + 0x18, &sz0, 8); std::memcpy(p + 0x20, &so0, 4);
    u64 off1 = 5, sz1 = 8; u32 so1 = 10;
    std::memcpy(p + 0x10 + 0x18, &off1, 8); std::memcpy(p + 0x18 + 0x18, &sz1, 8); std::memcpy(p + 0x20 + 0x18, &so1, 4);
    std::memcpy(p + header_size, str_table, str_table_size);
    std::memcpy(p + header_size + str_table_size, "Hello", 5);
    std::memcpy(p + header_size + str_table_size + 5, "World!!!", 8);
    return data;
}

TEST(Pfs0Test, ParseHeader) {
    auto data = buildTestPfs0();
    Pfs0 pfs0;
    ASSERT_TRUE(pfs0.parse(data.data(), data.size()));
    EXPECT_EQ(pfs0.fileCount(), 2u);
}

TEST(Pfs0Test, FileNames) {
    auto data = buildTestPfs0();
    Pfs0 pfs0; pfs0.parse(data.data(), data.size());
    EXPECT_EQ(pfs0.fileName(0), "hello.txt");
    EXPECT_EQ(pfs0.fileName(1), "world.bin");
}

TEST(Pfs0Test, FileData) {
    auto data = buildTestPfs0();
    Pfs0 pfs0; pfs0.parse(data.data(), data.size());
    auto [p0, s0] = pfs0.fileData(0);
    ASSERT_NE(p0, nullptr); EXPECT_EQ(s0, 5u);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(p0), s0), "Hello");
    auto [p1, s1] = pfs0.fileData(1);
    ASSERT_NE(p1, nullptr); EXPECT_EQ(s1, 8u);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(p1), s1), "World!!!");
}

TEST(Pfs0Test, FindFile) {
    auto data = buildTestPfs0();
    Pfs0 pfs0; pfs0.parse(data.data(), data.size());
    EXPECT_EQ(pfs0.findFile("hello.txt"), 0);
    EXPECT_EQ(pfs0.findFile("world.bin"), 1);
    EXPECT_EQ(pfs0.findFile("nope"), -1);
}

TEST(Pfs0Test, InvalidMagic) {
    std::vector<u8> bad(64, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    Pfs0 pfs0;
    EXPECT_FALSE(pfs0.parse(bad.data(), bad.size()));
}
