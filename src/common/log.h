#pragma once

#include <spdlog/spdlog.h>
#include <memory>

namespace aethernx::log {

// Per-module loggers
enum class Module {
    Core,
    CPU,
    GPU,
    Memory,
    HLE,
    Audio,
    Input,
    Loader,
    Frontend,
};

// Initialize all loggers. Call once at startup.
void init();

// Shutdown all loggers. Call before exit.
void shutdown();

// Get a logger by module.
std::shared_ptr<spdlog::logger> get(Module module);

// Set log level for a specific module.
void setLevel(Module module, spdlog::level::level_enum level);

// Set log level for all modules.
void setLevelAll(spdlog::level::level_enum level);

} // namespace aethernx::log

// Convenience macros — usage: LOG_INFO(CPU, "Decoded instruction at {:#x}", addr);
#define LOG_TRACE(mod, ...) ::aethernx::log::get(::aethernx::log::Module::mod)->trace(__VA_ARGS__)
#define LOG_DEBUG(mod, ...) ::aethernx::log::get(::aethernx::log::Module::mod)->debug(__VA_ARGS__)
#define LOG_INFO(mod, ...)  ::aethernx::log::get(::aethernx::log::Module::mod)->info(__VA_ARGS__)
#define LOG_WARN(mod, ...)  ::aethernx::log::get(::aethernx::log::Module::mod)->warn(__VA_ARGS__)
#define LOG_ERROR(mod, ...) ::aethernx::log::get(::aethernx::log::Module::mod)->error(__VA_ARGS__)
