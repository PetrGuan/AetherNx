#pragma once

#include "common/types.h"
#include <array>
#include <vector>

namespace aethernx::crypto {

// AES-128-ECB decrypt. Key must be 16 bytes. Data length must be multiple of 16.
std::vector<u8> aesEcbDecrypt(const std::vector<u8>& key, const std::vector<u8>& data);

// AES-128-CTR decrypt. Key must be 16 bytes, iv must be 16 bytes.
std::vector<u8> aesCtrDecrypt(const std::vector<u8>& key, const std::vector<u8>& iv,
                               const std::vector<u8>& data);

// Standard AES-128-XTS decrypt/encrypt. Key must be 32 bytes (cipher + tweak).
std::vector<u8> aesXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);
std::vector<u8> aesXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);

// NCA-specific AES-128-XTS with big-endian tweak (Nintendo's non-standard format).
std::vector<u8> ncaXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);
std::vector<u8> ncaXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);

// Build AES-CTR counter for NCA section decryption.
std::array<u8, 16> buildNcaCtr(const u8* section_ctr, u64 offset);

} // namespace aethernx::crypto
