#pragma once

#include "Framework/Component/Component.h"
#include "Combat/EnemyBeamStates.h"
#include "Core/Math/Transform.h"
#include "Renderer/Object/3D/Primitive/Primitive3DObject.h"
#include "Renderer/Data/LightningParams.h"
#include "Renderer/Data/AOEParams.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include <memory>

namespace Irufemi {
class GameObject;
}

/**
 * @class EnemyBeamComponent
 * @brief 敵が発射するビーム演出および当たり判定を管理するコンポーネント (State Pattern)
 */
class EnemyBeamComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    EnemyBeamComponent() = default;
    ~EnemyBeamComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 毎フレームの更新処理を行う
    void Update() override;
    /// @brief ビーム演出の描画処理を行う
    void Draw() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "EnemyBeamComponent";
    }

    /**
     * @brief クローンを作成する
     */
    std::shared_ptr<Irufemi::Component> Clone() override;

    /**
     * @brief ビーム発射シーケンスを開始する
     * @param startPos 発射元の座標
     * @param targetPos ターゲットの座標
     */
    void Fire(const Irufemi::Vector3& startPos, const Irufemi::Vector3& targetPos);

    /**
     * @brief ビームが稼働中（チャージ中または発射中）か
     */
    bool IsActive() const {
        return currentState_ != nullptr;
    }

    /**
     * @brief ビームが発射直前の射線ロックフェーズ中か
     */
    bool IsAimLocked() const {
        return currentState_ && currentState_->IsAimLocked();
    }

    /**
     * @brief チャージ完了（ビーム発射）までの残り時間（秒）を取得する（チャージ中以外は負値）
     */
    float GetChargeTimeRemaining() const {
        return currentState_ ? currentState_->GetChargeTimeRemaining(*this) : -1.0f;
    }

    /**
     * @brief ビームステートを遷移させる
     * @param newState 新しいステートインスタンス（nullptrの場合はIDLE化）
     */
    void ChangeState(std::unique_ptr<IBeamState> newState);

    // --- 各種データ・オブジェクトアクセサ (State側から利用) ---
    /// @brief ビーム設定パラメータを取得する
    /// @return ビーム設定へのconst参照
    const BeamConfig& GetConfig() const {
        return config_;
    }

    /// @brief ビーム発射起点座標の取得・設定を行う
    const Irufemi::Vector3& GetStartPos() const {
        return startPos_;
    }
    void SetStartPos(const Irufemi::Vector3& pos) {
        startPos_ = pos;
    }

    /// @brief ビーム照射方向ベクトルの取得・設定を行う
    const Irufemi::Vector3& GetDirection() const {
        return direction_;
    }
    void SetDirection(const Irufemi::Vector3& dir) {
        direction_ = dir;
    }

    /// @brief
    /// ビーム演出用の各種プリミティブ描画オブジェクト（チャージ球・予兆円柱・レーザーコア・外側オーラ）を取得する
    Irufemi::Primitive3DObject* GetChargeSphere() {
        return chargeSphere_.get();
    }
    Irufemi::Primitive3DObject* GetTelegraphCylinder() {
        return telegraphCylinder_.get();
    }
    Irufemi::Primitive3DObject* GetAttackCylinder() {
        return attackCylinder_.get();
    }
    Irufemi::Primitive3DObject* GetAttackCylinderOuter() {
        return attackCylinderOuter_.get();
    }

    /**
     * @brief AOE予兆パラメータを更新しバッファへ反映
     * @param warningRatio 溜め進行度 (0.0f～1.0f)
     * @param frameIndex バックバッファインデックス
     */
    void UpdateAOEParams(float warningRatio, uint32_t frameIndex);

    /**
     * @brief AOE予兆定数バッファのGPU仮想アドレスを取得
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetAOEParamsGPUAddress(uint32_t frameIndex) const {
        return aoeParamsBuffer_.GetGPUVirtualAddress(frameIndex);
    }

    /**
     * @brief ビームコア定数バッファのGPU仮想アドレスを取得
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetBeamParamsGPUAddress(uint32_t frameIndex) const {
        return beamParamsBuffer_.GetGPUVirtualAddress(frameIndex);
    }

    /**
     * @brief オーラ定数バッファのGPU仮想アドレスを取得
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetAuraParamsGPUAddress(uint32_t frameIndex) const {
        return auraParamsBuffer_.GetGPUVirtualAddress(frameIndex);
    }

    /// @brief 現在のビーム照射で既にプレイヤーへ命中済みかどうかの設定・取得を行う
    void SetHasHitCurrentBeam(bool hit) {
        hasHitCurrentBeam_ = hit;
    }
    bool HasHitCurrentBeam() const {
        return hasHitCurrentBeam_;
    }

    /// @brief プレイヤーのGameObjectを取得する
    /// @return プレイヤーGameObjectへのポインタ（未発見時はnullptr）
    Irufemi::GameObject* GetPlayerObject();
    /// @brief 現在の砲口ワールド座標を取得する
    /// @return 砲口のワールド座標
    Irufemi::Vector3 GetCurrentMuzzlePosition() const;
    /// @brief ビームの当たり判定を行い、プレイヤーへのダメージを適用する
    void CheckBeamCollision();

private:
    /// @brief ビーム描画用プリミティブおよび定数バッファの遅延初期化を保証する
    void EnsureResources();
    /// @brief シェーダー用定数バッファパラメータを更新する
    void UpdateParameters();

    BeamConfig config_;
    std::unique_ptr<IBeamState> currentState_ = nullptr;

    Irufemi::Vector3 startPos_{0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 direction_{0.0f, 0.0f, 1.0f};

    // 描画オブジェクト
    std::unique_ptr<Irufemi::Primitive3DObject> chargeSphere_ = nullptr;
    std::unique_ptr<Irufemi::Primitive3DObject> telegraphCylinder_ = nullptr;   // AOE予兆危険円柱
    std::unique_ptr<Irufemi::Primitive3DObject> attackCylinder_ = nullptr;      // 内側の極太レーザーコア
    std::unique_ptr<Irufemi::Primitive3DObject> attackCylinderOuter_ = nullptr; // 外側の電撃オーラ

    // シェーダーパラメータ定数バッファ
    Irufemi::ConstantBuffer<Irufemi::AOEParams> aoeParamsBuffer_;
    Irufemi::AOEParams aoeParamsData_{};

    Irufemi::ConstantBuffer<Irufemi::LightningParams> beamParamsBuffer_;
    Irufemi::LightningParams beamParamsData_{};

    Irufemi::ConstantBuffer<Irufemi::LightningParams> auraParamsBuffer_;
    Irufemi::LightningParams auraParamsData_{};

    // プレイヤーオブジェクトのキャッシュ
    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> mainCameraObj_;

    Irufemi::Vector3 muzzleLocalOffset_ = {0.0f, 0.0f, 0.0f};
    bool hasHitCurrentBeam_ = false;
};
