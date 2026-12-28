#pragma once
#include "Input/IPlayerCommand.h"

/**
 * @class PullDebrisCommand
 * @brief ガレキ引き寄せアクション（Command Pattern）
 */
class PullDebrisCommand : public IPlayerCommand {
public:
    /// @brief コンストラクタ・デストラクタ
    PullDebrisCommand() = default;
    ~PullDebrisCommand() override = default;

    /// @brief プレイヤーに対してガレキ引き寄せアクションを実行する
    /// @param[in] player 実行対象のプレイヤーコンポーネント
    void Execute(GravityPlayerComponent* player) override;
};

/**
 * @class ThrowDebrisCommand
 * @brief ガレキ投擲・射出アクション（Command Pattern）
 */
class ThrowDebrisCommand : public IPlayerCommand {
public:
    /// @brief コンストラクタ・デストラクタ
    ThrowDebrisCommand() = default;
    ~ThrowDebrisCommand() override = default;

    /// @brief プレイヤーに対してガレキ投擲・射出アクションを実行する
    /// @param[in] player 実行対象のプレイヤーコンポーネント
    void Execute(GravityPlayerComponent* player) override;
};

/**
 * @class MarkTargetCommand
 * @brief ターゲットマーキングアクション（Command Pattern）
 */
class MarkTargetCommand : public IPlayerCommand {
public:
    /// @brief コンストラクタ・デストラクタ
    MarkTargetCommand() = default;
    ~MarkTargetCommand() override = default;

    /// @brief プレイヤーに対してターゲットマーキングアクションを実行する
    /// @param[in] player 実行対象のプレイヤーコンポーネント
    void Execute(GravityPlayerComponent* player) override;
};
