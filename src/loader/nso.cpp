#include "loader/nso.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>
#include <lz4.h>

namespace aethernx {

bool NsoLoader::load(const u8* data, size_t size) {
    if (size < 0x100) { LOG_ERROR(Loader, "NSO: File too small ({} bytes)", size); return false; }
    if (std::memcmp(data, "NSO0", 4) != 0) { LOG_ERROR(Loader, "NSO: Invalid magic"); return false; }

    flags_ = readLE32(data + 0x0C);
    u32 text_file_offset = readLE32(data + 0x10);
    text_mem_offset_ = readLE32(data + 0x14);
    text_decompressed_size_ = readLE32(data + 0x18);
    u32 rodata_file_offset = readLE32(data + 0x20);
    rodata_mem_offset_ = readLE32(data + 0x24);
    rodata_decompressed_size_ = readLE32(data + 0x28);
    u32 data_file_offset = readLE32(data + 0x30);
    data_mem_offset_ = readLE32(data + 0x34);
    data_decompressed_size_ = readLE32(data + 0x38);
    bss_size_ = readLE32(data + 0x3C);
    u32 text_compressed_size = readLE32(data + 0x60);
    u32 rodata_compressed_size = readLE32(data + 0x64);
    u32 data_compressed_size = readLE32(data + 0x68);

    bool text_compressed = (flags_ & 0x01) != 0;
    bool rodata_compressed = (flags_ & 0x02) != 0;
    bool data_compressed = (flags_ & 0x04) != 0;

    if (text_decompressed_size_ > 0) {
        if (!decompressSegment(data, size, text_file_offset, text_compressed_size,
                                text_decompressed_size_, text_compressed, text_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .text"); return false;
        }
    }
    if (rodata_decompressed_size_ > 0) {
        if (!decompressSegment(data, size, rodata_file_offset, rodata_compressed_size,
                                rodata_decompressed_size_, rodata_compressed, rodata_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .rodata"); return false;
        }
    }
    if (data_decompressed_size_ > 0) {
        if (!decompressSegment(data, size, data_file_offset, data_compressed_size,
                                data_decompressed_size_, data_compressed, data_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .data"); return false;
        }
    }

    LOG_INFO(Loader, "NSO: Loaded .text={} .rodata={} .data={} .bss={} bytes",
             text_.size(), rodata_.size(), data_.size(), bss_size_);
    return true;
}

bool NsoLoader::decompressSegment(const u8* nso_data, size_t nso_size, u32 file_offset,
                                    u32 compressed_size, u32 decompressed_size, bool compressed,
                                    std::vector<u8>& out) {
    if (decompressed_size == 0) { out.clear(); return true; }

    // Bounds check: ensure we don't read past the NSO buffer
    size_t read_size = compressed ? compressed_size : decompressed_size;
    if (static_cast<size_t>(file_offset) + read_size > nso_size) {
        LOG_ERROR(Loader, "NSO: Segment at offset {:#x} + size {:#x} exceeds NSO size {:#x}",
                  file_offset, read_size, nso_size);
        return false;
    }

    if (!compressed) {
        out.assign(nso_data + file_offset, nso_data + file_offset + decompressed_size);
        return true;
    }
    out.resize(decompressed_size);
    int result = LZ4_decompress_safe(
        reinterpret_cast<const char*>(nso_data + file_offset),
        reinterpret_cast<char*>(out.data()),
        static_cast<int>(compressed_size),
        static_cast<int>(decompressed_size));
    if (result < 0) { LOG_ERROR(Loader, "NSO: LZ4 decompression failed (error {})", result); return false; }
    return true;
}

} // namespace aethernx
