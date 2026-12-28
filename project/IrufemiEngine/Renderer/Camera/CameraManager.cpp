#include "Renderer/Camera/CameraManager.h"
#include <cstdint>
#include <cassert>

namespace Irufemi {

void CameraManager::AddCamera(const std::string& name, std::shared_ptr<Camera> camera) {
    if (camera) {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        cameras_[name] = camera;
        // 初めて追加されたカメラをアクティブにし、同名カメラの差し替え時はキャッシュも更新する
        if (activeCameraName_.empty()) {
            activeCameraName_ = name;
            activeCameraCache_.store(camera.get(), std::memory_order_release);
        } else if (activeCameraName_ == name) {
            activeCameraCache_.store(camera.get(), std::memory_order_release);
        }
    }
}

void CameraManager::RemoveCamera(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = cameras_.find(name);
    if (it != cameras_.end()) {
        cameras_.erase(it);
        // 削除対象がアクティブカメラだった場合はキャッシュを無効化し、残存カメラへフォールバックする
        if (activeCameraName_ == name) {
            activeCameraName_.clear();
            activeCameraCache_.store(nullptr, std::memory_order_release);
            if (!cameras_.empty()) {
                activeCameraName_ = cameras_.begin()->first;
                activeCameraCache_.store(cameras_.begin()->second.get(), std::memory_order_release);
            }
        }
    }
}

void CameraManager::RemoveCamera(const std::shared_ptr<Camera>& camera) {
    if (!camera) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // 一致するカメラインスタンスを探索して登録解除する
    for (auto it = cameras_.begin(); it != cameras_.end(); ++it) {
        if (it->second == camera) {
            std::string name = it->first;
            cameras_.erase(it);
            // アクティブカメラを削除した場合は他の登録済みカメラへ切り替える
            if (activeCameraName_ == name) {
                activeCameraName_.clear();
                activeCameraCache_.store(nullptr, std::memory_order_release);
                if (!cameras_.empty()) {
                    activeCameraName_ = cameras_.begin()->first;
                    activeCameraCache_.store(cameras_.begin()->second.get(), std::memory_order_release);
                }
            }
            break;
        }
    }
}

void CameraManager::SetActiveCamera(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // 登録済みのカメラであればアクティブ名とロックフリー取得用キャッシュを更新する
    auto it = cameras_.find(name);
    if (it != cameras_.end()) {
        activeCameraName_ = name;
        activeCameraCache_.store(it->second.get(), std::memory_order_release);
    }
}

Camera* CameraManager::GetActiveCamera() const {
    // 描画スレッド等からロックなしで参照できるよう atomic キャッシュから取得する
    return activeCameraCache_.load(std::memory_order_acquire);
}

std::string CameraManager::GetActiveCameraName() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return activeCameraName_;
}

Camera* CameraManager::GetCamera(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = cameras_.find(name);
    if (it != cameras_.end()) {
        return it->second.get();
    }
    return nullptr;
}

void CameraManager::Update() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // 管理下の全カメラのビュー・射影行列を更新する
    for (auto& pair : cameras_) {
        if (pair.second) {
            pair.second->Update();
        }
    }
}

void CameraManager::OnResize(int32_t width, int32_t height) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // ウィンドウサイズ変更に伴い全カメラのアスペクト比・解像度を再初期化する
    for (auto& pair : cameras_) {
        if (pair.second) {
            pair.second->Initialize(width, height);
        }
    }
}

void CameraManager::Clear() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // 全登録カメラとアクティブカメラのキャッシュを初期化する
    cameras_.clear();
    activeCameraName_.clear();
    activeCameraCache_.store(nullptr, std::memory_order_release);
}

} // namespace Irufemi
