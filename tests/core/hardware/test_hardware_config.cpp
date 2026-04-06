#include <gtest/gtest.h>
#include "core/hardware/hardware_config.h"

using namespace aethernx;

TEST(HardwareConfigTest, Switch1Preset) {
    auto config = HardwareConfig::Switch1();

    EXPECT_EQ(config.cpu_core_count, 4u);
    EXPECT_EQ(config.cpu_cores_for_game, 3u);
    EXPECT_EQ(config.cpu_clock_hz, 1020000000u);
    EXPECT_EQ(config.gpu_arch, GpuArch::Maxwell);
    EXPECT_EQ(config.cuda_core_count, 256u);
    EXPECT_FALSE(config.supports_ray_tracing);
    EXPECT_FALSE(config.supports_dlss);
    EXPECT_EQ(config.ram_size, 4ULL * 1024 * 1024 * 1024);
    EXPECT_EQ(config.max_resolution_w, 1920u);
    EXPECT_EQ(config.max_resolution_h, 1080u);
    EXPECT_EQ(config.max_refresh_rate, 60u);
}

TEST(HardwareConfigTest, Switch2Preset) {
    auto config = HardwareConfig::Switch2();

    EXPECT_EQ(config.cpu_core_count, 8u);
    EXPECT_EQ(config.cpu_cores_for_game, 6u);
    EXPECT_EQ(config.cpu_clock_hz, 1700000000u);
    EXPECT_EQ(config.gpu_arch, GpuArch::Ampere);
    EXPECT_EQ(config.cuda_core_count, 1536u);
    EXPECT_TRUE(config.supports_ray_tracing);
    EXPECT_TRUE(config.supports_dlss);
    EXPECT_EQ(config.ram_size, 12ULL * 1024 * 1024 * 1024);
    EXPECT_EQ(config.max_resolution_w, 3840u);
    EXPECT_EQ(config.max_resolution_h, 2160u);
    EXPECT_EQ(config.max_refresh_rate, 120u);
}

TEST(HardwareConfigTest, CntfrqIs19_2MHz) {
    auto s1 = HardwareConfig::Switch1();
    auto s2 = HardwareConfig::Switch2();
    EXPECT_EQ(s1.cntfrq, 19200000u);
    EXPECT_EQ(s2.cntfrq, 19200000u);
}
