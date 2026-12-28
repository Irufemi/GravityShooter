#include "Framework/Component/Audio/AudioSourceComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Audio/AudioManager.h"
#include <filesystem>

namespace Irufemi {

AudioSourceComponent::~AudioSourceComponent() {
    OnDestroy();
}

void AudioSourceComponent::OnRegisterProperties() {
    // インスペクタおよびシリアライズ対象のプロパティを登録
    RegisterProperty("Audio Type (0:BGM, 1:SE)", &audioType_);
    RegisterProperty("Audio Path", &audioPath_);
    RegisterProperty("Play On Awake", &playOnAwake_);
    RegisterProperty("Loop", &loop_);
    RegisterProperty("Volume", &volume_);
}

void AudioSourceComponent::Initialize() {
    if (!audioPath_.empty()) {
        InitializeAudio();
    }
}

void AudioSourceComponent::OnSpawned() {
    if (!player_ || loadedAudioPath_ != audioPath_) {
        InitializeAudio();
    }
}

void AudioSourceComponent::Start() {
    // 未ロードまたはパス変更済みの場合はプレイヤーを初期化し、PlayOnAwake が有効なら自動再生
    if (!player_ || loadedAudioPath_ != audioPath_) {
        InitializeAudio();
    }
    auto engine = GetEngine();
    if (playOnAwake_ && engine && engine->IsPlayMode()) {
        if (player_ && !player_->IsPlaying()) {
            Play();
        }
    }
}

void AudioSourceComponent::OnDisable() {
    Stop();
}

void AudioSourceComponent::OnDestroy() {
    Stop();
}

void AudioSourceComponent::InitializeAudio() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    if (audioPath_.empty()) {
        return;
    }

    auto audioManager = engine->GetAudioManager();
    if (audioManager) {
        // AudioPlayer が未生成なら作成し、既存なら種別（BGM/SE）のみ更新
        if (!player_) {
            player_ = std::make_unique<Irufemi::AudioPlayer>(audioManager, static_cast<Irufemi::AudioType>(audioType_));
        } else {
            player_->SetAudioType(static_cast<Irufemi::AudioType>(audioType_));
        }

        // 相対パスを正規化し、resources/ プレフィックスを補完して音声を初期化
        std::string normalizedPath = std::filesystem::path(audioPath_).lexically_normal().generic_string();
        if (normalizedPath.rfind("./", 0) == 0) {
            normalizedPath.erase(0, 2);
        }
        std::string fullPath =
            (normalizedPath.rfind("resources/", 0) == 0) ? normalizedPath : ("resources/" + normalizedPath);
        player_->Initialize(fullPath);
        player_->SetVolume(volume_);
        lastVolume_ = volume_;
        lastAudioType_ = audioType_;
        loadedAudioPath_ = audioPath_;
    }
}

void AudioSourceComponent::Update() {
    auto engine = GetEngine();
    bool isPlayMode = engine ? engine->IsPlayMode() : true;

    // 非Playモード（Editモード）の場合は音声を停止し、エディタでの再生暴発を防止
    if (!isPlayMode) {
        if (player_ && player_->IsPlaying()) {
            player_->Stop();
        }
        return;
    }

    // パスがインスペクタ等で動的に変更された場合のホットリロード
    if (loadedAudioPath_ != audioPath_) {
        bool wasPlaying = player_ && player_->IsPlaying();
        InitializeAudio();
        if (wasPlaying) {
            Play();
        }
    }

    // インスペクターからの動的変更を反映（変更があった場合のみ適用）
    if (player_) {
        if (lastAudioType_ != audioType_) {
            player_->SetAudioType(static_cast<Irufemi::AudioType>(audioType_));
            lastAudioType_ = audioType_;
        }
        if (lastVolume_ != volume_) {
            player_->SetVolume(volume_);
            lastVolume_ = volume_;
        }
    }
}

void AudioSourceComponent::Play() {
    if (player_) {
        player_->Play(loop_);
    }
}

void AudioSourceComponent::Stop() {
    if (player_) {
        player_->Stop();
    }
}

void AudioSourceComponent::SetAudioPath(const std::string& path) {
    audioPath_ = path;
    InitializeAudio();
}

void AudioSourceComponent::SetVolume(float volume) {
    // 値が変化した場合のみ AudioPlayer 側へ音量を反映
    volume_ = volume;
    if (player_ && lastVolume_ != volume_) {
        player_->SetVolume(volume);
        lastVolume_ = volume;
    }
}

void AudioSourceComponent::SetLoop(bool loop) {
    loop_ = loop;
}

void AudioSourceComponent::SetAudioType(Irufemi::AudioType type) {
    audioType_ = static_cast<int32_t>(type);
    if (player_) {
        player_->SetAudioType(type);
        lastAudioType_ = audioType_;
    }
}

} // namespace Irufemi
