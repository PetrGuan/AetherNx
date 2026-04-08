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
