#pragma once
#include "Renderer/System/ParticleGPU/GPUParticleSystem.h"
#include <cstdint>
#include "Core/Utility/Synchronized.h"
#include <unordered_map>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include "Core/Type/BlendMode.h"

namespace Irufemi {

/**
 * @class GPUParticleManager
 * @brief テクスチャ・ブレンドモード別にGPUパーティクルシステムを一元管理するマネージャークラス
 */
class GPUParticleManager {
public:
    /// @brief コンストラクタ・デストラクタ
    GPUParticleManager() = default;
    ~GPUParticleManager() = default;

    /**
     * @brief Initialize を実行する。
     */
    void Initialize();
    /**
     * @brief Update を実行する。
     */
    void Update();
    /**
     * @brief Draw を実行する。
     */
    void Draw();
    /**
     * @brief Finalize を実行する。
     */
    void Finalize();

    /**
     * @brief 現在GPU上に残っているすべてのパーティクルをクリアする（シーン遷移時などに使用）
     */
    void ClearAllParticles();

    /**
     * @brief シーン開始前にパーティクル基盤のウォームアップを行う
     */
    void WarmUp();

    /**
     * @struct EmitterHandle
     * @brief パーティクルエミッターを一意に識別・操作するための不透明ハンドル (Opaque Handle)
     */
    struct EmitterHandle {
        uint32_t systemId = 0;          ///< システム一意ID（0は無効値）
        uint16_t emitterIndex = 0xFFFF; ///< スロット番号
        uint16_t generation = 0;        ///< スロット世代番号（解放・再利用の検知用）

        /**
         * @brief 有効なハンドルかどうかを判定する。
         * @return 判定結果 (true/false)
         */
        bool IsValid() const {
            return systemId != 0 && emitterIndex != 0xFFFF;
        }

        /// @brief ハンドルの等価・非等価比較演算子
        bool operator==(const EmitterHandle& other) const {
            return systemId == other.systemId && emitterIndex == other.emitterIndex && generation == other.generation;
        }
        bool operator!=(const EmitterHandle& other) const {
            return !(*this == other);
        }
    };

    /**
     * @brief 現在稼働しているパーティクルシステム（テクスチャ）の種類数を取得する。
     * @return アクティブなシステム数
     */
    int32_t GetActiveSystemCount() const {
        return static_cast<int32_t>(state_.Read()->systems.size());
    }

    /**
     * @brief 使用中の全エミッター数を取得する。
     * @return エミッターの総数
     */
    int32_t GetTotalEmittersUsed() const;

    /**
     * @brief 指定したテクスチャ、ブレンドモード、タイムスケール設定に対するシステムを取得し、エミッターを登録する
     */
    EmitterHandle RegisterEmitter(const std::string& texturePath, BlendMode blendMode, bool isUnscaledTime,
                                  bool enableLighting,
                                  PSOManager::DepthWrite depthWrite = PSOManager::DepthWrite::Disable);

    /**
     * @brief 登録したエミッターを解放する
     */
    void UnregisterEmitter(const EmitterHandle& handle);

    /**
     * @brief エミッターデータを更新する
     */
    void UpdateEmitterData(const EmitterHandle& handle, const GPUParticleEmitter& data);
    /**
     * @brief MeshEmitterBuffer を設定する（後方互換ラッパー）。
     * @param[in] handle 対象エミッターハンドル
     * @param[in] vbAddress 頂点バッファのGPU仮想アドレス
     */
    void SetMeshEmitterBuffer(EmitterHandle handle, D3D12_GPU_VIRTUAL_ADDRESS vbAddress);

    /**
     * @brief Mesh / SkinnedMesh エミッターの参照バッファと部位インデックス情報を設定する
     * @param[in] handle 対象エミッターハンドル
     * @param[in] source 頂点リソース・SRVアドレス・部位インデックスSRV・UAVフラグ情報
     */
    void SetMeshEmitterSource(EmitterHandle handle, const MeshEmitterSource& source);

    /** @name Field Management */
    ///@{
    struct FieldHandle {
        static constexpr uint32_t kInvalidIndex = 0xFFFFFFFF;
        uint32_t index = kInvalidIndex;
        uint32_t generation = 0; ///< スロット世代番号（二重解放・再利用の検知用）

        /**
         * @brief IsValid かどうかを判定する。
         * @return 判定結果 (true/false)
         */
        bool IsValid() const {
            return index != kInvalidIndex;
        }

        /// @brief ハンドルの等価・非等価比較演算子
        bool operator==(const FieldHandle& other) const {
            return index == other.index && generation == other.generation;
        }
        bool operator!=(const FieldHandle& other) const {
            return !(*this == other);
        }
    };
    /**
     * @brief RegisterField を実行する。
     */
    FieldHandle RegisterField();
    /**
     * @brief UnregisterField を実行する。
     */
    void UnregisterField(const FieldHandle& handle);
    /**
     * @brief UpdateFieldData を実行する。
     */
    void UpdateFieldData(const FieldHandle& handle, const ParticleField& data);
    ///@}

    /**
     * @brief デバッグ表示用に登録済み各パーティクルシステムへ安全に走査アクセスする
     * @param[in] visitor 各システム (texturePath, activeEmitterCount, maxEmitterCount, system) に対するコールバック
     */
    void
    ForEachSystemForDebug(const std::function<void(const std::string&, int32_t, int32_t, GPUParticleSystem*)>& visitor);

private:
    GPUParticleManager(const GPUParticleManager&) = delete;
    GPUParticleManager& operator=(const GPUParticleManager&) = delete;
    GPUParticleManager(GPUParticleManager&&) = delete;
    GPUParticleManager& operator=(GPUParticleManager&&) = delete;

    /**
     * @struct SystemContext
     * @brief 管理IDとGPUParticleSystemインスタンスを紐付けるコンテキスト構造体
     */
    struct SystemContext {
        uint32_t systemId = 0;
        std::unique_ptr<GPUParticleSystem> system;
        std::vector<uint32_t> freeIndices;
        std::vector<uint16_t> slotGenerations;
        uint32_t nextIndex = 0;
    };

    /**
     * @struct SystemKey
     * @brief GPUパーティクルシステムを識別・共有するための複合キー（テクスチャパス・ブレンドモード）
     */
    struct SystemKey {
        std::string texturePath;
        BlendMode blendMode;
        bool isUnscaledTime;
        bool enableLighting;
        PSOManager::DepthWrite depthWrite;

        /// @brief キーの等価比較演算子
        bool operator==(const SystemKey& other) const {
            return texturePath == other.texturePath && blendMode == other.blendMode &&
                   isUnscaledTime == other.isUnscaledTime && enableLighting == other.enableLighting &&
                   depthWrite == other.depthWrite;
        }
    };

    /**
     * @struct SystemKeyHasher
     * @brief SystemKey を unordered_map のキーとして使用するためのハッシュファンクタ
     */
    struct SystemKeyHasher {
        /// @brief SystemKey のハッシュ値を計算する
        /// @param[in] k 対象キー
        /// @return 計算されたハッシュ値
        std::size_t operator()(const SystemKey& k) const {
            std::size_t seed = std::hash<std::string>()(k.texturePath);
            auto hashCombine = [](std::size_t& s, std::size_t h) { s ^= h + 0x9e3779b9 + (s << 6) + (s >> 2); };
            hashCombine(seed, std::hash<int32_t>()(static_cast<int32_t>(k.blendMode)));
            hashCombine(seed, std::hash<bool>()(k.isUnscaledTime));
            hashCombine(seed, std::hash<bool>()(k.enableLighting));
            hashCombine(seed, std::hash<int32_t>()(static_cast<int32_t>(k.depthWrite)));
            return seed;
        }
    };

    /**
     * @struct ManagerState
     * @brief スレッドセーフに共有管理されるGPUパーティクルシステム群の内部状態構造体
     */
    struct ManagerState {
        /**
         * @brief テクスチャ・描画設定ごとのシステムコンテキスト（Rehash 時のアドレス不変性を保証するため unique_ptr
         * 管理）
         */
        std::unordered_map<SystemKey, std::unique_ptr<SystemContext>, SystemKeyHasher> systems;
        /**
         * @brief システムIDからシステムコンテキストへの高速逆引きマップ (O(1) 解除・更新用、非所有ポインタ)
         */
        std::unordered_map<uint32_t, SystemContext*> idLookup;
        uint32_t nextSystemId = 1;

        // グローバルなField管理
        std::vector<ParticleField> globalFields;
        std::vector<uint32_t> freeFieldIndices;
        std::vector<uint32_t> fieldSlotGenerations;
        uint32_t nextFieldIndex = 0;
    };

    mutable Synchronized<ManagerState> state_;
};

} // namespace Irufemi
