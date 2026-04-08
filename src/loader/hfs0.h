#pragma once
#include "common/types.h"
#include <string>
#include <utility>
#include <vector>

namespace aethernx {

class Hfs0 {
public:
    bool parse(const u8* data, size_t size);
    u32 fileCount() const { return file_count_; }
    std::string fileName(u32 index) const;
    std::pair<const u8*, size_t> fileData(u32 index) const;
    int findFile(const std::string& name) const;

private:
    struct FileEntry {
        u64 data_offset;
        u64 data_size;
        u32 string_offset;
        u32 hashed_region_size;
    };
    const u8* base_ = nullptr;
    size_t total_size_ = 0;
    u32 file_count_ = 0;
    u32 string_table_size_ = 0;
    u32 header_size_ = 0;
    const u8* string_table_ = nullptr;
    const u8* file_data_start_ = nullptr;
    std::vector<FileEntry> entries_;
};

} // namespace aethernx
