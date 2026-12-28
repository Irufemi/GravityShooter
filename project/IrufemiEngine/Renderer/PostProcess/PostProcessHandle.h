#pragma once

#include "Renderer/PostProcess/PostProcessManager.h"
#include <utility>

namespace Irufemi {

/**
 * @class ScopedEffectHandle
 * @brief ポストプロセスエフェクトのRAII（自動寿命管理）ハンドル
 * @details このハンドルが破棄されるかスコープを抜けると、
 *          デストラクタ経由で自動的にPostProcessManagerからエフェクトが解除されます。
 *          開発者が手動でRemoveActiveModeを呼ぶ必要をなくし、演出残留バグを根絶します。
 */
class ScopedEffectHandle {
public:
    /// @brief デフォルトコンストラクタ（無効ハンドルを生成）
    ScopedEffectHandle() = default;

    /**
     * @brief エフェクトの自動解除を管理するハンドルを構築する
     * @param[in] manager 対象の PostProcessManager
     * @param[in] mode 管理対象のエフェクトモード
     * @param[in] layer 適用レイヤー
     */
    ScopedEffectHandle(PostProcessManager* manager, PostProcessMode mode, PostProcessManager::Layer layer)
        : manager_(manager), mode_(mode), layer_(layer), active_(true) {}

    /// @brief デストラクタ（有効なエフェクトを自動解除する）
    ~ScopedEffectHandle() {
        Release();
    }

    // コピー禁止 (所有権の唯一性を保証)
    ScopedEffectHandle(const ScopedEffectHandle&) = delete;
    ScopedEffectHandle& operator=(const ScopedEffectHandle&) = delete;

    /// @brief ムーブコンストラクタ・ムーブ代入演算子（所有権を移譲する）
    ScopedEffectHandle(ScopedEffectHandle&& other) noexcept
        : manager_(other.manager_), mode_(other.mode_), layer_(other.layer_), active_(other.active_) {
        other.manager_ = nullptr;
        other.mode_ = PostProcessMode::None;
        other.active_ = false;
    }

    ScopedEffectHandle& operator=(ScopedEffectHandle&& other) noexcept {
        if (this != &other) {
            Release();
            manager_ = other.manager_;
            mode_ = other.mode_;
            layer_ = other.layer_;
            active_ = other.active_;
            other.manager_ = nullptr;
            other.mode_ = PostProcessMode::None;
            other.active_ = false;
        }
        return *this;
    }

    /**
     * @brief 明示的にエフェクトを解除する
     */
    void Release() {
        if (active_ && manager_) {
            manager_->RemoveActiveMode(mode_, layer_);
            active_ = false;
            manager_ = nullptr;
        }
    }

    /**
     * @brief エフェクトが現在有効かどうか
     */
    bool IsActive() const {
        return active_;
    }

    /// @brief 管理対象のエフェクトモードを取得する
    /// @return エフェクトモード
    PostProcessMode GetMode() const {
        return mode_;
    }

    /// @brief 管理対象の適用レイヤーを取得する
    /// @return 適用レイヤー
    PostProcessManager::Layer GetLayer() const {
        return layer_;
    }

private:
    PostProcessManager* manager_ = nullptr;
    PostProcessMode mode_ = PostProcessMode::None;
    PostProcessManager::Layer layer_ = PostProcessManager::Layer::All;
    bool active_ = false;
};

} // namespace Irufemi
