#include "loader/cnmt.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>
#include <sstream>
#include <iomanip>

namespace aethernx {

std::string CnmtContentEntry::contentIdHex() const {
    std::ostringstream ss;
    for (int i = 0; i < 16; i++)
        ss << std::setfill('0') << std::setw(2) << std::hex << static_cast<int>(content_id[i]);
    return ss.str();
}

bool CnmtParser::parse(const u8* data, size_t size) {
    if (size < 0x18) { LOG_ERROR(Loader, "CNMT: Data too small ({} bytes)", size); return false; }

    title_id_ = readLE64(data);
    version_ = readLE32(data + 8);
    extended_header_size_ = readLE16(data + 0x0E);
    content_count_ = readLE16(data + 0x10);

    LOG_DEBUG(Loader, "CNMT: TitleId={:#018x} Version={} ContentCount={}", title_id_, version_, content_count_);

    size_t entries_offset = 0x18 + extended_header_size_;
    for (u16 i = 0; i < content_count_; i++) {
        size_t entry_offset = entries_offset + i * 0x38;
        if (entry_offset + 0x38 > size) { LOG_WARN(Loader, "CNMT: Entry {} extends beyond data", i); break; }

        CnmtContentEntry entry{};
        std::memcpy(entry.content_id, data + entry_offset + 0x20, 16);
        entry.content_type = static_cast<CnmtContentType>(data[entry_offset + 0x36]);

        LOG_DEBUG(Loader, "CNMT: Entry {}: ContentId={} Type={}", i, entry.contentIdHex(), static_cast<int>(entry.content_type));
        entries_.push_back(entry);
    }
    return true;
}

std::string CnmtParser::findProgramContentId() const {
    for (const auto& entry : entries_) {
        if (entry.content_type == CnmtContentType::Program) return entry.contentIdHex();
    }
    LOG_WARN(Loader, "CNMT: No Program content found");
    return "";
}

} // namespace aethernx
