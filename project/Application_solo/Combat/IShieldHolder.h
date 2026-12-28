#pragma once
#include <memory>

namespace Irufemi {
class GameObject;
}

/**
 * @class IShieldHolder
 * @brief 周囲に瓦礫シールドを展開し、プレイヤーによる破壊・強奪を受け付けるアクターの共通インターフェース
 */
class IShieldHolder {
public:
    /// @brief 仮想デストラクタ
    virtual ~IShieldHolder() = default;

    /**
     * @brief 指定されたシールド瓦礫を保持リストから除去する（強奪・破壊時に呼ばれる）
     * @param[in] shield 除去対象のシールド瓦礫オブジェクト
     */
    virtual void RemoveShield(std::shared_ptr<Irufemi::GameObject> shield) = 0;

    /**
     * @brief 現在有効なシールドが残っているかを判定する
     * @return 有効なシールドが1枚以上残っていれば true
     */
    virtual bool HasActiveShield() const = 0;
};
