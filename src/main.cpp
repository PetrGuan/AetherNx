#include "common/log.h"
#include "core/hardware/hardware_config.h"
#include "frontend/imgui_frontend.h"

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

    while (!frontend.shouldClose()) {
        frontend.beginFrame();
        frontend.endFrame();
    }

    frontend.shutdown();
    LOG_INFO(Core, "AetherNx shut down cleanly");
    aethernx::log::shutdown();
    return 0;
}
