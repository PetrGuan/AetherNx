#pragma once
#include "common/types.h"
#include <vector>

namespace aethernx {

class NsoLoader {
public:
    bool load(const u8* data, size_t size);
    const std::vector<u8>& textSegment() const { return text_; }
    const std::vector<u8>& rodataSegment() const { return rodata_; }
    const std::vector<u8>& dataSegment() const { return data_; }
    u32 textMemoryOffset() const { return text_mem_offset_; }
    u32 rodataMemoryOffset() const { return rodata_mem_offset_; }
    u32 dataMemoryOffset() const { return data_mem_offset_; }
    u32 textDecompressedSize() const { return text_decompressed_size_; }
    u32 bssSize() const { return bss_size_; }

private:
    bool decompressSegment(const u8* nso_data, size_t nso_size, u32 file_offset,
                            u32 compressed_size, u32 decompressed_size, bool compressed,
                            std::vector<u8>& out);
    std::vector<u8> text_, rodata_, data_;
    u32 text_mem_offset_ = 0, rodata_mem_offset_ = 0, data_mem_offset_ = 0;
    u32 text_decompressed_size_ = 0, rodata_decompressed_size_ = 0, data_decompressed_size_ = 0;
    u32 bss_size_ = 0, flags_ = 0;
};

} // namespace aethernx
