#include "common/log.h"
#include "core/hardware/hardware_config.h"
#include "frontend/imgui_frontend.h"
#include <filesystem>

int main(int argc, char* argv[]) {
    aethernx::log::init();
    LOG_INFO(Core, "AetherNx v0.1.0 starting");

    auto hw_config = aethernx::HardwareConfig::Switch1();
    LOG_INFO(Core, "Hardware target: {}", hw_config.name());

    aethernx::ImGuiFrontend frontend;
    if (!frontend.init("AetherNx v0.1.0", 1280, 720)) {
        LOG_ERROR(Core, "Failed to initialize frontend");
        aethernx::log::shutdown();
        return 1;
    }

    frontend.setHardwareConfig(hw_config);

    // Look for keys in ~/.aethernx/prod.keys or ~/.switch/prod.keys
    auto home = std::filesystem::path(getenv("HOME"));
    auto keys_path = home / ".aethernx" / "prod.keys";
    if (!std::filesystem::exists(keys_path)) {
        keys_path = home / ".switch" / "prod.keys";
    }
    if (std::filesystem::exists(keys_path)) {
        LOG_INFO(Core, "Found keys at: {}", keys_path.string());
    } else {
        LOG_WARN(Core, "No prod.keys found at ~/.aethernx/ or ~/.switch/");
    }
    frontend.setKeysPath(keys_path);

    // If ROM path provided as argument, load it
    if (argc > 1) {
        frontend.loadRom(argv[1]);
    }

    while (!frontend.shouldClose()) {
        frontend.beginFrame();
        frontend.endFrame();
    }

    frontend.shutdown();
    LOG_INFO(Core, "AetherNx shut down cleanly");
    aethernx::log::shutdown();
    return 0;
}
