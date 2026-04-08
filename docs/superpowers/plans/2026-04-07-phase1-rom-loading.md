# Phase 1: ROM Loading — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Load a real Nintendo Switch XCI game file, decrypt its contents, extract the executable code, and display ARM instructions in the ImGui UI — proving the entire decryption and loading pipeline works.

**Architecture:** A linear pipeline: XCI container → HFS0 partitions → NCA files → AES decryption (XTS header + ECB key area + CTR content) → ExeFS (PFS0) → NSO executables → LZ4 decompress → ARM code in memory → capstone disassembly → ImGui hex viewer. Only XCI format and standard key area decryption are supported (no NSP, no titlekey).

**Tech Stack:** C++20, OpenSSL (AES-128-XTS/ECB/CTR), LZ4, capstone (ARM64 disassembly), existing AetherNx infrastructure (spdlog, ImGui, CMake + vcpkg)

---

## File Map

| Action | File | Responsibility |
|--------|------|----------------|
| Modify | `vcpkg.json` | Add openssl, lz4, capstone dependencies |
| Modify | `CMakeLists.txt` | Add loader library, link new deps |
| Create | `src/common/bytes.h` | Byte-order helpers (readLE16/32/64, readBE16/32/64) |
| Create | `src/common/mapped_file.h` | Memory-mapped file (mmap on macOS/Linux, CreateFileMapping on Windows) |
| Create | `src/common/mapped_file.cpp` | MappedFile implementation |
| Create | `src/loader/key_manager.h` | Key storage and lookup interface |
| Create | `src/loader/key_manager.cpp` | Parse prod.keys file, store keys by name |
| Create | `src/loader/pfs0.h` | PFS0 container parser (header + file entries) |
| Create | `src/loader/pfs0.cpp` | PFS0 implementation |
| Create | `src/loader/hfs0.h` | HFS0 container parser (header + file entries) |
| Create | `src/loader/hfs0.cpp` | HFS0 implementation |
| Create | `src/loader/xci.h` | XCI loader — CardHeader, partition enumeration |
| Create | `src/loader/xci.cpp` | XCI implementation |
| Create | `src/loader/crypto.h` | AES wrapper functions (XTS, ECB, CTR) |
| Create | `src/loader/crypto.cpp` | OpenSSL-based AES implementations |
| Create | `src/loader/nca.h` | NCA header parsing, key derivation, section decryption |
| Create | `src/loader/nca.cpp` | NCA implementation |
| Create | `src/loader/cnmt.h` | CNMT parser — find Program NCA by ContentType |
| Create | `src/loader/cnmt.cpp` | CNMT implementation |
| Create | `src/loader/nso.h` | NSO loader — header parsing, LZ4 decompression |
| Create | `src/loader/nso.cpp` | NSO implementation |
| Create | `src/loader/rom_loader.h` | Top-level orchestrator: XCI → NCA → NSO → memory |
| Create | `src/loader/rom_loader.cpp` | ROM loader implementation |
| Create | `src/frontend/hex_viewer.h` | ImGui hex viewer + ARM disassembly panel |
| Create | `src/frontend/hex_viewer.cpp` | Hex viewer implementation using capstone |
| Modify | `src/frontend/imgui_frontend.h` | Add hex viewer integration, ROM loading trigger |
| Modify | `src/frontend/imgui_frontend.cpp` | Wire up Load ROM menu item + hex viewer display |
| Modify | `src/main.cpp` | Pass ROM path from command line or file dialog |
| Create | `tests/loader/test_key_manager.cpp` | Tests for key parsing |
| Create | `tests/loader/test_pfs0.cpp` | Tests for PFS0 parsing |
| Create | `tests/loader/test_hfs0.cpp` | Tests for HFS0 parsing |
| Create | `tests/loader/test_crypto.cpp` | Tests for AES operations |
| Create | `tests/loader/test_nso.cpp` | Tests for NSO decompression |
| Modify | `tests/CMakeLists.txt` | Add new test targets |

---

### Task 1: Add New Dependencies

**Files:**
- Modify: `vcpkg.json`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Update vcpkg.json**

```json
{
  "name": "aethernx",
  "version-string": "0.1.0",
  "description": "Next-generation Nintendo Switch emulator",
  "dependencies": [
    "sdl2",
    {
      "name": "imgui",
      "features": ["opengl3-binding", "vulkan-binding"]
    },
    "spdlog",
    "vulkan-headers",
    "glew",
    "gtest",
    "openssl",
    "lz4",
    "capstone"
  ]
}
```

- [ ] **Step 2: Add find_package and loader library stub to CMakeLists.txt**

Add after the existing find_package lines:

```cmake
find_package(OpenSSL REQUIRED)
find_package(lz4 CONFIG REQUIRED)
find_package(capstone CONFIG REQUIRED)
```

Add a loader library (initially empty, will grow with each task):

```cmake
# Loader library
add_library(aethernx_loader
    src/loader/key_manager.cpp
)
target_include_directories(aethernx_loader PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(aethernx_loader PUBLIC
    aethernx_common
    OpenSSL::Crypto
    lz4::lz4
    capstone::capstone
)
```

Note: We start with just `key_manager.cpp` and add source files in later tasks. This avoids creating an empty library.

Also link `aethernx_loader` into the main executable:

```cmake
target_link_libraries(aethernx PRIVATE
    aethernx_frontend
    aethernx_loader
    SDL2::SDL2main
)
```

- [ ] **Step 3: Create src/common/bytes.h**

```cpp
#pragma once

#include "common/types.h"
#include <cstring>

namespace aethernx {

inline u16 readLE16(const u8* p) {
    u16 v;
    std::memcpy(&v, p, 2);
    return v;
}

inline u32 readLE32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}

inline u64 readLE64(const u8* p) {
    u64 v;
    std::memcpy(&v, p, 8);
    return v;
}

inline u16 readBE16(const u8* p) {
    return static_cast<u16>((p[0] << 8) | p[1]);
}

inline u32 readBE32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) |
           (static_cast<u32>(p[2]) << 8) | p[3];
}

inline u64 readBE64(const u8* p) {
    return (static_cast<u64>(readBE32(p)) << 32) | readBE32(p + 4);
}

} // namespace aethernx
```

- [ ] **Step 4: Create src/common/mapped_file.h**

Memory-mapped file to avoid reading multi-GB XCI/NCA files into memory. Uses `mmap` on macOS/Linux, `CreateFileMapping` on Windows.

```cpp
#pragma once

#include "common/types.h"
#include <filesystem>

namespace aethernx {

class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile();

    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;

    bool open(const std::filesystem::path& path);
    void close();

    const u8* data() const { return data_; }
    size_t size() const { return size_; }
    bool isOpen() const { return data_ != nullptr; }

private:
    u8* data_ = nullptr;
    size_t size_ = 0;
#ifdef _WIN32
    void* file_handle_ = nullptr;   // HANDLE
    void* mapping_handle_ = nullptr; // HANDLE
#else
    int fd_ = -1;
#endif
};

} // namespace aethernx
```

- [ ] **Step 5: Create src/common/mapped_file.cpp**

```cpp
#include "common/mapped_file.h"
#include "common/log.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace aethernx {

MappedFile::~MappedFile() {
    close();
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(other.data_), size_(other.size_) {
#ifdef _WIN32
    file_handle_ = other.file_handle_;
    mapping_handle_ = other.mapping_handle_;
    other.file_handle_ = nullptr;
    other.mapping_handle_ = nullptr;
#else
    fd_ = other.fd_;
    other.fd_ = -1;
#endif
    other.data_ = nullptr;
    other.size_ = 0;
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        close();
        data_ = other.data_;
        size_ = other.size_;
#ifdef _WIN32
        file_handle_ = other.file_handle_;
        mapping_handle_ = other.mapping_handle_;
        other.file_handle_ = nullptr;
        other.mapping_handle_ = nullptr;
#else
        fd_ = other.fd_;
        other.fd_ = -1;
#endif
        other.data_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

bool MappedFile::open(const std::filesystem::path& path) {
    close();

#ifdef _WIN32
    file_handle_ = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_handle_ == INVALID_HANDLE_VALUE) {
        LOG_ERROR(Loader, "MappedFile: Failed to open {}", path.string());
        file_handle_ = nullptr;
        return false;
    }

    LARGE_INTEGER file_size;
    GetFileSizeEx(file_handle_, &file_size);
    size_ = static_cast<size_t>(file_size.QuadPart);

    mapping_handle_ = CreateFileMappingW(file_handle_, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_handle_) {
        LOG_ERROR(Loader, "MappedFile: CreateFileMapping failed for {}", path.string());
        CloseHandle(file_handle_);
        file_handle_ = nullptr;
        return false;
    }

    data_ = static_cast<u8*>(MapViewOfFile(mapping_handle_, FILE_MAP_READ, 0, 0, 0));
    if (!data_) {
        LOG_ERROR(Loader, "MappedFile: MapViewOfFile failed for {}", path.string());
        CloseHandle(mapping_handle_);
        CloseHandle(file_handle_);
        mapping_handle_ = nullptr;
        file_handle_ = nullptr;
        return false;
    }
#else
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        LOG_ERROR(Loader, "MappedFile: Failed to open {}", path.string());
        return false;
    }

    struct stat st;
    if (fstat(fd_, &st) != 0) {
        LOG_ERROR(Loader, "MappedFile: fstat failed for {}", path.string());
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    size_ = static_cast<size_t>(st.st_size);

    data_ = static_cast<u8*>(mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0));
    if (data_ == MAP_FAILED) {
        LOG_ERROR(Loader, "MappedFile: mmap failed for {}", path.string());
        data_ = nullptr;
        ::close(fd_);
        fd_ = -1;
        return false;
    }
#endif

    LOG_INFO(Loader, "MappedFile: Mapped {} ({} bytes)", path.string(), size_);
    return true;
}

void MappedFile::close() {
#ifdef _WIN32
    if (data_) { UnmapViewOfFile(data_); data_ = nullptr; }
    if (mapping_handle_) { CloseHandle(mapping_handle_); mapping_handle_ = nullptr; }
    if (file_handle_) { CloseHandle(file_handle_); file_handle_ = nullptr; }
#else
    if (data_) { munmap(data_, size_); data_ = nullptr; }
    if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
#endif
    size_ = 0;
}

} // namespace aethernx
```

- [ ] **Step 6: Add mapped_file.cpp to aethernx_common in CMakeLists.txt**

```cmake
add_library(aethernx_common
    src/common/log.cpp
    src/common/mapped_file.cpp
)
```

- [ ] **Step 7: Configure and build to verify dependencies resolve**

```bash
export VCPKG_ROOT="$HOME/vcpkg"
cmake --preset debug
cmake --build build/debug
```

Expected: Builds with no errors. New dependencies are downloaded and linked.

- [ ] **Step 8: Commit**

```bash
git add vcpkg.json CMakeLists.txt src/common/bytes.h src/common/mapped_file.h src/common/mapped_file.cpp
git commit -m "feat: add OpenSSL, LZ4, capstone deps + byte helpers + MappedFile

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 2: Key Manager

**Files:**
- Create: `src/loader/key_manager.h`
- Create: `src/loader/key_manager.cpp`
- Create: `tests/loader/test_key_manager.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Write test — tests/loader/test_key_manager.cpp**

```cpp
#include <gtest/gtest.h>
#include "loader/key_manager.h"
#include <fstream>
#include <filesystem>

using namespace aethernx;

class KeyManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path() / "aethernx_test_keys";
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }

    void writeKeysFile(const std::string& content) {
        auto path = test_dir_ / "prod.keys";
        std::ofstream f(path);
        f << content;
    }

    std::filesystem::path test_dir_;
};

TEST_F(KeyManagerTest, ParseSimpleKeys) {
    writeKeysFile(
        "nca_header_key = 00112233445566778899AABBCCDDEEFF00112233445566778899AABBCCDDEEFF\n"
        "master_key_00  = AABBCCDDEEFF00112233445566778899\n"
    );
    KeyManager km;
    ASSERT_TRUE(km.loadFromFile(test_dir_ / "prod.keys"));

    auto header_key = km.getKey("nca_header_key");
    ASSERT_TRUE(header_key.has_value());
    EXPECT_EQ(header_key->size(), 32u);
    EXPECT_EQ((*header_key)[0], 0x00);
    EXPECT_EQ((*header_key)[1], 0x11);
    EXPECT_EQ((*header_key)[31], 0xFF);

    auto master = km.getKey("master_key_00");
    ASSERT_TRUE(master.has_value());
    EXPECT_EQ(master->size(), 16u);
    EXPECT_EQ((*master)[0], 0xAA);
}

TEST_F(KeyManagerTest, IgnoresCommentsAndBlankLines) {
    writeKeysFile(
        "; This is a comment\n"
        "\n"
        "master_key_00 = AABBCCDDEEFF00112233445566778899\n"
        "  \n"
        "; another comment\n"
    );
    KeyManager km;
    ASSERT_TRUE(km.loadFromFile(test_dir_ / "prod.keys"));
    EXPECT_TRUE(km.getKey("master_key_00").has_value());
}

TEST_F(KeyManagerTest, MissingKeyReturnsNullopt) {
    writeKeysFile("master_key_00 = AABBCCDDEEFF00112233445566778899\n");
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_FALSE(km.getKey("nonexistent_key").has_value());
}

TEST_F(KeyManagerTest, CaseInsensitiveKeyNames) {
    writeKeysFile("NCA_Header_Key = 00112233445566778899AABBCCDDEEFF00112233445566778899AABBCCDDEEFF\n");
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_TRUE(km.getKey("nca_header_key").has_value());
}

TEST_F(KeyManagerTest, HasKeyAreaKeys) {
    writeKeysFile(
        "nca_key_area_key_application_00 = 00112233445566778899AABBCCDDEEFF\n"
        "nca_key_area_key_ocean_00       = FFEEDDCCBBAA99887766554433221100\n"
        "nca_key_area_key_system_00      = 11223344556677889900AABBCCDDEEFF\n"
    );
    KeyManager km;
    km.loadFromFile(test_dir_ / "prod.keys");
    EXPECT_TRUE(km.getKey("nca_key_area_key_application_00").has_value());
    EXPECT_TRUE(km.getKey("nca_key_area_key_ocean_00").has_value());
    EXPECT_TRUE(km.getKey("nca_key_area_key_system_00").has_value());
}
```

- [ ] **Step 2: Add test to tests/CMakeLists.txt**

```cmake
add_executable(test_key_manager loader/test_key_manager.cpp)
target_link_libraries(test_key_manager PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_key_manager COMMAND test_key_manager)
```

- [ ] **Step 3: Create src/loader/key_manager.h**

```cpp
#pragma once

#include "common/types.h"
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace aethernx {

class KeyManager {
public:
    bool loadFromFile(const std::filesystem::path& path);
    std::optional<std::vector<u8>> getKey(const std::string& name) const;
    bool hasKey(const std::string& name) const;
    size_t keyCount() const { return keys_.size(); }

private:
    static std::string toLower(const std::string& s);
    static std::string trim(const std::string& s);
    static std::vector<u8> hexToBytes(const std::string& hex);

    std::unordered_map<std::string, std::vector<u8>> keys_;
};

} // namespace aethernx
```

- [ ] **Step 4: Create src/loader/key_manager.cpp**

```cpp
#include "loader/key_manager.h"
#include "common/log.h"
#include <algorithm>
#include <fstream>

namespace aethernx {

bool KeyManager::loadFromFile(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        LOG_ERROR(Loader, "Failed to open key file: {}", path.string());
        return false;
    }

    std::string line;
    int line_num = 0;
    while (std::getline(file, line)) {
        line_num++;
        line = trim(line);

        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }

        auto eq_pos = line.find('=');
        if (eq_pos == std::string::npos) {
            LOG_WARN(Loader, "{}:{}: Skipping malformed line (no '=')", path.string(), line_num);
            continue;
        }

        std::string name = toLower(trim(line.substr(0, eq_pos)));
        std::string value = trim(line.substr(eq_pos + 1));

        if (name.empty() || value.empty()) {
            continue;
        }

        auto bytes = hexToBytes(value);
        if (bytes.empty() && !value.empty()) {
            LOG_WARN(Loader, "{}:{}: Invalid hex value for key '{}'", path.string(), line_num, name);
            continue;
        }

        keys_[name] = std::move(bytes);
    }

    LOG_INFO(Loader, "Loaded {} keys from {}", keys_.size(), path.string());
    return true;
}

std::optional<std::vector<u8>> KeyManager::getKey(const std::string& name) const {
    auto it = keys_.find(toLower(name));
    if (it != keys_.end()) {
        return it->second;
    }
    return std::nullopt;
}

bool KeyManager::hasKey(const std::string& name) const {
    return keys_.contains(toLower(name));
}

std::string KeyManager::toLower(const std::string& s) {
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return result;
}

std::string KeyManager::trim(const std::string& s) {
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::vector<u8> KeyManager::hexToBytes(const std::string& hex) {
    if (hex.length() % 2 != 0) return {};

    std::vector<u8> bytes;
    bytes.reserve(hex.length() / 2);

    for (size_t i = 0; i < hex.length(); i += 2) {
        char hi = hex[i], lo = hex[i + 1];
        auto hexDigit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        int h = hexDigit(hi), l = hexDigit(lo);
        if (h < 0 || l < 0) return {};
        bytes.push_back(static_cast<u8>((h << 4) | l));
    }
    return bytes;
}

} // namespace aethernx
```

- [ ] **Step 5: Build and run tests**

```bash
export VCPKG_ROOT="$HOME/vcpkg"
cmake --preset debug
cmake --build build/debug
cd build/debug && ctest --output-on-failure
```

Expected: All tests pass including new key_manager tests.

- [ ] **Step 6: Commit**

```bash
git add src/loader/key_manager.h src/loader/key_manager.cpp tests/loader/ tests/CMakeLists.txt
git commit -m "feat: add KeyManager — parse prod.keys file

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 3: AES Crypto Wrappers

**Files:**
- Create: `src/loader/crypto.h`
- Create: `src/loader/crypto.cpp`
- Create: `tests/loader/test_crypto.cpp`
- Modify: `CMakeLists.txt` (add crypto.cpp to loader lib)

- [ ] **Step 1: Write test — tests/loader/test_crypto.cpp**

Tests use known AES test vectors.

```cpp
#include <gtest/gtest.h>
#include "loader/crypto.h"
#include <vector>
#include <cstring>

using namespace aethernx;
using namespace aethernx::crypto;

TEST(CryptoTest, AesEcbDecrypt) {
    // NIST AES-128 ECB test vector
    // Key:       2b7e151628aed2a6abf7158809cf4f3c
    // Plaintext: 6bc1bee22e409f96e93d7e117393172a
    // Cipher:    3ad77bb40d7a3660a89ecaf32466ef97
    std::vector<u8> key = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    std::vector<u8> ciphertext = {
        0x3a, 0xd7, 0x7b, 0xb4, 0x0d, 0x7a, 0x36, 0x60,
        0xa8, 0x9e, 0xca, 0xf3, 0x24, 0x66, 0xef, 0x97
    };
    std::vector<u8> expected = {
        0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
        0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a
    };

    auto result = aesEcbDecrypt(key, ciphertext);
    ASSERT_EQ(result.size(), expected.size());
    EXPECT_EQ(result, expected);
}

TEST(CryptoTest, AesCtrDecrypt) {
    // NIST SP 800-38A AES-128-CTR test vector (F.5.2)
    std::vector<u8> key = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    std::vector<u8> iv = {
        0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
        0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff
    };
    std::vector<u8> ciphertext = {
        0x87, 0x4d, 0x61, 0x91, 0xb6, 0x20, 0xe3, 0x26,
        0x1b, 0xef, 0x68, 0x64, 0x99, 0x0d, 0xb6, 0xce
    };
    std::vector<u8> expected = {
        0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
        0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a
    };

    auto result = aesCtrDecrypt(key, iv, ciphertext);
    ASSERT_EQ(result.size(), expected.size());
    EXPECT_EQ(result, expected);
}

TEST(CryptoTest, AesXtsDecryptSector) {
    // Basic XTS test: encrypt then decrypt should roundtrip.
    // We use a 32-byte key (two 16-byte halves) and a known sector.
    std::vector<u8> key(32, 0x01);  // simple test key
    std::vector<u8> plaintext(512, 0x42);  // one sector of 0x42

    auto encrypted = aesXtsEncrypt(key, plaintext, 512, 0);
    ASSERT_EQ(encrypted.size(), 512u);
    EXPECT_NE(encrypted, plaintext);  // should be different after encryption

    auto decrypted = aesXtsDecrypt(key, encrypted, 512, 0);
    ASSERT_EQ(decrypted.size(), 512u);
    EXPECT_EQ(decrypted, plaintext);  // roundtrip should restore original
}

TEST(CryptoTest, NcaXtsDecryptWithReversedTweak) {
    // Test that NCA-specific XTS (big-endian tweak) roundtrips.
    std::vector<u8> key(32, 0xAB);
    std::vector<u8> data(0x200, 0xCD);

    auto enc = ncaXtsEncrypt(key, data, 0x200, 0);
    auto dec = ncaXtsDecrypt(key, enc, 0x200, 0);
    EXPECT_EQ(dec, data);

    // Different sectors should produce different ciphertext
    auto enc0 = ncaXtsEncrypt(key, data, 0x200, 0);
    auto enc1 = ncaXtsEncrypt(key, data, 0x200, 1);
    EXPECT_NE(enc0, enc1);
}
```

- [ ] **Step 2: Create src/loader/crypto.h**

```cpp
#pragma once

#include "common/types.h"
#include <vector>

namespace aethernx::crypto {

// AES-128-ECB decrypt. Key must be 16 bytes. Data length must be multiple of 16.
std::vector<u8> aesEcbDecrypt(const std::vector<u8>& key, const std::vector<u8>& data);

// AES-128-CTR decrypt. Key must be 16 bytes, iv must be 16 bytes.
std::vector<u8> aesCtrDecrypt(const std::vector<u8>& key, const std::vector<u8>& iv,
                               const std::vector<u8>& data);

// Standard AES-128-XTS decrypt/encrypt. Key must be 32 bytes (cipher + tweak).
// sector_size is the block size for tweak calculation. sector_index is the starting sector.
std::vector<u8> aesXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);
std::vector<u8> aesXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);

// NCA-specific AES-128-XTS with big-endian tweak (Nintendo's non-standard format).
// Same interface as standard XTS but tweak byte order is reversed.
std::vector<u8> ncaXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);
std::vector<u8> ncaXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index);

// Build AES-CTR counter for NCA section decryption.
// section_ctr: 8 bytes from NCA FsHeader offset 0x140.
// offset: byte offset within the section being decrypted.
std::array<u8, 16> buildNcaCtr(const u8* section_ctr, u64 offset);

} // namespace aethernx::crypto
```

- [ ] **Step 3: Create src/loader/crypto.cpp**

Uses OpenSSL's native `EVP_aes_128_xts()` for XTS. For NCA's non-standard big-endian tweak, we pre-process the sector number into a custom IV and use OpenSSL's XTS with that IV. All OpenSSL calls check return values.

```cpp
#include "loader/crypto.h"
#include "common/log.h"

#include <openssl/evp.h>
#include <array>
#include <cstring>

namespace aethernx::crypto {

namespace {

// RAII wrapper for EVP_CIPHER_CTX
struct EvpCtx {
    EVP_CIPHER_CTX* ctx;
    EvpCtx() : ctx(EVP_CIPHER_CTX_new()) {}
    ~EvpCtx() { if (ctx) EVP_CIPHER_CTX_free(ctx); }
    operator EVP_CIPHER_CTX*() { return ctx; }
};

} // namespace

std::vector<u8> aesEcbDecrypt(const std::vector<u8>& key, const std::vector<u8>& data) {
    if (key.size() != 16 || data.empty() || data.size() % 16 != 0) {
        LOG_ERROR(Loader, "aesEcbDecrypt: invalid key size {} or data size {}", key.size(), data.size());
        return {};
    }

    std::vector<u8> out(data.size());
    EvpCtx ctx;
    if (!ctx.ctx) { LOG_ERROR(Loader, "aesEcbDecrypt: EVP_CIPHER_CTX_new failed"); return {}; }
    if (!EVP_DecryptInit_ex(ctx, EVP_aes_128_ecb(), nullptr, key.data(), nullptr)) {
        LOG_ERROR(Loader, "aesEcbDecrypt: EVP_DecryptInit_ex failed"); return {};
    }
    EVP_CIPHER_CTX_set_padding(ctx, 0);

    int out_len = 0;
    if (!EVP_DecryptUpdate(ctx, out.data(), &out_len, data.data(), static_cast<int>(data.size()))) {
        LOG_ERROR(Loader, "aesEcbDecrypt: EVP_DecryptUpdate failed"); return {};
    }
    int final_len = 0;
    EVP_DecryptFinal_ex(ctx, out.data() + out_len, &final_len);
    out.resize(out_len + final_len);
    return out;
}

std::vector<u8> aesCtrDecrypt(const std::vector<u8>& key, const std::vector<u8>& iv,
                               const std::vector<u8>& data) {
    if (key.size() != 16 || iv.size() != 16 || data.empty()) {
        LOG_ERROR(Loader, "aesCtrDecrypt: invalid sizes key={} iv={} data={}", key.size(), iv.size(), data.size());
        return {};
    }

    std::vector<u8> out(data.size());
    EvpCtx ctx;
    if (!ctx.ctx) { LOG_ERROR(Loader, "aesCtrDecrypt: EVP_CIPHER_CTX_new failed"); return {}; }
    // CTR mode: encrypt == decrypt, so we use EncryptInit for both directions
    if (!EVP_EncryptInit_ex(ctx, EVP_aes_128_ctr(), nullptr, key.data(), iv.data())) {
        LOG_ERROR(Loader, "aesCtrDecrypt: EVP_EncryptInit_ex failed"); return {};
    }

    int out_len = 0;
    if (!EVP_EncryptUpdate(ctx, out.data(), &out_len, data.data(), static_cast<int>(data.size()))) {
        LOG_ERROR(Loader, "aesCtrDecrypt: EVP_EncryptUpdate failed"); return {};
    }
    int final_len = 0;
    EVP_EncryptFinal_ex(ctx, out.data() + out_len, &final_len);
    out.resize(out_len + final_len);
    return out;
}

// XTS implementation using OpenSSL's EVP_aes_128_xts.
// For NCA (big_endian_tweak=true), we construct the 16-byte IV with the sector number
// in big-endian format. OpenSSL's XTS uses this IV directly as the tweak input,
// so we control the byte order by how we build the IV.
namespace {

std::vector<u8> xtsProcess(const std::vector<u8>& key, const std::vector<u8>& data,
                            size_t sector_size, u64 sector_index, bool encrypt, bool big_endian_tweak) {
    if (key.size() != 32 || data.empty() || data.size() % sector_size != 0) {
        LOG_ERROR(Loader, "xtsProcess: invalid key size {} or data size {} (sector_size={})",
                  key.size(), data.size(), sector_size);
        return {};
    }

    // OpenSSL XTS processes one "data unit" per call. We process sector by sector.
    std::vector<u8> out(data.size());
    size_t num_sectors = data.size() / sector_size;

    for (size_t s = 0; s < num_sectors; s++) {
        // Build 16-byte IV/tweak for this sector
        u8 iv[16] = {};
        u64 sec = sector_index + s;
        if (big_endian_tweak) {
            // NCA non-standard: big-endian sector number in upper bytes
            for (int i = 0; i < 8; i++) {
                iv[15 - i] = static_cast<u8>((sec >> (i * 8)) & 0xFF);
            }
        } else {
            // Standard IEEE XTS: little-endian sector number
            for (int i = 0; i < 8; i++) {
                iv[i] = static_cast<u8>((sec >> (i * 8)) & 0xFF);
            }
        }

        EvpCtx ctx;
        if (!ctx.ctx) { LOG_ERROR(Loader, "xtsProcess: EVP_CIPHER_CTX_new failed"); return {}; }

        int out_len = 0;
        const u8* sector_in = data.data() + s * sector_size;
        u8* sector_out = out.data() + s * sector_size;

        if (encrypt) {
            if (!EVP_EncryptInit_ex(ctx, EVP_aes_128_xts(), nullptr, key.data(), iv)) {
                LOG_ERROR(Loader, "xtsProcess: EVP_EncryptInit_ex failed for sector {}", s); return {};
            }
            if (!EVP_EncryptUpdate(ctx, sector_out, &out_len, sector_in, static_cast<int>(sector_size))) {
                LOG_ERROR(Loader, "xtsProcess: EVP_EncryptUpdate failed for sector {}", s); return {};
            }
        } else {
            if (!EVP_DecryptInit_ex(ctx, EVP_aes_128_xts(), nullptr, key.data(), iv)) {
                LOG_ERROR(Loader, "xtsProcess: EVP_DecryptInit_ex failed for sector {}", s); return {};
            }
            if (!EVP_DecryptUpdate(ctx, sector_out, &out_len, sector_in, static_cast<int>(sector_size))) {
                LOG_ERROR(Loader, "xtsProcess: EVP_DecryptUpdate failed for sector {}", s); return {};
            }
        }
    }

    return out;
}

} // namespace

std::vector<u8> aesXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index) {
    return xtsProcess(key, data, sector_size, sector_index, false, false);
}

std::vector<u8> aesXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index) {
    return xtsProcess(key, data, sector_size, sector_index, true, false);
}

std::vector<u8> ncaXtsDecrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index) {
    return xtsProcess(key, data, sector_size, sector_index, false, true);
}

std::vector<u8> ncaXtsEncrypt(const std::vector<u8>& key, const std::vector<u8>& data,
                               size_t sector_size, u64 sector_index) {
    return xtsProcess(key, data, sector_size, sector_index, true, true);
}

std::array<u8, 16> buildNcaCtr(const u8* section_ctr, u64 offset) {
    std::array<u8, 16> ctr{};
    // Upper 8 bytes: section_ctr in big-endian (reversed from storage order)
    for (int j = 0; j < 8; j++) {
        ctr[j] = section_ctr[7 - j];
    }
    // Lower 8 bytes: offset/16 in big-endian
    u64 block_index = offset >> 4;
    for (int j = 0; j < 8; j++) {
        ctr[15 - j] = static_cast<u8>(block_index & 0xFF);
        block_index >>= 8;
    }
    return ctr;
}

} // namespace aethernx::crypto
```

- [ ] **Step 4: Add crypto.cpp to CMakeLists.txt loader library**

```cmake
add_library(aethernx_loader
    src/loader/key_manager.cpp
    src/loader/crypto.cpp
)
```

- [ ] **Step 5: Add test to tests/CMakeLists.txt**

```cmake
add_executable(test_crypto loader/test_crypto.cpp)
target_link_libraries(test_crypto PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_crypto COMMAND test_crypto)
```

- [ ] **Step 6: Build and run tests**

```bash
export VCPKG_ROOT="$HOME/vcpkg"
cmake --preset debug
cmake --build build/debug
cd build/debug && ctest --output-on-failure
```

Expected: All tests pass.

- [ ] **Step 7: Commit**

```bash
git add src/loader/crypto.h src/loader/crypto.cpp tests/loader/test_crypto.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat: add AES crypto wrappers (ECB, CTR, XTS, NCA-XTS)

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 4: PFS0 Parser

**Files:**
- Create: `src/loader/pfs0.h`
- Create: `src/loader/pfs0.cpp`
- Create: `tests/loader/test_pfs0.cpp`
- Modify: `CMakeLists.txt` (add pfs0.cpp to loader lib)

- [ ] **Step 1: Write test — tests/loader/test_pfs0.cpp**

```cpp
#include <gtest/gtest.h>
#include "loader/pfs0.h"
#include <cstring>

using namespace aethernx;

// Build a minimal PFS0 in memory with two files
static std::vector<u8> buildTestPfs0() {
    // Header: magic(4) + file_count(4) + string_table_size(4) + reserved(4)
    // FileEntry: offset(8) + size(8) + string_offset(4) + reserved(4) = 0x18 each
    // String table: "hello.txt\0world.bin\0" = 20 bytes
    // File data: "Hello" (5 bytes) + "World!!!" (8 bytes)

    const char* str_table = "hello.txt\0world.bin\0";
    u32 str_table_size = 20;
    u32 file_count = 2;
    u32 header_size = 0x10 + file_count * 0x18;

    std::vector<u8> data(header_size + str_table_size + 5 + 8, 0);
    u8* p = data.data();

    // Magic
    std::memcpy(p, "PFS0", 4);
    // FileCount
    std::memcpy(p + 4, &file_count, 4);
    // StringTableSize
    std::memcpy(p + 8, &str_table_size, 4);

    // FileEntry 0: hello.txt, offset=0, size=5, string_offset=0
    u64 offset0 = 0, size0 = 5;
    u32 stroff0 = 0;
    std::memcpy(p + 0x10, &offset0, 8);
    std::memcpy(p + 0x18, &size0, 8);
    std::memcpy(p + 0x20, &stroff0, 4);

    // FileEntry 1: world.bin, offset=5, size=8, string_offset=10
    u64 offset1 = 5, size1 = 8;
    u32 stroff1 = 10;
    std::memcpy(p + 0x10 + 0x18, &offset1, 8);
    std::memcpy(p + 0x18 + 0x18, &size1, 8);
    std::memcpy(p + 0x20 + 0x18, &stroff1, 4);

    // String table
    std::memcpy(p + header_size, str_table, str_table_size);

    // File data
    std::memcpy(p + header_size + str_table_size, "Hello", 5);
    std::memcpy(p + header_size + str_table_size + 5, "World!!!", 8);

    return data;
}

TEST(Pfs0Test, ParseHeader) {
    auto data = buildTestPfs0();
    Pfs0 pfs0;
    ASSERT_TRUE(pfs0.parse(data.data(), data.size()));
    EXPECT_EQ(pfs0.fileCount(), 2u);
}

TEST(Pfs0Test, FileNames) {
    auto data = buildTestPfs0();
    Pfs0 pfs0;
    pfs0.parse(data.data(), data.size());
    EXPECT_EQ(pfs0.fileName(0), "hello.txt");
    EXPECT_EQ(pfs0.fileName(1), "world.bin");
}

TEST(Pfs0Test, FileData) {
    auto data = buildTestPfs0();
    Pfs0 pfs0;
    pfs0.parse(data.data(), data.size());

    auto [ptr0, size0] = pfs0.fileData(0);
    ASSERT_NE(ptr0, nullptr);
    EXPECT_EQ(size0, 5u);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(ptr0), size0), "Hello");

    auto [ptr1, size1] = pfs0.fileData(1);
    ASSERT_NE(ptr1, nullptr);
    EXPECT_EQ(size1, 8u);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(ptr1), size1), "World!!!");
}

TEST(Pfs0Test, InvalidMagic) {
    std::vector<u8> bad(64, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    Pfs0 pfs0;
    EXPECT_FALSE(pfs0.parse(bad.data(), bad.size()));
}
```

- [ ] **Step 2: Create src/loader/pfs0.h**

```cpp
#pragma once

#include "common/types.h"
#include <string>
#include <utility>
#include <vector>

namespace aethernx {

class Pfs0 {
public:
    bool parse(const u8* data, size_t size);

    u32 fileCount() const { return file_count_; }
    std::string fileName(u32 index) const;
    std::pair<const u8*, size_t> fileData(u32 index) const;

    // Find file by name, returns index or -1
    int findFile(const std::string& name) const;

private:
    struct FileEntry {
        u64 data_offset;
        u64 data_size;
        u32 string_offset;
    };

    const u8* base_ = nullptr;
    size_t total_size_ = 0;
    u32 file_count_ = 0;
    u32 string_table_size_ = 0;
    u32 header_size_ = 0;
    const u8* string_table_ = nullptr;
    const u8* file_data_start_ = nullptr;
    std::vector<FileEntry> entries_;
};

} // namespace aethernx
```

- [ ] **Step 3: Create src/loader/pfs0.cpp**

```cpp
#include "loader/pfs0.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>

namespace aethernx {

bool Pfs0::parse(const u8* data, size_t size) {
    if (size < 0x10) {
        LOG_ERROR(Loader, "PFS0: data too small ({} bytes)", size);
        return false;
    }

    if (std::memcmp(data, "PFS0", 4) != 0) {
        LOG_ERROR(Loader, "PFS0: invalid magic");
        return false;
    }

    base_ = data;
    total_size_ = size;
    file_count_ = readLE32(data + 4);
    string_table_size_ = readLE32(data + 8);
    header_size_ = 0x10 + file_count_ * 0x18;

    if (header_size_ + string_table_size_ > size) {
        LOG_ERROR(Loader, "PFS0: header exceeds data size");
        return false;
    }

    string_table_ = data + header_size_;
    file_data_start_ = data + header_size_ + string_table_size_;

    entries_.resize(file_count_);
    for (u32 i = 0; i < file_count_; i++) {
        const u8* entry = data + 0x10 + i * 0x18;
        entries_[i].data_offset = readLE64(entry);
        entries_[i].data_size = readLE64(entry + 8);
        entries_[i].string_offset = readLE32(entry + 0x10);
    }

    LOG_DEBUG(Loader, "PFS0: parsed {} files", file_count_);
    return true;
}

std::string Pfs0::fileName(u32 index) const {
    if (index >= file_count_) return "";
    return reinterpret_cast<const char*>(string_table_ + entries_[index].string_offset);
}

std::pair<const u8*, size_t> Pfs0::fileData(u32 index) const {
    if (index >= file_count_) return {nullptr, 0};
    const auto& e = entries_[index];
    return {file_data_start_ + e.data_offset, static_cast<size_t>(e.data_size)};
}

int Pfs0::findFile(const std::string& name) const {
    for (u32 i = 0; i < file_count_; i++) {
        if (fileName(i) == name) return static_cast<int>(i);
    }
    return -1;
}

} // namespace aethernx
```

- [ ] **Step 4: Add pfs0.cpp to loader library and test to tests/CMakeLists.txt**

In root CMakeLists.txt, add `src/loader/pfs0.cpp` to aethernx_loader sources.

In tests/CMakeLists.txt:
```cmake
add_executable(test_pfs0 loader/test_pfs0.cpp)
target_link_libraries(test_pfs0 PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_pfs0 COMMAND test_pfs0)
```

- [ ] **Step 5: Build and run tests**

```bash
export VCPKG_ROOT="$HOME/vcpkg"
cmake --build build/debug
cd build/debug && ctest --output-on-failure
```

- [ ] **Step 6: Commit**

```bash
git add src/loader/pfs0.h src/loader/pfs0.cpp tests/loader/test_pfs0.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat: add PFS0 container parser

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 5: HFS0 Parser

**Files:**
- Create: `src/loader/hfs0.h`
- Create: `src/loader/hfs0.cpp`
- Create: `tests/loader/test_hfs0.cpp`
- Modify: `CMakeLists.txt` (add hfs0.cpp to loader lib)

- [ ] **Step 1: Write test — tests/loader/test_hfs0.cpp**

```cpp
#include <gtest/gtest.h>
#include "loader/hfs0.h"
#include <cstring>

using namespace aethernx;

// Build a minimal HFS0 with one file
static std::vector<u8> buildTestHfs0() {
    // HFS0 FileEntry is 0x40 bytes (vs PFS0's 0x18)
    // Includes HashedRegionSize at +0x14 and SHA-256 hash at +0x20
    u32 file_count = 1;
    const char* str_table = "test.nca\0";
    u32 str_table_size = 9;
    // Pad to alignment
    while (str_table_size % 4 != 0) str_table_size++;
    u32 header_size = 0x10 + file_count * 0x40;

    std::vector<u8> data(header_size + str_table_size + 16, 0);
    u8* p = data.data();

    std::memcpy(p, "HFS0", 4);
    std::memcpy(p + 4, &file_count, 4);
    std::memcpy(p + 8, &str_table_size, 4);

    // FileEntry 0: offset=0, size=16, string_offset=0, hashed_region_size=16
    u64 offset = 0, size = 16;
    u32 stroff = 0, hashed = 16;
    std::memcpy(p + 0x10, &offset, 8);
    std::memcpy(p + 0x18, &size, 8);
    std::memcpy(p + 0x20, &stroff, 4);
    std::memcpy(p + 0x24, &hashed, 4);
    // SHA-256 at +0x30: skip for test, leave zeros

    // String table
    std::memcpy(p + header_size, "test.nca", 9);

    // File data: 16 bytes of 0xAA
    std::memset(p + header_size + str_table_size, 0xAA, 16);

    return data;
}

TEST(Hfs0Test, ParseHeader) {
    auto data = buildTestHfs0();
    Hfs0 hfs0;
    ASSERT_TRUE(hfs0.parse(data.data(), data.size()));
    EXPECT_EQ(hfs0.fileCount(), 1u);
}

TEST(Hfs0Test, FileName) {
    auto data = buildTestHfs0();
    Hfs0 hfs0;
    hfs0.parse(data.data(), data.size());
    EXPECT_EQ(hfs0.fileName(0), "test.nca");
}

TEST(Hfs0Test, FileData) {
    auto data = buildTestHfs0();
    Hfs0 hfs0;
    hfs0.parse(data.data(), data.size());
    auto [ptr, size] = hfs0.fileData(0);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(size, 16u);
    EXPECT_EQ(ptr[0], 0xAA);
}

TEST(Hfs0Test, InvalidMagic) {
    std::vector<u8> bad(128, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    Hfs0 hfs0;
    EXPECT_FALSE(hfs0.parse(bad.data(), bad.size()));
}
```

- [ ] **Step 2: Create src/loader/hfs0.h**

```cpp
#pragma once

#include "common/types.h"
#include <string>
#include <utility>
#include <vector>

namespace aethernx {

class Hfs0 {
public:
    bool parse(const u8* data, size_t size);

    u32 fileCount() const { return file_count_; }
    std::string fileName(u32 index) const;
    std::pair<const u8*, size_t> fileData(u32 index) const;
    int findFile(const std::string& name) const;

private:
    struct FileEntry {
        u64 data_offset;
        u64 data_size;
        u32 string_offset;
        u32 hashed_region_size;
    };

    const u8* base_ = nullptr;
    size_t total_size_ = 0;
    u32 file_count_ = 0;
    u32 string_table_size_ = 0;
    u32 header_size_ = 0;
    const u8* string_table_ = nullptr;
    const u8* file_data_start_ = nullptr;
    std::vector<FileEntry> entries_;
};

} // namespace aethernx
```

- [ ] **Step 3: Create src/loader/hfs0.cpp**

```cpp
#include "loader/hfs0.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>

namespace aethernx {

bool Hfs0::parse(const u8* data, size_t size) {
    if (size < 0x10) {
        LOG_ERROR(Loader, "HFS0: data too small ({} bytes)", size);
        return false;
    }

    if (std::memcmp(data, "HFS0", 4) != 0) {
        LOG_ERROR(Loader, "HFS0: invalid magic");
        return false;
    }

    base_ = data;
    total_size_ = size;
    file_count_ = readLE32(data + 4);
    string_table_size_ = readLE32(data + 8);
    header_size_ = 0x10 + file_count_ * 0x40;  // HFS0 entries are 0x40 bytes

    if (header_size_ + string_table_size_ > size) {
        LOG_ERROR(Loader, "HFS0: header exceeds data size");
        return false;
    }

    string_table_ = data + header_size_;
    file_data_start_ = data + header_size_ + string_table_size_;

    entries_.resize(file_count_);
    for (u32 i = 0; i < file_count_; i++) {
        const u8* entry = data + 0x10 + i * 0x40;
        entries_[i].data_offset = readLE64(entry);
        entries_[i].data_size = readLE64(entry + 8);
        entries_[i].string_offset = readLE32(entry + 0x10);
        entries_[i].hashed_region_size = readLE32(entry + 0x14);
    }

    LOG_DEBUG(Loader, "HFS0: parsed {} files", file_count_);
    return true;
}

std::string Hfs0::fileName(u32 index) const {
    if (index >= file_count_) return "";
    return reinterpret_cast<const char*>(string_table_ + entries_[index].string_offset);
}

std::pair<const u8*, size_t> Hfs0::fileData(u32 index) const {
    if (index >= file_count_) return {nullptr, 0};
    const auto& e = entries_[index];
    return {file_data_start_ + e.data_offset, static_cast<size_t>(e.data_size)};
}

int Hfs0::findFile(const std::string& name) const {
    for (u32 i = 0; i < file_count_; i++) {
        if (fileName(i) == name) return static_cast<int>(i);
    }
    return -1;
}

} // namespace aethernx
```

- [ ] **Step 4: Add hfs0.cpp to loader library and test**

Add `src/loader/hfs0.cpp` to `aethernx_loader` in CMakeLists.txt.

Add to tests/CMakeLists.txt:
```cmake
add_executable(test_hfs0 loader/test_hfs0.cpp)
target_link_libraries(test_hfs0 PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_hfs0 COMMAND test_hfs0)
```

- [ ] **Step 5: Build and run tests**

```bash
cmake --build build/debug && cd build/debug && ctest --output-on-failure
```

- [ ] **Step 6: Commit**

```bash
git add src/loader/hfs0.h src/loader/hfs0.cpp tests/loader/test_hfs0.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat: add HFS0 container parser (for XCI partitions)

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 6: XCI Loader

**Files:**
- Create: `src/loader/xci.cpp` (replace existing stub `xci.h`)
- Modify: `src/loader/xci.h`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Replace src/loader/xci.h**

```cpp
#pragma once

#include "common/types.h"
#include "common/mapped_file.h"
#include "loader/hfs0.h"
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace aethernx {

class XciLoader {
public:
    bool load(const std::filesystem::path& path);

    // Get a file from the secure partition by name
    std::pair<const u8*, size_t> getSecureFile(const std::string& name) const;

    // List all files in the secure partition
    std::vector<std::string> listSecureFiles() const;

    // Get the raw secure partition data for an NCA by content ID
    std::pair<const u8*, size_t> getNcaByContentId(const std::string& content_id) const;

private:
    bool parseCardHeader();
    bool parseRootPartition();
    bool parseSecurePartition();

    MappedFile mapped_file_;  // Memory-mapped XCI — no full read into RAM
    u64 partition_fs_header_offset_ = 0;
    Hfs0 root_hfs0_;
    Hfs0 secure_hfs0_;
    const u8* secure_data_ = nullptr;
    size_t secure_size_ = 0;
};

} // namespace aethernx
```

- [ ] **Step 2: Create src/loader/xci.cpp**

```cpp
#include "loader/xci.h"
#include "common/bytes.h"
#include "common/log.h"
#include <fstream>
#include <cstring>
#include <algorithm>

namespace aethernx {

bool XciLoader::load(const std::filesystem::path& path) {
    if (!mapped_file_.open(path)) {
        LOG_ERROR(Loader, "XCI: Failed to memory-map {}", path.string());
        return false;
    }

    LOG_INFO(Loader, "XCI: Mapped {} bytes from {}", mapped_file_.size(), path.string());

    if (!parseCardHeader()) return false;
    if (!parseRootPartition()) return false;
    if (!parseSecurePartition()) return false;

    return true;
}

bool XciLoader::parseCardHeader() {
    // CardHeader starts at 0x1000
    if (mapped_file_.size() < 0x1200) {
        LOG_ERROR(Loader, "XCI: File too small for CardHeader");
        return false;
    }

    const u8* header = mapped_file_.data() + 0x100;  // Skip RSA signature at 0x1000
    const u8* magic_ptr = mapped_file_.data() + 0x1100;

    if (std::memcmp(magic_ptr, "HEAD", 4) != 0) {
        LOG_ERROR(Loader, "XCI: Invalid CardHeader magic");
        return false;
    }

    partition_fs_header_offset_ = readLE64(magic_ptr + 0x30);  // offset 0x130 from card header start
    u64 partition_fs_header_size = readLE64(magic_ptr + 0x38);

    LOG_DEBUG(Loader, "XCI: PartitionFs at offset {:#x}, size {:#x}",
              partition_fs_header_offset_, partition_fs_header_size);

    return true;
}

bool XciLoader::parseRootPartition() {
    if (partition_fs_header_offset_ >= mapped_file_.size()) {
        LOG_ERROR(Loader, "XCI: Root HFS0 offset {:#x} beyond file size", partition_fs_header_offset_);
        return false;
    }

    const u8* root_data = mapped_file_.data() + partition_fs_header_offset_;
    size_t remaining = mapped_file_.size() - static_cast<size_t>(partition_fs_header_offset_);

    if (!root_hfs0_.parse(root_data, remaining)) {
        LOG_ERROR(Loader, "XCI: Failed to parse root HFS0");
        return false;
    }

    LOG_INFO(Loader, "XCI: Root partition has {} sub-partitions", root_hfs0_.fileCount());
    for (u32 i = 0; i < root_hfs0_.fileCount(); i++) {
        auto [ptr, size] = root_hfs0_.fileData(i);
        LOG_DEBUG(Loader, "  Partition: {} ({} bytes)", root_hfs0_.fileName(i), size);
    }

    return true;
}

bool XciLoader::parseSecurePartition() {
    int secure_idx = root_hfs0_.findFile("secure");
    if (secure_idx < 0) {
        LOG_ERROR(Loader, "XCI: 'secure' partition not found");
        return false;
    }

    auto [data, size] = root_hfs0_.fileData(secure_idx);
    if (!secure_hfs0_.parse(data, size)) {
        LOG_ERROR(Loader, "XCI: Failed to parse secure partition HFS0");
        return false;
    }

    secure_data_ = data;
    secure_size_ = size;

    LOG_INFO(Loader, "XCI: Secure partition has {} files", secure_hfs0_.fileCount());
    return true;
}

std::pair<const u8*, size_t> XciLoader::getSecureFile(const std::string& name) const {
    int idx = secure_hfs0_.findFile(name);
    if (idx < 0) return {nullptr, 0};
    return secure_hfs0_.fileData(idx);
}

std::vector<std::string> XciLoader::listSecureFiles() const {
    std::vector<std::string> names;
    for (u32 i = 0; i < secure_hfs0_.fileCount(); i++) {
        names.push_back(secure_hfs0_.fileName(i));
    }
    return names;
}

std::pair<const u8*, size_t> XciLoader::getNcaByContentId(const std::string& content_id) const {
    // NCA filenames in secure partition are <content_id>.nca
    std::string filename = content_id + ".nca";
    // Try exact match first
    auto result = getSecureFile(filename);
    if (result.first) return result;

    // Try case-insensitive match
    std::string lower_id = content_id;
    std::transform(lower_id.begin(), lower_id.end(), lower_id.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    for (u32 i = 0; i < secure_hfs0_.fileCount(); i++) {
        std::string fname = secure_hfs0_.fileName(i);
        std::string lower_fname = fname;
        std::transform(lower_fname.begin(), lower_fname.end(), lower_fname.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if (lower_fname == lower_id + ".nca") {
            return secure_hfs0_.fileData(i);
        }
    }
    return {nullptr, 0};
}

} // namespace aethernx
```

- [ ] **Step 3: Add xci.cpp to loader library in CMakeLists.txt**

- [ ] **Step 4: Build and verify**

```bash
cmake --build build/debug
```

- [ ] **Step 5: Commit**

```bash
git add src/loader/xci.h src/loader/xci.cpp CMakeLists.txt
git commit -m "feat: add XCI loader — parse CardHeader and secure partition

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 7: NCA Decryption

**Files:**
- Modify: `src/loader/nca.h` (replace stub)
- Create: `src/loader/nca.cpp`
- Modify: `CMakeLists.txt`

This is the most complex task. NCA decryption involves: XTS header decryption → parse header → ECB key area decryption → CTR section decryption.

- [ ] **Step 1: Replace src/loader/nca.h**

```cpp
#pragma once

#include "common/types.h"
#include "loader/key_manager.h"
#include <string>
#include <vector>

namespace aethernx {

enum class NcaContentType : u8 {
    Program = 0,
    Meta = 1,
    Control = 2,
    Manual = 3,
    Data = 4,
    PublicData = 5,
};

enum class NcaFsType : u8 {
    RomFs = 0,
    PartitionFs = 1,
};

enum class NcaEncryptionType : u8 {
    Auto = 0,
    None = 1,
    AesXts = 2,
    AesCtr = 3,
    AesCtrEx = 4,
};

struct NcaFsEntry {
    u32 start_offset;  // in 0x200 media units
    u32 end_offset;    // in 0x200 media units
};

struct NcaFsHeader {
    NcaFsType fs_type;
    NcaEncryptionType encryption_type;
    u8 section_ctr[8];  // at FsHeader + 0x140
};

struct NcaHeader {
    char magic[4];              // "NCA3"
    u8 distribution_type;
    NcaContentType content_type;
    u8 key_generation_old;
    u8 key_area_encryption_key_index;
    u64 content_size;
    u64 program_id;
    u8 key_generation;
    u8 rights_id[16];
    NcaFsEntry fs_entries[4];
    u8 encrypted_key_area[64];  // 4 x 16 bytes

    NcaFsHeader fs_headers[4];
};

class NcaLoader {
public:
    // Parse and decrypt an NCA. data/size point to the raw NCA bytes.
    bool load(const u8* data, size_t size, const KeyManager& keys);

    NcaContentType contentType() const { return header_.content_type; }
    u64 programId() const { return header_.program_id; }

    // Get decrypted section data. Returns empty vector if section doesn't exist.
    std::vector<u8> decryptSection(u32 section_index) const;

    // Convenience: get ExeFS (section 0 of Program NCA, should be PFS0)
    // NOTE: This loads the entire section into memory. Fine for ExeFS (~few MB).
    // For RomFS (potentially multi-GB), Phase 2+ must use streaming decryption.
    std::vector<u8> getExeFs() const { return decryptSection(0); }

    const NcaHeader& header() const { return header_; }

private:
    bool decryptHeader(const u8* raw_header, const KeyManager& keys);
    bool deriveContentKey(const KeyManager& keys);

    NcaHeader header_{};
    std::vector<u8> decrypted_key_area_;
    std::vector<u8> content_key_;
    const u8* nca_data_ = nullptr;
    size_t nca_size_ = 0;
};

} // namespace aethernx
```

- [ ] **Step 2: Create src/loader/nca.cpp**

```cpp
#include "loader/nca.h"
#include "common/bytes.h"
#include "common/log.h"
#include "loader/crypto.h"
#include <cstring>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace aethernx {

bool NcaLoader::load(const u8* data, size_t size, const KeyManager& keys) {
    if (size < 0xC00) {
        LOG_ERROR(Loader, "NCA: File too small ({} bytes, need at least 0xC00)", size);
        return false;
    }

    nca_data_ = data;
    nca_size_ = size;

    if (!decryptHeader(data, keys)) return false;
    if (!deriveContentKey(keys)) return false;

    LOG_INFO(Loader, "NCA: Loaded {} content, ProgramId={:#018x}, size={} bytes",
             static_cast<int>(header_.content_type), header_.program_id, header_.content_size);

    return true;
}

bool NcaLoader::decryptHeader(const u8* raw_header, const KeyManager& keys) {
    auto nca_header_key = keys.getKey("nca_header_key");
    if (!nca_header_key) {
        LOG_ERROR(Loader, "NCA: nca_header_key not found in keys");
        return false;
    }
    if (nca_header_key->size() != 32) {
        LOG_ERROR(Loader, "NCA: nca_header_key wrong size ({}, expected 32)", nca_header_key->size());
        return false;
    }

    // Decrypt first 0xC00 bytes with NCA XTS (big-endian tweak), sector size 0x200
    std::vector<u8> encrypted(raw_header, raw_header + 0xC00);
    auto decrypted = crypto::ncaXtsDecrypt(*nca_header_key, encrypted, 0x200, 0);
    if (decrypted.empty()) {
        LOG_ERROR(Loader, "NCA: Header decryption failed");
        return false;
    }

    // Parse NCA header (starts at offset 0x200 in decrypted data — after RSA signatures)
    const u8* h = decrypted.data() + 0x200;

    std::memcpy(header_.magic, h, 4);
    if (std::memcmp(header_.magic, "NCA3", 4) != 0 &&
        std::memcmp(header_.magic, "NCA2", 4) != 0) {
        LOG_ERROR(Loader, "NCA: Invalid magic: {:c}{:c}{:c}{:c}",
                  header_.magic[0], header_.magic[1], header_.magic[2], header_.magic[3]);
        return false;
    }

    header_.distribution_type = h[4];
    header_.content_type = static_cast<NcaContentType>(h[5]);
    header_.key_generation_old = h[6];
    header_.key_area_encryption_key_index = h[7];
    header_.content_size = readLE64(h + 8);
    header_.program_id = readLE64(h + 0x10);
    header_.key_generation = h[0x20];
    std::memcpy(header_.rights_id, h + 0x30, 16);

    // Parse FsEntry table at h + 0x40
    for (int i = 0; i < 4; i++) {
        const u8* entry = h + 0x40 + i * 0x10;
        header_.fs_entries[i].start_offset = readLE32(entry);
        header_.fs_entries[i].end_offset = readLE32(entry + 4);
    }

    // Encrypted key area at h + 0x100
    std::memcpy(header_.encrypted_key_area, h + 0x100, 64);

    // Parse FsHeaders (at offsets 0x400, 0x600, 0x800, 0xA00 in decrypted data)
    for (int i = 0; i < 4; i++) {
        const u8* fsh = decrypted.data() + 0x400 + i * 0x200;
        header_.fs_headers[i].fs_type = static_cast<NcaFsType>(fsh[2]);
        header_.fs_headers[i].encryption_type = static_cast<NcaEncryptionType>(fsh[4]);
        std::memcpy(header_.fs_headers[i].section_ctr, fsh + 0x140, 8);
    }

    LOG_DEBUG(Loader, "NCA: Magic={:.4s} ContentType={} KeyGenOld={} KeyGen={} KeyAreaIdx={}",
              header_.magic, static_cast<int>(header_.content_type),
              header_.key_generation_old, header_.key_generation,
              header_.key_area_encryption_key_index);

    return true;
}

bool NcaLoader::deriveContentKey(const KeyManager& keys) {
    // Check if this NCA uses titlekey (RightsId != 0)
    bool has_rights_id = false;
    for (int i = 0; i < 16; i++) {
        if (header_.rights_id[i] != 0) { has_rights_id = true; break; }
    }
    if (has_rights_id) {
        LOG_ERROR(Loader, "NCA: Titlekey-based encryption not yet supported (RightsId is non-zero)");
        return false;
    }

    // Determine master key index
    u8 effective_gen = std::max(header_.key_generation_old, header_.key_generation);
    u8 master_key_index = (effective_gen > 0) ? (effective_gen - 1) : 0;

    // Determine key area encryption key name
    const char* key_types[] = {"application", "ocean", "system"};
    u8 kaek_idx = header_.key_area_encryption_key_index;
    if (kaek_idx > 2) {
        LOG_ERROR(Loader, "NCA: Invalid key area encryption key index: {}", kaek_idx);
        return false;
    }

    std::ostringstream kaek_name;
    kaek_name << "nca_key_area_key_" << key_types[kaek_idx]
              << "_" << std::setfill('0') << std::setw(2) << std::hex << static_cast<int>(master_key_index);
    std::string key_name = kaek_name.str();

    auto kaek = keys.getKey(key_name);
    if (!kaek) {
        LOG_ERROR(Loader, "NCA: Key '{}' not found", key_name);
        return false;
    }

    // Decrypt key area (64 bytes = 4 x 16-byte keys) with AES-128-ECB
    std::vector<u8> encrypted_area(header_.encrypted_key_area, header_.encrypted_key_area + 64);
    decrypted_key_area_ = crypto::aesEcbDecrypt(*kaek, encrypted_area);
    if (decrypted_key_area_.size() != 64) {
        LOG_ERROR(Loader, "NCA: Key area decryption failed");
        return false;
    }

    // Content key is slot 2 (bytes 32-47) for AES-CTR
    content_key_.assign(decrypted_key_area_.begin() + 32, decrypted_key_area_.begin() + 48);

    LOG_DEBUG(Loader, "NCA: Derived content key using {} (master_key_index={})",
              key_name, master_key_index);
    return true;
}

std::vector<u8> NcaLoader::decryptSection(u32 section_index) const {
    if (section_index >= 4) return {};

    const auto& fs_entry = header_.fs_entries[section_index];
    if (fs_entry.start_offset == 0 && fs_entry.end_offset == 0) {
        return {};  // Section doesn't exist
    }

    u64 section_start = static_cast<u64>(fs_entry.start_offset) * 0x200;
    u64 section_end = static_cast<u64>(fs_entry.end_offset) * 0x200;
    u64 section_size = section_end - section_start;

    if (section_start + section_size > nca_size_) {
        LOG_ERROR(Loader, "NCA: Section {} extends beyond NCA (start={:#x}, size={:#x}, nca_size={:#x})",
                  section_index, section_start, section_size, nca_size_);
        return {};
    }

    const auto& fs_header = header_.fs_headers[section_index];

    if (fs_header.encryption_type == NcaEncryptionType::None) {
        // No encryption
        return std::vector<u8>(nca_data_ + section_start, nca_data_ + section_start + section_size);
    }

    if (fs_header.encryption_type == NcaEncryptionType::AesCtr) {
        // AES-128-CTR decryption
        if (content_key_.size() != 16) {
            LOG_ERROR(Loader, "NCA: No content key available for CTR decryption");
            return {};
        }

        std::vector<u8> encrypted(nca_data_ + section_start, nca_data_ + section_start + section_size);
        auto ctr = crypto::buildNcaCtr(fs_header.section_ctr, 0);
        std::vector<u8> iv(ctr.begin(), ctr.end());

        auto decrypted = crypto::aesCtrDecrypt(content_key_, iv, encrypted);
        LOG_DEBUG(Loader, "NCA: Decrypted section {} ({} bytes, AES-CTR)", section_index, decrypted.size());
        return decrypted;
    }

    LOG_WARN(Loader, "NCA: Unsupported encryption type {} for section {}",
             static_cast<int>(fs_header.encryption_type), section_index);
    return {};
}

} // namespace aethernx
```

- [ ] **Step 3: Add nca.cpp to loader library in CMakeLists.txt**

- [ ] **Step 4: Build and verify**

```bash
cmake --build build/debug
```

- [ ] **Step 5: Commit**

```bash
git add src/loader/nca.h src/loader/nca.cpp CMakeLists.txt
git commit -m "feat: add NCA loader — header/key area/content decryption

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 8: CNMT Parser

**Files:**
- Create: `src/loader/cnmt.h` (replace stub)
- Create: `src/loader/cnmt.cpp`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Replace src/loader/cnmt.h**

```cpp
#pragma once

#include "common/types.h"
#include <string>
#include <vector>

namespace aethernx {

enum class CnmtContentType : u8 {
    Meta = 0,
    Program = 1,
    Control = 2,
    Manual = 3,
    Data = 4,
    PublicData = 5,
};

struct CnmtContentEntry {
    u8 content_id[16];
    CnmtContentType content_type;

    // Returns content_id as lowercase hex string (32 chars)
    std::string contentIdHex() const;
};

class CnmtParser {
public:
    bool parse(const u8* data, size_t size);

    u64 titleId() const { return title_id_; }
    u32 version() const { return version_; }
    const std::vector<CnmtContentEntry>& entries() const { return entries_; }

    // Find the Program NCA content ID
    std::string findProgramContentId() const;

private:
    u64 title_id_ = 0;
    u32 version_ = 0;
    u16 content_count_ = 0;
    u16 extended_header_size_ = 0;
    std::vector<CnmtContentEntry> entries_;
};

} // namespace aethernx
```

- [ ] **Step 2: Create src/loader/cnmt.cpp**

```cpp
#include "loader/cnmt.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>
#include <sstream>
#include <iomanip>

namespace aethernx {

std::string CnmtContentEntry::contentIdHex() const {
    std::ostringstream ss;
    for (int i = 0; i < 16; i++) {
        ss << std::setfill('0') << std::setw(2) << std::hex << static_cast<int>(content_id[i]);
    }
    return ss.str();
}

bool CnmtParser::parse(const u8* data, size_t size) {
    if (size < 0x18) {
        LOG_ERROR(Loader, "CNMT: Data too small ({} bytes)", size);
        return false;
    }

    title_id_ = readLE64(data);
    version_ = readLE32(data + 8);
    // data[0x0C] = content_meta_type
    // data[0x0D] = platform
    extended_header_size_ = readLE16(data + 0x0E);
    content_count_ = readLE16(data + 0x10);

    LOG_DEBUG(Loader, "CNMT: TitleId={:#018x} Version={} ContentCount={}",
              title_id_, version_, content_count_);

    // Content entries start after header (0x18) + extended header
    size_t entries_offset = 0x18 + extended_header_size_;

    // Each PackagedContentInfo is 0x38 bytes
    for (u16 i = 0; i < content_count_; i++) {
        size_t entry_offset = entries_offset + i * 0x38;
        if (entry_offset + 0x38 > size) {
            LOG_WARN(Loader, "CNMT: Entry {} extends beyond data", i);
            break;
        }

        CnmtContentEntry entry{};
        // SHA-256 hash at +0x00 (0x20 bytes) — skip
        // ContentId at +0x20 (0x10 bytes)
        std::memcpy(entry.content_id, data + entry_offset + 0x20, 16);
        // Size at +0x30 (5 bytes) — skip
        // ContentAttributes at +0x35 (1 byte) — skip
        // ContentType at +0x36 (1 byte)
        entry.content_type = static_cast<CnmtContentType>(data[entry_offset + 0x36]);

        LOG_DEBUG(Loader, "CNMT: Entry {}: ContentId={} Type={}", i,
                  entry.contentIdHex(), static_cast<int>(entry.content_type));

        entries_.push_back(entry);
    }

    return true;
}

std::string CnmtParser::findProgramContentId() const {
    for (const auto& entry : entries_) {
        if (entry.content_type == CnmtContentType::Program) {
            return entry.contentIdHex();
        }
    }
    LOG_WARN(Loader, "CNMT: No Program content found");
    return "";
}

} // namespace aethernx
```

- [ ] **Step 3: Add cnmt.cpp to loader library, build and verify**

- [ ] **Step 4: Commit**

```bash
git add src/loader/cnmt.h src/loader/cnmt.cpp CMakeLists.txt
git commit -m "feat: add CNMT parser — find Program NCA content ID

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 9: NSO Loader

**Files:**
- Modify: `src/loader/nso.h` (replace stub)
- Create: `src/loader/nso.cpp`
- Create: `tests/loader/test_nso.cpp`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Write test — tests/loader/test_nso.cpp**

```cpp
#include <gtest/gtest.h>
#include "loader/nso.h"
#include <cstring>
#include <lz4.h>

using namespace aethernx;

// Build a minimal valid NSO with LZ4-compressed .text segment
static std::vector<u8> buildTestNso() {
    // Create a simple .text segment: 64 bytes of NOP instructions (0xD503201F for ARM64)
    std::vector<u8> text_plain(64);
    for (int i = 0; i < 64; i += 4) {
        text_plain[i] = 0x1F;
        text_plain[i + 1] = 0x20;
        text_plain[i + 2] = 0x03;
        text_plain[i + 3] = 0xD5;
    }

    // LZ4 compress
    int max_compressed = LZ4_compressBound(64);
    std::vector<u8> text_compressed(max_compressed);
    int compressed_size = LZ4_compress_default(
        reinterpret_cast<const char*>(text_plain.data()), 
        reinterpret_cast<char*>(text_compressed.data()),
        64, max_compressed);
    text_compressed.resize(compressed_size);

    // Build NSO header (0x100 bytes)
    std::vector<u8> nso(0x100 + compressed_size, 0);
    u8* h = nso.data();

    // Magic
    std::memcpy(h, "NSO0", 4);
    // Flags: bit 0 = TextCompress
    u32 flags = 0x01;
    std::memcpy(h + 0x0C, &flags, 4);
    // TextFileOffset
    u32 text_file_offset = 0x100;
    std::memcpy(h + 0x10, &text_file_offset, 4);
    // TextMemoryOffset
    u32 text_mem_offset = 0;
    std::memcpy(h + 0x14, &text_mem_offset, 4);
    // TextDecompressedSize
    u32 text_decompressed = 64;
    std::memcpy(h + 0x18, &text_decompressed, 4);
    // TextCompressedSize
    u32 text_comp_size = static_cast<u32>(compressed_size);
    std::memcpy(h + 0x60, &text_comp_size, 4);
    // RoDataCompressedSize and DataCompressedSize = 0 (no rodata or data)
    // BssSize = 0

    // Append compressed text
    std::memcpy(nso.data() + 0x100, text_compressed.data(), compressed_size);

    return nso;
}

TEST(NsoTest, ParseHeader) {
    auto data = buildTestNso();
    NsoLoader nso;
    ASSERT_TRUE(nso.load(data.data(), data.size()));
    EXPECT_EQ(nso.textDecompressedSize(), 64u);
}

TEST(NsoTest, DecompressText) {
    auto data = buildTestNso();
    NsoLoader nso;
    nso.load(data.data(), data.size());

    const auto& text = nso.textSegment();
    ASSERT_EQ(text.size(), 64u);

    // Should be NOP instructions
    for (int i = 0; i < 64; i += 4) {
        EXPECT_EQ(text[i], 0x1F);
        EXPECT_EQ(text[i + 1], 0x20);
        EXPECT_EQ(text[i + 2], 0x03);
        EXPECT_EQ(text[i + 3], 0xD5);
    }
}

TEST(NsoTest, InvalidMagic) {
    std::vector<u8> bad(0x100, 0);
    std::memcpy(bad.data(), "BAD!", 4);
    NsoLoader nso;
    EXPECT_FALSE(nso.load(bad.data(), bad.size()));
}
```

- [ ] **Step 2: Replace src/loader/nso.h**

```cpp
#pragma once

#include "common/types.h"
#include <vector>

namespace aethernx {

class NsoLoader {
public:
    bool load(const u8* data, size_t size);

    const std::vector<u8>& textSegment() const { return text_; }
    const std::vector<u8>& rodataSegment() const { return rodata_; }
    const std::vector<u8>& dataSegment() const { return data_; }

    u32 textMemoryOffset() const { return text_mem_offset_; }
    u32 rodataMemoryOffset() const { return rodata_mem_offset_; }
    u32 dataMemoryOffset() const { return data_mem_offset_; }
    u32 textDecompressedSize() const { return text_decompressed_size_; }
    u32 bssSize() const { return bss_size_; }

private:
    bool decompressSegment(const u8* nso_data, u32 file_offset, u32 compressed_size,
                            u32 decompressed_size, bool compressed, std::vector<u8>& out);

    std::vector<u8> text_;
    std::vector<u8> rodata_;
    std::vector<u8> data_;

    u32 text_mem_offset_ = 0;
    u32 rodata_mem_offset_ = 0;
    u32 data_mem_offset_ = 0;
    u32 text_decompressed_size_ = 0;
    u32 rodata_decompressed_size_ = 0;
    u32 data_decompressed_size_ = 0;
    u32 bss_size_ = 0;
    u32 flags_ = 0;
};

} // namespace aethernx
```

- [ ] **Step 3: Create src/loader/nso.cpp**

```cpp
#include "loader/nso.h"
#include "common/bytes.h"
#include "common/log.h"
#include <cstring>
#include <lz4.h>

namespace aethernx {

bool NsoLoader::load(const u8* data, size_t size) {
    if (size < 0x100) {
        LOG_ERROR(Loader, "NSO: File too small ({} bytes)", size);
        return false;
    }

    if (std::memcmp(data, "NSO0", 4) != 0) {
        LOG_ERROR(Loader, "NSO: Invalid magic");
        return false;
    }

    flags_ = readLE32(data + 0x0C);

    u32 text_file_offset = readLE32(data + 0x10);
    text_mem_offset_ = readLE32(data + 0x14);
    text_decompressed_size_ = readLE32(data + 0x18);

    u32 rodata_file_offset = readLE32(data + 0x20);
    rodata_mem_offset_ = readLE32(data + 0x24);
    rodata_decompressed_size_ = readLE32(data + 0x28);

    u32 data_file_offset = readLE32(data + 0x30);
    data_mem_offset_ = readLE32(data + 0x34);
    data_decompressed_size_ = readLE32(data + 0x38);

    bss_size_ = readLE32(data + 0x3C);

    u32 text_compressed_size = readLE32(data + 0x60);
    u32 rodata_compressed_size = readLE32(data + 0x64);
    u32 data_compressed_size = readLE32(data + 0x68);

    bool text_compressed = (flags_ & 0x01) != 0;
    bool rodata_compressed = (flags_ & 0x02) != 0;
    bool data_compressed = (flags_ & 0x04) != 0;

    // Decompress/copy segments
    if (text_decompressed_size_ > 0) {
        if (!decompressSegment(data, text_file_offset, text_compressed_size,
                                text_decompressed_size_, text_compressed, text_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .text");
            return false;
        }
    }

    if (rodata_decompressed_size_ > 0) {
        if (!decompressSegment(data, rodata_file_offset, rodata_compressed_size,
                                rodata_decompressed_size_, rodata_compressed, rodata_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .rodata");
            return false;
        }
    }

    if (data_decompressed_size_ > 0) {
        if (!decompressSegment(data, data_file_offset, data_compressed_size,
                                data_decompressed_size_, data_compressed, data_)) {
            LOG_ERROR(Loader, "NSO: Failed to decompress .data");
            return false;
        }
    }

    LOG_INFO(Loader, "NSO: Loaded .text={} .rodata={} .data={} .bss={} bytes",
             text_.size(), rodata_.size(), data_.size(), bss_size_);
    return true;
}

bool NsoLoader::decompressSegment(const u8* nso_data, u32 file_offset, u32 compressed_size,
                                    u32 decompressed_size, bool compressed, std::vector<u8>& out) {
    if (decompressed_size == 0) {
        out.clear();
        return true;
    }

    if (!compressed) {
        out.assign(nso_data + file_offset, nso_data + file_offset + decompressed_size);
        return true;
    }

    out.resize(decompressed_size);
    int result = LZ4_decompress_safe(
        reinterpret_cast<const char*>(nso_data + file_offset),
        reinterpret_cast<char*>(out.data()),
        static_cast<int>(compressed_size),
        static_cast<int>(decompressed_size)
    );

    if (result < 0) {
        LOG_ERROR(Loader, "NSO: LZ4 decompression failed (error {})", result);
        return false;
    }

    return true;
}

} // namespace aethernx
```

- [ ] **Step 4: Add nso.cpp to loader library and test**

In tests/CMakeLists.txt:
```cmake
add_executable(test_nso loader/test_nso.cpp)
target_link_libraries(test_nso PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_nso COMMAND test_nso)
```

- [ ] **Step 5: Build and run tests**

```bash
cmake --preset debug
cmake --build build/debug
cd build/debug && ctest --output-on-failure
```

- [ ] **Step 6: Commit**

```bash
git add src/loader/nso.h src/loader/nso.cpp tests/loader/test_nso.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat: add NSO loader — LZ4 decompression of ARM64 code segments

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 10a: ROM Loader Orchestrator

**Files:**
- Create: `src/loader/rom_loader.h`
- Create: `src/loader/rom_loader.cpp`
- Modify: `CMakeLists.txt`

This task wires the complete pipeline: XCI → NCA → NSO.

- [ ] **Step 1: Create src/loader/rom_loader.h**

```cpp
#pragma once

#include "common/types.h"
#include "loader/key_manager.h"
#include "loader/nso.h"
#include <filesystem>
#include <string>
#include <vector>

namespace aethernx {

struct LoadedRom {
    std::string title_id;
    NsoLoader main_nso;
    std::vector<NsoLoader> additional_nsos;  // rtld, sdk, etc.
    bool valid = false;
};

class RomLoader {
public:
    bool loadKeys(const std::filesystem::path& keys_path);
    LoadedRom loadXci(const std::filesystem::path& xci_path);

private:
    KeyManager keys_;
};

} // namespace aethernx
```

- [ ] **Step 2: Create src/loader/rom_loader.cpp**

```cpp
#include "loader/rom_loader.h"
#include "loader/xci.h"
#include "loader/nca.h"
#include "loader/cnmt.h"
#include "loader/pfs0.h"
#include "common/log.h"
#include <sstream>
#include <iomanip>

namespace aethernx {

bool RomLoader::loadKeys(const std::filesystem::path& keys_path) {
    return keys_.loadFromFile(keys_path);
}

LoadedRom RomLoader::loadXci(const std::filesystem::path& xci_path) {
    LoadedRom result;

    // Step 1: Load XCI container
    XciLoader xci;
    if (!xci.load(xci_path)) {
        LOG_ERROR(Loader, "ROM: Failed to load XCI");
        return result;
    }

    auto files = xci.listSecureFiles();
    LOG_INFO(Loader, "ROM: Found {} files in secure partition", files.size());

    // Step 2: Find and decrypt Meta NCA to get CNMT
    std::string program_content_id;
    for (const auto& fname : files) {
        auto [data, size] = xci.getSecureFile(fname);
        if (!data || size < 0xC00) continue;

        NcaLoader nca;
        if (!nca.load(data, size, keys_)) continue;

        if (nca.contentType() == NcaContentType::Meta) {
            LOG_INFO(Loader, "ROM: Found Meta NCA: {}", fname);
            auto exefs = nca.getExeFs();
            if (exefs.empty()) {
                LOG_WARN(Loader, "ROM: Meta NCA ExeFS is empty, trying direct parse");
                auto section = nca.decryptSection(0);
                if (section.empty()) continue;
                // Try parsing as PFS0
                Pfs0 pfs0;
                if (!pfs0.parse(section.data(), section.size())) continue;
                // Find .cnmt file
                for (u32 i = 0; i < pfs0.fileCount(); i++) {
                    std::string name = pfs0.fileName(i);
                    if (name.find(".cnmt") != std::string::npos) {
                        auto [cnmt_data, cnmt_size] = pfs0.fileData(i);
                        CnmtParser cnmt;
                        if (cnmt.parse(cnmt_data, cnmt_size)) {
                            program_content_id = cnmt.findProgramContentId();
                            result.title_id = std::to_string(cnmt.titleId());
                            std::ostringstream ss;
                            ss << std::setfill('0') << std::setw(16) << std::hex << cnmt.titleId();
                            result.title_id = ss.str();
                        }
                        break;
                    }
                }
            } else {
                Pfs0 pfs0;
                if (!pfs0.parse(exefs.data(), exefs.size())) continue;
                for (u32 i = 0; i < pfs0.fileCount(); i++) {
                    std::string name = pfs0.fileName(i);
                    if (name.find(".cnmt") != std::string::npos) {
                        auto [cnmt_data, cnmt_size] = pfs0.fileData(i);
                        CnmtParser cnmt;
                        if (cnmt.parse(cnmt_data, cnmt_size)) {
                            program_content_id = cnmt.findProgramContentId();
                            std::ostringstream ss;
                            ss << std::setfill('0') << std::setw(16) << std::hex << cnmt.titleId();
                            result.title_id = ss.str();
                        }
                        break;
                    }
                }
            }
            if (!program_content_id.empty()) break;
        }
    }

    if (program_content_id.empty()) {
        LOG_ERROR(Loader, "ROM: Could not find Program NCA content ID from CNMT");
        return result;
    }

    LOG_INFO(Loader, "ROM: Program NCA content ID: {}", program_content_id);

    // Step 3: Find and decrypt Program NCA
    auto [prog_data, prog_size] = xci.getNcaByContentId(program_content_id);
    if (!prog_data) {
        LOG_ERROR(Loader, "ROM: Program NCA not found in secure partition");
        return result;
    }

    NcaLoader program_nca;
    if (!program_nca.load(prog_data, prog_size, keys_)) {
        LOG_ERROR(Loader, "ROM: Failed to load Program NCA");
        return result;
    }

    // Step 4: Extract ExeFS from Program NCA
    auto exefs_data = program_nca.getExeFs();
    if (exefs_data.empty()) {
        LOG_ERROR(Loader, "ROM: Failed to decrypt Program NCA ExeFS");
        return result;
    }

    Pfs0 exefs;
    if (!exefs.parse(exefs_data.data(), exefs_data.size())) {
        LOG_ERROR(Loader, "ROM: Failed to parse ExeFS as PFS0");
        return result;
    }

    LOG_INFO(Loader, "ROM: ExeFS contains {} files", exefs.fileCount());
    for (u32 i = 0; i < exefs.fileCount(); i++) {
        LOG_DEBUG(Loader, "  ExeFS file: {}", exefs.fileName(i));
    }

    // Step 5: Load main NSO
    int main_idx = exefs.findFile("main");
    if (main_idx < 0) {
        LOG_ERROR(Loader, "ROM: 'main' NSO not found in ExeFS");
        return result;
    }

    auto [main_data, main_size] = exefs.fileData(main_idx);
    if (!result.main_nso.load(main_data, main_size)) {
        LOG_ERROR(Loader, "ROM: Failed to load 'main' NSO");
        return result;
    }

    LOG_INFO(Loader, "ROM: Successfully loaded main NSO (.text={} bytes)",
             result.main_nso.textSegment().size());

    result.valid = true;
    return result;
}

} // namespace aethernx
```

- [ ] **Step 3: Add rom_loader.cpp to loader library in CMakeLists.txt**

- [ ] **Step 4: Build and verify**

```bash
cmake --build build/debug
```

- [ ] **Step 5: Commit**

```bash
git add src/loader/rom_loader.h src/loader/rom_loader.cpp CMakeLists.txt
git commit -m "feat: add ROM loader orchestrator — XCI to NSO pipeline

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 10b: ImGui Hex Viewer with ARM64 Disassembly

**Files:**
- Create: `src/frontend/hex_viewer.h`
- Create: `src/frontend/hex_viewer.cpp`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Create src/frontend/hex_viewer.h**

```cpp
#pragma once

#include "common/types.h"
#include <vector>
#include <string>

namespace aethernx {

class HexViewer {
public:
    void setData(const std::vector<u8>& data, const std::string& label);
    void draw();
    bool isVisible() const { return visible_; }
    void setVisible(bool v) { visible_ = v; }

private:
    void drawHexDump();
    void drawDisassembly();
    void cacheDisassembly();  // Called once by setData, results cached

    std::vector<u8> data_;
    std::string label_;
    bool visible_ = false;

    // Cached disassembly — computed once in setData(), not per-frame
    struct DisasmLine {
        u64 address;
        std::string text;  // "address: mnemonic operands"
    };
    std::vector<DisasmLine> disasm_cache_;
};

} // namespace aethernx
```

- [ ] **Step 4: Create src/frontend/hex_viewer.cpp**

```cpp
#include "frontend/hex_viewer.h"
#include <imgui.h>
#include <capstone/capstone.h>
#include <cstdio>

namespace aethernx {

void HexViewer::setData(const std::vector<u8>& data, const std::string& label) {
    data_ = data;
    label_ = label;
    visible_ = true;
    cacheDisassembly();  // Disassemble once, cache results
}

void HexViewer::cacheDisassembly() {
    disasm_cache_.clear();
    if (data_.empty()) return;

    csh handle;
    if (cs_open(CS_ARCH_AARCH64, CS_MODE_ARM, &handle) != CS_ERR_OK) {
        return;
    }

    cs_insn* insn;
    size_t count = cs_disasm(handle, data_.data(), data_.size(), 0, 0, &insn);
    if (count > 0) {
        disasm_cache_.reserve(count);
        for (size_t i = 0; i < count; i++) {
            char buf[128];
            std::snprintf(buf, sizeof(buf), "%08" PRIx64 ":  %-8s %s",
                          insn[i].address, insn[i].mnemonic, insn[i].op_str);
            disasm_cache_.push_back({insn[i].address, buf});
        }
        cs_free(insn, count);
    }
    cs_close(&handle);

    LOG_INFO(Frontend, "HexViewer: Cached {} disassembled instructions", disasm_cache_.size());
}

void HexViewer::draw() {
    if (!visible_ || data_.empty()) return;

    ImGui::SetNextWindowSize(ImVec2(800, 600), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(("Hex Viewer - " + label_).c_str(), &visible_)) {
        ImGui::Text("Size: %zu bytes (0x%zx)", data_.size(), data_.size());
        ImGui::Separator();

        if (ImGui::BeginTabBar("ViewerTabs")) {
            if (ImGui::BeginTabItem("Hex Dump")) {
                drawHexDump();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("ARM64 Disassembly")) {
                drawDisassembly();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

void HexViewer::drawHexDump() {
    ImGui::BeginChild("HexDump", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    ImGuiListClipper clipper;
    int total_lines = static_cast<int>((data_.size() + 15) / 16);
    clipper.Begin(total_lines);

    while (clipper.Step()) {
        for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; line++) {
            size_t offset = static_cast<size_t>(line) * 16;
            char buf[128];
            int pos = std::snprintf(buf, sizeof(buf), "%08zX: ", offset);

            // Hex bytes
            for (int i = 0; i < 16; i++) {
                if (offset + i < data_.size()) {
                    pos += std::snprintf(buf + pos, sizeof(buf) - pos, "%02X ", data_[offset + i]);
                } else {
                    pos += std::snprintf(buf + pos, sizeof(buf) - pos, "   ");
                }
                if (i == 7) buf[pos++] = ' ';
            }

            // ASCII
            buf[pos++] = '|';
            for (int i = 0; i < 16 && offset + i < data_.size(); i++) {
                u8 c = data_[offset + i];
                buf[pos++] = (c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '.';
            }
            buf[pos++] = '|';
            buf[pos] = '\0';

            ImGui::TextUnformatted(buf);
        }
    }

    ImGui::EndChild();
}

void HexViewer::drawDisassembly() {
    ImGui::BeginChild("Disasm", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    if (disasm_cache_.empty()) {
        ImGui::Text("No valid ARM64 instructions found");
        ImGui::EndChild();
        return;
    }

    // Use cached results — no per-frame disassembly
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(disasm_cache_.size()));

    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
            ImGui::TextUnformatted(disasm_cache_[i].text.c_str());
        }
    }

    ImGui::EndChild();
}

} // namespace aethernx
```

- [ ] **Step 3: Add hex_viewer.cpp to frontend library and link capstone**

In CMakeLists.txt, add `src/frontend/hex_viewer.cpp` to `aethernx_frontend` sources. Link `capstone::capstone` to `aethernx_frontend`.

- [ ] **Step 4: Build and verify**

```bash
cmake --build build/debug
```

- [ ] **Step 5: Commit**

```bash
git add src/frontend/hex_viewer.h src/frontend/hex_viewer.cpp CMakeLists.txt
git commit -m "feat: add ImGui hex viewer with cached ARM64 disassembly

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

---

### Task 10c: ImGui Integration + main.cpp

**Files:**
- Modify: `src/frontend/imgui_frontend.h`
- Modify: `src/frontend/imgui_frontend.cpp`
- Modify: `src/main.cpp`

- [ ] **Step 1: Update src/frontend/imgui_frontend.h — add hex viewer and ROM loading**

Add these includes and members:

```cpp
#include "frontend/hex_viewer.h"
#include "loader/rom_loader.h"
```

Add to the class:
```cpp
    void loadRom(const std::filesystem::path& path);
    void setKeysPath(const std::filesystem::path& path) { keys_path_ = path; }

    HexViewer hex_viewer_;
    RomLoader rom_loader_;
    LoadedRom loaded_rom_;
    std::filesystem::path keys_path_;
    bool keys_loaded_ = false;
```

- [ ] **Step 6: Update src/frontend/imgui_frontend.cpp**

Add the `loadRom` method, update `drawMenuBar` to trigger file loading with a hardcoded path (or nfd dialog if available), and call `hex_viewer_.draw()` in `beginFrame`.

Key changes:
- In `beginFrame()`, after `drawMenuBar()` and about window, add: `hex_viewer_.draw();`
- In `drawMenuBar()`, enable "Load ROM..." and have it call `loadRom()` with a path from the command line or a fixed test path
- Add `loadRom()` method that:
  1. Loads keys if not already loaded
  2. Calls `rom_loader_.loadXci(path)`
  3. If successful, passes the .text segment to `hex_viewer_.setData()`

- [ ] **Step 7: Update src/main.cpp — accept ROM path from command line**

```cpp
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
```

- [ ] **Step 8: Update CMakeLists.txt**

Add all new source files to appropriate libraries:
- `src/loader/rom_loader.cpp`, `src/loader/cnmt.cpp`, `src/loader/nso.cpp`, `src/loader/nca.cpp`, `src/loader/xci.cpp`, `src/loader/pfs0.cpp`, `src/loader/hfs0.cpp`, `src/loader/crypto.cpp`, `src/loader/key_manager.cpp` → `aethernx_loader`
- `src/frontend/hex_viewer.cpp` → `aethernx_frontend`
- Link `aethernx_frontend` to `aethernx_loader` and `capstone::capstone`

- [ ] **Step 9: Build**

```bash
export VCPKG_ROOT="$HOME/vcpkg"
cmake --preset debug
cmake --build build/debug
```

- [ ] **Step 10: Run tests**

```bash
cd build/debug && ctest --output-on-failure
```

- [ ] **Step 11: Test with a real XCI (manual)**

```bash
# Place prod.keys at ~/.aethernx/prod.keys
./build/debug/aethernx /path/to/game.xci
```

Expected: Window opens. If keys and XCI are valid, hex viewer shows ARM64 disassembly of the game's main executable. Logs show the complete decryption chain.

- [ ] **Step 8: Commit**

```bash
git add src/frontend/imgui_frontend.h src/frontend/imgui_frontend.cpp src/main.cpp
git commit -m "feat: integrate ROM loading and hex viewer into ImGui frontend

Co-Authored-By: Claude Opus 4.6 (1M context) <noreply@anthropic.com>"
```

- [ ] **Step 9: Tag Phase 1 complete**

```bash
git tag v0.1.0-rom-loading
git push origin main --tags
```
