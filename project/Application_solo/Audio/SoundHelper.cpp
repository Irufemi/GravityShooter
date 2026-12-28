#include "Audio/SoundHelper.h"
#include "Audio/AudioManager.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/JsonUtility.h"
#include "Core/Utility/FileSystem.h"
#include <unordered_map>
#include <shared_mutex>
#include <iostream>

using namespace Irufemi;

namespace {

AudioManager* sAudioManager = nullptr;
std::unordered_map<std::string, SoundActionDescriptor> sSeMap;
std::unordered_map<std::string, SoundActionDescriptor> sBgmMap;
std::shared_mutex sSoundMutex;

} // namespace

namespace SoundHelper {

bool Initialize(AudioManager* audioManager, const std::string& configPath) {
    sAudioManager = audioManager;
    if (!sAudioManager) {
        Log::OutPutLog(std::cerr, "[SoundHelper] AudioManager is null.\n");
        return false;
    }

    nlohmann::json root;
    // エンジンの FileSystem 基盤を用いてリソースパスを自動解決
    std::string resolvedPath = FileSystem::GetResourcePath(configPath);
    if (!Irufemi::JsonUtility::LoadFromFile(resolvedPath, root)) {
        // 開発環境ルート（カレントディレクトリ）からの相対パスでもフォールバック試行
        if (!Irufemi::JsonUtility::LoadFromFile(configPath, root)) {
            std::string fallback = "project/Application_solo/" + configPath;
            if (!Irufemi::JsonUtility::LoadFromFile(fallback, root)) {
                Log::OutPutLog(std::cerr, "[SoundHelper] Failed to load config via JsonUtility: " + configPath + "\n");
                return false;
            }
            resolvedPath = fallback;
        } else {
            resolvedPath = configPath;
        }
    }
    std::string loadedPath = resolvedPath;

    // 書き込みロックを取得して既存のサウンド定義マップをクリアし、JSONから再構築する
    std::unique_lock<std::shared_mutex> lock(sSoundMutex);
    sSeMap.clear();
    sBgmMap.clear();

    // SEセクションの定義を読み込み
    if (root.contains("SE") && root["SE"].is_object()) {
        for (auto& [key, val] : root["SE"].items()) {
            SoundActionDescriptor desc;
            desc.path = val.value("Path", "");
            desc.volume = val.value("Volume", 1.0f);
            desc.pitch = val.value("Pitch", 1.0f);
            desc.loop = val.value("Loop", false);
            desc.duration = val.value("Duration", 0.0f);
            desc.fadeOut = val.value("FadeOut", 0.0f);
            sSeMap[key] = desc;
        }
    }

    // BGMセクションの定義を読み込み
    if (root.contains("BGM") && root["BGM"].is_object()) {
        for (auto& [key, val] : root["BGM"].items()) {
            SoundActionDescriptor desc;
            desc.path = val.value("Path", "");
            desc.volume = val.value("Volume", 1.0f);
            desc.pitch = val.value("Pitch", 1.0f);
            desc.loop = val.value("Loop", true);
            sBgmMap[key] = desc;
        }
    }

    Log::OutPutLog(std::cout, "[SoundHelper] Initialized successfully from " + loadedPath + " (SE: " +
                                  std::to_string(sSeMap.size()) + ", BGM: " + std::to_string(sBgmMap.size()) + ")\n");
    return true;
}

void PreloadAll() {
    if (!sAudioManager) {
        return;
    }
    // 再生時の読み込みスパイクを防ぐため、登録済みの全SE・BGMを事前ロード
    std::shared_lock<std::shared_mutex> lock(sSoundMutex);
    for (const auto& [name, desc] : sSeMap) {
        if (!desc.path.empty()) {
            sAudioManager->GetOrLoadSoundByFile(desc.path);
        }
    }
    for (const auto& [name, desc] : sBgmMap) {
        if (!desc.path.empty()) {
            sAudioManager->GetOrLoadSoundByFile(desc.path);
        }
    }
}

const SoundActionDescriptor* GetDescriptor(GameSE se) {
    // Enumからキー文字列に変換し、SE定義マップを検索
    std::shared_lock<std::shared_mutex> lock(sSoundMutex);
    const char* key = GameSEToString(se);
    auto it = sSeMap.find(key);
    if (it != sSeMap.end()) {
        return &it->second;
    }
    return nullptr;
}

const SoundActionDescriptor* GetDescriptor(GameBGM bgm) {
    // Enumからキー文字列に変換し、BGM定義マップを検索
    std::shared_lock<std::shared_mutex> lock(sSoundMutex);
    const char* key = GameBGMToString(bgm);
    auto it = sBgmMap.find(key);
    if (it != sBgmMap.end()) {
        return &it->second;
    }
    return nullptr;
}

namespace {
void PlaySoundDescriptor(const SoundActionDescriptor& desc, std::optional<float> volumeMultiplier,
                         std::optional<float> pitchMultiplier) {
    if (desc.path.empty() || !sAudioManager) {
        return;
    }
    // 定義値に呼び出し元の倍率を合成して最終的な音量・ピッチを算出
    float finalVol = volumeMultiplier.has_value() ? (desc.volume * (*volumeMultiplier)) : desc.volume;
    float finalPitch = pitchMultiplier.has_value() ? (desc.pitch * (*pitchMultiplier)) : desc.pitch;

    // 再生時間の上限指定がある場合はフェードアウト付きで再生し、なければ通常再生
    if (desc.duration > 0.0f) {
        float fade = desc.fadeOut > 0.0f ? desc.fadeOut : 0.3f;
        sAudioManager->PlayByFileWithFade(desc.path, desc.duration, fade, finalVol, AudioCategory::SE);
    } else {
        sAudioManager->PlayByFile(desc.path, finalVol, finalPitch, AudioCategory::SE);
    }
}
} // namespace

void Play(GameSE se, std::optional<float> volumeMultiplier, std::optional<float> pitchMultiplier) {
    if (!sAudioManager) {
        return;
    }
    const auto* desc = GetDescriptor(se);
    if (!desc) {
        return;
    }
    PlaySoundDescriptor(*desc, volumeMultiplier, pitchMultiplier);
}

void PlayByName(std::string_view name, std::optional<float> volumeMultiplier, std::optional<float> pitchMultiplier) {
    if (!sAudioManager) {
        return;
    }
    std::shared_lock<std::shared_mutex> lock(sSoundMutex);
    auto it = sSeMap.find(std::string(name));
    if (it == sSeMap.end()) {
        return;
    }
    PlaySoundDescriptor(it->second, volumeMultiplier, pitchMultiplier);
}

void PlayBGM(GameBGM bgm, std::optional<float> volumeMultiplier) {
    if (!sAudioManager) {
        return;
    }
    const auto* desc = GetDescriptor(bgm);
    if (!desc || desc->path.empty()) {
        return;
    }

    // BGMの音声データを取得してループ・音量設定付きで再生開始
    float finalVol = volumeMultiplier.has_value() ? (desc->volume * (*volumeMultiplier)) : desc->volume;
    auto soundData = sAudioManager->GetOrLoadSoundByFile(desc->path);
    if (soundData) {
        sAudioManager->Play(soundData, desc->loop, finalVol, AudioCategory::BGM);
    }
}

void StopBGM() {
    if (sAudioManager) {
        sAudioManager->StopCategory(AudioCategory::BGM);
    }
}

} // namespace SoundHelper
