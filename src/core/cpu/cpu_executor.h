#pragma once
#include "common/types.h"
namespace aethernx {
struct CpuState;
class CpuExecutor {
public:
    virtual ~CpuExecutor() = default;
    virtual void execute(CpuState& state, u64 cycles) = 0;
    virtual void invalidateCache(u64 addr, u64 size) = 0;
};
} // namespace aethernx
