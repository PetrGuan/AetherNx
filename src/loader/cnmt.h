#pragma once

#include "common/types.h"
#include <string>
#include <vector>

namespace aethernx {

enum class CnmtContentType : u8 {
    Meta = 0, Program = 1, Control = 2, Manual = 3, Data = 4, PublicData = 5,
};

struct CnmtContentEntry {
    u8 content_id[16];
    CnmtContentType content_type;
    std::string contentIdHex() const;
};

class CnmtParser {
public:
    bool parse(const u8* data, size_t size);
    u64 titleId() const { return title_id_; }
    u32 version() const { return version_; }
    const std::vector<CnmtContentEntry>& entries() const { return entries_; }
    std::string findProgramContentId() const;

private:
    u64 title_id_ = 0;
    u32 version_ = 0;
    u16 content_count_ = 0;
    u16 extended_header_size_ = 0;
    std::vector<CnmtContentEntry> entries_;
};

} // namespace aethernx
