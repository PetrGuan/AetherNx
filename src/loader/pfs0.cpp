#include "loader/pfs0.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>

namespace aethernx {

bool Pfs0::parse(const u8* data, size_t size) {
    if (size < 0x10) { LOG_ERROR(Loader, "PFS0: data too small"); return false; }
    if (std::memcmp(data, "PFS0", 4) != 0) { LOG_ERROR(Loader, "PFS0: invalid magic"); return false; }

    base_ = data;
    total_size_ = size;
    file_count_ = readLE32(data + 4);
    string_table_size_ = readLE32(data + 8);
    header_size_ = 0x10 + file_count_ * 0x18;

    if (header_size_ + string_table_size_ > size) { LOG_ERROR(Loader, "PFS0: header exceeds data"); return false; }

    string_table_ = data + header_size_;
    file_data_start_ = data + header_size_ + string_table_size_;

    entries_.resize(file_count_);
    for (u32 i = 0; i < file_count_; i++) {
        const u8* entry = data + 0x10 + i * 0x18;
        entries_[i].data_offset = readLE64(entry);
        entries_[i].data_size = readLE64(entry + 8);
        entries_[i].string_offset = readLE32(entry + 0x10);
    }
    LOG_DEBUG(Loader, "PFS0: parsed {} files", file_count_);
    return true;
}

std::string Pfs0::fileName(u32 index) const {
    if (index >= file_count_) return "";
    u32 offset = entries_[index].string_offset;
    if (offset >= string_table_size_) return "";
    // Bounded string construction — don't read past string table
    size_t max_len = string_table_size_ - offset;
    const char* start = reinterpret_cast<const char*>(string_table_ + offset);
    size_t len = strnlen(start, max_len);
    return std::string(start, len);
}

std::pair<const u8*, size_t> Pfs0::fileData(u32 index) const {
    if (index >= file_count_) return {nullptr, 0};
    const auto& e = entries_[index];
    return {file_data_start_ + e.data_offset, static_cast<size_t>(e.data_size)};
}

int Pfs0::findFile(const std::string& name) const {
    for (u32 i = 0; i < file_count_; i++) {
        if (fileName(i) == name) return static_cast<int>(i);
    }
    return -1;
}

} // namespace aethernx
