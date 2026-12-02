#pragma once

#include <chrono>

namespace Irufemi {

/**
 * @class FrameRateController
 * @brief FPS（フレームレート）を一定に保つための制御クラス
 * @details 1/60秒などの一定間隔でフレームを更新するようにスリープ処理を行います。
 */
class FrameRateController {
public:
    /**
     * @brief 初期化
     */
    void Initialize();

    /**
     * @brief フレームの更新（待機処理）
     */
    void Update();

    /**
     * @brief フレームレート固定（60FPSスリープ制御）の有効・無効を設定する
     * @param[in] enable 有効にする場合は true（デフォルト: true）
     * @details ベンチマーク時のアンキャップ計測では一時的に false を指定し、終了時に復元します。
     */
    void SetEnabled(bool enable) {
        enabled_ = enable;
        if (enabled_) {
            reference_ = std::chrono::steady_clock::now();
        }
    }

    /**
     * @brief フレームレート固定が有効かを取得する
     * @return 有効であれば true
     */
    bool IsEnabled() const {
        return enabled_;
    }

private:
    /**
     * @brief 記録時間
     */
    std::chrono::steady_clock::time_point reference_;
    bool enabled_ = true; ///< フレームレート制限の有効フラグ
};

} // namespace Irufemi
