#include "loader/xci.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>
#include <algorithm>

namespace aethernx {

bool XciLoader::load(const std::filesystem::path& path) {
    if (!mapped_file_.open(path)) {
        LOG_ERROR(Loader, "XCI: Failed to memory-map {}", path.string());
        return false;
    }
    LOG_INFO(Loader, "XCI: Mapped {} bytes from {}", mapped_file_.size(), path.string());
    if (!parseCardHeader()) return false;
    if (!parseRootPartition()) return false;
    if (!parseSecurePartition()) return false;
    return true;
}

bool XciLoader::parseCardHeader() {
    if (mapped_file_.size() < 0x1200) {
        LOG_ERROR(Loader, "XCI: File too small for CardHeader");
        return false;
    }
    // XCI layout: 0x0000-0x0FFF = CardKeyArea (initial data, 4KB)
    //             0x1000-0x11FF = CardHeader (RSA sig 0x100 + header 0x100)
    // HEAD magic is at CardHeader + 0x100 = absolute offset 0x1100
    // PartitionFsHeaderAddress is at HEAD + 0x30 = absolute offset 0x1130
    // See: https://switchbrew.org/wiki/XCI
    const u8* magic_ptr = mapped_file_.data() + 0x1100;
    if (std::memcmp(magic_ptr, "HEAD", 4) != 0) {
        LOG_ERROR(Loader, "XCI: Invalid CardHeader magic");
        return false;
    }
    partition_fs_header_offset_ = readLE64(magic_ptr + 0x30);
    u64 partition_fs_header_size = readLE64(magic_ptr + 0x38);
    LOG_DEBUG(Loader, "XCI: PartitionFs at offset {:#x}, size {:#x}",
              partition_fs_header_offset_, partition_fs_header_size);
    return true;
}

bool XciLoader::parseRootPartition() {
    if (partition_fs_header_offset_ >= mapped_file_.size()) {
        LOG_ERROR(Loader, "XCI: Root HFS0 offset beyond file size");
        return false;
    }
    const u8* root_data = mapped_file_.data() + partition_fs_header_offset_;
    size_t remaining = mapped_file_.size() - static_cast<size_t>(partition_fs_header_offset_);
    if (!root_hfs0_.parse(root_data, remaining)) {
        LOG_ERROR(Loader, "XCI: Failed to parse root HFS0");
        return false;
    }
    LOG_INFO(Loader, "XCI: Root partition has {} sub-partitions", root_hfs0_.fileCount());
    for (u32 i = 0; i < root_hfs0_.fileCount(); i++) {
        auto [ptr, size] = root_hfs0_.fileData(i);
        LOG_DEBUG(Loader, "  Partition: {} ({} bytes)", root_hfs0_.fileName(i), size);
    }
    return true;
}

bool XciLoader::parseSecurePartition() {
    int secure_idx = root_hfs0_.findFile("secure");
    if (secure_idx < 0) {
        LOG_ERROR(Loader, "XCI: 'secure' partition not found");
        return false;
    }
    auto [data, size] = root_hfs0_.fileData(secure_idx);
    if (!secure_hfs0_.parse(data, size)) {
        LOG_ERROR(Loader, "XCI: Failed to parse secure partition HFS0");
        return false;
    }
    LOG_INFO(Loader, "XCI: Secure partition has {} files", secure_hfs0_.fileCount());
    return true;
}

std::pair<const u8*, size_t> XciLoader::getSecureFile(const std::string& name) const {
    int idx = secure_hfs0_.findFile(name);
    if (idx < 0) return {nullptr, 0};
    return secure_hfs0_.fileData(idx);
}

std::vector<std::string> XciLoader::listSecureFiles() const {
    std::vector<std::string> names;
    for (u32 i = 0; i < secure_hfs0_.fileCount(); i++) {
        names.push_back(secure_hfs0_.fileName(i));
    }
    return names;
}

std::pair<const u8*, size_t> XciLoader::getNcaByContentId(const std::string& content_id) const {
    std::string filename = content_id + ".nca";
    auto result = getSecureFile(filename);
    if (result.first) return result;

    // Case-insensitive fallback
    std::string lower_id = content_id;
    std::transform(lower_id.begin(), lower_id.end(), lower_id.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    for (u32 i = 0; i < secure_hfs0_.fileCount(); i++) {
        std::string fname = secure_hfs0_.fileName(i);
        std::string lower_fname = fname;
        std::transform(lower_fname.begin(), lower_fname.end(), lower_fname.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if (lower_fname == lower_id + ".nca") {
            return secure_hfs0_.fileData(i);
        }
    }
    return {nullptr, 0};
}

} // namespace aethernx
