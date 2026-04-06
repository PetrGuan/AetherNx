#pragma once
#include "core/cpu/cpu_executor.h"
namespace aethernx {
class Interpreter : public CpuExecutor {
public:
    void execute(CpuState& state, u64 cycles) override { /* Phase 2 */ }
    void invalidateCache(u64 addr, u64 size) override { /* Phase 2 */ }
};
} // namespace aethernx
