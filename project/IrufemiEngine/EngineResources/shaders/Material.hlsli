#pragma once

/**
 * @file Material.hlsli
 * @brief 統一マテリアル構造体の定義
 */

struct Material {
    float32_t4 color;           //!< ベースカラー
    int32_t enableLighting;      //!< ライティング有効フラグ
    int32_t hasTexture;          //!< テクスチャ有効フラグ
    int32_t lightingMode;        //!< 0:None, 1:Lambert, 2:Half-Lambert, 3:PBR
    float32_t environmentCoefficient; //!< 環境マップの映り込み係数
    
    float32_t4x4 uvTransform;    //!< UV座標変換行列
    
    float32_t metallic;          //!< 金属度
    float32_t roughness;         //!< 粗さ
    int32_t useClampSampler;     //!< パーティクル等で使用するサンプラー切替 (0:WRAP, 1:CLAMP)
    float32_t alphaReference;    //!< ディスカード閾値
    
    uint32_t textureIndex;       //!< [Bindless] メインテクスチャのSRVインデックス (space1)
    uint32_t envMapIndex;        //!< [Bindless] 環境マップのSRVインデックス (space2)
    int32_t customEffectType;    //!< カスタムエフェクトのタイプ (0: なし)
    float32_t customEffectParam; //!< カスタムエフェクトのパラメータ
    
    int32_t enableEffectMask;    //!< 1: エフェクト等のマスクバッファにシルエットを出力する
    float32_t saturation;        //!< 彩度乗数 (0.0: グレースケール, 1.0: 元色そのまま, >1.0: 彩度強調)
    int32_t padding[2];          //!< 16バイトアライメント用
};
