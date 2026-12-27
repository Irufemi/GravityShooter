#include "Core/Profiler/CpuProfiler.h"
#include "Core/Utility/ErrorUtility.h"
#include <cstdint>
#include "Audio/AudioManager.h"
#include "Core/System/ThreadPool.h"
#include "Core/System/TaskGroup.h"
#include <filesystem> // フォルダ内のファイルを探索するために使用
#include <algorithm>  // 文字列を小文字に変換するために使用
#include <vector>
#include <Windows.h>
#include <iostream>
#include "Framework/Utility/CVar.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/FileSystem.h"

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "Mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "Mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace {
// UTF-8 -> UTF-16
std::wstring ToWide(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    int32_t size = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int32_t)s.size(), nullptr, 0);
    std::wstring w(size, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int32_t)s.size(), w.data(), size);
    return w;
}
// パス正規化(キーとして安定化させる)
std::string NormalizePath(const std::string& path) {
    std::filesystem::path p(path);
    p.make_preferred();
    return p.generic_string(); // すべて'/'に統一
}
} // namespace

namespace Irufemi {

AudioManager::~AudioManager() {
    Finalize();
}

void AudioManager::Initialize() {
    // 再初期化に備えて
    finalized_ = false;

    // Media Foundationの初期化
    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
    ASSERT_IF_FAILED(hr);

    // XAudio2エンジンの生成
    hr = XAudio2Create(&pXAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
    ASSERT_IF_FAILED(hr);

    // マスターボイスの生成
    hr = pXAudio2_->CreateMasteringVoice(&pMasteringVoice_);
    ASSERT_IF_FAILED(hr);

    // マスタリングボイスのチャンネル数・サンプルレートを動的取得し不要なリサンプリングを回避
    XAUDIO2_VOICE_DETAILS masterDetails{};
    pMasteringVoice_->GetVoiceDetails(&masterDetails);
    const UINT32 submixChannels = masterDetails.InputChannels > 0 ? masterDetails.InputChannels : 2;
    const UINT32 submixSampleRate = masterDetails.InputSampleRate > 0 ? masterDetails.InputSampleRate : 44100;

    // 階層型サブミックス・バス（Audio Submix Graph）の構築
    // BGM, SE, UI 用のサブミックスボイスを生成（自動でMasteringVoiceへルーティング）
    hr = pXAudio2_->CreateSubmixVoice(&pSubmixBgm_, submixChannels, submixSampleRate, 0, 0, nullptr, nullptr);
    ASSERT_IF_FAILED(hr);

    hr = pXAudio2_->CreateSubmixVoice(&pSubmixSe_, submixChannels, submixSampleRate, 0, 0, nullptr, nullptr);
    ASSERT_IF_FAILED(hr);

    hr = pXAudio2_->CreateSubmixVoice(&pSubmixUi_, submixChannels, submixSampleRate, 0, 0, nullptr, nullptr);
    ASSERT_IF_FAILED(hr);

    // CVar（コンソール変数）との自動データ同期コールバックを登録
    cachedMasterVolume_ = -1.0f;
    Irufemi::CVarSystem::SetOnChangeCallback("a.MasterVolume", [this]() {
        if (pMasteringVoice_) {
            float masterVol = Irufemi::CVarSystem::GetFloat("a.MasterVolume");
            if (masterVol != cachedMasterVolume_) {
                cachedMasterVolume_ = masterVol;
                pMasteringVoice_->SetVolume(masterVol);
            }
        }
    });

    cachedBgmVolume_ = -1.0f;
    Irufemi::CVarSystem::SetOnChangeCallback("a.BGMVolume", [this]() {
        if (pSubmixBgm_) {
            float bgmVol = Irufemi::CVarSystem::GetFloat("a.BGMVolume");
            if (bgmVol != cachedBgmVolume_) {
                cachedBgmVolume_ = bgmVol;
                pSubmixBgm_->SetVolume(bgmVol);
            }
        }
    });

    cachedSeVolume_ = -1.0f;
    Irufemi::CVarSystem::SetOnChangeCallback("a.SEVolume", [this]() {
        float seVol = Irufemi::CVarSystem::GetFloat("a.SEVolume");
        if (seVol != cachedSeVolume_) {
            cachedSeVolume_ = seVol;
            if (pSubmixSe_) {
                pSubmixSe_->SetVolume(seVol);
            }
            if (pSubmixUi_) {
                pSubmixUi_->SetVolume(seVol);
            }
        }
    });

    // 初期音量の適用
    if (pMasteringVoice_) {
        cachedMasterVolume_ = Irufemi::CVarSystem::GetFloat("a.MasterVolume");
        pMasteringVoice_->SetVolume(cachedMasterVolume_);
    }
    if (pSubmixBgm_) {
        cachedBgmVolume_ = Irufemi::CVarSystem::GetFloat("a.BGMVolume");
        pSubmixBgm_->SetVolume(cachedBgmVolume_);
    }
    if (pSubmixSe_) {
        cachedSeVolume_ = Irufemi::CVarSystem::GetFloat("a.SEVolume");
        pSubmixSe_->SetVolume(cachedSeVolume_);
    }
    if (pSubmixUi_) {
        pSubmixUi_->SetVolume(cachedSeVolume_);
    }
}

void AudioManager::Finalize() {
    if (finalized_) {
        return; // 多重 Finalize 防止
    }
    finalized_ = true; // 以降の操作は無効化

    // CVarコールバックの解除（ダングリング参照防止）
    Irufemi::CVarSystem::SetOnChangeCallback("a.MasterVolume", nullptr);
    Irufemi::CVarSystem::SetOnChangeCallback("a.BGMVolume", nullptr);
    Irufemi::CVarSystem::SetOnChangeCallback("a.SEVolume", nullptr);

    // 1. XAudio2処理スレッドの停止（非同期コールバック競合の防止）
    if (pXAudio2_) {
        pXAudio2_->StopEngine();
    }

    // 2. すべての SourceVoice を停止・破棄
    {
        voiceState_.WithWrite([](auto& state) {
            for (auto& voice : state.activeVoices) {
                if (voice) {
                    voice->Destroy();
                }
            }
            state.activeVoices.clear();
            state.fadeTasks.clear();
            state.categoryFadeTasks.clear();
        });
    }

    // 3. サブミックスボイスの破棄（MasteringVoiceより先に破棄）
    if (pSubmixUi_) {
        pSubmixUi_->DestroyVoice();
        pSubmixUi_ = nullptr;
    }
    if (pSubmixSe_) {
        pSubmixSe_->DestroyVoice();
        pSubmixSe_ = nullptr;
    }
    if (pSubmixBgm_) {
        pSubmixBgm_->DestroyVoice();
        pSubmixBgm_ = nullptr;
    }

    if (pMasteringVoice_) {
        pMasteringVoice_->DestroyVoice();
        pMasteringVoice_ = nullptr;
    }

    // ComPtrが自動で解放するが、明示的にリセット
    pXAudio2_.Reset();

    HRESULT hr = MFShutdown();
    ASSERT_IF_FAILED(hr);
}

bool AudioManager::IsManagedVoice(std::shared_ptr<VoiceInstance> instance) const {
    return voiceState_.WithRead([&](const auto& state) {
        return std::find(state.activeVoices.begin(), state.activeVoices.end(), instance) != state.activeVoices.end();
    });
}

void AudioManager::Update(float deltaTime) {
    // ロック解放後に反映するカテゴリ音量更新リスト（CVarコールバック経由のデッドロック防止）
    std::vector<std::pair<AudioCategory, float>> pendingCategoryVolumes;

    {
        auto lock = voiceState_.Write();

        // デルタタイム算出（未指定または0以下の場合は高精度クロックから自己補正）
        float dt = deltaTime;
        auto now = std::chrono::steady_clock::now();
        if (dt <= 0.0f) {
            dt = std::chrono::duration<float>(now - lastUpdateTime_).count();
        }
        lastUpdateTime_ = now;
        // 極端なスパイク（一時停止復帰時など）をガード
        dt = std::clamp(dt, 0.0f, 0.2f);

        // 1. フェードタスク（音量補間・オートメーション）の更新
        for (auto& task : lock->fadeTasks) {
            auto voice = task.voice.lock();
            if (!voice) {
                continue;
            }

            task.elapsedTime += dt;
            if (task.elapsedTime < task.sustainDuration) {
                // 持続（Sustain）区間: 初期音量を維持
                voice->SetVolume(task.startVolume);
            } else {
                // フェード（Fade）区間: 人間の聴覚特性に合わせた滑らかな減衰カーブ
                float fadeElapsed = task.elapsedTime - task.sustainDuration;
                float progress =
                    task.fadeDuration > 0.0f ? std::clamp(fadeElapsed / task.fadeDuration, 0.0f, 1.0f) : 1.0f;

                if (task.targetVolume < task.startVolume) {
                    // 音量減衰: 対数的・二乗的カーブで消え際を滑らかに収束
                    float factor = std::pow(1.0f - progress, 1.5f);
                    float curVol = task.targetVolume + (task.startVolume - task.targetVolume) * factor;
                    voice->SetVolume(curVol);
                } else {
                    // 音量上昇
                    float factor = 1.0f - std::pow(1.0f - progress, 2.0f);
                    float curVol = task.startVolume + (task.targetVolume - task.startVolume) * factor;
                    voice->SetVolume(curVol);
                }

                if (progress >= 1.0f) {
                    voice->SetVolume(task.targetVolume);
                    if (task.stopOnComplete) {
                        voice->Stop();
                    }
                }
            }
        }

        // 完了したフェードタスクのクリーンアップ
        std::erase_if(lock->fadeTasks, [](const FadeTask& task) {
            auto v = task.voice.lock();
            if (!v) {
                return true;
            }
            return (task.elapsedTime >= (task.sustainDuration + task.fadeDuration));
        });

        // 2. カテゴリフェードタスク（バス全体の音量オートメーション）の更新
        pendingCategoryVolumes.reserve(lock->categoryFadeTasks.size());
        for (auto& task : lock->categoryFadeTasks) {
            task.elapsedTime += dt;
            if (task.elapsedTime < task.delayDuration) {
                continue; // 遅延待機中
            }
            float fadeElapsed = task.elapsedTime - task.delayDuration;
            float progress =
                task.fadeDuration > 0.0f ? std::clamp(fadeElapsed / task.fadeDuration, 0.0f, 1.0f) : 1.0f;

            float curVol = task.targetVolume;
            if (progress < 1.0f) {
                if (task.targetVolume < task.startVolume) {
                    // 音量減衰: 人間の聴覚特性に合わせた 1.5 乗の滑らかな減衰
                    float factor = std::pow(1.0f - progress, 1.5f);
                    curVol = task.targetVolume + (task.startVolume - task.targetVolume) * factor;
                } else {
                    // 音量上昇: 2次加速で自然に持ち上げ
                    float factor = 1.0f - std::pow(1.0f - progress, 2.0f);
                    curVol = task.startVolume + (task.targetVolume - task.startVolume) * factor;
                }
            }
            pendingCategoryVolumes.emplace_back(task.category, curVol);
        }

        // 完了したカテゴリフェードタスクのクリーンアップ
        std::erase_if(lock->categoryFadeTasks, [](const CategoryFadeTask& task) {
            return (task.elapsedTime >= (task.delayDuration + task.fadeDuration));
        });

        // 3. 終了したボイスをリストから削除
        // 削除されると shared_ptr の参照が外れ、VoiceInstance のデストラクタで DestroyVoice される
        std::erase_if(lock->activeVoices, [](const std::shared_ptr<VoiceInstance>& instance) {
            return instance->GetCallback()->IsFinished();
        });
    }

    // ロック解放後にカテゴリ音量およびCVarを反映
    for (const auto& [category, vol] : pendingCategoryVolumes) {
        SetCategoryVolume(category, vol);
    }
}

void AudioManager::LoadAllSoundsFromFolder(const std::string& folderPath, ThreadPool* threadPool) {
    IRUFEMI_PROFILE_CATEGORY("Load", "AudioManager::LoadAllSoundsFromFolder");
    soundRegistry_.WithWrite([](auto& state) {
        state.registry.clear();
        state.categoryMap.clear();
    });
    namespace fs = std::filesystem;
    std::string targetPath = folderPath;
    if (!fs::exists(targetPath) || !fs::is_directory(targetPath)) {
        targetPath = FileSystem::GetResourcePath(folderPath);
    }
    if (!fs::exists(targetPath) || !fs::is_directory(targetPath)) {
        // オプショナルなディレクトリのため、存在しない場合は安全にスキップ
        Log::OutPutLog(std::cout, "[AudioManager] Info: Bulk sound directory not found (skipping bulk preload): " +
                                      folderPath + "\n");
        return;
    }

    std::shared_ptr<TaskGroup> taskGroup = nullptr;
    if (threadPool) {
        taskGroup = std::make_shared<TaskGroup>();
    }

    for (const auto& entry : fs::directory_iterator(targetPath)) {
        if (entry.is_directory()) {
            std::string category = entry.path().filename().string();
            LoadSoundsFromFolder(entry.path().string(), category, threadPool, taskGroup);
        }
    }

    if (taskGroup) {
        taskGroup->Wait();
    }

    // 全てのカテゴリ名リストをソート
    soundRegistry_.WithWrite([](auto& state) {
        for (auto& [cat, names] : state.categoryMap) {
            std::sort(names.begin(), names.end());
        }
    });
}

// サブフォルダ単位でロードするオーバーロード版
void AudioManager::LoadSoundsFromFolder(const std::string& folderPath, const std::string& category,
                                        ThreadPool* threadPool, std::shared_ptr<TaskGroup> group) {
    namespace fs = std::filesystem;

    if (!fs::exists(folderPath) || !fs::is_directory(folderPath)) {
        Log::OutPutLog(std::cerr,
                       "[AudioManager] Warning: Category folder not found or is not a directory: " + folderPath + "\n");
        return;
    }

    for (const auto& entry : fs::directory_iterator(folderPath)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        std::string ext = entry.path().extension().string();
        if (_stricmp(ext.c_str(), ".wav") != 0 && _stricmp(ext.c_str(), ".mp3") != 0 &&
            _stricmp(ext.c_str(), ".wma") != 0) {
            continue;
        }

        std::string filename = entry.path().filename().string();
        std::wstring wpath = entry.path().wstring();

        // キーは "カテゴリ/ファイル名" にする
        std::string key = category + "/" + filename;

        auto loadSoundTask = [this, wpath, key, category, filename]() {
            // ワーカースレッド用のCOM初期化
            HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

            auto sd = std::make_shared<Sound>();
            if (sd->Load(wpath)) {
                soundRegistry_.WithWrite([&](auto& state) {
                    state.registry[key] = sd;
                    state.categoryMap[category].push_back(filename);
                });
            } else {
                Log::OutPutLog(std::cerr, "[AudioManager] Warning: Failed to load sound file: " + key + "\n");
            }

            if (SUCCEEDED(hrCo)) {
                CoUninitialize();
            }
        };

        if (threadPool && group) {
            threadPool->Enqueue(group, loadSoundTask);
        } else {
            loadSoundTask();
        }
    }

    // threadPoolがない同期ロード時のみここでソート
    if (!threadPool) {
        soundRegistry_.WithWrite([&](auto& state) {
            auto& names = state.categoryMap[category];
            std::sort(names.begin(), names.end());
        });
    }
}

std::vector<std::string> AudioManager::GetSoundNames(const std::string& category) const {
    return soundRegistry_.WithRead([&](const auto& state) -> std::vector<std::string> {
        auto it = state.categoryMap.find(category);
        if (it == state.categoryMap.end()) {
            return {};
        }
        return it->second;
    });
}

std::shared_ptr<Sound> AudioManager::GetSoundData(const std::string& name) const {
    return soundRegistry_.WithRead([&](const auto& state) -> std::shared_ptr<Sound> {
        auto it = state.registry.find(name);
        if (it != state.registry.end()) {
            return it->second;
        }
        return nullptr;
    });
}

std::vector<std::string> AudioManager::GetCategories() const {
    return soundRegistry_.WithRead([](const auto& state) {
        std::vector<std::string> cats;
        cats.reserve(state.categoryMap.size());
        for (auto const& [cat, _] : state.categoryMap) {
            cats.push_back(cat);
        }
        std::sort(cats.begin(), cats.end());
        return cats;
    });
}

IXAudio2SubmixVoice* AudioManager::GetSubmixVoice(AudioCategory category) const {
    switch (category) {
    case AudioCategory::BGM:
        return pSubmixBgm_;
    case AudioCategory::SE:
        return pSubmixSe_;
    case AudioCategory::UI:
        return pSubmixUi_;
    case AudioCategory::Master:
    default:
        return nullptr;
    }
}

void AudioManager::SetCategoryVolume(AudioCategory category, float volume) {
    float clampedVol = std::clamp(volume, 0.0f, 1.0f);
    if (category == AudioCategory::Master) {
        if (pMasteringVoice_) {
            pMasteringVoice_->SetVolume(clampedVol);
            cachedMasterVolume_ = clampedVol;
        }
        Irufemi::CVarSystem::SetFloat("a.MasterVolume", clampedVol);
    } else if (category == AudioCategory::BGM) {
        if (pSubmixBgm_) {
            pSubmixBgm_->SetVolume(clampedVol);
            cachedBgmVolume_ = clampedVol;
        }
        Irufemi::CVarSystem::SetFloat("a.BGMVolume", clampedVol);
    } else if (category == AudioCategory::SE) {
        if (pSubmixSe_) {
            pSubmixSe_->SetVolume(clampedVol);
            cachedSeVolume_ = clampedVol;
        }
        Irufemi::CVarSystem::SetFloat("a.SEVolume", clampedVol);
    } else if (category == AudioCategory::UI) {
        if (pSubmixUi_) {
            pSubmixUi_->SetVolume(clampedVol);
        }
    }
}

void AudioManager::FadeCategoryVolume(AudioCategory category, float targetVolume, float duration, float delay) {
    voiceState_.WithWrite([&](auto& state) {
        // 既存の同一カテゴリのフェードタスクがあれば除去
        std::erase_if(state.categoryFadeTasks,
                      [category](const CategoryFadeTask& t) { return t.category == category; });

        CategoryFadeTask task;
        task.category = category;
        task.startVolume = GetCategoryVolume(category);
        task.targetVolume = std::clamp(targetVolume, 0.0f, 1.0f);
        task.delayDuration = (std::max)(0.0f, delay);
        task.fadeDuration = (std::max)(0.001f, duration);
        task.elapsedTime = 0.0f;

        state.categoryFadeTasks.push_back(task);
    });
}

float AudioManager::GetCategoryVolume(AudioCategory category) const {
    switch (category) {
    case AudioCategory::Master:
        return Irufemi::CVarSystem::GetFloat("a.MasterVolume");
    case AudioCategory::BGM:
        return Irufemi::CVarSystem::GetFloat("a.BGMVolume");
    case AudioCategory::SE:
        return Irufemi::CVarSystem::GetFloat("a.SEVolume");
    case AudioCategory::UI:
        if (pSubmixUi_) {
            float vol = 1.0f;
            pSubmixUi_->GetVolume(&vol);
            return vol;
        }
        return Irufemi::CVarSystem::GetFloat("a.SEVolume");
    default:
        return 1.0f;
    }
}

std::weak_ptr<VoiceInstance> AudioManager::Play(std::shared_ptr<Sound> soundData, bool loop, float volume,
                                                AudioCategory category) {
    if (finalized_) {
        return {};
    }
    if (!pXAudio2_ || !soundData) {
        return {};
    }

    auto callback = std::make_unique<VoiceCallback>();
    IXAudio2SourceVoice* pSourceVoice{nullptr};

    // 階層型サブミックス・バスへのルーティング設定（SendList）
    IXAudio2SubmixVoice* targetSubmix = GetSubmixVoice(category);
    XAUDIO2_VOICE_SENDS sendList{};
    XAUDIO2_SEND_DESCRIPTOR sendDesc{};
    const XAUDIO2_VOICE_SENDS* pSendList = nullptr;

    if (targetSubmix) {
        sendDesc.Flags = 0;
        sendDesc.pOutputVoice = targetSubmix;
        sendList.SendCount = 1;
        sendList.pSends = &sendDesc;
        pSendList = &sendList;
    }

    HRESULT hr = pXAudio2_->CreateSourceVoice(&pSourceVoice, soundData->GetFormat(), 0, XAUDIO2_DEFAULT_FREQ_RATIO,
                                              callback.get(), pSendList, nullptr);
    if (FAILED(hr) || !pSourceVoice) {
        return {};
    }

    // 音量を設定（バス全体の音量はSubmixVoice側で自動乗算されるため、個別サウンド基準音量のみを適用）
    pSourceVoice->SetVolume(volume);

    // 再生するオーディオバッファの準備
    XAUDIO2_BUFFER buffer{0};
    buffer.pAudioData = soundData->GetData();
    buffer.Flags = XAUDIO2_END_OF_STREAM; // これで再生が最後まで行くとストリームが終了したとみなされる
    buffer.AudioBytes = soundData->GetSize();
    if (loop) {
        buffer.LoopCount = XAUDIO2_LOOP_INFINITE; // ループ再生
    }

    // バッファをソースボイスに送信
    hr = pSourceVoice->SubmitSourceBuffer(&buffer);
    ASSERT_IF_FAILED(hr);

    // 再生開始
    hr = pSourceVoice->Start(0);
    ASSERT_IF_FAILED(hr);

    // 管理インスタンスを生成してリストに追加（Soundの所有権を共有し再生中の解放を防止）
    auto instance = std::make_shared<VoiceInstance>(pSourceVoice, std::move(callback), category, std::move(soundData));
    voiceState_.WithWrite([&](auto& state) { state.activeVoices.push_back(instance); });
    return instance;
}

std::weak_ptr<VoiceInstance> AudioManager::Play(std::shared_ptr<Sound> soundData, bool loop, float volume, float pitch,
                                                AudioCategory category) {
    auto instance = Play(soundData, loop, volume, category);
    if (auto v = instance.lock()) {
        if (pitch != 1.0f && v->GetVoice()) {
            v->GetVoice()->SetFrequencyRatio(std::clamp(pitch, 0.5f, 2.0f));
        }
    }
    return instance;
}

std::weak_ptr<VoiceInstance> AudioManager::PlayByFile(const std::string& filePath, float volume, float pitch,
                                                      AudioCategory category, const std::string& fallbackPath) {
    auto sound = GetOrLoadSoundByFile(filePath);
    if (!sound && !fallbackPath.empty()) {
        sound = GetOrLoadSoundByFile(fallbackPath);
    }
    if (!sound) {
        return {};
    }
    return Play(sound, false, volume, pitch, category);
}

void AudioManager::Stop(const std::weak_ptr<VoiceInstance>& instance) {
    auto locked = instance.lock();
    if (!locked) {
        return;
    }

    if (finalized_) {
        return;
    }

    // 管理リストから除去 (shared_ptr が外れて VoiceInstance のデストラクタで破棄される)
    voiceState_.WithWrite([&](auto& state) { std::erase(state.activeVoices, locked); });
}

void AudioManager::StopAll() {
    voiceState_.WithWrite([](auto& state) {
        for (auto& voice : state.activeVoices) {
            if (voice) {
                voice->Destroy();
            }
        }
        state.activeVoices.clear();
    });
}

void AudioManager::StopCategory(AudioCategory category, float fadeOutDuration) {
    voiceState_.WithWrite([&](auto& state) {
        if (fadeOutDuration <= 0.0f) {
            // 即時停止・破棄
            for (auto it = state.activeVoices.begin(); it != state.activeVoices.end();) {
                if (*it && (*it)->GetCategory() == category) {
                    (*it)->Destroy();
                    it = state.activeVoices.erase(it);
                } else {
                    ++it;
                }
            }
        } else {
            // フェードアウトタスクを登録して滑らかに減衰停止
            for (auto& voice : state.activeVoices) {
                if (voice && voice->GetCategory() == category) {
                    std::erase_if(state.fadeTasks, [&](const FadeTask& task) {
                        auto v = task.voice.lock();
                        return v && v == voice;
                    });

                    FadeTask task;
                    task.voice = voice;
                    task.startVolume = voice->GetVolume();
                    task.targetVolume = 0.0f;
                    task.sustainDuration = 0.0f;
                    task.fadeDuration = (std::max)(0.001f, fadeOutDuration);
                    task.elapsedTime = 0.0f;
                    task.stopOnComplete = true;
                    state.fadeTasks.push_back(task);
                }
            }
        }
    });
}

void AudioManager::PauseAll() {
    voiceState_.WithWrite([](auto& state) {
        for (auto& voice : state.activeVoices) {
            if (voice) {
                voice->Pause();
            }
        }
    });
}

void AudioManager::ResumeAll() {
    voiceState_.WithWrite([](auto& state) {
        for (auto& voice : state.activeVoices) {
            if (voice) {
                voice->Resume();
            }
        }
    });
}

void AudioManager::PauseCategory(AudioCategory category) {
    voiceState_.WithWrite([&](auto& state) {
        for (auto& voice : state.activeVoices) {
            if (voice && voice->GetCategory() == category) {
                voice->Pause();
            }
        }
    });
}

void AudioManager::ResumeCategory(AudioCategory category) {
    voiceState_.WithWrite([&](auto& state) {
        for (auto& voice : state.activeVoices) {
            if (voice && voice->GetCategory() == category) {
                voice->Resume();
            }
        }
    });
}

bool AudioManager::HasSound(const std::string& key) const {
    return soundRegistry_.WithRead([&](const auto& state) { return state.registry.find(key) != state.registry.end(); });
}

std::shared_ptr<Sound> AudioManager::GetOrLoadSoundByFile(const std::string& filePath, const std::string& key) {
    std::string normPath = NormalizePath(filePath);
    std::string useKey = key.empty() ? normPath : key;

    // 1. 指定キーでの高速検索
    {
        auto sound = soundRegistry_.WithRead([&](const auto& state) -> std::shared_ptr<Sound> {
            auto it = state.registry.find(useKey);
            if (it != state.registry.end()) {
                return it->second;
            }
            return nullptr;
        });
        if (sound) {
            return sound;
        }
    }

    // 2. キャノニカルパス（エイリアス）解決
    // "resources/audio/SE/xxx.mp3" や "audio/SE/xxx.mp3" から先頭プレフィックスを除去したキー ("SE/xxx.mp3") で再検索
    std::string relativeKey = normPath;
    const std::string kPrefixResourcesAudio = "resources/audio/";
    const std::string kPrefixAudio = "audio/";
    if (relativeKey.rfind(kPrefixResourcesAudio, 0) == 0) {
        relativeKey = relativeKey.substr(kPrefixResourcesAudio.length());
    } else if (relativeKey.rfind(kPrefixAudio, 0) == 0) {
        relativeKey = relativeKey.substr(kPrefixAudio.length());
    }

    if (relativeKey != useKey) {
        auto sound = soundRegistry_.WithRead([&](const auto& state) -> std::shared_ptr<Sound> {
            auto it = state.registry.find(relativeKey);
            if (it != state.registry.end()) {
                return it->second;
            }
            return nullptr;
        });
        if (sound) {
            // 次回からフルパス指定でも O(1) で引けるようにエイリアスを逆登録
            soundRegistry_.WithWrite([&](auto& state) { state.registry.emplace(useKey, sound); });
            return sound;
        }
    }

    // 3. キャッシュに存在しない場合のみ同期ロードを実行
    auto sound = std::make_shared<Sound>();
    if (!sound->Load(ToWide(normPath))) {
        // 読み込み失敗時は nullptr を返す
        return nullptr;
    }

    soundRegistry_.WithWrite([&](auto& state) {
        state.registry.emplace(useKey, sound);
        if (relativeKey != useKey) {
            state.registry.emplace(relativeKey, sound);
        }
    });
    return sound;
}

std::weak_ptr<VoiceInstance> AudioManager::PlayWithFade(std::shared_ptr<Sound> soundData, float sustainDuration,
                                                        float fadeOutDuration, float volume, AudioCategory category) {
    auto weakVoice = Play(soundData, false, volume, category);
    FadeVoice(weakVoice, 0.0f, fadeOutDuration, sustainDuration, true);
    return weakVoice;
}

std::weak_ptr<VoiceInstance> AudioManager::PlayByFileWithFade(const std::string& filePath, float sustainDuration,
                                                              float fadeOutDuration, float volume,
                                                              AudioCategory category) {
    auto sound = GetOrLoadSoundByFile(filePath);
    if (!sound) {
        return {};
    }
    return PlayWithFade(sound, sustainDuration, fadeOutDuration, volume, category);
}

void AudioManager::FadeVoice(std::weak_ptr<VoiceInstance> voice, float targetVolume, float duration, float delay,
                             bool stopOnComplete) {
    auto strongVoice = voice.lock();
    if (!strongVoice) {
        return;
    }

    voiceState_.WithWrite([&](auto& state) {
        // 同一ボイスに対する既存のフェードタスクがあれば上書き
        std::erase_if(state.fadeTasks, [&](const FadeTask& task) {
            auto v = task.voice.lock();
            return v && v == strongVoice;
        });

        FadeTask task;
        task.voice = voice;
        task.startVolume = strongVoice->GetVolume();
        task.targetVolume = targetVolume;
        task.sustainDuration = (std::max)(0.0f, delay);
        task.fadeDuration = (std::max)(0.001f, duration);
        task.elapsedTime = 0.0f;
        task.stopOnComplete = stopOnComplete;

        state.fadeTasks.push_back(task);
    });
}

} // namespace Irufemi
