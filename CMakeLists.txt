cmake_minimum_required(VERSION 3.21)
project(AetherNx VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Dependencies
find_package(SDL2 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(VulkanHeaders CONFIG REQUIRED)
find_package(GLEW CONFIG REQUIRED)
find_package(GTest CONFIG REQUIRED)

# Common library
add_library(aethernx_common
    src/common/log.cpp
)
target_include_directories(aethernx_common PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_common PUBLIC spdlog::spdlog)

# Core library
add_library(aethernx_core
    src/core/hardware/hardware_config.cpp
)
target_include_directories(aethernx_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_core PUBLIC aethernx_common)

# Main executable
add_executable(aethernx
    src/main.cpp
)

target_include_directories(aethernx PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(aethernx PRIVATE
    aethernx_common
    aethernx_core
    SDL2::SDL2
    SDL2::SDL2main
    imgui::imgui
    spdlog::spdlog
    Vulkan::Headers
    GLEW::GLEW
)

# Tests
enable_testing()
add_subdirectory(tests)
