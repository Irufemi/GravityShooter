#pragma once
#include <xaudio2.h>
#include <memory>
#include "Audio/VoiceCallback.h"
#include "Core/Utility/ErrorUtility.h"

namespace Irufemi {

class Sound;

enum class AudioCategory {
    Master, // 特殊な用途
    BGM,
    SE,
    UI
};

/**
 * @class VoiceInstance
 * @brief XAudio2 ソースボイスのライフサイクルと再生状態（音量・ピッチ・フェード等）を管理するクラス
 */
class VoiceInstance {
public:
    // コピーの明示的禁止 (ハードウェアボイスハンドルの多重解放防止)
    VoiceInstance(const VoiceInstance&) = delete;
    VoiceInstance& operator=(const VoiceInstance&) = delete;

    /**
     * @brief コンストラクタ
     * @param[in] voice XAudio2 ソースボイスへのポインタ
     * @param[in] callback 再生状態通知用コールバック
     * @param[in] category オーディオカテゴリ
     * @param[in] sound 再生対象サウンドの共有ポインタ
     */
    VoiceInstance(IXAudio2SourceVoice* voice, std::unique_ptr<VoiceCallback> callback,
                  AudioCategory category = AudioCategory::SE, std::shared_ptr<Sound> sound = nullptr)
        : voice_(voice), callback_(std::move(callback)), category_(category), sound_(std::move(sound)) {}

    /// @brief デストラクタ
    ~VoiceInstance() {
        Destroy();
    }

    /**
     * @brief ボイスリソースを安全に停止・破棄し、無効化する
     * @details 一線級エンジンの設計規約に準拠し、エンジン終了時の一括無効化に対応します
     */
    void Destroy() {
        if (voice_) {
            if (!IRUFEMI_CHECK_HR(voice_->Stop(0), "VoiceInstance::Destroy: IXAudio2SourceVoice::Stop failed.")) {
                // 破棄処理のため、失敗しても後続のFlush/DestroyVoiceを継続する
            }
            if (!IRUFEMI_CHECK_HR(voice_->FlushSourceBuffers(),
                                  "VoiceInstance::Destroy: IXAudio2SourceVoice::FlushSourceBuffers failed.")) {
                // 破棄処理のため、失敗してもDestroyVoiceを継続する
            }
            voice_->DestroyVoice();
            voice_ = nullptr;
        }
        // XAudio2ボイス破棄完了後にオーディオバッファの所有権を解放（UAF防止）
        sound_.reset();
    }

    /**
     * @brief Volume を設定する。
     * @param[in] volume 設定する Volume の値
     */
    void SetVolume(float volume) {
        if (voice_) {
            if (!IRUFEMI_CHECK_HR(voice_->SetVolume(volume),
                                  "VoiceInstance::SetVolume: IXAudio2SourceVoice::SetVolume failed.")) {
                return;
            }
        }
    }

    /**
     * @brief 現在の Volume を取得する。
     * @return ボイスの Volume 値
     */
    float GetVolume() const {
        float volume = 1.0f;
        if (voice_) {
            voice_->GetVolume(&volume);
        }
        return volume;
    }

    /**
     * @brief Stop を実行する。
     */
    void Stop() {
        if (voice_) {
            if (!IRUFEMI_CHECK_HR(voice_->Stop(0), "VoiceInstance::Stop: IXAudio2SourceVoice::Stop failed.")) {
                return;
            }
        }
    }

    /**
     * @brief Pause を実行する。
     */
    void Pause() {
        if (voice_) {
            if (!IRUFEMI_CHECK_HR(voice_->Stop(0), "VoiceInstance::Pause: IXAudio2SourceVoice::Stop failed.")) {
                return;
            }
        }
    }

    /**
     * @brief Resume を実行する。
     */
    void Resume() {
        if (voice_) {
            if (!IRUFEMI_CHECK_HR(voice_->Start(0), "VoiceInstance::Resume: IXAudio2SourceVoice::Start failed.")) {
                return;
            }
        }
    }

    /**
     * @brief Voice を取得する。
     * @return 取得された Voice
     */
    IXAudio2SourceVoice* GetVoice() const {
        return voice_;
    }

    /**
     * @brief Callback を取得する。
     * @return 取得された Callback
     */
    VoiceCallback* GetCallback() const {
        return callback_.get();
    }

    /**
     * @brief 再生が終了したかどうかを判定する
     * @return 再生終了していれば true
     */
    bool IsFinished() const {
        return callback_ && callback_->IsFinished();
    }

    /**
     * @brief オーディオカテゴリを取得する
     * @return オーディオカテゴリ
     */
    AudioCategory GetCategory() const {
        return category_;
    }

private:
    IXAudio2SourceVoice* voice_;
    std::unique_ptr<VoiceCallback> callback_;
    AudioCategory category_;
    std::shared_ptr<Sound> sound_; ///< 再生中のオーディオバッファ寿命を保証するための共有所有権
};

} // namespace Irufemi
