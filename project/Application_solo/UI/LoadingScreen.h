#pragma once
#include <array>
#include <memory>

#include "Core/System/ILoadingScreen.h"
namespace Irufemi {
class IrufemiEngine;
class Sprite;
class Primitive2DObject;
class Camera;
class Text;
class Object2DResource;
} // namespace Irufemi

/**
 * @class LoadingScreen
 * @brief すべてのScene共通で使用されるローディング画面クラス
 * @details SceneManagerによって保持され、モデルやテクスチャのロード中（非同期読み込み待ち）の間だけ更新・描画されます。
 */
class LoadingScreen : public Irufemi::ILoadingScreen {
public:
    /// @brief コンストラクタ・デストラクタ
    LoadingScreen();
    ~LoadingScreen() override;

    /// @brief ローディング画面の背景・テキスト・重力流体膜リソースを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine);
    /// @brief 確保したローディング画面リソースを解放する
    void Finalize();
    /// @brief ローディングアニメーションおよび点滅タイマーを更新する
    /// @param deltaTime デルタタイム（秒）
    void Update(float deltaTime);
    /// @brief ローディング画面全体を描画する
    /// @param engine エンジン本体ポインタ
    void Draw(Irufemi::IrufemiEngine* engine);

    // ILoadingScreen の実装
    /// @brief SceneManager から呼び出されるローディング画面の更新・描画フック
    /// @param engine エンジン本体ポインタ
    /// @param deltaTime デルタタイム（秒）
    void OnDrawLoadingScreen(Irufemi::IrufemiEngine* engine, float deltaTime) override;

    /// @brief ローディング画面全体のフェード不透明度を設定する
    /// @param alpha 不透明度 (0.0〜1.0)
    void SetFadeAlpha(float alpha) override {
        masterAlpha_ = alpha;
    }

private:
    float masterAlpha_ = 1.0f; ///< フェードイン/アウトの全体不透明度
    std::shared_ptr<Irufemi::Camera> camera_;
    std::unique_ptr<Irufemi::Sprite> bgSprite_;
    std::unique_ptr<Irufemi::Text> nowLoadingText_;
    std::array<std::unique_ptr<Irufemi::Primitive2DObject>, 3> dots_;

    // アトラクトデモ中のシステムオーバーレイHUD
    std::unique_ptr<Irufemi::Text> demoText_;
    float demoBlinkTimer_ = 0.0f;

    float animationTimer_ = 0.0f;

    // --- 重力水面膜（Gravitational Veil Surface）---
    std::unique_ptr<Irufemi::Object2DResource> veilResource_; ///< 全画面プロシージャル重力流体膜
};
