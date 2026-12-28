#include "Resource/Model/AnimationSerializer.h"
#include <fstream>
#include <iostream>
#include "Core/Utility/Log.h"
#include <vector>

namespace Irufemi {

namespace {
// POD 型・文字列・キーフレームカーブのバイナリ読み書き用ヘルパー群
template <typename T> void WritePOD(std::ofstream& ofs, const T& value) {
    ofs.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T> [[nodiscard]] bool ReadPOD(std::ifstream& ifs, T& value) {
    ifs.read(reinterpret_cast<char*>(&value), sizeof(T));
    return static_cast<bool>(ifs);
}

void WriteString(std::ofstream& ofs, const std::string& str) {
    uint32_t size = static_cast<uint32_t>(str.size());
    WritePOD(ofs, size);
    if (size > 0) {
        ofs.write(str.data(), size);
    }
}

[[nodiscard]] bool ReadString(std::ifstream& ifs, std::string& str, std::streampos fileSize) {
    uint32_t size = 0;
    if (!ReadPOD(ifs, size)) {
        str.clear();
        return false;
    }

    // サイズおよび残りファイルサイズバリデーション（キャッシュ破損による巨大アロケーションクラッシュ防止）
    const std::streampos currentPos = ifs.tellg();
    if (size > 4096 || currentPos < 0 || static_cast<uint64_t>(fileSize - currentPos) < size) {
        Log::OutPutLog(std::cerr, "[AnimationSerializer] Error: Invalid string size detected (" + std::to_string(size) +
                                      " bytes). File might be corrupted.\n");
        str.clear();
        return false;
    }

    if (size > 0) {
        str.resize(size);
        ifs.read(str.data(), size);
        if (!ifs) {
            str.clear();
            return false;
        }
    } else {
        str.clear();
    }
    return true;
}

template <typename T> void WriteCurve(std::ofstream& ofs, const AnimationCurve<T>& curve) {
    uint32_t size = static_cast<uint32_t>(curve.keyframes.size());
    WritePOD(ofs, size);
    if (size > 0) {
        ofs.write(reinterpret_cast<const char*>(curve.keyframes.data()), size * sizeof(Keyframe<T>));
    }
}

template <typename T>
[[nodiscard]] bool ReadCurve(std::ifstream& ifs, AnimationCurve<T>& curve, std::streampos fileSize) {
    uint32_t size = 0;
    if (!ReadPOD(ifs, size)) {
        curve.keyframes.clear();
        return false;
    }

    // 破損ファイルによる過大なメモリ確保を防ぐため、キーフレーム数と残りバイト数を検証する
    const uint64_t bytesNeeded = static_cast<uint64_t>(size) * sizeof(Keyframe<T>);
    const std::streampos currentPos = ifs.tellg();
    if (size > 65536 || currentPos < 0 || static_cast<uint64_t>(fileSize - currentPos) < bytesNeeded) {
        Log::OutPutLog(std::cerr, "[AnimationSerializer] Error: Unreasonable keyframe count (" + std::to_string(size) +
                                      "). File corrupted.\n");
        curve.keyframes.clear();
        return false;
    }
    if (size > 0) {
        curve.keyframes.resize(size);
        ifs.read(reinterpret_cast<char*>(curve.keyframes.data()), static_cast<std::streamsize>(bytesNeeded));
        if (!ifs) {
            curve.keyframes.clear();
            return false;
        }
    } else {
        curve.keyframes.clear();
    }
    return true;
}

void WriteNodeAnimation(std::ofstream& ofs, const NodeAnimation& na) {
    WriteCurve(ofs, na.translate);
    WriteCurve(ofs, na.rotate);
    WriteCurve(ofs, na.scale);
}

[[nodiscard]] bool ReadNodeAnimation(std::ifstream& ifs, NodeAnimation& na, std::streampos fileSize) {
    return ReadCurve(ifs, na.translate, fileSize) && ReadCurve(ifs, na.rotate, fileSize) &&
           ReadCurve(ifs, na.scale, fileSize);
}
} // namespace

bool AnimationSerializer::Serialize(const std::string& filepath, const Animation& animation,
                                    uint64_t sourceLastWriteTime) {
    std::ofstream ofs(filepath, std::ios::binary);
    if (!ofs.is_open()) {
        Log::OutPutLog(std::cerr, "[AnimationSerializer] Error: Failed to open file for writing: " + filepath + "\n");
        return false;
    }

    // ヘッダ（マジック番号・バージョン・元ファイル更新日時）を書き込む
    Header header;
    header.magic = kMagicNumber;
    header.version = kVersion;
    header.sourceLastWriteTime = sourceLastWriteTime;
    WritePOD(ofs, header);

    // アニメーション尺と各ノードの SRT カーブを順にシリアライズする
    WritePOD(ofs, animation.duration);

    uint32_t animCount = static_cast<uint32_t>(animation.nodeAnimations.size());
    WritePOD(ofs, animCount);
    for (const auto& pair : animation.nodeAnimations) {
        WriteString(ofs, pair.first);
        WriteNodeAnimation(ofs, pair.second);
    }

    return !ofs.fail();
}

bool AnimationSerializer::Deserialize(const std::string& filepath, Animation& outAnimation,
                                      uint64_t& outSourceLastWriteTime) {
    std::ifstream ifs(filepath, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) {
        Log::OutPutLog(std::cerr, "[AnimationSerializer] Error: Failed to open file for reading: " + filepath + "\n");
        return false;
    }

    // ファイルサイズおよびヘッダのマジック番号・バージョンを検証する
    const std::streampos fileSize = ifs.tellg();
    if (fileSize < static_cast<std::streampos>(sizeof(Header))) {
        return false;
    }
    ifs.seekg(0, std::ios::beg);

    Header header{};
    if (!ReadPOD(ifs, header) || header.magic != kMagicNumber || header.version != kVersion) {
        return false;
    }

    outSourceLastWriteTime = header.sourceLastWriteTime;

    if (!ReadPOD(ifs, outAnimation.duration)) {
        return false;
    }

    // ノードアニメーション数の上限を検証してから各ノードのカーブを復元する
    uint32_t animCount = 0;
    if (!ReadPOD(ifs, animCount)) {
        return false;
    }
    constexpr uint32_t kMaxNodeAnimations = 4096;
    if (animCount > kMaxNodeAnimations) {
        Log::OutPutLog(std::cerr, "[AnimationSerializer] Error: Unreasonable node animation count (" +
                                      std::to_string(animCount) + "). File corrupted.\n");
        return false;
    }

    outAnimation.nodeAnimations.clear();
    for (uint32_t i = 0; i < animCount; ++i) {
        std::string key;
        if (!ReadString(ifs, key, fileSize)) {
            outAnimation.nodeAnimations.clear();
            return false;
        }
        NodeAnimation na;
        if (!ReadNodeAnimation(ifs, na, fileSize)) {
            outAnimation.nodeAnimations.clear();
            return false;
        }
        outAnimation.nodeAnimations[std::move(key)] = std::move(na);
    }

    return true;
}

bool AnimationSerializer::ReadHeader(const std::string& filepath, Header& outHeader) {
    std::ifstream ifs(filepath, std::ios::binary);
    if (!ifs.is_open()) {
        Log::OutPutLog(std::cerr,
                       "[AnimationSerializer] Error: Failed to open file for reading header: " + filepath + "\n");
        return false;
    }

    // キャッシュ鮮度チェック用にヘッダのみを読み込み、フォーマットの妥当性を確認する
    if (!ReadPOD(ifs, outHeader)) {
        return false;
    }
    if (outHeader.magic != kMagicNumber) {
        return false;
    }
    if (outHeader.version != kVersion) {
        return false;
    }

    return true;
}

} // namespace Irufemi
