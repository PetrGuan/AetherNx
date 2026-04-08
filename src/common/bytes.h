#pragma once

#include "common/types.h"
#include <cstring>

namespace aethernx {

inline u16 readLE16(const u8* p) {
    u16 v;
    std::memcpy(&v, p, 2);
    return v;
}

inline u32 readLE32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}

inline u64 readLE64(const u8* p) {
    u64 v;
    std::memcpy(&v, p, 8);
    return v;
}

inline u16 readBE16(const u8* p) {
    return static_cast<u16>((p[0] << 8) | p[1]);
}

inline u32 readBE32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) |
           (static_cast<u32>(p[2]) << 8) | p[3];
}

inline u64 readBE64(const u8* p) {
    return (static_cast<u64>(readBE32(p)) << 32) | readBE32(p + 4);
}

} // namespace aethernx
