#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"
#include <vector>
#include <string>

namespace Irufemi {

class Line3DBatch;

/**
 * @enum SplineCurveType
 * @brief スプラインの補間曲線タイプ
 */
enum class SplineCurveType : int32_t {
    CatmullRom = 0,  ///< 通過点のみで自動補間する Catmull-Rom スプライン（デフォルト・既存互換）
    CubicBezier = 1, ///< 各通過点の In/Out 接線ハンドルで局所制御できる三次ベジェ曲線
};

/**
 * @class SplineComponent
 * @brief 複数のウェイポイント間を Catmull-Rom / Cubic Bezier スプラインで補間し、座標や接線を取得する汎用コンポーネント
 */
class SplineComponent : public Component {
public:
    SplineComponent() = default;
    ~SplineComponent() override = default;

    /**
     * @brief OnRegisterProperties を実行する。
     */
    void OnRegisterProperties() override;
    /**
     * @brief Update を実行する。
     */
    void Update() override;

    /**
     * @brief エディタモード中も子オブジェクトの配置変更を検知して更新を行うかを判定します
     */
    bool CanUpdateInEditMode() const override {
        return true;
    }

    /**
     * @brief ComponentName を取得する。
     * @return 取得された ComponentName
     */
    std::string GetComponentName() const override {
        return "SplineComponent";
    }

    /**
     * @brief 0.0 ~ 1.0 の進行度(t)から、スプライン上の座標を取得する
     * @param t 進行度 (0.0=開始地点, 1.0=終了地点)
     * @return 補間された座標
     */
    Irufemi::Vector3 GetPointAt(float t) const;

    /**
     * @brief 指定した進行度(t)における接線（進行方向）ベクトルを取得する
     * @param t 進行度 (0.0~1.0)
     * @return 正規化された接線ベクトル
     */
    Irufemi::Vector3 GetTangentAt(float t) const;

    /**
     * @brief 距離（m）ベースでスプライン上の座標を取得する
     */
    Irufemi::Vector3 GetPointAtDistance(float distance) const;

    /**
     * @brief 距離（m）ベースで接線（進行方向）を取得する
     */
    Irufemi::Vector3 GetTangentAtDistance(float distance) const;

    /**
     * @brief スプラインの総距離（m）を取得する
     */
    float GetTotalLength() const;

    /**
     * @brief 距離ルックアップテーブルを再計算する
     */
    void UpdateDistanceTable();

    // ウェイポイントのリストを取得・設定
    /**
     * @brief Waypoints を取得する。
     * @return 取得された Waypoints
     */
    const std::vector<Irufemi::Vector3>& GetWaypoints() const {
        return waypoints_;
    }
    /**
     * @brief Waypoints を設定する。
     * @param[in] points 設定する Waypoints の値
     */
    void SetWaypoints(const std::vector<Irufemi::Vector3>& points);

    /**
     * @brief スプラインの曲線タイプを取得する
     */
    SplineCurveType GetCurveType() const {
        return static_cast<SplineCurveType>(curveType_);
    }

    /**
     * @brief スプラインの曲線タイプを設定する
     * @details CubicBezier 切替時に接線配列が未構築の場合は自動で Catmull-Rom 相当の接線を生成します。
     */
    void SetCurveType(SplineCurveType type);

    /**
     * @brief 現在のウェイポイント群から Catmull-Rom 相当の滑らかなベジェ接線ハンドルを自動生成する
     */
    void GenerateAutoBezierTangents();

    /**
     * @brief 入力側接線ハンドル配列（各ウェイポイントからの相対ベクトル）を取得する
     */
    const std::vector<Irufemi::Vector3>& GetInTangents() const {
        return inTangents_;
    }

    /**
     * @brief 出力側接線ハンドル配列（各ウェイポイントからの相対ベクトル）を取得する
     */
    const std::vector<Irufemi::Vector3>& GetOutTangents() const {
        return outTangents_;
    }

    /**
     * @brief 指定ウェイポイントの入力側接線ハンドルを更新する
     * @param[in] index ウェイポイントインデックス
     * @param[in] tangent 相対接線ベクトル
     * @param[in] mirror true の場合、反対側（Out）ハンドルを対称反転追従させる
     */
    void SetInTangent(size_t index, const Irufemi::Vector3& tangent, bool mirror = false);

    /**
     * @brief 指定ウェイポイントの出力側接線ハンドルを更新する
     * @param[in] index ウェイポイントインデックス
     * @param[in] tangent 相対接線ベクトル
     * @param[in] mirror true の場合、反対側（In）ハンドルを対称反転追従させる
     */
    void SetOutTangent(size_t index, const Irufemi::Vector3& tangent, bool mirror = false);

    // --- エディタ 3D ギズモハンドル編集用の選択状態（非シリアライズ） ---
    /// @brief 3D ギズモ編集中のウェイポイントインデックスを取得・設定する
    int32_t GetEditingHandleWaypointIndex() const {
        return editingHandleWaypointIndex_;
    }
    void SetEditingHandleWaypointIndex(int32_t index) {
        editingHandleWaypointIndex_ = index;
    }
    /// @brief 3D ギズモ編集中のハンドルが Out 側かどうかを取得・設定する
    bool IsEditingHandleOut() const {
        return editingHandleIsOut_;
    }
    void SetEditingHandleIsOut(bool isOut) {
        editingHandleIsOut_ = isOut;
    }
    /// @brief ベジェハンドルの対称ミラー連動の有効/無効を取得・設定する
    bool GetMirrorBezierHandles() const {
        return mirrorBezierHandles_;
    }
    void SetMirrorBezierHandles(bool mirror) {
        mirrorBezierHandles_ = mirror;
    }
    /// @brief ベジェ接線ハンドルのデバッグ描画有効/無効を取得・設定する
    bool GetDrawBezierHandles() const {
        return drawBezierHandles_;
    }
    void SetDrawBezierHandles(bool enable) {
        drawBezierHandles_ = enable;
    }

    /**
     * @brief 子オブジェクトのTransformからウェイポイントを更新する
     */
    void UpdateWaypointsFromChildren();
    /**
     * @brief Initialize を実行する。
     */
    void Initialize() override;
    /**
     * @brief 生成時の自己完結初期化（Line3DBatchの初期化・距離テーブル更新）を行います
     */
    void OnAwake() override;
    /**
     * @brief Draw を実行する。
     */
    void Draw() override;

    /// @brief デバッグ用レール曲線の描画有効/無効を取得・設定する
    bool GetDrawDebugRail() const {
        return drawDebugRail_;
    }
    void SetDrawDebugRail(bool enable) {
        drawDebugRail_ = enable;
    }

    /// @brief デバッグ用ウェイポイントノード球体の描画有効/無効を取得・設定する
    bool GetDrawDebugNodes() const {
        return drawDebugNodes_;
    }
    void SetDrawDebugNodes(bool enable) {
        drawDebugNodes_ = enable;
    }

    /// @brief ウェイポイント球体ギズモの描画半径を取得・設定する
    float GetNodeRadius() const {
        return nodeRadius_;
    }
    void SetNodeRadius(float radius) {
        nodeRadius_ = radius;
    }

private:
    /// @brief ウェイポイント数に合わせてベジェ接線ハンドル配列長を安全に同期する
    void EnsureBezierTangentCount();

    /// @brief スプライン上の距離を二分探索 (O(log N)) で正規化パラメータ t (0.0〜1.0) へ変換する
    float DistanceToT(float distance) const;

    std::vector<Irufemi::Vector3> waypoints_;   ///< スプラインの制御点
    int32_t curveType_ = 0;                     ///< 曲線タイプ (0: CatmullRom, 1: CubicBezier)
    std::vector<Irufemi::Vector3> inTangents_;  ///< 各ウェイポイントの入力側相対接線ハンドル
    std::vector<Irufemi::Vector3> outTangents_; ///< 各ウェイポイントの出力側相対接線ハンドル
    std::vector<float> distanceLUT_;            ///< 距離のルックアップテーブル (t=0.0~1.0を等分した距離の累積)
    float totalLength_ = 0.0f;                  ///< スプラインの総距離
    int32_t lastChildCount_ = -1;               ///< 子オブジェクト数のキャッシュ
    bool drawDebugRail_ = true;                 ///< エディタやデバッグ時にレール曲線を描画するかどうか
    bool drawDebugNodes_ = true;              ///< エディタやデバッグ時に各ウェイポイントの球体ギズモを描画するかどうか
    bool drawBezierHandles_ = true;           ///< CubicBezier時に接線ハンドル補助線・球体を描画するかどうか
    float nodeRadius_ = 0.5f;                 ///< ウェイポイント球体ギズモの描画半径
    int32_t editingHandleWaypointIndex_ = -1; ///< エディタで3Dギズモ編集中のウェイポイント番号 (-1: 無効)
    bool editingHandleIsOut_ = true;          ///< エディタで3Dギズモ編集中のハンドル側 (true: Out, false: In)
    bool mirrorBezierHandles_ = true;         ///< エディタ編集時にIn/Outハンドルを対称ミラー連動するか
    std::unique_ptr<Irufemi::Line3DBatch> debugLineBatch_; ///< デバッグ描画用のラインバッチ
};

} // namespace Irufemi
