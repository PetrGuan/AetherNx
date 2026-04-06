#pragma once
#include "core/cpu/cpu_executor.h"
namespace aethernx {
class JitCompiler : public CpuExecutor {
public:
    void execute(CpuState& state, u64 cycles) override { /* Phase 5 */ }
    void invalidateCache(u64 addr, u64 size) override { /* Phase 5 */ }
};
} // namespace aethernx
