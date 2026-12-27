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

    ChangeValueCommand(ParamType oldValue, ParamType newValue, std::function<void(ParamType)> setter)
        : oldValue_(oldValue), newValue_(newValue), setter_(std::move(setter)) {}

    void Do() override {
        if (setter_) {
            setter_(newValue_);
        }
    }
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
    CreateObjectCommand(Irufemi::BaseScene* scene, std::shared_ptr<Irufemi::GameObject> object,
                        std::shared_ptr<Irufemi::GameObject> parent = nullptr,
                        size_t index = (std::numeric_limits<size_t>::max)())
        : scene_(scene), object_(object), parent_(parent), index_(index) {}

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
    AddComponentCommand(std::shared_ptr<Irufemi::GameObject> target, std::shared_ptr<Irufemi::Component> component)
        : target_(target), component_(component) {}

    void Do() override {
        if (target_ && component_) {
            target_->AddComponent(component_);
        }
    }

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
    RemoveComponentCommand(std::shared_ptr<Irufemi::GameObject> target, std::shared_ptr<Irufemi::Component> component)
        : target_(target), component_(component) {}

    void Do() override {
        if (target_ && component_) {
            target_->RemoveComponent(component_.get());
        }
    }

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
    CompositeCommand() = default;

    void Add(std::unique_ptr<ICommand> command) {
        if (command) {
            commands_.push_back(std::move(command));
        }
    }

    bool IsEmpty() const {
        return commands_.empty();
    }

    void Do() override {
        for (auto& cmd : commands_) {
            if (cmd) {
                cmd->Do();
            }
        }
    }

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
