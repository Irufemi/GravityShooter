#pragma once

#include "Framework/Component/Component.h"
#include "Renderer/Object/3D/AnimationModel/AnimatedMeshObject.h"
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include "Resource/Model/Data/ObjModel.h"

namespace Irufemi {

/**
 * @class SkinnedMeshRendererComponent
 * @brief エディタ対応のスキニングメッシュ描画コンポーネント。
 * 低レイヤーの AnimatedMeshObject をラップし、インスペクタからモデルを指定できるようにします。
 */
class SkinnedMeshRendererComponent : public Component {
public:
    SkinnedMeshRendererComponent();
    ~SkinnedMeshRendererComponent() override;

    /**
     * @brief Initialize を実行する。
     */
    void Initialize() override;
    /**
     * @brief 生成時の自己完結初期化（AnimatedMeshObjectの生成・モデル初期化）を行います
     */
    void OnAwake() override;
    /**
     * @brief ワールド座標・Transform確定時の描画ステート同期を行います
     */
    void OnSpawned() override;
    /**
     * @brief Update を実行する。
     */
    void Update() override;
    /**
     * @brief Draw を実行する。
     */
    void Draw() override;
    /// @brief 描画開始前に Transform 等の最新描画ステートを同期する
    void SyncRenderState() override;

    /**
     * @brief CanUpdateInEditMode かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool CanUpdateInEditMode() const override {
        return true;
    }

    /**
     * @brief OnRegisterProperties を実行する。
     */
    void OnRegisterProperties() override;

    /**
     * @brief ComponentName を取得する。
     * @return 取得された ComponentName
     */
    std::string GetComponentName() const override {
        return "SkinnedMeshRendererComponent";
    }
    /**
     * @brief Raycast を実行する。
     */
    bool Raycast(const Irufemi::Ray& ray, float& outDistance) const override;
    /**
     * @brief Renderable を取得する。
     * @return 取得された Renderable
     */
    Irufemi::IRenderable* GetRenderable() override {
        return animatedMesh_.get();
    }

    /**
     * @brief LoadModel を実行する。
     */
    void LoadModel(const std::string& filename);

    /**
     * @brief Serialize を実行する。
     */
    nlohmann::json Serialize() override;
    /**
     * @brief Deserialize を実行する。
     */
    void Deserialize(const nlohmann::json& j) override;

    /**
     * @brief コンポーネントのディープコピーを生成する
     * @return 複製されたコンポーネントの共有ポインタ
     */
    std::shared_ptr<Component> Clone() override;

    // アニメーターや他のロジックからポーズを流し込むための窓口
    /**
     * @brief RawObject を取得する。
     * @return 取得された RawObject
     */
    Irufemi::AnimatedMeshObject* GetRawObject() {
        return animatedMesh_.get();
    }

    // Animatorからのポーズ上書き用
    /**
     * @brief PoseOverride を設定する。
     * @param[in] pose 設定する PoseOverride の値
     */
    void SetPoseOverride(const Irufemi::SkeletonPose* pose) {
        poseOverride_ = pose;
    }

    /**
     * @brief Visible を設定する。
     * @param[in] visible 設定する Visible の値
     */
    void SetVisible(bool visible) {
        isVisible_ = visible;
    }
    /**
     * @brief IsVisible かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsVisible() const {
        return isVisible_;
    }

    /**
     * @brief フラストゥムカリングの有効/無効を設定する
     * @param[in] enabled 設定する CullingEnabled の値
     */
    void SetCullingEnabled(bool enabled) {
        isCullingEnabled_ = enabled;
        if (animatedMesh_) {
            animatedMesh_->SetCullingEnabled(enabled);
        }
    }
    /**
     * @brief CullingEnabled かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsCullingEnabled() const {
        return isCullingEnabled_;
    }

    /**
     * @brief EnableEffectMask を設定する。
     * @param[in] enable 設定する EnableEffectMask の値
     */
    void SetEnableEffectMask(bool enable);
    /**
     * @brief CustomEffectType を設定する。
     * @param[in] type 設定する CustomEffectType の値
     */
    void SetCustomEffectType(int32_t type);
    /**
     * @brief CustomEffectParam を設定する。
     * @param[in] param 設定する CustomEffectParam の値
     */
    void SetCustomEffectParam(float param);

    /**
     * @brief CustomPSO を設定する（名前指定）
     * @param[in] psoName PSO名（空文字の場合は解除）
     * @param[in] blend ブレンドモード
     * @param[in] depth 深度設定
     * @param[in] cull カリングモード
     */
    void SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend = Irufemi::BlendMode::kBlendModeNormal,
                      PSOManager::DepthWrite depth = PSOManager::DepthWrite::Enable,
                      PSOManager::CullMode cull = PSOManager::CullMode::Back);

    /**
     * @brief 設定されている CustomPSO を解除し、通常のパイプラインに戻す
     */
    void ClearCustomPSO();

    /**
     * @brief 汎用カスタム定数バッファ（RootSlot::Special = b6）のGPU仮想アドレスを設定する
     * @param[in] addr GPU仮想アドレス
     */
    void SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr);

    /// @brief ローカル座標オフセットを取得・設定する
    const Irufemi::Vector3& GetLocalOffsetPosition() const {
        return localOffsetPosition_;
    }
    void SetLocalOffsetPosition(const Irufemi::Vector3& pos) {
        localOffsetPosition_ = pos;
    }

    /// @brief ローカル回転オフセットを取得・設定する
    const Irufemi::Vector3& GetLocalOffsetRotation() const {
        return localOffsetRotation_;
    }
    void SetLocalOffsetRotation(const Irufemi::Vector3& rot) {
        localOffsetRotation_ = rot;
    }

    /// @brief ローカルスケールオフセットを取得・設定する
    const Irufemi::Vector3& GetLocalOffsetScale() const {
        return localOffsetScale_;
    }
    void SetLocalOffsetScale(const Irufemi::Vector3& scale) {
        localOffsetScale_ = scale;
    }

    /**
     * @brief 読み込まれているモデルファイルパスを取得する
     * @return モデルファイルパス
     */
    const std::string& GetModelFilename() const {
        return modelFilename_;
    }

    /**
     * @brief 指定したボーン（ソケット）の現在のワールド空間行列を取得する
     * @details
     * 現在のスケルトン姿勢（skeletonSpaceMatrix）と本コンポーネントのワールド行列・オフセットを合成して返します。
     * @param[in] boneName 対象ボーン名（例: "mixamorig:RightHand"）
     * @return ボーンが見つかった場合はワールド行列、未ロード・未発見時は std::nullopt
     */
    [[nodiscard]] std::optional<Irufemi::Matrix4x4> GetBoneWorldMatrix(const std::string& boneName) const;

    /**
     * @brief 指定したボーン（ソケット）の現在のワールド座標を取得する
     * @param[in] boneName 対象ボーン名（例: "mixamorig:RightHand"）
     * @return ボーンが見つかった場合はワールド座標、未ロード・未発見時は std::nullopt
     */
    [[nodiscard]] std::optional<Irufemi::Vector3> GetBoneWorldPosition(const std::string& boneName) const;

    /**
     * @brief ローカルオフセットを合成した現在のメッシュ描画ワールド行列を取得する
     * @return ワールド行列（Transform未設定時は単位行列）
     */
    [[nodiscard]] Irufemi::Matrix4x4 GetMeshWorldMatrix() const;

    /**
     * @brief スケルトンデータ（ボーン一覧・階層）を取得する
     * @return スケルトンデータポインタ（未ロード時は nullptr）
     */
    const Irufemi::SkeletonData* GetSkeletonData() const;

    /**
     * @brief 部位フィルタに対応するサンプリングリージョンを取得（未生成時は構築してキャッシュ）する
     */
    std::shared_ptr<Irufemi::MeshSamplingRegion> GetOrCreateSamplingRegion(const Irufemi::MeshSamplingFilter& filter);

    /**
     * @brief GPUパーティクルエミッター向けに現在フレームの頂点バッファ情報を取得する
     */
    bool GetEmitterVertexBufferInfo(ID3D12Resource*& outResource, D3D12_GPU_VIRTUAL_ADDRESS& outGpuAddress,
                                    uint32_t& outTotalVertices, bool& outIsSkinnedUAV) const;

private:
    std::unique_ptr<Irufemi::AnimatedMeshObject> animatedMesh_;
    std::string modelFilename_ = "";
    std::string currentLoadedFilename_ = "";

    Irufemi::Vector3 localOffsetPosition_ = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 localOffsetRotation_ = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 localOffsetScale_ = {1.0f, 1.0f, 1.0f};

    const Irufemi::SkeletonPose* poseOverride_ = nullptr;
    bool isVisible_ = true;
    bool isCullingEnabled_ = false;

    std::unordered_map<size_t, Irufemi::ObjMaterial> materialOverrides_;
    bool materialOverridesDirty_ = false;

public:
    /**
     * @brief HasMaterialOverride かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool HasMaterialOverride(size_t meshIndex) const {
        return materialOverrides_.find(meshIndex) != materialOverrides_.end();
    }
    /**
     * @brief MaterialOverride を取得する。
     * @return 取得された MaterialOverride
     */
    const Irufemi::ObjMaterial* GetMaterialOverride(size_t meshIndex) const {
        auto it = materialOverrides_.find(meshIndex);
        return it != materialOverrides_.end() ? &it->second : nullptr;
    }
    /**
     * @brief MaterialOverrideMutable を取得する。
     * @return 取得された MaterialOverrideMutable
     */
    Irufemi::ObjMaterial* GetMaterialOverrideMutable(size_t meshIndex) {
        auto it = materialOverrides_.find(meshIndex);
        return it != materialOverrides_.end() ? &it->second : nullptr;
    }
    /**
     * @brief MaterialOverride を設定する。
     * @param[in] meshIndex 設定する MaterialOverride の値
     * @param[in] material 設定する MaterialOverride の値
     */
    void SetMaterialOverride(size_t meshIndex, const Irufemi::ObjMaterial& material) {
        materialOverrides_[meshIndex] = material;
        materialOverridesDirty_ = true;
    }
    /**
     * @brief RemoveMaterialOverride を実行する。
     */
    void RemoveMaterialOverride(size_t meshIndex) {
        materialOverrides_.erase(meshIndex);
        materialOverridesDirty_ = true;
    }
    /// @brief 設定されている全マテリアルオーバーライドのマップを取得する
    /// @return メッシュインデックスとマテリアルの対応マップ
    const std::unordered_map<size_t, Irufemi::ObjMaterial>& GetAllMaterialOverrides() const {
        return materialOverrides_;
    }
};

} // namespace Irufemi
