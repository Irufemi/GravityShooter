#include "Renderer/Camera/CameraManager.h"
#include <cstdint>
#include <cassert>

namespace Irufemi {

void CameraManager::AddCamera(const std::string& name, std::shared_ptr<Camera> camera) {
    if (camera) {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        cameras_[name] = camera;
        // 初めて追加されたカメラをアクティブにする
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
        if (activeCameraName_ == name) {
            activeCameraName_.clear();
            activeCameraCache_.store(nullptr, std::memory_order_release);
            // 代替となる登録済みカメラをアクティブに設定する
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
    for (auto it = cameras_.begin(); it != cameras_.end(); ++it) {
        if (it->second == camera) {
            std::string name = it->first;
            cameras_.erase(it);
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
    auto it = cameras_.find(name);
    if (it != cameras_.end()) {
        activeCameraName_ = name;
        activeCameraCache_.store(it->second.get(), std::memory_order_release);
    }
}

Camera* CameraManager::GetActiveCamera() const {
    return activeCameraCache_.load(std::memory_order_acquire);
}

const std::string& CameraManager::GetActiveCameraName() const {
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
    for (auto& pair : cameras_) {
        if (pair.second) {
            pair.second->Update();
        }
    }
}

void CameraManager::OnResize(int32_t width, int32_t height) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (auto& pair : cameras_) {
        if (pair.second) {
            pair.second->Initialize(width, height);
        }
    }
}

void CameraManager::Clear() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    cameras_.clear();
    activeCameraName_.clear();
    activeCameraCache_.store(nullptr, std::memory_order_release);
}

} // namespace Irufemi
