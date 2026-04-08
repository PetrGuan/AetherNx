#include "loader/hfs0.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>

namespace aethernx {

bool Hfs0::parse(const u8* data, size_t size) {
    if (size < 0x10) { LOG_ERROR(Loader, "HFS0: data too small"); return false; }
    if (std::memcmp(data, "HFS0", 4) != 0) { LOG_ERROR(Loader, "HFS0: invalid magic"); return false; }

    base_ = data;
    total_size_ = size;
    file_count_ = readLE32(data + 4);
    string_table_size_ = readLE32(data + 8);
    header_size_ = 0x10 + file_count_ * 0x40;  // HFS0 entries are 0x40 bytes

    if (header_size_ + string_table_size_ > size) { LOG_ERROR(Loader, "HFS0: header exceeds data"); return false; }

    string_table_ = data + header_size_;
    file_data_start_ = data + header_size_ + string_table_size_;

    entries_.resize(file_count_);
    for (u32 i = 0; i < file_count_; i++) {
        const u8* entry = data + 0x10 + i * 0x40;
        entries_[i].data_offset = readLE64(entry);
        entries_[i].data_size = readLE64(entry + 8);
        entries_[i].string_offset = readLE32(entry + 0x10);
        entries_[i].hashed_region_size = readLE32(entry + 0x14);
    }
    LOG_DEBUG(Loader, "HFS0: parsed {} files", file_count_);
    return true;
}

std::string Hfs0::fileName(u32 index) const {
    if (index >= file_count_) return "";
    u32 offset = entries_[index].string_offset;
    if (offset >= string_table_size_) return "";
    size_t max_len = string_table_size_ - offset;
    const char* start = reinterpret_cast<const char*>(string_table_ + offset);
    size_t len = strnlen(start, max_len);
    return std::string(start, len);
}

std::pair<const u8*, size_t> Hfs0::fileData(u32 index) const {
    if (index >= file_count_) return {nullptr, 0};
    const auto& e = entries_[index];
    return {file_data_start_ + e.data_offset, static_cast<size_t>(e.data_size)};
}

int Hfs0::findFile(const std::string& name) const {
    for (u32 i = 0; i < file_count_; i++) {
        if (fileName(i) == name) return static_cast<int>(i);
    }
    return -1;
}

} // namespace aethernx
