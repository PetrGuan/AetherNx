#include <gtest/gtest.h>
#include "loader/crypto.h"
#include "common/log.h"

using namespace aethernx;
using namespace aethernx::crypto;

static struct CryptoLogInit { CryptoLogInit() { log::init(); } } g_log_init;

TEST(CryptoTest, AesEcbDecrypt) {
    // NIST AES-128 ECB test vector
    std::vector<u8> key = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    std::vector<u8> ciphertext = {0x3a,0xd7,0x7b,0xb4,0x0d,0x7a,0x36,0x60,0xa8,0x9e,0xca,0xf3,0x24,0x66,0xef,0x97};
    std::vector<u8> expected = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
    auto result = aesEcbDecrypt(key, ciphertext);
    ASSERT_EQ(result.size(), expected.size());
    EXPECT_EQ(result, expected);
}

TEST(CryptoTest, AesCtrDecrypt) {
    // NIST SP 800-38A F.5.2
    std::vector<u8> key = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    std::vector<u8> iv = {0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xfb,0xfc,0xfd,0xfe,0xff};
    std::vector<u8> ciphertext = {0x87,0x4d,0x61,0x91,0xb6,0x20,0xe3,0x26,0x1b,0xef,0x68,0x64,0x99,0x0d,0xb6,0xce};
    std::vector<u8> expected = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
    auto result = aesCtrDecrypt(key, iv, ciphertext);
    ASSERT_EQ(result.size(), expected.size());
    EXPECT_EQ(result, expected);
}

TEST(CryptoTest, AesXtsRoundtrip) {
    // XTS requires the two 16-byte key halves to differ (OpenSSL enforces this)
    std::vector<u8> key(32);
    for (int i = 0; i < 16; i++) key[i] = 0x01;
    for (int i = 16; i < 32; i++) key[i] = 0x02;
    std::vector<u8> plaintext(512, 0x42);
    auto encrypted = aesXtsEncrypt(key, plaintext, 512, 0);
    ASSERT_EQ(encrypted.size(), 512u);
    EXPECT_NE(encrypted, plaintext);
    auto decrypted = aesXtsDecrypt(key, encrypted, 512, 0);
    ASSERT_EQ(decrypted.size(), 512u);
    EXPECT_EQ(decrypted, plaintext);
}

TEST(CryptoTest, NcaXtsRoundtrip) {
    // XTS requires the two 16-byte key halves to differ (OpenSSL enforces this)
    std::vector<u8> key(32);
    for (int i = 0; i < 16; i++) key[i] = 0xAB;
    for (int i = 16; i < 32; i++) key[i] = 0xCD;
    std::vector<u8> data(0x200, 0xCD);
    auto enc = ncaXtsEncrypt(key, data, 0x200, 0);
    auto dec = ncaXtsDecrypt(key, enc, 0x200, 0);
    EXPECT_EQ(dec, data);
    // Different sectors produce different ciphertext
    auto enc0 = ncaXtsEncrypt(key, data, 0x200, 0);
    auto enc1 = ncaXtsEncrypt(key, data, 0x200, 1);
    EXPECT_NE(enc0, enc1);
}

TEST(CryptoTest, BuildNcaCtr) {
    u8 section_ctr[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    auto ctr = buildNcaCtr(section_ctr, 0x100);
    // Upper 8: reversed section_ctr
    EXPECT_EQ(ctr[0], 0x08);
    EXPECT_EQ(ctr[7], 0x01);
    // Lower 8: 0x100 >> 4 = 0x10 in big-endian
    EXPECT_EQ(ctr[15], 0x10);
    EXPECT_EQ(ctr[14], 0x00);
}
