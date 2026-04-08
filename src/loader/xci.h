#pragma once

#include "common/types.h"
#include "common/mapped_file.h"
#include "loader/hfs0.h"
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace aethernx {

class XciLoader {
public:
    bool load(const std::filesystem::path& path);
    std::pair<const u8*, size_t> getSecureFile(const std::string& name) const;
    std::vector<std::string> listSecureFiles() const;
    std::pair<const u8*, size_t> getNcaByContentId(const std::string& content_id) const;

private:
    bool parseCardHeader();
    bool parseRootPartition();
    bool parseSecurePartition();

    MappedFile mapped_file_;
    u64 partition_fs_header_offset_ = 0;
    Hfs0 root_hfs0_;
    Hfs0 secure_hfs0_;
};

} // namespace aethernx
