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
find_package(OpenSSL REQUIRED)
find_package(lz4 CONFIG REQUIRED)
find_package(capstone CONFIG REQUIRED)

# Common library
add_library(aethernx_common
    src/common/log.cpp
    src/common/mapped_file.cpp
)
target_include_directories(aethernx_common PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_common PUBLIC spdlog::spdlog)

# Core library
add_library(aethernx_core
    src/core/hardware/hardware_config.cpp
)
target_include_directories(aethernx_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_core PUBLIC aethernx_common)

# Loader library
add_library(aethernx_loader
    src/loader/key_manager.cpp
    src/loader/crypto.cpp
    src/loader/pfs0.cpp
    src/loader/hfs0.cpp
    src/loader/xci.cpp
    src/loader/nca.cpp
    src/loader/cnmt.cpp
    src/loader/nso.cpp
    src/loader/rom_loader.cpp
)
target_include_directories(aethernx_loader PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_loader PUBLIC
    aethernx_common
    OpenSSL::Crypto
    lz4::lz4
    capstone::capstone
)

# Frontend library
find_package(OpenGL REQUIRED)

add_library(aethernx_frontend
    src/frontend/imgui_frontend.cpp
    src/frontend/backends/imgui_impl_sdl2.cpp
    src/frontend/hex_viewer.cpp
)
target_include_directories(aethernx_frontend PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_frontend PUBLIC
    aethernx_core
    aethernx_loader
    SDL2::SDL2
    imgui::imgui
    OpenGL::GL
    capstone::capstone
)
if (NOT APPLE)
    target_link_libraries(aethernx_frontend PUBLIC GLEW::GLEW)
endif()

# Main executable
add_executable(aethernx
    src/main.cpp
)

target_include_directories(aethernx PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(aethernx PRIVATE
    aethernx_frontend
    aethernx_loader
    SDL2::SDL2main
)

# Tests
enable_testing()
add_subdirectory(tests)
