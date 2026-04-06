#include <gtest/gtest.h>
#include "common/log.h"

TEST(LogTest, InitAndShutdown) {
    aethernx::log::init();

    auto cpu_logger = aethernx::log::get(aethernx::log::Module::CPU);
    ASSERT_NE(cpu_logger, nullptr);
    EXPECT_EQ(cpu_logger->name(), "cpu");

    auto gpu_logger = aethernx::log::get(aethernx::log::Module::GPU);
    ASSERT_NE(gpu_logger, nullptr);
    EXPECT_EQ(gpu_logger->name(), "gpu");

    aethernx::log::shutdown();
}

TEST(LogTest, SetLevel) {
    aethernx::log::init();

    aethernx::log::setLevel(aethernx::log::Module::CPU, spdlog::level::warn);
    auto cpu_logger = aethernx::log::get(aethernx::log::Module::CPU);
    EXPECT_EQ(cpu_logger->level(), spdlog::level::warn);

    aethernx::log::setLevelAll(spdlog::level::trace);
    EXPECT_EQ(cpu_logger->level(), spdlog::level::trace);

    aethernx::log::shutdown();
}
