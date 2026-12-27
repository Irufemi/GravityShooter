#pragma once
#include <assimp/DefaultIOSystem.h>
#include <cstdint>
#include <string>

namespace Irufemi {

/**
 * @brief glTF2.0規格等でURLエンコード（RFC 3986）された参照URI（%20等）を自動解決するAssimp用カスタムIOSystem
 * @details MixamoやBlender等から出力されたglTFファイルが内部で参照するバイナリファイルやテクスチャのURIが
 *          パーセントエンコーディングされている場合でも、ファイルシステム上で透過的にオープンできるようにします。
 */
class AssimpIOSystem : public Assimp::DefaultIOSystem {
public:
    static std::string UrlDecode(const std::string& in) {
        std::string out;
        out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i) {
            if (in[i] == '%' && i + 2 < in.size()) {
                auto hexVal = [](char c) -> int32_t {
                    if (c >= '0' && c <= '9') {
                        return c - '0';
                    }
                    if (c >= 'a' && c <= 'f') {
                        return c - 'a' + 10;
                    }
                    if (c >= 'A' && c <= 'F') {
                        return c - 'A' + 10;
                    }
                    return -1;
                };
                int32_t high = hexVal(in[i + 1]);
                int32_t low = hexVal(in[i + 2]);
                if (high != -1 && low != -1) {
                    out.push_back(static_cast<char>((high << 4) | low));
                    i += 2;
                    continue;
                }
            }
            out.push_back(in[i]);
        }
        return out;
    }

    Assimp::IOStream* Open(const char* pFile, const char* pMode = "rb") override {
        if (!pFile) {
            return nullptr;
        }
        if (Assimp::DefaultIOSystem::Exists(pFile)) {
            return Assimp::DefaultIOSystem::Open(pFile, pMode);
        }
        std::string decodedPath = UrlDecode(pFile);
        return Assimp::DefaultIOSystem::Open(decodedPath.c_str(), pMode);
    }

    bool Exists(const char* pFile) const override {
        if (!pFile) {
            return false;
        }
        if (Assimp::DefaultIOSystem::Exists(pFile)) {
            return true;
        }
        std::string decodedPath = UrlDecode(pFile);
        return Assimp::DefaultIOSystem::Exists(decodedPath.c_str());
    }
};

} // namespace Irufemi
