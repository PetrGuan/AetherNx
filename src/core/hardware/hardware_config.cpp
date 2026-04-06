#include "core/hardware/hardware_config.h"

namespace aethernx {

HardwareConfig HardwareConfig::Switch1() {
    return HardwareConfig{
        .cpu_core_count     = 4,
        .cpu_cores_for_game = 3,
        .cpu_clock_hz       = 1'020'000'000,
        .gpu_arch           = GpuArch::Maxwell,
        .cuda_core_count    = 256,
        .supports_ray_tracing = false,
        .supports_dlss      = false,
        .ram_size           = 4ULL * 1024 * 1024 * 1024,
        .max_resolution_w   = 1920,
        .max_resolution_h   = 1080,
        .max_refresh_rate   = 60,
        .cntfrq             = 19'200'000,
    };
}

HardwareConfig HardwareConfig::Switch2() {
    return HardwareConfig{
        .cpu_core_count     = 8,
        .cpu_cores_for_game = 6,
        .cpu_clock_hz       = 1'700'000'000,
        .gpu_arch           = GpuArch::Ampere,
        .cuda_core_count    = 1536,
        .supports_ray_tracing = true,
        .supports_dlss      = true,
        .ram_size           = 12ULL * 1024 * 1024 * 1024,
        .max_resolution_w   = 3840,
        .max_resolution_h   = 2160,
        .max_refresh_rate   = 120,
        .cntfrq             = 19'200'000,
    };
}

std::string HardwareConfig::name() const {
    switch (gpu_arch) {
        case GpuArch::Maxwell: return "Nintendo Switch";
        case GpuArch::Ampere:  return "Nintendo Switch 2";
    }
    return "Unknown";
}

} // namespace aethernx
