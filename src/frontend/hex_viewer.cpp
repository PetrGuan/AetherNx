#include "frontend/hex_viewer.h"
#include "common/log.h"
#include <imgui.h>
#include <capstone/capstone.h>
#include <cinttypes>
#include <cstdio>

namespace aethernx {

void HexViewer::setData(const std::vector<u8>& data, const std::string& label) {
    data_ = data;
    label_ = label;
    visible_ = true;
    cacheDisassembly();
}

void HexViewer::cacheDisassembly() {
    disasm_cache_.clear();
    if (data_.empty()) return;

    csh handle;
    if (cs_open(CS_ARCH_ARM64, CS_MODE_ARM, &handle) != CS_ERR_OK) {
        LOG_ERROR(Frontend, "HexViewer: Failed to init capstone");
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
            for (int i = 0; i < 16; i++) {
                if (offset + i < data_.size())
                    pos += std::snprintf(buf + pos, sizeof(buf) - pos, "%02X ", data_[offset + i]);
                else
                    pos += std::snprintf(buf + pos, sizeof(buf) - pos, "   ");
                if (i == 7) buf[pos++] = ' ';
            }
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
