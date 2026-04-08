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

    // Step 1: Load XCI
    XciLoader xci;
    if (!xci.load(xci_path)) {
        LOG_ERROR(Loader, "ROM: Failed to load XCI");
        return result;
    }

    auto files = xci.listSecureFiles();
    LOG_INFO(Loader, "ROM: Found {} files in secure partition", files.size());

    // Step 2: Find Meta NCA and parse CNMT to get Program NCA content ID
    std::string program_content_id;
    for (const auto& fname : files) {
        auto [data, size] = xci.getSecureFile(fname);
        if (!data || size < 0xC00) continue;

        NcaLoader nca;
        if (!nca.load(data, size, keys_)) continue;

        if (nca.contentType() == NcaContentType::Meta) {
            LOG_INFO(Loader, "ROM: Found Meta NCA: {}", fname);

            auto section_data = nca.decryptSection(0);
            if (section_data.empty()) continue;

            Pfs0 pfs0;
            if (!pfs0.parse(section_data.data(), section_data.size())) continue;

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
            if (!program_content_id.empty()) break;
        }
    }

    if (program_content_id.empty()) {
        LOG_ERROR(Loader, "ROM: Could not find Program NCA content ID from CNMT");
        return result;
    }

    LOG_INFO(Loader, "ROM: Program NCA content ID: {}", program_content_id);

    // Step 3: Decrypt Program NCA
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

    // Step 4: Extract ExeFS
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
