#include "loader/crypto.h"
#include "common/log.h"
#include <openssl/evp.h>
#include <cstring>

namespace aethernx::crypto {

namespace {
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

namespace {
std::vector<u8> xtsProcess(const std::vector<u8>& key, const std::vector<u8>& data,
                            size_t sector_size, u64 sector_index, bool encrypt, bool big_endian_tweak) {
    if (key.size() != 32 || data.empty() || data.size() % sector_size != 0) {
        LOG_ERROR(Loader, "xtsProcess: invalid key size {} or data size {} (sector_size={})",
                  key.size(), data.size(), sector_size);
        return {};
    }
    std::vector<u8> out(data.size());
    size_t num_sectors = data.size() / sector_size;

    for (size_t s = 0; s < num_sectors; s++) {
        u8 iv[16] = {};
        u64 sec = sector_index + s;
        if (big_endian_tweak) {
            for (int i = 0; i < 8; i++)
                iv[15 - i] = static_cast<u8>((sec >> (i * 8)) & 0xFF);
        } else {
            for (int i = 0; i < 8; i++)
                iv[i] = static_cast<u8>((sec >> (i * 8)) & 0xFF);
        }

        EvpCtx ctx;
        if (!ctx.ctx) { LOG_ERROR(Loader, "xtsProcess: EVP_CIPHER_CTX_new failed"); return {}; }
        int out_len = 0;
        const u8* sector_in = data.data() + s * sector_size;
        u8* sector_out = out.data() + s * sector_size;

        if (encrypt) {
            if (!EVP_EncryptInit_ex(ctx, EVP_aes_128_xts(), nullptr, key.data(), iv)) {
                LOG_ERROR(Loader, "xtsProcess: EVP_EncryptInit_ex failed sector {}", s); return {};
            }
            if (!EVP_EncryptUpdate(ctx, sector_out, &out_len, sector_in, static_cast<int>(sector_size))) {
                LOG_ERROR(Loader, "xtsProcess: EVP_EncryptUpdate failed sector {}", s); return {};
            }
        } else {
            if (!EVP_DecryptInit_ex(ctx, EVP_aes_128_xts(), nullptr, key.data(), iv)) {
                LOG_ERROR(Loader, "xtsProcess: EVP_DecryptInit_ex failed sector {}", s); return {};
            }
            if (!EVP_DecryptUpdate(ctx, sector_out, &out_len, sector_in, static_cast<int>(sector_size))) {
                LOG_ERROR(Loader, "xtsProcess: EVP_DecryptUpdate failed sector {}", s); return {};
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
    for (int j = 0; j < 8; j++) ctr[j] = section_ctr[7 - j];
    u64 block_index = offset >> 4;
    for (int j = 0; j < 8; j++) {
        ctr[15 - j] = static_cast<u8>(block_index & 0xFF);
        block_index >>= 8;
    }
    return ctr;
}

} // namespace aethernx::crypto
