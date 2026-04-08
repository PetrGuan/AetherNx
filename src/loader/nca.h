#pragma once

#include "common/types.h"
#include "loader/key_manager.h"
#include <string>
#include <vector>

namespace aethernx {

enum class NcaContentType : u8 {
    Program = 0, Meta = 1, Control = 2, Manual = 3, Data = 4, PublicData = 5,
};

enum class NcaFsType : u8 { RomFs = 0, PartitionFs = 1 };

enum class NcaEncryptionType : u8 {
    Auto = 0, None = 1, AesXts = 2, AesCtr = 3, AesCtrEx = 4,
};

struct NcaFsEntry {
    u32 start_offset;  // in 0x200 media units
    u32 end_offset;
};

struct NcaFsHeader {
    NcaFsType fs_type;
    NcaEncryptionType encryption_type;
    u8 section_ctr[8];
};

struct NcaHeader {
    char magic[4];
    u8 distribution_type;
    NcaContentType content_type;
    u8 key_generation_old;
    u8 key_area_encryption_key_index;
    u64 content_size;
    u64 program_id;
    u8 key_generation;
    u8 rights_id[16];
    NcaFsEntry fs_entries[4];
    u8 encrypted_key_area[64];
    NcaFsHeader fs_headers[4];
};

class NcaLoader {
public:
    bool load(const u8* data, size_t size, const KeyManager& keys);
    NcaContentType contentType() const { return header_.content_type; }
    u64 programId() const { return header_.program_id; }
    std::vector<u8> decryptSection(u32 section_index) const;
    // NOTE: Loads entire section into memory. Fine for ExeFS (~few MB).
    // For RomFS (potentially multi-GB), Phase 2+ must use streaming decryption.
    std::vector<u8> getExeFs() const { return decryptSection(0); }
    const NcaHeader& header() const { return header_; }

private:
    bool decryptHeader(const u8* raw_header, const KeyManager& keys);
    bool deriveContentKey(const KeyManager& keys);

    NcaHeader header_{};
    std::vector<u8> content_key_;
    const u8* nca_data_ = nullptr;
    size_t nca_size_ = 0;
};

} // namespace aethernx
