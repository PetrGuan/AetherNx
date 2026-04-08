#include <gtest/gtest.h>
#include "loader/key_manager.h"
#include "common/log.h"
#include <fstream>
#include <filesystem>

using namespace aethernx;

// Initialize logging once for all tests (no shutdown — avoids static destruction order crash)
static struct LogInit {
    LogInit() { log::init(); }
} g_log_init;

class KeyManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path() / "aethernx_test_keys";
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }

    void writeKeysFile(const std::string& content) {
        auto path = test_dir_ / "prod.keys";
        std::ofstream f(path);
        f << content;
    }

    std::filesystem::path test_dir_;
};

TEST_F(KeyManagerTest, ParseSimpleKeys) {
    writeKeysFile(
        "nca_header_key = 00112233445566778899AABBCCDDEEFF00112233445566778899AABBCCDDEEFF\n"
        "master_key_00  = AABBCCDDEEFF00112233445566778899\n"
    );
    KeyManager km;
    ASSERT_TRUE(km.loadFromFile(test_dir_ / "prod.keys"));

    auto header_key = km.getKey("nca_header_key");
    ASSERT_TRUE(header_key.has_value());
    EXPECT_EQ(header_key->size(), 32u);
    EXPECT_EQ((*header_key)[0], 0x00);
    EXPECT_EQ((*header_key)[1], 0x11);
    EXPECT_EQ((*header_key)[31], 0xFF);

    auto master = km.getKey("master_key_00");
    ASSERT_TRUE(master.has_value());
    EXPECT_EQ(master->size(), 16u);
    EXPECT_EQ((*master)[0], 0xAA);
}

TEST_F(KeyManagerTest, IgnoresCommentsAndBlankLines) {
    writeKeysFile(
        "; This is a comment\n"
        "\n"
        "master_key_00 = AABBCCDDEEFF00112233445566778899\n"
        "  \n"
        "; another comment\n"
    );
    KeyManager km;
    ASSERT_TRUE(km.loadFromFile(test_dir_ / "prod.keys"));
    EXPECT_TRUE(km.getKey("master_key_00").has_value());
}

TEST_F(KeyManagerTest, MissingKeyReturnsNullopt) {
    writeKeysFile("master_key_00 = AABBCCDDEEFF00112233445566778899\n");
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_FALSE(km.getKey("nonexistent_key").has_value());
}

TEST_F(KeyManagerTest, CaseInsensitiveKeyNames) {
    writeKeysFile("NCA_Header_Key = 00112233445566778899AABBCCDDEEFF00112233445566778899AABBCCDDEEFF\n");
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_TRUE(km.getKey("nca_header_key").has_value());
}

TEST_F(KeyManagerTest, HasKeyAreaKeys) {
    writeKeysFile(
        "nca_key_area_key_application_00 = 00112233445566778899AABBCCDDEEFF\n"
        "nca_key_area_key_ocean_00       = FFEEDDCCBBAA99887766554433221100\n"
        "nca_key_area_key_system_00      = 11223344556677889900AABBCCDDEEFF\n"
    );
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_TRUE(km.getKey("nca_key_area_key_application_00").has_value());
    EXPECT_TRUE(km.getKey("nca_key_area_key_ocean_00").has_value());
    EXPECT_TRUE(km.getKey("nca_key_area_key_system_00").has_value());
}
