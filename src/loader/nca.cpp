#include "loader/nca.h"
#include "common/bytes.h"
#include "common/log.h"
#include "loader/crypto.h"
#include <cstring>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace aethernx {

bool NcaLoader::load(const u8* data, size_t size, const KeyManager& keys) {
    if (size < 0xC00) {
        LOG_ERROR(Loader, "NCA: File too small ({} bytes, need at least 0xC00)", size);
        return false;
    }
    nca_data_ = data;
    nca_size_ = size;
    if (!decryptHeader(data, keys)) return false;
    if (!deriveContentKey(keys)) return false;
    LOG_INFO(Loader, "NCA: Loaded ContentType={} ProgramId={:#018x} size={} bytes",
             static_cast<int>(header_.content_type), header_.program_id, header_.content_size);
    return true;
}

bool NcaLoader::decryptHeader(const u8* raw_header, const KeyManager& keys) {
    auto nca_header_key = keys.getKey("nca_header_key");
    if (!nca_header_key) { LOG_ERROR(Loader, "NCA: nca_header_key not found"); return false; }
    if (nca_header_key->size() != 32) { LOG_ERROR(Loader, "NCA: nca_header_key wrong size ({})", nca_header_key->size()); return false; }

    std::vector<u8> encrypted(raw_header, raw_header + 0xC00);
    auto decrypted = crypto::ncaXtsDecrypt(*nca_header_key, encrypted, 0x200, 0);
    if (decrypted.empty()) { LOG_ERROR(Loader, "NCA: Header decryption failed"); return false; }

    // NCA header starts at offset 0x200 (after two 0x100-byte RSA signatures)
    const u8* h = decrypted.data() + 0x200;

    std::memcpy(header_.magic, h, 4);
    if (std::memcmp(header_.magic, "NCA3", 4) != 0 && std::memcmp(header_.magic, "NCA2", 4) != 0) {
        LOG_ERROR(Loader, "NCA: Invalid magic: {:c}{:c}{:c}{:c}",
                  header_.magic[0], header_.magic[1], header_.magic[2], header_.magic[3]);
        return false;
    }

    header_.distribution_type = h[4];
    header_.content_type = static_cast<NcaContentType>(h[5]);
    header_.key_generation_old = h[6];
    header_.key_area_encryption_key_index = h[7];
    header_.content_size = readLE64(h + 8);
    header_.program_id = readLE64(h + 0x10);
    header_.key_generation = h[0x20];
    std::memcpy(header_.rights_id, h + 0x30, 16);

    for (int i = 0; i < 4; i++) {
        const u8* entry = h + 0x40 + i * 0x10;
        header_.fs_entries[i].start_offset = readLE32(entry);
        header_.fs_entries[i].end_offset = readLE32(entry + 4);
    }

    std::memcpy(header_.encrypted_key_area, h + 0x100, 64);

    for (int i = 0; i < 4; i++) {
        const u8* fsh = decrypted.data() + 0x400 + i * 0x200;
        header_.fs_headers[i].fs_type = static_cast<NcaFsType>(fsh[2]);
        header_.fs_headers[i].encryption_type = static_cast<NcaEncryptionType>(fsh[4]);
        std::memcpy(header_.fs_headers[i].section_ctr, fsh + 0x140, 8);
    }

    LOG_DEBUG(Loader, "NCA: Magic={:.4s} ContentType={} KeyGenOld={} KeyGen={} KeyAreaIdx={}",
              header_.magic, static_cast<int>(header_.content_type),
              header_.key_generation_old, header_.key_generation,
              header_.key_area_encryption_key_index);
    return true;
}

bool NcaLoader::deriveContentKey(const KeyManager& keys) {
    bool has_rights_id = false;
    for (int i = 0; i < 16; i++) { if (header_.rights_id[i] != 0) { has_rights_id = true; break; } }
    if (has_rights_id) {
        LOG_ERROR(Loader, "NCA: Titlekey-based encryption not yet supported");
        return false;
    }

    u8 effective_gen = std::max(header_.key_generation_old, header_.key_generation);
    u8 master_key_index = (effective_gen > 0) ? (effective_gen - 1) : 0;

    const char* key_types[] = {"application", "ocean", "system"};
    u8 kaek_idx = header_.key_area_encryption_key_index;
    if (kaek_idx > 2) { LOG_ERROR(Loader, "NCA: Invalid key area index: {}", kaek_idx); return false; }

    std::ostringstream ss;
    ss << "nca_key_area_key_" << key_types[kaek_idx] << "_"
       << std::setfill('0') << std::setw(2) << std::hex << static_cast<int>(master_key_index);
    std::string key_name = ss.str();

    auto kaek = keys.getKey(key_name);
    if (!kaek) { LOG_ERROR(Loader, "NCA: Key '{}' not found", key_name); return false; }

    std::vector<u8> encrypted_area(header_.encrypted_key_area, header_.encrypted_key_area + 64);
    auto decrypted_keys = crypto::aesEcbDecrypt(*kaek, encrypted_area);
    if (decrypted_keys.size() != 64) { LOG_ERROR(Loader, "NCA: Key area decryption failed"); return false; }

    content_key_.assign(decrypted_keys.begin() + 32, decrypted_keys.begin() + 48);
    LOG_DEBUG(Loader, "NCA: Derived content key using {} (master_key_index={})", key_name, master_key_index);
    return true;
}

std::vector<u8> NcaLoader::decryptSection(u32 section_index) const {
    if (section_index >= 4) return {};
    const auto& fs_entry = header_.fs_entries[section_index];
    if (fs_entry.start_offset == 0 && fs_entry.end_offset == 0) return {};

    u64 section_start = static_cast<u64>(fs_entry.start_offset) * 0x200;
    u64 section_end = static_cast<u64>(fs_entry.end_offset) * 0x200;
    u64 section_size = section_end - section_start;

    if (section_start + section_size > nca_size_) {
        LOG_ERROR(Loader, "NCA: Section {} extends beyond NCA", section_index);
        return {};
    }

    const auto& fs_header = header_.fs_headers[section_index];

    if (fs_header.encryption_type == NcaEncryptionType::None) {
        return std::vector<u8>(nca_data_ + section_start, nca_data_ + section_start + section_size);
    }

    if (fs_header.encryption_type == NcaEncryptionType::AesCtr) {
        if (content_key_.size() != 16) { LOG_ERROR(Loader, "NCA: No content key for CTR"); return {}; }
        std::vector<u8> encrypted(nca_data_ + section_start, nca_data_ + section_start + section_size);
        auto ctr = crypto::buildNcaCtr(fs_header.section_ctr, 0);
        std::vector<u8> iv(ctr.begin(), ctr.end());
        auto decrypted = crypto::aesCtrDecrypt(content_key_, iv, encrypted);
        LOG_DEBUG(Loader, "NCA: Decrypted section {} ({} bytes, AES-CTR)", section_index, decrypted.size());
        return decrypted;
    }

    LOG_WARN(Loader, "NCA: Unsupported encryption type {} for section {}",
             static_cast<int>(fs_header.encryption_type), section_index);
    return {};
}

} // namespace aethernx
