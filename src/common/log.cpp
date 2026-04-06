#include "common/log.h"

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <array>
#include <mutex>

namespace aethernx::log {

namespace {

constexpr std::array<const char*, 9> kModuleNames = {
    "core", "cpu", "gpu", "memory", "hle", "audio", "input", "loader", "frontend"
};

std::array<std::shared_ptr<spdlog::logger>, 9> g_loggers;
bool g_initialized = false;

} // namespace

void init() {
    if (g_initialized) return;

    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("aethernx.log", true);

    console_sink->set_pattern("[%H:%M:%S.%e] [%n] [%^%l%$] %v");
    file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] [thread %t] %v");

    for (size_t i = 0; i < kModuleNames.size(); ++i) {
        g_loggers[i] = std::make_shared<spdlog::logger>(
            kModuleNames[i],
            spdlog::sinks_init_list{console_sink, file_sink}
        );
        g_loggers[i]->set_level(spdlog::level::debug);
        // Drop existing registration before re-registering (safe across test runs)
        spdlog::drop(kModuleNames[i]);
        spdlog::register_logger(g_loggers[i]);
    }

    g_initialized = true;
}

void shutdown() {
    spdlog::shutdown();
    // Clear logger pointers so they are re-created on next init()
    for (auto& logger : g_loggers) {
        logger.reset();
    }
    g_initialized = false;
}

std::shared_ptr<spdlog::logger> get(Module module) {
    return g_loggers[static_cast<size_t>(module)];
}

void setLevel(Module module, spdlog::level::level_enum level) {
    g_loggers[static_cast<size_t>(module)]->set_level(level);
}

void setLevelAll(spdlog::level::level_enum level) {
    for (auto& logger : g_loggers) {
        logger->set_level(level);
    }
}

} // namespace aethernx::log
