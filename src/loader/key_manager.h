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
