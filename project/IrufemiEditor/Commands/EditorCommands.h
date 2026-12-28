#pragma once

#ifdef EditorMode
#include "Core/ICommand.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/EditorManager.h"
#include <functional>
#include <memory>
#include <limits>
#include <type_traits>
#include <vector>

/**
 * @brief 64bit以下かつトリビアルコピー可能な型は値渡し、それ以外は const 参照渡しを選択する型特性
 */
template <typename T>
using CommandParamType =
    std::conditional_t<(sizeof(T) <= sizeof(void*) && std::is_trivially_copyable_v<T>), T, const T&>;

/**
 * @class ChangeValueCommand
 * @brief 値の変更を記録し、Undo/Redo を行う汎用コマンド
 */
template <typename T> class ChangeValueCommand : public ICommand {
public:
    using ParamType = CommandParamType<T>;

    /**
     * @brief コンストラクタ
     * @param oldValue 変更前の値
     * @param newValue 変更後の値
     * @param setter 値を適用するセッター関数
     */
    ChangeValueCommand(ParamType oldValue, ParamType newValue, std::function<void(ParamType)> setter)
        : oldValue_(oldValue), newValue_(newValue), setter_(std::move(setter)) {}

    /// @brief 変更後の値を適用する
    void Do() override {
        if (setter_) {
            setter_(newValue_);
        }
    }
    /// @brief 変更前の値に戻す
    void Undo() override {
        if (setter_) {
            setter_(oldValue_);
        }
    }

private:
    T oldValue_;
    T newValue_;
    std::function<void(ParamType)> setter_;
};

/**
 * @class CreateObjectCommand
 * @brief オブジェクトの生成を記録するコマンド
 */
class CreateObjectCommand : public ICommand {
public:
    /**
     * @brief コンストラクタ
     * @param scene 追加先のシーン
     * @param object 生成・追加する GameObject
     * @param parent 親オブジェクト（ルートに追加する場合は nullptr）
     * @param index 挿入位置インデックス（末尾追加の場合は size_t 最大値）
     */
    CreateObjectCommand(Irufemi::BaseScene* scene, std::shared_ptr<Irufemi::GameObject> object,
                        std::shared_ptr<Irufemi::GameObject> parent = nullptr,
                        size_t index = (std::numeric_limits<size_t>::max)())
        : scene_(scene), object_(object), parent_(parent), index_(index) {}

    /// @brief オブジェクトをシーンまたは親オブジェクトへ追加する
    void Do() override {
        if (!object_) {
            return;
        }
        if (parent_) {
            if (index_ == (std::numeric_limits<size_t>::max)()) {
                parent_->AddChild(object_);
            } else {
                parent_->InsertChild(object_, index_);
            }
        } else if (scene_) {
            if (index_ == (std::numeric_limits<size_t>::max)()) {
                scene_->AddGameObject(object_);
            } else {
                scene_->InsertGameObject(object_, index_);
            }
        }
    }

    /// @brief 追加したオブジェクトをシーンまたは親オブジェクトから除去する
    void Undo() override {
        if (!object_) {
            return;
        }
        if (parent_) {
            parent_->RemoveChild(object_);
        } else if (scene_) {
            scene_->RemoveGameObject(object_);
        }
    }

private:
    Irufemi::BaseScene* scene_;
    std::shared_ptr<Irufemi::GameObject> object_;
    std::shared_ptr<Irufemi::GameObject> parent_;
    size_t index_;
};

/**
 * @class DeleteObjectCommand
 * @brief オブジェクトの削除を記録するコマンド
 */
class DeleteObjectCommand : public ICommand {
public:
    /**
     * @brief コンストラクタ
     * @param scene 削除元のシーン
     * @param object 削除する GameObject
     */
    DeleteObjectCommand(Irufemi::BaseScene* scene, std::shared_ptr<Irufemi::GameObject> object)
        : scene_(scene), object_(object), index_(0) {
        if (!object_) {
            return;
        }
        parent_ = object_->GetParent();
        if (parent_) {
            index_ = parent_->GetChildIndex(object_);
        } else if (scene_) {
            index_ = scene_->GetGameObjectIndex(object_);
        }
    }

    /// @brief オブジェクトをシーンまたは親オブジェクトから削除する
    void Do() override {
        if (!object_) {
            return;
        }
        if (parent_) {
            parent_->RemoveChild(object_);
        } else if (scene_) {
            scene_->RemoveGameObject(object_);
        }
    }

    /// @brief 削除したオブジェクトを元の位置へ復元する
    void Undo() override {
        if (!object_) {
            return;
        }
        if (parent_) {
            parent_->InsertChild(object_, index_);
        } else if (scene_) {
            scene_->InsertGameObject(object_, index_);
        }
    }

private:
    Irufemi::BaseScene* scene_;
    std::shared_ptr<Irufemi::GameObject> object_;
    std::shared_ptr<Irufemi::GameObject> parent_;
    size_t index_;
};

/**
 * @class AddComponentCommand
 * @brief コンポーネントの追加を記録するコマンド
 */
class AddComponentCommand : public ICommand {
public:
    /**
     * @brief コンストラクタ
     * @param target 追加先の GameObject
     * @param component 追加するコンポーネント
     */
    AddComponentCommand(std::shared_ptr<Irufemi::GameObject> target, std::shared_ptr<Irufemi::Component> component)
        : target_(target), component_(component) {}

    /// @brief コンポーネントを対象オブジェクトへ追加する
    void Do() override {
        if (target_ && component_) {
            target_->AddComponent(component_);
        }
    }

    /// @brief 追加したコンポーネントを対象オブジェクトから除去する
    void Undo() override {
        if (target_ && component_) {
            target_->RemoveComponent(component_.get());
        }
    }

private:
    std::shared_ptr<Irufemi::GameObject> target_;
    std::shared_ptr<Irufemi::Component> component_;
};

/**
 * @class RemoveComponentCommand
 * @brief コンポーネントの削除を記録するコマンド
 */
class RemoveComponentCommand : public ICommand {
public:
    /**
     * @brief コンストラクタ
     * @param target 削除元の GameObject
     * @param component 削除するコンポーネント
     */
    RemoveComponentCommand(std::shared_ptr<Irufemi::GameObject> target, std::shared_ptr<Irufemi::Component> component)
        : target_(target), component_(component) {}

    /// @brief コンポーネントを対象オブジェクトから削除する
    void Do() override {
        if (target_ && component_) {
            target_->RemoveComponent(component_.get());
        }
    }

    /// @brief 削除したコンポーネントを対象オブジェクトへ再追加する
    void Undo() override {
        if (target_ && component_) {
            target_->AddComponent(component_);
        }
    }

private:
    std::shared_ptr<Irufemi::GameObject> target_;
    std::shared_ptr<Irufemi::Component> component_;
};

/**
 * @class CompositeCommand
 * @brief 複数の ICommand を 1 回の Undo/Redo トランザクションへ束ねるバッチコマンド（マルチオブジェクト編集用）
 */
class CompositeCommand : public ICommand {
public:
    /// @brief デフォルトコンストラクタ
    CompositeCommand() = default;

    /**
     * @brief 子コマンドを追加する
     * @param command 追加するコマンド
     */
    void Add(std::unique_ptr<ICommand> command) {
        if (command) {
            commands_.push_back(std::move(command));
        }
    }

    /**
     * @brief 子コマンドが空かどうかを判定する
     * @return コマンドが1つも登録されていない場合 true
     */
    bool IsEmpty() const {
        return commands_.empty();
    }

    /// @brief 登録された全コマンドを順番に実行する
    void Do() override {
        for (auto& cmd : commands_) {
            if (cmd) {
                cmd->Do();
            }
        }
    }

    /// @brief 登録された全コマンドを逆順に元に戻す
    void Undo() override {
        for (auto it = commands_.rbegin(); it != commands_.rend(); ++it) {
            if (*it) {
                (*it)->Undo();
            }
        }
    }

private:
    std::vector<std::unique_ptr<ICommand>> commands_;
};

#endif // EditorMode
