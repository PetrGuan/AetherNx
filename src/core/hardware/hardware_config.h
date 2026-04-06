#pragma once

#include "common/types.h"
#include <string>

namespace aethernx {

enum class GpuArch {
    Maxwell,
    Ampere,
};

struct HardwareConfig {
    // CPU
    u32 cpu_core_count;
    u32 cpu_cores_for_game;
    u64 cpu_clock_hz;

    // GPU
    GpuArch gpu_arch;
    u32 cuda_core_count;
    bool supports_ray_tracing;
    bool supports_dlss;

    // Memory
    u64 ram_size;

    // Display
    u32 max_resolution_w;
    u32 max_resolution_h;
    u32 max_refresh_rate;

    // Timers
    u32 cntfrq;  // ARM counter frequency (19.2 MHz for both Switch 1 and 2)

    // Factory methods
    static HardwareConfig Switch1();
    static HardwareConfig Switch2();

    // Human-readable name
    std::string name() const;
};

} // namespace aethernx
