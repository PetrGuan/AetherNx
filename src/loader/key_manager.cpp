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
