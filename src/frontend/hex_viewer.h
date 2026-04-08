#pragma once

#include "common/types.h"
#include <string>
#include <vector>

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
    void cacheDisassembly();

    std::vector<u8> data_;
    std::string label_;
    bool visible_ = false;

    struct DisasmLine {
        u64 address;
        std::string text;
    };
    std::vector<DisasmLine> disasm_cache_;
};

} // namespace aethernx
