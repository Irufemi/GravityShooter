#include "Resource/Model/ModelManager.h"
#include <cstdint>
#include "Core/Profiler/CpuProfiler.h"
#include "Core/Utility/ErrorUtility.h"
#include "Core/Utility/StringUtility.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/FileSystem.h"
#include "Core/System/ThreadPool.h"
#include "Resource/Model/ModelImporter.h"
#include "Resource/Model/ModelSerializer.h"
#include "Resource/Model/VoxelSerializer.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DescriptorPool.h"
#include "Resource/Texture/TextureManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/SceneManager.h"
#include "Renderer/Data/Material.h"
#include "Renderer/Data/VertexData.h"
#include "Resource/Model/Data/Node.h"
#include "Resource/Model/Data/SkinCluster.h"
#include <Windows.h>
#include <iostream>
#include <filesystem>
#include <chrono>
#include <string>
#include <thread>
#include <format>
#include <algorithm>
#include <limits>
#include <unordered_set>

namespace Irufemi {

//======================
// キャッシュ系(インスタンス)
//======================

DirectXCommon* GpuMesh::dxCommon_ = nullptr;

GpuMesh::~GpuMesh() {
    if (srvIndex == 0xFFFFFFFF) {
        return;
    }
    if (auto alive = ownerAliveToken.lock()) {
        if (!alive->load(std::memory_order_acquire)) {
            return;
        }
        DirectXCommon* dx = dxCommon ? dxCommon : dxCommon_;
        if (dx && dx->GetSrvPool()) {
            dx->GetSrvPool()->FreeAfterFence(srvIndex, dx->GetCurrentFrameFenceValue());
        }
        return;
    }
    if (ownerAliveToken.expired() && dxCommon != nullptr) {
        return; // 所有元 ModelManager が既に破棄済みのため安全にスキップ
    }
    if (dxCommon_ && dxCommon_->GetSrvPool()) {
        dxCommon_->GetSrvPool()->FreeAfterFence(srvIndex, dxCommon_->GetCurrentFrameFenceValue());
    }
}

GpuMaterial::~GpuMaterial() {
    if (textureManager_ && textureHandle.IsValid()) {
        textureManager_->ReleaseTexture(textureHandle);
    }
}

ModelManager::ModelManager() = default;
ModelManager::~ModelManager() {
    Finalize();
}

void ModelManager::Finalize() {
    threadPool_.reset();
    directoryWatcher_.reset();
    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        managedModels_.clear();
        nameToHandleMap_.clear();
    }
    if (aliveToken_) {
        aliveToken_->store(false, std::memory_order_release);
    }
    GpuMesh::dxCommon_ = nullptr;
    dxCommon_ = nullptr;
    textureManager_ = nullptr;
}

void ModelManager::Initialize(DirectXCommon* dxCommon, TextureManager* textureManager) {
    dxCommon_ = dxCommon;
    GpuMesh::dxCommon_ = dxCommon;
    textureManager_ = textureManager;
    aliveToken_ = std::make_shared<std::atomic<bool>>(true);
    if (rootDir_.empty()) {
        rootDir_ = FileSystem::GetResourcePath("model");
    }
    if (!threadPool_) {
        threadPool_ = std::make_unique<ThreadPool>(4); // 推奨された4スレッド
    }
    if (!taskGroup_) {
        taskGroup_ = std::make_shared<TaskGroup>();
    }
    if (!backgroundTaskGroup_) {
        backgroundTaskGroup_ = std::make_shared<TaskGroup>();
    }

    // メモリ予算の設定（RTX 3060 (12GB/8GB) 等に合わせて設定: 1GB）
    modelPool_.SetMemoryBudget(1024ULL * 1024ULL * 1024ULL);
}

void ModelManager::SetRootDirectory(std::string root) {
    std::replace(root.begin(), root.end(), '\\', '/');
    if (!root.empty() && root.back() == '/') {
        root.pop_back();
    }
    rootDir_ = std::move(root);

    // DirectoryWatcherの初期化
    directoryWatcher_ = std::make_unique<DirectoryWatcher>(rootDir_, [this]() { OnDirectoryChanged(); });
}

ResourceHandle ModelManager::LoadModel(const std::string& filename) {
    if (filename.empty()) {
        return ResourceHandle(); // 無効なハンドル
    }

    const std::string key = filename;
    std::lock_guard<std::recursive_mutex> lock(mutex_);

    if (auto it = nameToHandleMap_.find(key); it != nameToHandleMap_.end() && modelPool_.IsValid(it->second)) {
        modelPool_.RetainSlot(it->second);
        return it->second;
    }

    // 古いキャッシュを破棄
    modelPool_.EnforceMemoryBudget([this](uint32_t index) {
        if (index < managedModels_.size() && managedModels_[index]) {
            managedModels_[index].reset();
        }
        std::erase_if(nameToHandleMap_, [index](const auto& pair) { return pair.second.index == index; });
    });

    // サイズを推定 (仮: 5MB)
    size_t estimatedSize = 5 * 1024 * 1024;
    ResourceHandle handle = modelPool_.AllocateSlot(estimatedSize);

    if (handle.index >= managedModels_.size()) {
        managedModels_.resize(handle.index + 1);
    }
    managedModels_[handle.index] = std::make_shared<ManagedModel>();
    auto& managedModel = managedModels_[handle.index];
    managedModel->status.store(ManagedModel::LoadingStatus::Pending);

    nameToHandleMap_[key] = handle;

    // ファイルパスを解決
    std::string fullPath;
    if (filename.find('/') != std::string::npos || filename.find('\\') != std::string::npos) {
        fullPath = NormalizeAndResolve(filename);
    } else {
        fullPath = FindFileRecursive(filename);
    }

    if (fullPath.empty() || !std::filesystem::exists(fullPath)) {
        Log::OutPutLog(std::cerr, "[ModelManager] File not found: " + filename);
        managedModel->SetStatusAndNotify(ManagedModel::LoadingStatus::Failed);
        return handle;
    }

    Log::OutPutLog(std::cout,
                   std::format("[ModelManager] [Thread:{}] Request async load: {}", GetCurrentThreadId(), filename));

    auto managedModelPtr = managedModel;
    EnqueueTask([managedModelPtr, fullPath, handle, this]() {
        LoadInternal(managedModelPtr, fullPath);
        modelPool_.SetLoaded(handle, true);
    });

    return handle;
}

void ModelManager::ReleaseModel(ResourceHandle handle) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    modelPool_.ReleaseSlot(handle);
}

std::shared_ptr<ManagedModel> ModelManager::Resolve(ResourceHandle handle) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!modelPool_.IsValid(handle)) {
        return nullptr;
    }
    const_cast<ModelManager*>(this)->modelPool_.TouchSlot(handle);

    if (handle.index < managedModels_.size() && managedModels_[handle.index]) {
        return managedModels_[handle.index];
    }
    return nullptr;
}

void ModelManager::LoadInternal(std::shared_ptr<ManagedModel> managedModel, const std::string& fullPath) {

    std::string key = SplitDirectoryAndFile(fullPath).second;
    IRUFEMI_PROFILE_CATEGORY("Load", "Model::Load:" + key);
    Log::OutPutLog(std::cout, std::format("[ModelManager] [Thread:{}] Worker START: {}", GetCurrentThreadId(), key));

    managedModel->status.store(ManagedModel::LoadingStatus::Loading);

    try {
        uint64_t currentLwt = 0;
        std::error_code ec;
        if (std::filesystem::exists(fullPath, ec)) {
            auto lastWrite = std::filesystem::last_write_time(fullPath, ec);
            currentLwt = std::chrono::duration_cast<std::chrono::seconds>(lastWrite.time_since_epoch()).count();
        }
        managedModel->lastLoadTime = currentLwt;
        managedModel->sourceFilePath = fullPath;

        std::string binPathStr = StringUtility::GetCacheFilePath(fullPath, "model", ".model.ibin");
        std::filesystem::path binPathFs(binPathStr);
        if (binPathFs.has_parent_path()) {
            std::filesystem::create_directories(binPathFs.parent_path());
        }
        std::string binPath = binPathStr;

        bool shouldImport = true;

        if (std::filesystem::exists(binPath, ec)) {
            auto loaded = std::make_shared<ObjModel>();
            uint64_t cachedLwt = 0;
            if (ModelSerializer::Deserialize(binPath, *loaded, cachedLwt) && cachedLwt == currentLwt) {
                managedModel->cpuModel = loaded;
                shouldImport = false;
                Log::OutPutLog(std::cout, std::format("[ModelManager] [Thread:{}] Loaded from Cache: {}",
                                                      GetCurrentThreadId(), key));
            }
        }

        if (shouldImport) {
            managedModel->cpuModel = std::make_shared<ObjModel>(ModelImporter::Import(fullPath));
            if (!managedModel->cpuModel->meshes.empty()) {
                ModelSerializer::Serialize(binPath, *managedModel->cpuModel, currentLwt);
            }
        }

        // GPUリソース生成（ホットリロード時の描画スレッド競合を避けるためローカル配列へ構築してから差し替える）
        std::vector<std::shared_ptr<GpuMesh>> newGpuMeshes;
        std::vector<std::shared_ptr<GpuMaterial>> newGpuMaterials;
        newGpuMeshes.reserve(managedModel->cpuModel->meshes.size());
        newGpuMaterials.reserve(managedModel->cpuModel->meshes.size());

        for (const auto& cpuMesh : managedModel->cpuModel->meshes) {
            auto gpuMesh = std::make_shared<GpuMesh>();
            gpuMesh->dxCommon = dxCommon_;
            gpuMesh->ownerAliveToken = aliveToken_;

            // Vertex Buffer
            if (!cpuMesh.vertices.empty()) {
                const size_t vbSize = sizeof(VertexData) * cpuMesh.vertices.size();
                gpuMesh->vertexResource = dxCommon_->CreateBufferResource(vbSize);
                if (!gpuMesh->vertexResource) {
                    Log::OutPutLog(std::cerr, "[ModelManager] Failed to create vertex buffer resource!");
                    continue; // Skip this mesh if resource creation failed
                }
                gpuMesh->vertexCount = static_cast<UINT>(cpuMesh.vertices.size());
                gpuMesh->vertexBufferView.BufferLocation = gpuMesh->vertexResource->GetGPUVirtualAddress();
                gpuMesh->vertexBufferView.SizeInBytes = static_cast<UINT>(vbSize);
                gpuMesh->vertexBufferView.StrideInBytes = sizeof(VertexData);
                VertexData* vbData = nullptr;
                HRESULT hr = gpuMesh->vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vbData));
                IRUFEMI_ASSERT_HR(hr, "Failed to map vertex buffer resource");
                if (SUCCEEDED(hr) && vbData) {
                    std::memcpy(vbData, cpuMesh.vertices.data(), vbSize);
                    gpuMesh->vertexResource->Unmap(0, nullptr);
                } else {
                    Log::OutPutLog(std::cerr, "[ModelManager] Failed to map vertex buffer resource!");
                    continue;
                }

                gpuMesh->srvIndex = dxCommon_->GetSrvPool()->Allocate();
                IRUFEMI_ASSERT(gpuMesh->srvIndex != DescriptorPool::kInvalid);
                D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
                srvDesc.Format = DXGI_FORMAT_UNKNOWN;
                srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
                srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
                srvDesc.Buffer.FirstElement = 0;
                srvDesc.Buffer.NumElements = gpuMesh->vertexCount;
                srvDesc.Buffer.StructureByteStride = sizeof(VertexData);
                dxCommon_->GetDevice()->CreateShaderResourceView(
                    gpuMesh->vertexResource.Get(), &srvDesc, dxCommon_->GetSrvPool()->GetCPUHandle(gpuMesh->srvIndex));
                gpuMesh->vertexSrvHandle = dxCommon_->GetSrvPool()->GetGPUHandle(gpuMesh->srvIndex);
            }

            // Index Buffer
            if (!cpuMesh.indices.empty()) {
                const size_t ibSize = sizeof(uint32_t) * cpuMesh.indices.size();
                gpuMesh->indexResource = dxCommon_->CreateBufferResource(ibSize);
                if (gpuMesh->indexResource) {
                    gpuMesh->indexCount = static_cast<UINT>(cpuMesh.indices.size());
                    gpuMesh->indexBufferView.BufferLocation = gpuMesh->indexResource->GetGPUVirtualAddress();
                    gpuMesh->indexBufferView.SizeInBytes = static_cast<UINT>(ibSize);
                    gpuMesh->indexBufferView.Format = DXGI_FORMAT_R32_UINT;
                    uint32_t* ibData = nullptr;
                    HRESULT hr = gpuMesh->indexResource->Map(0, nullptr, reinterpret_cast<void**>(&ibData));
                    IRUFEMI_ASSERT_HR(hr, "Failed to map index buffer resource");
                    if (SUCCEEDED(hr) && ibData) {
                        std::memcpy(ibData, cpuMesh.indices.data(), ibSize);
                        gpuMesh->indexResource->Unmap(0, nullptr);
                    } else {
                        Log::OutPutLog(std::cerr, "[ModelManager] Failed to map index buffer resource!");
                    }
                } else {
                    Log::OutPutLog(std::cerr, "[ModelManager] Failed to create index buffer resource!");
                }
            }
            newGpuMeshes.push_back(std::move(gpuMesh));

            // Materialリソース生成
            auto gpuMaterial = std::make_shared<GpuMaterial>(textureManager_);
            gpuMaterial->materialResource = dxCommon_->CreateBufferResource(sizeof(Material));
            if (gpuMaterial->materialResource) {
                Material* materialData = nullptr;
                HRESULT hr = gpuMaterial->materialResource->Map(0, nullptr, reinterpret_cast<void**>(&materialData));
                IRUFEMI_ASSERT_HR(hr, "Failed to map material buffer resource");
                if (SUCCEEDED(hr) && materialData) {
                    materialData->color = cpuMesh.material.color;
                    materialData->enableLighting = cpuMesh.material.enableLighting;
                    materialData->uvTransform = cpuMesh.material.uvTransform;
                    materialData->metallic = cpuMesh.material.metallic;
                    materialData->roughness = cpuMesh.material.roughness;
                    materialData->hasTexture = !cpuMesh.material.textureFilePath.empty();
                    materialData->environmentCoefficient = 0.0f;
                    materialData->lightingMode = cpuMesh.material.enableLighting ? 3 : 0;
                    if (materialData->color.w <= 0.0f) {
                        materialData->color.w = 1.0f;
                    }
                    gpuMaterial->materialResource->Unmap(0, nullptr);
                } else {
                    Log::OutPutLog(std::cerr, "[ModelManager] Failed to map material buffer resource!");
                }
            } else {
                Log::OutPutLog(std::cerr, "[ModelManager] Failed to create material buffer resource!");
            }

            if (!cpuMesh.material.textureFilePath.empty() && textureManager_) {
                gpuMaterial->textureHandle = textureManager_->LoadTexture(cpuMesh.material.textureFilePath);
            } else {
                gpuMaterial->textureHandle = ResourceHandle();
            }
            newGpuMaterials.push_back(std::move(gpuMaterial));
        }

        {
            std::lock_guard<std::recursive_mutex> lock(mutex_);
            managedModel->gpuMeshes.swap(newGpuMeshes);
            managedModel->gpuMaterials.swap(newGpuMaterials);
        }

        // NOTE: テクスチャのロード完了待機はここで行わず、IrufemiEngine::IsAssetLoading() の
        // モデル＆テクスチャ全体同期バリアへ委譲する。これにより ModelManager の 4 スレッドが
        // テクスチャ完了待ちスピンロックで占有されるのを防ぎ、全モデル・全テクスチャを完全並列ロードできる。
        managedModel->SetStatusAndNotify(ManagedModel::LoadingStatus::Loaded);
        Log::OutPutLog(std::cout,
                       std::format("[ModelManager] [Thread:{}] Worker FINISH: {}", GetCurrentThreadId(), key));
    } catch (...) {
        managedModel->SetStatusAndNotify(ManagedModel::LoadingStatus::Failed);
        Log::OutPutLog(std::cerr,
                       std::format("[ModelManager] [Thread:{}] Worker FAILED: {}", GetCurrentThreadId(), key));
    }
}

bool ModelManager::IsCurrentSceneInitializing() const {
    if (!dxCommon_) {
        return false;
    }
    auto engine = dxCommon_->GetEngine();
    if (!engine) {
        return false;
    }
    auto sceneManager = engine->GetSceneManager();
    if (!sceneManager) {
        return false;
    }
    return sceneManager->IsInitializing();
}

void ModelManager::PreloadAllUnder(const std::string& relativeFolder) {
    namespace fs = std::filesystem;
    const std::string rootBase = rootDir_.empty() ? "resources/model" : rootDir_;
    fs::path start = fs::path(rootBase) / relativeFolder;
    if (!fs::exists(start)) {
        Log::OutPutLog(std::cerr, "[ModelManager] Warning: Preload directory not found: " + start.string() + "\n");
        return;
    }

    for (auto& entry : fs::recursive_directory_iterator(start)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        auto p = entry.path();
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".obj" || ext == ".gltf" || ext == ".glb") {
            ResourceHandle h = LoadModel(p.filename().string());
            ReleaseModel(h); // すぐにReleaseして参照カウントを0にする（プールに残る）
        }
    }
}

std::vector<std::string> ModelManager::GetCachedKeys() const {
    std::vector<std::string> out;
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (const auto& kv : nameToHandleMap_) {
        if (modelPool_.IsValid(kv.second)) {
            out.push_back(kv.first);
        }
    }
    return out;
}

void ModelManager::RefreshAvailableModels() {
    namespace fs = std::filesystem;
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    availableModelsCache_.clear();

    const fs::path rootPath = rootDir_.empty() ? "resources/model" : rootDir_;
    if (!fs::exists(rootPath) || !fs::is_directory(rootPath)) {
        Log::OutPutLog(std::cerr,
                       "[ModelManager] Warning: Model root directory not found: " + rootPath.string() + "\n");
        isAvailableModelsCached_ = true;
        return;
    }

    for (const auto& entry : fs::recursive_directory_iterator(rootPath)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

            if (ext == ".obj" || ext == ".gltf" || ext == ".fbx" || ext == ".glb") {
                // 同名ファイル対策として、ルートディレクトリからの相対パスでリスト化する
                std::string relPath = std::filesystem::relative(entry.path(), rootDir_).string();
                std::replace(relPath.begin(), relPath.end(), '\\', '/');
                availableModelsCache_.push_back(relPath);
            }
        }
    }
    isAvailableModelsCached_ = true;
}

std::vector<std::string> ModelManager::GetAvailableModels() const {
    if (!isAvailableModelsCached_) {
        const_cast<ModelManager*>(this)->RefreshAvailableModels();
    }
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return availableModelsCache_;
}

void ModelManager::ClearAll() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    managedModels_.clear();
    nameToHandleMap_.clear();
    modelPool_.ClearAll([](uint32_t) {});
    filePathCache_.clear();
}

void ModelManager::SetMemoryBudget(size_t bytes) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    modelPool_.SetMemoryBudget(bytes);
}

size_t ModelManager::GetMemoryBudget() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return modelPool_.GetMemoryBudget();
}

size_t ModelManager::GetCurrentMemoryUsage() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return modelPool_.GetCurrentMemoryUsage();
}

void ModelManager::OnDirectoryChanged() {
    // 変更が複数回呼ばれることを防ぐため少し待つ
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::vector<std::shared_ptr<ManagedModel>> modelsToReload;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        for (const auto& modelPtr : managedModels_) {
            if (modelPtr && modelPtr->status.load() == ManagedModel::LoadingStatus::Loaded) {
                if (modelPtr->sourceFilePath.empty()) {
                    continue;
                }

                std::error_code ec;
                if (std::filesystem::exists(modelPtr->sourceFilePath, ec)) {
                    auto lastWrite = std::filesystem::last_write_time(modelPtr->sourceFilePath, ec);
                    uint64_t currentLwt =
                        std::chrono::duration_cast<std::chrono::seconds>(lastWrite.time_since_epoch()).count();

                    // タイムスタンプが新しければリロード対象
                    if (currentLwt > modelPtr->lastLoadTime) {
                        modelsToReload.push_back(modelPtr);
                        modelPtr->lastLoadTime = currentLwt; // 二重検知を防ぐ
                    }
                }
            }
        }
    }

    for (auto model : modelsToReload) {
        Log::OutPutLog(std::cout, "[ModelManager] Hot-Reloading: " + model->sourceFilePath);
        // Criticalタスクとして積み、LoadInternal内で新GPUリソースを構築してから一括スワップする
        EnqueueTask(true, [this, model]() { LoadInternal(model, model->sourceFilePath); });
    }
}

std::string ModelManager::NormalizeAndResolve(const std::string& filename) const {
    std::string f = filename;
    std::replace(f.begin(), f.end(), '\\', '/');
    std::string f_clean = f;
    if (f_clean.find("./") == 0) {
        f_clean = f_clean.substr(2);
    } else if (f_clean.find("/") == 0) {
        f_clean = f_clean.substr(1);
    }

    std::string root_clean = rootDir_;
    if (root_clean.find("./") == 0) {
        root_clean = root_clean.substr(2);
    } else if (root_clean.find("/") == 0) {
        root_clean = root_clean.substr(1);
    }

    if (StartsWith(f_clean, root_clean + "/")) {
        f = "./" + f_clean;
    } else if (StartsWith(f_clean, root_clean)) {
        f = "./" + root_clean + "/" + f_clean.substr(root_clean.size());
    } else {
        f = "./" + root_clean + "/" + f_clean;
    }
    std::transform(f.begin(), f.end(), f.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return f;
}

bool ModelManager::StartsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && std::equal(prefix.begin(), prefix.end(), s.begin());
}

std::pair<std::string, std::string> ModelManager::SplitDirectoryAndFile(const std::string& full) {
    auto pos = full.find_last_of('/');
    if (pos == std::string::npos) {
        return {".", full};
    }
    return {full.substr(0, pos), full.substr(pos + 1)};
}

void ModelManager::DebugLogLoad(const std::string& key, size_t meshCount) {
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    std::string msg = "[ModelManager] Loaded GPU resources for: " + key + " meshes=" + std::to_string(meshCount) + "\n";
    Log::OutPutLog(std::cout, msg);
#endif
}

std::string ModelManager::FindFileRecursive(const std::string& filename) const {
    namespace fs = std::filesystem;
    std::string lowerFilename = filename;
    std::transform(lowerFilename.begin(), lowerFilename.end(), lowerFilename.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        if (auto it = filePathCache_.find(lowerFilename); it != filePathCache_.end()) {
            return it->second;
        }
    }

    const fs::path rootPath = rootDir_;
    if (!fs::exists(rootPath) || !fs::is_directory(rootPath)) {
        Log::OutPutLog(std::cerr, "[ModelManager] Warning: Materials directory not found: " + rootPath.string() + "\n");
        return "";
    }

    for (const auto& entry : fs::recursive_directory_iterator(rootPath)) {
        if (entry.is_regular_file()) {
            std::string entryFilename = entry.path().filename().string();

            // _stricmp を用いて大文字小文字を無視した比較を行う（ループ内の無駄なアロケーションを排除）
            if (_stricmp(entryFilename.c_str(), filename.c_str()) == 0) {
                std::string foundPath = entry.path().string();
                std::replace(foundPath.begin(), foundPath.end(), '\\', '/');
                {
                    std::lock_guard<std::recursive_mutex> lock(mutex_);
                    filePathCache_[lowerFilename] = foundPath;
                }
                return foundPath;
            }
        }
    }

    return ""; // 見つからなかった
}

//======================
// 静的ロード関数群(旧 Function.h 移植)
//======================

namespace {
// レイと三角形の交差判定
bool IntersectRayTriangle(const Irufemi::Vector3& origin, const Irufemi::Vector3& direction, const Irufemi::Vector3& v0,
                          const Irufemi::Vector3& v1, const Irufemi::Vector3& v2, float& t) {
    const float kEpsilon = 1e-6f;
    Irufemi::Vector3 edge1 = Irufemi::Math::Subtract(v1, v0);
    Irufemi::Vector3 edge2 = Irufemi::Math::Subtract(v2, v0);
    Irufemi::Vector3 h = Irufemi::Math::Cross(direction, edge2);
    float a = Irufemi::Math::Dot(edge1, h);
    if (a > -kEpsilon && a < kEpsilon) {
        return false; // レイは三角形と平行
    }

    float f = 1.0f / a;
    Irufemi::Vector3 s = Irufemi::Math::Subtract(origin, v0);
    float u = f * Irufemi::Math::Dot(s, h);
    if (u < 0.0f || u > 1.0f) {
        return false;
    }

    Irufemi::Vector3 q = Irufemi::Math::Cross(s, edge1);
    float v = f * Irufemi::Math::Dot(direction, q);
    if (v < 0.0f || u + v > 1.0f) {
        return false;
    }

    t = f * Irufemi::Math::Dot(edge2, q);
    return (t > kEpsilon);
}

// 点と三角形の最近接点を求める
Irufemi::Vector3 ClosestPointOnTriangle(const Irufemi::Vector3& p, const Irufemi::Vector3& a, const Irufemi::Vector3& b,
                                        const Irufemi::Vector3& c) {
    Irufemi::Vector3 ab = b - a;
    Irufemi::Vector3 ac = c - a;
    Irufemi::Vector3 ap = p - a;
    float d1 = Irufemi::Math::Dot(ab, ap);
    float d2 = Irufemi::Math::Dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) {
        return a;
    }

    Irufemi::Vector3 bp = p - b;
    float d3 = Irufemi::Math::Dot(ab, bp);
    float d4 = Irufemi::Math::Dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) {
        return b;
    }

    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        float v = d1 / (d1 - d3);
        return a + v * ab;
    }

    Irufemi::Vector3 cp = p - c;
    float d5 = Irufemi::Math::Dot(ab, cp);
    float d6 = Irufemi::Math::Dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) {
        return c;
    }

    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        float w = d2 / (d2 - d6);
        return a + w * ac;
    }

    float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return b + w * (c - b);
    }

    float denom = 1.0f / (va + vb + vc);
    float v = vb * denom;
    float w = vc * denom;
    return a + ab * v + ac * w;
}

// 重心座標を計算
Irufemi::Vector3 Barycentric(const Irufemi::Vector3& p, const Irufemi::Vector3& a, const Irufemi::Vector3& b,
                             const Irufemi::Vector3& c) {
    Irufemi::Vector3 v0 = b - a, v1 = c - a, v2 = p - a;
    float d00 = Irufemi::Math::Dot(v0, v0);
    float d01 = Irufemi::Math::Dot(v0, v1);
    float d11 = Irufemi::Math::Dot(v1, v1);
    float d20 = Irufemi::Math::Dot(v2, v0);
    float d21 = Irufemi::Math::Dot(v2, v1);
    float denom = d00 * d11 - d01 * d01;
    if (std::abs(denom) < 1e-12f) {
        return {1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f};
    }
    float v = (d11 * d20 - d01 * d21) / denom;
    float w = (d00 * d21 - d01 * d20) / denom;
    float u = 1.0f - v - w;
    return {u, v, w};
}
} // namespace

VoxelizedModel ModelManager::VoxelizeModel(const ObjModel& model, const Irufemi::Vector3Int& resolution,
                                           TextureManager* textureManager) {
    IRUFEMI_PROFILE_CATEGORY("Load", "ModelManager::VoxelizeModel");
    // 非水密・薄型メッシュ対応の3段階フォールバック付きボクセル化:
    // Step 1: 3軸（X/Y/Z）2D軸別グリッドバケット加速によるレイキャスト奇偶判定（2/3 多数決）
    // Step 2: 生成数0個時（羽・薄板装甲・オープンメッシュ等）のみ、各三角形重心をグリッドへサンプリング
    // Step 3: それでも0個なら AABB 中心へ1個保証（Voxelization FAILED を構造的に根絶）
    const Irufemi::Vector3Int safeResolution = {
        (std::max)(1, resolution.x),
        (std::max)(1, resolution.y),
        (std::max)(1, resolution.z),
    };
    VoxelizedModel result;
    result.resolution = safeResolution;

    // 1. Irufemi::AABB(バウンディングボックス)の計算
    result.aabbMin = {(std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)(),
                      (std::numeric_limits<float>::max)()};
    result.aabbMax = {(std::numeric_limits<float>::lowest)(), (std::numeric_limits<float>::lowest)(),
                      (std::numeric_limits<float>::lowest)()};

    for (const auto& mesh : model.meshes) {
        for (const auto& vertex : mesh.vertices) {
            result.aabbMin.x = (std::min)(result.aabbMin.x, vertex.position.x);
            result.aabbMin.y = (std::min)(result.aabbMin.y, vertex.position.y);
            result.aabbMin.z = (std::min)(result.aabbMin.z, vertex.position.z);
            result.aabbMax.x = (std::max)(result.aabbMax.x, vertex.position.x);
            result.aabbMax.y = (std::max)(result.aabbMax.y, vertex.position.y);
            result.aabbMax.z = (std::max)(result.aabbMax.z, vertex.position.z);
        }
    }

    Irufemi::Vector3 aabbSize = {result.aabbMax.x - result.aabbMin.x, result.aabbMax.y - result.aabbMin.y,
                                 result.aabbMax.z - result.aabbMin.z};
    Irufemi::Vector3 voxelSize = {aabbSize.x / safeResolution.x, aabbSize.y / safeResolution.y,
                                  aabbSize.z / safeResolution.z};
    const float invVoxelX = (voxelSize.x > 1e-6f) ? (1.0f / voxelSize.x) : 0.0f;
    const float invVoxelY = (voxelSize.y > 1e-6f) ? (1.0f / voxelSize.y) : 0.0f;
    const float invVoxelZ = (voxelSize.z > 1e-6f) ? (1.0f / voxelSize.z) : 0.0f;

    // 1.5. 全三角形の事前フラット化と 2D 軸別グリッドバケット構築（空間分割高速化）
    struct TriRecord {
        Irufemi::Vector3 p0;
        Irufemi::Vector3 p1;
        Irufemi::Vector3 p2;
        Irufemi::Vector3 minB;
        Irufemi::Vector3 maxB;
        const ObjMesh* mesh = nullptr;
        VertexData v0;
        VertexData v1;
        VertexData v2;
    };

    std::vector<TriRecord> triangles;
    {
        size_t totalTris = 0;
        for (const auto& mesh : model.meshes) {
            size_t faceCount = mesh.indices.empty() ? mesh.vertices.size() : mesh.indices.size();
            totalTris += faceCount / 3;
        }
        triangles.reserve(totalTris);
        for (const auto& mesh : model.meshes) {
            size_t faceCount = mesh.indices.empty() ? mesh.vertices.size() : mesh.indices.size();
            for (size_t i = 0; i + 2 < faceCount; i += 3) {
                TriRecord tri;
                tri.v0 = mesh.indices.empty() ? mesh.vertices[i] : mesh.vertices[mesh.indices[i]];
                tri.v1 = mesh.indices.empty() ? mesh.vertices[i + 1] : mesh.vertices[mesh.indices[i + 1]];
                tri.v2 = mesh.indices.empty() ? mesh.vertices[i + 2] : mesh.vertices[mesh.indices[i + 2]];
                tri.p0 = {tri.v0.position.x, tri.v0.position.y, tri.v0.position.z};
                tri.p1 = {tri.v1.position.x, tri.v1.position.y, tri.v1.position.z};
                tri.p2 = {tri.v2.position.x, tri.v2.position.y, tri.v2.position.z};
                tri.minB = {(std::min)({tri.p0.x, tri.p1.x, tri.p2.x}), (std::min)({tri.p0.y, tri.p1.y, tri.p2.y}),
                            (std::min)({tri.p0.z, tri.p1.z, tri.p2.z})};
                tri.maxB = {(std::max)({tri.p0.x, tri.p1.x, tri.p2.x}), (std::max)({tri.p0.y, tri.p1.y, tri.p2.y}),
                            (std::max)({tri.p0.z, tri.p1.z, tri.p2.z})};
                tri.mesh = &mesh;
                triangles.push_back(tri);
            }
        }
    }

    const int32_t resX = safeResolution.x;
    const int32_t resY = safeResolution.y;
    const int32_t resZ = safeResolution.z;
    std::vector<std::vector<uint32_t>> gridX(static_cast<size_t>(resY) * resZ); // X+レイ用 (y, z)
    std::vector<std::vector<uint32_t>> gridY(static_cast<size_t>(resX) * resZ); // Y+レイ用 (x, z)
    std::vector<std::vector<uint32_t>> gridZ(static_cast<size_t>(resX) * resY); // Z+レイ用 (x, y)

    for (uint32_t ti = 0; ti < static_cast<uint32_t>(triangles.size()); ++ti) {
        const auto& tri = triangles[ti];
        const int32_t x0 =
            std::clamp(static_cast<int32_t>(std::floor((tri.minB.x - result.aabbMin.x) * invVoxelX)) - 1, 0, resX - 1);
        const int32_t x1 =
            std::clamp(static_cast<int32_t>(std::floor((tri.maxB.x - result.aabbMin.x) * invVoxelX)) + 1, 0, resX - 1);
        const int32_t y0 =
            std::clamp(static_cast<int32_t>(std::floor((tri.minB.y - result.aabbMin.y) * invVoxelY)) - 1, 0, resY - 1);
        const int32_t y1 =
            std::clamp(static_cast<int32_t>(std::floor((tri.maxB.y - result.aabbMin.y) * invVoxelY)) + 1, 0, resY - 1);
        const int32_t z0 =
            std::clamp(static_cast<int32_t>(std::floor((tri.minB.z - result.aabbMin.z) * invVoxelZ)) - 1, 0, resZ - 1);
        const int32_t z1 =
            std::clamp(static_cast<int32_t>(std::floor((tri.maxB.z - result.aabbMin.z) * invVoxelZ)) + 1, 0, resZ - 1);

        for (int32_t z = z0; z <= z1; ++z) {
            for (int32_t y = y0; y <= y1; ++y) {
                gridX[static_cast<size_t>(z) * resY + y].push_back(ti);
            }
        }
        for (int32_t z = z0; z <= z1; ++z) {
            for (int32_t x = x0; x <= x1; ++x) {
                gridY[static_cast<size_t>(z) * resX + x].push_back(ti);
            }
        }
        for (int32_t y = y0; y <= y1; ++y) {
            for (int32_t x = x0; x <= x1; ++x) {
                gridZ[static_cast<size_t>(y) * resX + x].push_back(ti);
            }
        }
    }

    const Irufemi::Vector3 rayDirX = {1.0f, 0.0f, 0.0f};
    const Irufemi::Vector3 rayDirY = {0.0f, 1.0f, 0.0f};
    const Irufemi::Vector3 rayDirZ = {0.0f, 0.0f, 1.0f};

    // 圧縮テクスチャ（BC7 等）からボクセル色・法線をサンプリングするための 1 回限りミップ 0 展開キャッシュ
    std::unordered_map<std::string, DirectX::ScratchImage> decompressedTexCache;
    auto getReadableImage = [&](const std::string& texPath) -> const DirectX::Image* {
        if (texPath.empty() || !textureManager) {
            return nullptr;
        }
        const DirectX::ScratchImage* img = textureManager->GetScratchImage(texPath);
        if (!img || img->GetMetadata().width == 0 || img->GetMetadata().height == 0) {
            return nullptr;
        }
        const DirectX::Image* baseImg = img->GetImage(0, 0, 0);
        if (!baseImg) {
            return nullptr;
        }
        if (!DirectX::IsCompressed(img->GetMetadata().format)) {
            return baseImg;
        }
        auto it = decompressedTexCache.find(texPath);
        if (it == decompressedTexCache.end()) {
            DirectX::ScratchImage dec;
            if (SUCCEEDED(DirectX::Decompress(*baseImg, DXGI_FORMAT_R8G8B8A8_UNORM, dec))) {
                it = decompressedTexCache.emplace(texPath, std::move(dec)).first;
            } else {
                return nullptr;
            }
        }
        return it->second.GetImage(0, 0, 0);
    };

    // 2. 全てのボクセルをループ処理
    for (int32_t z = 0; z < resZ; ++z) {
        for (int32_t y = 0; y < resY; ++y) {
            const auto& cellX = gridX[static_cast<size_t>(z) * resY + y];
            for (int32_t x = 0; x < resX; ++x) {
                // 3. 各ボクセルの中心座標を計算
                Irufemi::Vector3 voxelCenter = {result.aabbMin.x + (x + 0.5f) * voxelSize.x,
                                                result.aabbMin.y + (y + 0.5f) * voxelSize.y,
                                                result.aabbMin.z + (z + 0.5f) * voxelSize.z};

                // 4. 2D 軸別グリッドバケットを用いて 3 方向独立に交差カウント
                int32_t hitX = 0;
                for (uint32_t ti : cellX) {
                    const auto& tri = triangles[ti];
                    if (tri.maxB.x < voxelCenter.x) {
                        continue;
                    }
                    float t;
                    if (IntersectRayTriangle(voxelCenter, rayDirX, tri.p0, tri.p1, tri.p2, t) && t > 0.0f) {
                        hitX++;
                    }
                }

                int32_t hitY = 0;
                const auto& cellY = gridY[static_cast<size_t>(z) * resX + x];
                for (uint32_t ti : cellY) {
                    const auto& tri = triangles[ti];
                    if (tri.maxB.y < voxelCenter.y) {
                        continue;
                    }
                    float t;
                    if (IntersectRayTriangle(voxelCenter, rayDirY, tri.p0, tri.p1, tri.p2, t) && t > 0.0f) {
                        hitY++;
                    }
                }

                // X と Y がどちらも偶数（0票）なら Z の結果に関わらず 2/3 多数決を満たさないため早期スキップ
                int32_t insideVotes = (hitX & 1) + (hitY & 1);
                if (insideVotes == 0) {
                    continue;
                }

                if (insideVotes == 1) {
                    int32_t hitZ = 0;
                    const auto& cellZ = gridZ[static_cast<size_t>(y) * resX + x];
                    for (uint32_t ti : cellZ) {
                        const auto& tri = triangles[ti];
                        if (tri.maxB.z < voxelCenter.z) {
                            continue;
                        }
                        float t;
                        if (IntersectRayTriangle(voxelCenter, rayDirZ, tri.p0, tri.p1, tri.p2, t) && t > 0.0f) {
                            hitZ++;
                        }
                    }
                    insideVotes += (hitZ & 1);
                }

                // 5. 内部のボクセルのみ生成（2/3方向以上が内部判定で採用）
                // 最近傍ポリゴン探索は内部ボクセルに対してのみ遅延実行＋AABB最短距離²枝刈りを行う
                if (insideVotes >= 2) {
                    float minDistance = (std::numeric_limits<float>::max)();
                    const TriRecord* closestTriRec = nullptr;

                    for (const auto& tri : triangles) {
                        // 三角形 AABB までの最短距離²で枝刈り
                        const float dx = (voxelCenter.x < tri.minB.x)   ? (tri.minB.x - voxelCenter.x)
                                         : (voxelCenter.x > tri.maxB.x) ? (voxelCenter.x - tri.maxB.x)
                                                                        : 0.0f;
                        const float dy = (voxelCenter.y < tri.minB.y)   ? (tri.minB.y - voxelCenter.y)
                                         : (voxelCenter.y > tri.maxB.y) ? (voxelCenter.y - tri.maxB.y)
                                                                        : 0.0f;
                        const float dz = (voxelCenter.z < tri.minB.z)   ? (tri.minB.z - voxelCenter.z)
                                         : (voxelCenter.z > tri.maxB.z) ? (voxelCenter.z - tri.maxB.z)
                                                                        : 0.0f;
                        if (dx * dx + dy * dy + dz * dz >= minDistance) {
                            continue;
                        }

                        Irufemi::Vector3 closestPoint = ClosestPointOnTriangle(voxelCenter, tri.p0, tri.p1, tri.p2);
                        Irufemi::Vector3 diff = closestPoint - voxelCenter;
                        float distanceSq = Irufemi::Math::Dot(diff, diff);
                        if (distanceSq < minDistance) {
                            minDistance = distanceSq;
                            closestTriRec = &tri;
                        }
                    }

                    const ObjMesh* closestMesh = closestTriRec ? closestTriRec->mesh : nullptr;
                    VertexData closestTri[3];
                    if (closestTriRec) {
                        closestTri[0] = closestTriRec->v0;
                        closestTri[1] = closestTriRec->v1;
                        closestTri[2] = closestTriRec->v2;
                    }

                    Irufemi::Voxel newVoxel;
                    newVoxel.position = voxelCenter;
                    newVoxel.normal = {0.0f, 1.0f, 0.0f};      // 初期法線
                    newVoxel.color = {1.0f, 1.0f, 1.0f, 1.0f}; // 初期色
                    newVoxel.uv = {0.0f, 0.0f};                // 初期UV

                    if (closestMesh != nullptr) {
                        Irufemi::Vector3 p0 = {closestTri[0].position.x, closestTri[0].position.y,
                                               closestTri[0].position.z};
                        Irufemi::Vector3 p1 = {closestTri[1].position.x, closestTri[1].position.y,
                                               closestTri[1].position.z};
                        Irufemi::Vector3 p2 = {closestTri[2].position.x, closestTri[2].position.y,
                                               closestTri[2].position.z};

                        // Barycentric(重心座標)の計算
                        Irufemi::Vector3 closestPoint = ClosestPointOnTriangle(voxelCenter, p0, p1, p2);
                        Irufemi::Vector3 uvw = Barycentric(closestPoint, p0, p1, p2);

                        // ==========================================
                        // 法線(Normal)の補間と設定
                        // ==========================================
                        Irufemi::Vector3 n0 = closestTri[0].normal;
                        Irufemi::Vector3 n1 = closestTri[1].normal;
                        Irufemi::Vector3 n2 = closestTri[2].normal;

                        Irufemi::Vector3 interpolatedNormal = {n0.x * uvw.x + n1.x * uvw.y + n2.x * uvw.z,
                                                               n0.y * uvw.x + n1.y * uvw.y + n2.y * uvw.z,
                                                               n0.z * uvw.x + n1.z * uvw.y + n2.z * uvw.z};
                        newVoxel.normal = Irufemi::Math::Normalize(interpolatedNormal); // 正規化してボクセルに保存

                        // UVの取得
                        Irufemi::Vector2 uv0 = closestTri[0].texcoord;
                        Irufemi::Vector2 uv1 = closestTri[1].texcoord;
                        Irufemi::Vector2 uv2 = closestTri[2].texcoord;

                        Irufemi::Vector2 interpolatedUV = {uv0.x * uvw.x + uv1.x * uvw.y + uv2.x * uvw.z,
                                                           uv0.y * uvw.x + uv1.y * uvw.y + uv2.y * uvw.z};
                        newVoxel.uv = interpolatedUV;

                        // ==========================================
                        // 法線マップからの詳細な法線の計算・焼き付け
                        // ==========================================
                        if (!closestMesh->material.normalMapFilePath.empty() && textureManager) {
                            const DirectX::Image* nimage = getReadableImage(closestMesh->material.normalMapFilePath);
                            if (nimage && nimage->width > 0 && nimage->height > 0) {
                                int32_t nwidth = static_cast<int32_t>(nimage->width);
                                int32_t nheight = static_cast<int32_t>(nimage->height);

                                int32_t ntexX = static_cast<int32_t>(interpolatedUV.x * nwidth) % nwidth;
                                int32_t ntexY = static_cast<int32_t>(interpolatedUV.y * nheight) % nheight;
                                if (ntexX < 0) {
                                    ntexX += nwidth;
                                }
                                if (ntexY < 0) {
                                    ntexY += nheight;
                                }

                                size_t npixelStride = DirectX::BitsPerPixel(nimage->format) / 8;
                                if (npixelStride >= 3) {
                                    uint8_t* npixels = nimage->pixels;
                                    size_t nrowPitch = nimage->rowPitch;
                                    uint8_t* npixel = npixels + (ntexY * nrowPitch) + (ntexX * npixelStride);

                                    // 1. サンプリングしたRGB[0, 255]を[-1.0, 1.0]のベクトルに変換
                                    Irufemi::Vector3 sampledNormal;
                                    sampledNormal.x = (npixel[0] / 255.0f) * 2.0f - 1.0f;
                                    sampledNormal.y = (npixel[1] / 255.0f) * 2.0f - 1.0f;
                                    sampledNormal.z = (npixel[2] / 255.0f) * 2.0f - 1.0f;

                                    // 2. 接空間ベクトル (Tangent, Bitangent) の計算
                                    Irufemi::Vector3 edge1 = p1 - p0;
                                    Irufemi::Vector3 edge2 = p2 - p0;
                                    Irufemi::Vector2 deltaUV1 = uv1 - uv0;
                                    Irufemi::Vector2 deltaUV2 = uv2 - uv0;

                                    const float uvDet = deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y;
                                    if (std::abs(uvDet) > 1e-8f) {
                                        const float f = 1.0f / uvDet;

                                        Irufemi::Vector3 tangent;
                                        tangent.x = f * (deltaUV2.y * edge1.x - deltaUV1.y * edge2.x);
                                        tangent.y = f * (deltaUV2.y * edge1.y - deltaUV1.y * edge2.y);
                                        tangent.z = f * (deltaUV2.y * edge1.z - deltaUV1.y * edge2.z);
                                        tangent = Irufemi::Math::Normalize(tangent);

                                        // グラム・シュミットの直交化を用いてTangentを再直交化
                                        tangent = Irufemi::Math::Normalize(
                                            tangent - newVoxel.normal * Irufemi::Math::Dot(tangent, newVoxel.normal));

                                        // Bitangentの計算 (NormalとTangentの外積に、UV方向による符号を掛ける)
                                        Irufemi::Vector3 bitangent = Irufemi::Math::Cross(newVoxel.normal, tangent);
                                        if (f < 0.0f) {
                                            bitangent.x *= -1.0f;
                                            bitangent.y *= -1.0f;
                                            bitangent.z *= -1.0f;
                                        }

                                        // 3. Tangent SpaceからLocal Spaceへの変換行列で合成
                                        // Matrix TBN( tangent, bitangent, newVoxel.normal )
                                        Irufemi::Vector3 localNormal;
                                        localNormal.x = tangent.x * sampledNormal.x + bitangent.x * sampledNormal.y +
                                                        newVoxel.normal.x * sampledNormal.z;
                                        localNormal.y = tangent.y * sampledNormal.x + bitangent.y * sampledNormal.y +
                                                        newVoxel.normal.y * sampledNormal.z;
                                        localNormal.z = tangent.z * sampledNormal.x + bitangent.z * sampledNormal.y +
                                                        newVoxel.normal.z * sampledNormal.z;

                                        newVoxel.normal = Irufemi::Math::Normalize(localNormal);
                                    }
                                }
                            }
                        }
                        // ==========================================
                        // UVからテクスチャカラーをサンプリング
                        // ==========================================

                        if (!closestMesh->material.textureFilePath.empty() && textureManager) {
                            const DirectX::Image* image = getReadableImage(closestMesh->material.textureFilePath);
                            if (image && image->width > 0 && image->height > 0) {
                                int32_t width = static_cast<int32_t>(image->width);
                                int32_t height = static_cast<int32_t>(image->height);

                                int32_t texX = static_cast<int32_t>(interpolatedUV.x * width) % width;
                                int32_t texY = static_cast<int32_t>(interpolatedUV.y * height) % height;
                                if (texX < 0) {
                                    texX += width;
                                }
                                if (texY < 0) {
                                    texY += height;
                                }

                                size_t pixelStride = DirectX::BitsPerPixel(image->format) / 8;
                                if (pixelStride >= 4) {
                                    uint8_t* pixels = image->pixels;
                                    size_t rowPitch = image->rowPitch;
                                    uint8_t* pixel = pixels + (texY * rowPitch) + (texX * pixelStride);
                                    newVoxel.color.x = pixel[0] / 255.0f;
                                    newVoxel.color.y = pixel[1] / 255.0f;
                                    newVoxel.color.z = pixel[2] / 255.0f;
                                    newVoxel.color.w = pixel[3] / 255.0f;
                                } else {
                                    newVoxel.color = closestMesh->material.color;
                                }
                            } else {
                                newVoxel.color = closestMesh->material.color;
                            }
                        } else {
                            newVoxel.color = closestMesh->material.color;
                        }
                    }

                    result.voxels.push_back(newVoxel);
                }
            }
        }
    }

    // 6. フォールバック処理（薄型モデル・オープンメッシュ対応）
    // 閉じたソリッド（水密メッシュ）でない場合や解像度が粗い場合、insideVotes >= 2 に該当するボクセルが0個になる。
    // その場合、メッシュ表面の各ポリゴン重心をボクセルグリッドにサンプリングして確実にボクセルを生成する。
    if (result.voxels.empty()) {
        // 3軸座標を各 21bit でビットパッキングした uint64_t ハッシュで同一グリッドセルの重複配置を O(1) 排除する
        std::unordered_set<uint64_t> occupiedCells;
        auto getCellKey = [](int32_t x, int32_t y, int32_t z) -> uint64_t {
            return (static_cast<uint64_t>(x & 0x1FFFFF) << 42) | (static_cast<uint64_t>(y & 0x1FFFFF) << 21) |
                   (static_cast<uint64_t>(z & 0x1FFFFF));
        };

        for (const auto& mesh : model.meshes) {
            size_t faceCount = mesh.indices.empty() ? mesh.vertices.size() : mesh.indices.size();
            for (size_t i = 0; i + 2 < faceCount; i += 3) {
                VertexData v0 = mesh.indices.empty() ? mesh.vertices[i] : mesh.vertices[mesh.indices[i]];
                VertexData v1 = mesh.indices.empty() ? mesh.vertices[i + 1] : mesh.vertices[mesh.indices[i + 1]];
                VertexData v2 = mesh.indices.empty() ? mesh.vertices[i + 2] : mesh.vertices[mesh.indices[i + 2]];

                Irufemi::Vector3 p0 = {v0.position.x, v0.position.y, v0.position.z};
                Irufemi::Vector3 p1 = {v1.position.x, v1.position.y, v1.position.z};
                Irufemi::Vector3 p2 = {v2.position.x, v2.position.y, v2.position.z};

                // ポリゴンの重心位置
                Irufemi::Vector3 centroid = {(p0.x + p1.x + p2.x) / 3.0f, (p0.y + p1.y + p2.y) / 3.0f,
                                             (p0.z + p1.z + p2.z) / 3.0f};

                int32_t gx =
                    std::clamp(static_cast<int32_t>((centroid.x - result.aabbMin.x) / (std::max)(voxelSize.x, 0.0001f)),
                               0, safeResolution.x - 1);
                int32_t gy =
                    std::clamp(static_cast<int32_t>((centroid.y - result.aabbMin.y) / (std::max)(voxelSize.y, 0.0001f)),
                               0, safeResolution.y - 1);
                int32_t gz =
                    std::clamp(static_cast<int32_t>((centroid.z - result.aabbMin.z) / (std::max)(voxelSize.z, 0.0001f)),
                               0, safeResolution.z - 1);

                uint64_t key = getCellKey(gx, gy, gz);
                if (occupiedCells.find(key) != occupiedCells.end()) {
                    continue;
                }
                occupiedCells.insert(key);

                Irufemi::Voxel newVoxel;
                newVoxel.position = {result.aabbMin.x + (gx + 0.5f) * voxelSize.x,
                                     result.aabbMin.y + (gy + 0.5f) * voxelSize.y,
                                     result.aabbMin.z + (gz + 0.5f) * voxelSize.z};

                // 法線の平均
                Irufemi::Vector3 avgNormal = {(v0.normal.x + v1.normal.x + v2.normal.x) / 3.0f,
                                              (v0.normal.y + v1.normal.y + v2.normal.y) / 3.0f,
                                              (v0.normal.z + v1.normal.z + v2.normal.z) / 3.0f};
                newVoxel.normal = Irufemi::Math::Normalize(avgNormal);

                // テクスチャサンプリングまたはマテリアルカラー
                Irufemi::Vector2 avgUV = {(v0.texcoord.x + v1.texcoord.x + v2.texcoord.x) / 3.0f,
                                          (v0.texcoord.y + v1.texcoord.y + v2.texcoord.y) / 3.0f};
                newVoxel.uv = avgUV;

                newVoxel.color = mesh.material.color;
                if (!mesh.material.textureFilePath.empty() && textureManager) {
                    const DirectX::ScratchImage* img = textureManager->GetScratchImage(mesh.material.textureFilePath);
                    if (img) {
                        int32_t width = static_cast<int32_t>(img->GetMetadata().width);
                        int32_t height = static_cast<int32_t>(img->GetMetadata().height);
                        // 未ロードテクスチャ（幅・高さ 0）に対する % width 整数ゼロ除算クラッシュ（0xc0000094）を防止
                        if (width > 0 && height > 0) {
                            int32_t texX = static_cast<int32_t>(avgUV.x * width) % width;
                            int32_t texY = static_cast<int32_t>(avgUV.y * height) % height;
                            if (texX < 0) {
                                texX += width;
                            }
                            if (texY < 0) {
                                texY += height;
                            }

                            const DirectX::Image* image = img->GetImage(0, 0, 0);
                            if (image && !DirectX::IsCompressed(img->GetMetadata().format)) {
                                uint8_t* pixels = image->pixels;
                                size_t rowPitch = image->rowPitch;
                                size_t pixelStride = DirectX::BitsPerPixel(img->GetMetadata().format) / 8;
                                if (pixelStride >= 4) {
                                    uint8_t* pixel = pixels + (texY * rowPitch) + (texX * pixelStride);
                                    newVoxel.color.x = pixel[0] / 255.0f;
                                    newVoxel.color.y = pixel[1] / 255.0f;
                                    newVoxel.color.z = pixel[2] / 255.0f;
                                    newVoxel.color.w = pixel[3] / 255.0f;
                                }
                            }
                        }
                    }
                }

                result.voxels.push_back(newVoxel);
            }
        }
    }

    // 万一ポリゴンが0個の特殊メッシュでも空返却によるエラーを防止する安全ガード
    if (result.voxels.empty()) {
        Irufemi::Voxel fallbackVoxel;
        fallbackVoxel.position = {(result.aabbMin.x + result.aabbMax.x) * 0.5f,
                                  (result.aabbMin.y + result.aabbMax.y) * 0.5f,
                                  (result.aabbMin.z + result.aabbMax.z) * 0.5f};
        fallbackVoxel.normal = {0.0f, 1.0f, 0.0f};
        fallbackVoxel.color = {1.0f, 1.0f, 1.0f, 1.0f};
        fallbackVoxel.uv = {0.0f, 0.0f};
        result.voxels.push_back(fallbackVoxel);
    }

    return result;
}

std::shared_ptr<VoxelizedModel> ModelManager::GetVoxelizedModel(const std::string& filename,
                                                                const Irufemi::Vector3Int& resolution) {
    // モデルの非同期ロード完了を condition_variable で待機し、モデル×解像度単位でボクセル化結果をキャッシュ返却する
    ResourceHandle handle = LoadModel(filename);
    if (!modelPool_.IsValid(handle)) {
        return nullptr;
    }
    modelPool_.TouchSlot(handle);

    std::shared_ptr<ManagedModel> managedModel;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        if (handle.index < managedModels_.size()) {
            managedModel = managedModels_[handle.index];
        }
    }

    if (!managedModel) {
        return nullptr;
    }

    // イベント待機（condition_variable）により CPU 占有ビジーウェイトを排除
    {
        std::unique_lock<std::mutex> cvLock(managedModel->loadCvMutex);
        managedModel->loadCv.wait(cvLock, [&managedModel]() {
            auto s = managedModel->status.load(std::memory_order_acquire);
            return s == ManagedModel::LoadingStatus::Loaded || s == ManagedModel::LoadingStatus::Failed;
        });
    }

    if (managedModel->status.load(std::memory_order_acquire) == ManagedModel::LoadingStatus::Failed ||
        !managedModel->cpuModel) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(managedModel->voxelMutex);

    // 既に同じ解像度でメモリキャッシュされていれば返す
    for (const auto& cached : managedModel->cachedVoxelModels) {
        if (cached->resolution.x == resolution.x && cached->resolution.y == resolution.y &&
            cached->resolution.z == resolution.z) {
            return cached;
        }
    }

    // ディスク DDC キャッシュ (.voxel.ibin) を確認（モデルパスと解像度ごとに独立保存）
    const std::string voxelExt = std::format("_{}x{}x{}.voxel.ibin", resolution.x, resolution.y, resolution.z);
    const std::string cachePath = !managedModel->sourceFilePath.empty()
                                      ? StringUtility::GetCacheFilePath(managedModel->sourceFilePath, "voxel", voxelExt)
                                      : "";

    if (!cachePath.empty()) {
        auto cachedModel = std::make_shared<VoxelizedModel>();
        if (VoxelSerializer::Deserialize(cachePath, resolution, managedModel->lastLoadTime, *cachedModel)) {
            managedModel->cachedVoxelModels.push_back(cachedModel);
            return cachedModel;
        }
    }

    // キャッシュミス時は、参照テクスチャの非同期ロード完了を安全に待ってからボクセル化を実行する
    // （Texture::Initialize との ScratchImage 同時アクセス競合および未ロード白ボクセルのキャッシュ汚染を防止）
    if (textureManager_) {
        std::vector<std::string> refTextures;
        for (const auto& mesh : managedModel->cpuModel->meshes) {
            if (!mesh.material.textureFilePath.empty()) {
                refTextures.push_back(mesh.material.textureFilePath);
            }
            if (!mesh.material.normalMapFilePath.empty()) {
                refTextures.push_back(mesh.material.normalMapFilePath);
            }
        }
        bool allReady = false;
        while (!allReady) {
            allReady = true;
            for (const auto& texPath : refTextures) {
                auto st = textureManager_->GetTextureStatus(texPath);
                if (st == Texture::LoadingStatus::Loading || st == Texture::LoadingStatus::Pending) {
                    allReady = false;
                    break;
                }
            }
            if (!allReady) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }

    // キャッシュミス時は空間分割高速化版 VoxelizeModel を実行し、DDC キャッシュへ永続化
    IRUFEMI_PROFILE_CATEGORY("Load",
                             "Voxel::Build:" + SplitDirectoryAndFile(managedModel->sourceFilePath).second + voxelExt);
    auto vModel = std::make_shared<VoxelizedModel>(VoxelizeModel(*managedModel->cpuModel, resolution, textureManager_));
    if (!cachePath.empty()) {
        VoxelSerializer::Serialize(cachePath, *vModel, managedModel->lastLoadTime);
    }
    managedModel->cachedVoxelModels.push_back(vModel);

    return vModel;
}

} // namespace Irufemi
