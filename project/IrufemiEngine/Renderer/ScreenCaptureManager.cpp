#include "Renderer/ScreenCaptureManager.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DirectXUtils.h"
#include "RHI/DirectX12/RenderTexture.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Utility/Log.h"
#include <iostream>

// DirectXTex
#include "../../externals/DirectXTex/DirectXTex.h"
#include "../../externals/DirectXTex/d3dx12.h"

#include <fstream>
#include <sstream>
#include <filesystem>
#include <objbase.h>
#include "Core/Utility/ErrorUtility.h"

#pragma comment(lib, "Pathcch.lib")

namespace Irufemi {

ScreenCaptureManager::ScreenCaptureManager() {}

ScreenCaptureManager::~ScreenCaptureManager() {
    Finalize();
}

void ScreenCaptureManager::Initialize(DirectXCommon* dxCommon, ThreadPool* threadPool) {
    dxCommon_ = dxCommon;
    threadPool_ = threadPool;
    isEncoding_ = false;
}

void ScreenCaptureManager::Finalize() {
    pendingReadback_.reset();
    // エンコードタスクの完了を future で安全に待機（ThreadPool 先行破棄時でも永久ハングしない）
    if (encodeFuture_.valid()) {
        try {
            encodeFuture_.wait();
        } catch (...) {
        }
        encodeFuture_ = {};
    }
    isEncoding_ = false;
    colorCopyBufferWithoutUI_.Reset();
    colorCopyBufferWithUI_.Reset();
    depthCopyBuffer_.Reset();
}

void ScreenCaptureManager::Update() {
    // PostDraw()（メインコマンドリスト提出＋Signal）完了後のメインスレッドで安全にリードバックを実行する
    if (!pendingReadback_ || !dxCommon_) {
        return;
    }

    PendingReadbackTask task = std::move(*pendingReadback_);
    pendingReadback_.reset();

    auto image = std::make_shared<DirectX::ScratchImage>();
    HRESULT hr = DirectX::CaptureTexture(dxCommon_->GetCommandQueue(), task.sourceResource, false, *image,
                                         task.currentState, task.currentState);
    if (FAILED(hr)) {
        Log::OutPutLog(std::cerr, "[ScreenCaptureManager] Failed to capture texture.\n");
        isEncoding_ = false;
        return;
    }

    auto encodeWork = [this, image = std::move(image), req = std::move(task.request),
                       metadataJson = std::move(task.metadataJson)]() {
        // RAII で isEncoding_ を確実に解放（例外や早期リターン時もデッドロック防止）
        struct EncodingGuard {
            std::atomic<bool>& flag;
            ~EncodingGuard() {
                flag.store(false, std::memory_order_release);
            }
        } guard{isEncoding_};

        // ワーカースレッドでの WIC 保存用 COM 初期化
        HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool shouldUninitCom = SUCCEEDED(comHr);
        /**
         * @struct ComGuard
         * @brief キャプチャ保存ワーカースレッドでの COM 初期化・終了を安全に管理するRAIIガード
         */
        struct ComGuard {
            bool active = false;
            ~ComGuard() {
                if (active) {
                    CoUninitialize();
                }
            }
        } comGuard{shouldUninitCom};

        std::filesystem::path path(req.filePath);
        if (path.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
        }

        // 透過キャプチャ以外のみアルファチャンネルを 255 でサニタイズし、ビューアーでの白飛び・半透明ブレンドを防止
        if (!req.isAlphaRequested) {
            for (size_t i = 0; i < image->GetImageCount(); ++i) {
                const DirectX::Image* img = image->GetImage(i, 0, 0);
                if (img &&
                    (img->format == DXGI_FORMAT_R8G8B8A8_UNORM || img->format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                     img->format == DXGI_FORMAT_B8G8R8A8_UNORM || img->format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)) {
                    uint8_t* pixels = img->pixels;
                    for (size_t y = 0; y < img->height; ++y) {
                        uint8_t* row = pixels + y * img->rowPitch;
                        for (size_t x = 0; x < img->width; ++x) {
                            row[x * 4 + 3] = 255;
                        }
                    }
                }
            }
        }

        // カラーバッファは既にガンマ補正済みの色情報であるため、
        // WICエンコード時に /gAMA=1.0 が付与されてビューアー側で二重ガンマ補正（白浮き）されるのを防ぐ
        DirectX::WIC_FLAGS saveFlags = DirectX::WIC_FLAGS_NONE;
        if (!req.isDepthRequested) {
            saveFlags = DirectX::WIC_FLAGS_FORCE_SRGB;
        }

        HRESULT saveHr = DirectX::SaveToWICFile(image->GetImages(), image->GetImageCount(), saveFlags,
                                                DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), req.filePath.c_str());
        if (FAILED(saveHr)) {
            Log::OutPutLog(std::cerr, "[ScreenCaptureManager] Failed to save capture PNG via WIC.\n");
            return;
        }

        if (req.isMetadataRequested && !metadataJson.empty()) {
            GenerateMetadataJson(req.filePath, metadataJson);
        }

        if (req.onComplete) {
            req.onComplete();
        }
    };

    if (threadPool_) {
        try {
            encodeFuture_ = threadPool_->Enqueue(std::move(encodeWork));
        } catch (...) {
            isEncoding_ = false;
        }
    } else {
        encodeWork();
    }
}

bool ScreenCaptureManager::RequestCapture(const std::wstring& filePath, ScreenCaptureType type,
                                          std::function<void()> onComplete) {
    if (isEncoding_) {
        return false;
    }

    ScreenCaptureRequest req;
    req.filePath = filePath;
    req.type = type;
    req.isMetadataRequested = false;
    req.isAlphaRequested = false;
    req.isDepthRequested = false;
    req.onComplete = onComplete;

    pendingRequests_.WithWrite([&req](auto& requests) { requests.push_back(req); });
    return true;
}

bool ScreenCaptureManager::RequestCaptureWithMetadata(const std::wstring& filePath, ScreenCaptureType type,
                                                      std::function<void()> onComplete) {
    if (isEncoding_) {
        return false;
    }

    ScreenCaptureRequest req;
    req.filePath = filePath;
    req.type = type;
    req.isMetadataRequested = true;
    req.isAlphaRequested = false;
    req.isDepthRequested = false;
    req.onComplete = onComplete;

    pendingRequests_.WithWrite([&req](auto& requests) { requests.push_back(req); });
    return true;
}

bool ScreenCaptureManager::RequestCaptureWithAlpha(const std::wstring& filePath, std::function<void()> onComplete) {
    if (isEncoding_) {
        return false;
    }

    ScreenCaptureRequest req;
    req.filePath = filePath;
    req.type = ScreenCaptureType::SceneOnly;
    req.isMetadataRequested = false;
    req.isAlphaRequested = true;
    req.isDepthRequested = false;
    req.onComplete = onComplete;

    pendingRequests_.WithWrite([&req](auto& requests) { requests.push_back(req); });
    return true;
}

bool ScreenCaptureManager::RequestCaptureDepth(const std::wstring& filePath, std::function<void()> onComplete) {
    if (isEncoding_) {
        return false;
    }

    ScreenCaptureRequest req;
    req.filePath = filePath;
    req.type = ScreenCaptureType::SceneOnly;
    req.isMetadataRequested = false;
    req.isAlphaRequested = false;
    req.isDepthRequested = true;
    req.onComplete = onComplete;

    pendingRequests_.WithWrite([&req](auto& requests) { requests.push_back(req); });
    return true;
}

bool ScreenCaptureManager::IsCaptureWithAlphaRequested() const {
    return pendingRequests_.WithRead([](const auto& requests) {
        for (const auto& req : requests) {
            if (req.isAlphaRequested) {
                return true;
            }
        }
        return false;
    });
}

void ScreenCaptureManager::RecordMetadata(IrufemiEngine* engine) {
    if (!engine) {
        return;
    }

    std::stringstream ss;
    ss << "{\n";

    if (auto camManager = engine->GetCameraManager()) {
        if (auto cam = camManager->GetActiveCamera()) {
            Irufemi::Vector3 pos = cam->GetTranslate();
            Irufemi::Vector3 rot = cam->GetRotate();
            ss << "  \"camera\": {\n";
            ss << "    \"position\": [" << pos.x << ", " << pos.y << ", " << pos.z << "],\n";
            ss << "    \"rotation\": [" << rot.x << ", " << rot.y << ", " << rot.z << "]\n";
            ss << "  },\n";
        }
    }

    ss << "  \"engine\": {\n";
    ss << "    \"gameTime\": " << engine->GetGameTime() << ",\n";
    ss << "    \"resolution\": [" << engine->GetClientWidth() << ", " << engine->GetClientHeight() << "]\n";
    ss << "  }\n";
    ss << "}\n";

    currentMetadataJson_ = ss.str();
}

bool ScreenCaptureManager::EnsureCopyBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& buffer,
                                            ID3D12Resource* sourceResource, DXGI_FORMAT overrideFormat) {
    if (!sourceResource) {
        return false;
    }

    auto targetDesc = sourceResource->GetDesc();
    targetDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
    if (overrideFormat != DXGI_FORMAT_UNKNOWN) {
        targetDesc.Format = overrideFormat;
    }

    if (buffer) {
        auto currentDesc = buffer->GetDesc();
        if (currentDesc.Width == targetDesc.Width && currentDesc.Height == targetDesc.Height &&
            currentDesc.Format == targetDesc.Format && currentDesc.MipLevels == targetDesc.MipLevels &&
            currentDesc.DepthOrArraySize == targetDesc.DepthOrArraySize) {
            return true;
        }
        buffer.Reset();
    }

    CD3DX12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE_DEFAULT);
    HRESULT hr = dxCommon_->GetDevice()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &targetDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&buffer));
    return IRUFEMI_CHECK_HR(hr, "Failed to create copy buffer for screen capture!");
}

void ScreenCaptureManager::OnPreUIDraw(ID3D12GraphicsCommandList* commandList, RenderTexture* mainRenderTexture) {
    if (isEncoding_ || !mainRenderTexture || !mainRenderTexture->GetResource()) {
        return;
    }

    std::optional<ScreenCaptureRequest> matchedReq;
    pendingRequests_.WithWrite([&matchedReq](auto& requests) {
        for (auto it = requests.begin(); it != requests.end(); ++it) {
            if (it->type == ScreenCaptureType::SceneOnly && !it->isDepthRequested) {
                matchedReq = *it;
                requests.erase(it);
                break;
            }
        }
    });

    if (!matchedReq) {
        return;
    }
    const auto& req = *matchedReq;

    if (!EnsureCopyBuffer(colorCopyBufferWithoutUI_, mainRenderTexture->GetResource())) {
        return;
    }

    // RenderGraph 完了後の mainRenderTexture は PIXEL_SHADER_RESOURCE に遷移しているため、
    // PIXEL_SHADER_RESOURCE -> COPY_SOURCE -> PIXEL_SHADER_RESOURCE の対称バリアを発行する
    DirectXUtils::TransitionBarrier(commandList, mainRenderTexture->GetResource(),
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    DirectXUtils::TransitionBarrier(commandList, colorCopyBufferWithoutUI_.Get(), D3D12_RESOURCE_STATE_COMMON,
                                    D3D12_RESOURCE_STATE_COPY_DEST);

    commandList->CopyResource(colorCopyBufferWithoutUI_.Get(), mainRenderTexture->GetResource());

    DirectXUtils::TransitionBarrier(commandList, colorCopyBufferWithoutUI_.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
                                    D3D12_RESOURCE_STATE_COMMON);
    DirectXUtils::TransitionBarrier(commandList, mainRenderTexture->GetResource(), D3D12_RESOURCE_STATE_COPY_SOURCE,
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    if (req.isMetadataRequested) {
        RecordMetadata(dxCommon_->GetEngine());
    }

    EnqueueReadbackTask(colorCopyBufferWithoutUI_.Get(), D3D12_RESOURCE_STATE_COMMON, req);
}

void ScreenCaptureManager::OnPostUIDraw(ID3D12GraphicsCommandList* commandList, ID3D12Resource* backBuffer) {
    if (isEncoding_ || !backBuffer) {
        return;
    }

    std::optional<ScreenCaptureRequest> matchedReq;
    pendingRequests_.WithWrite([&matchedReq](auto& requests) {
        for (auto it = requests.begin(); it != requests.end(); ++it) {
            if (it->type == ScreenCaptureType::WithUI) {
                matchedReq = *it;
                requests.erase(it);
                break;
            }
        }
    });

    if (!matchedReq) {
        return;
    }
    const auto& req = *matchedReq;

    if (!EnsureCopyBuffer(colorCopyBufferWithUI_, backBuffer)) {
        return;
    }

    DirectXUtils::TransitionBarrier(commandList, backBuffer, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                    D3D12_RESOURCE_STATE_COPY_SOURCE);
    DirectXUtils::TransitionBarrier(commandList, colorCopyBufferWithUI_.Get(), D3D12_RESOURCE_STATE_COMMON,
                                    D3D12_RESOURCE_STATE_COPY_DEST);

    commandList->CopyResource(colorCopyBufferWithUI_.Get(), backBuffer);

    DirectXUtils::TransitionBarrier(commandList, colorCopyBufferWithUI_.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
                                    D3D12_RESOURCE_STATE_COMMON);
    DirectXUtils::TransitionBarrier(commandList, backBuffer, D3D12_RESOURCE_STATE_COPY_SOURCE,
                                    D3D12_RESOURCE_STATE_RENDER_TARGET);

    if (req.isMetadataRequested) {
        RecordMetadata(dxCommon_->GetEngine());
    }

    EnqueueReadbackTask(colorCopyBufferWithUI_.Get(), D3D12_RESOURCE_STATE_COMMON, req);
}

void ScreenCaptureManager::OnPostDepthDraw(ID3D12GraphicsCommandList* commandList, ID3D12Resource* depthBuffer) {
    if (isEncoding_ || !depthBuffer) {
        return;
    }

    std::optional<ScreenCaptureRequest> matchedReq;
    pendingRequests_.WithWrite([&matchedReq](auto& requests) {
        for (auto it = requests.begin(); it != requests.end(); ++it) {
            if (it->isDepthRequested) {
                matchedReq = *it;
                requests.erase(it);
                break;
            }
        }
    });

    if (!matchedReq) {
        return;
    }
    const auto& req = *matchedReq;

    if (!EnsureCopyBuffer(depthCopyBuffer_, depthBuffer, DXGI_FORMAT_R24_UNORM_X8_TYPELESS)) {
        return;
    }

    DirectXUtils::TransitionBarrier(commandList, depthBuffer, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                    D3D12_RESOURCE_STATE_COPY_SOURCE);
    DirectXUtils::TransitionBarrier(commandList, depthCopyBuffer_.Get(), D3D12_RESOURCE_STATE_COMMON,
                                    D3D12_RESOURCE_STATE_COPY_DEST);

    commandList->CopyResource(depthCopyBuffer_.Get(), depthBuffer);

    DirectXUtils::TransitionBarrier(commandList, depthCopyBuffer_.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
                                    D3D12_RESOURCE_STATE_COMMON);
    DirectXUtils::TransitionBarrier(commandList, depthBuffer, D3D12_RESOURCE_STATE_COPY_SOURCE,
                                    D3D12_RESOURCE_STATE_DEPTH_WRITE);

    EnqueueReadbackTask(depthCopyBuffer_.Get(), D3D12_RESOURCE_STATE_COMMON, req);
}

void ScreenCaptureManager::EnqueueReadbackTask(ID3D12Resource* sourceResource, D3D12_RESOURCE_STATES currentState,
                                               const ScreenCaptureRequest& req) {
    isEncoding_ = true;
    PendingReadbackTask task;
    task.sourceResource = sourceResource;
    task.currentState = currentState;
    task.request = req;
    task.metadataJson = req.isMetadataRequested ? currentMetadataJson_ : std::string{};
    pendingReadback_ = std::move(task);
}

void ScreenCaptureManager::GenerateMetadataJson(const std::wstring& imagePath, const std::string& metadataJson) {
    // 拡張子を .json に変更
    std::wstring jsonPath = imagePath;
    size_t dotPos = jsonPath.find_last_of(L".");
    if (dotPos != std::wstring::npos) {
        jsonPath = jsonPath.substr(0, dotPos) + L".json";
    } else {
        jsonPath += L".json";
    }

    std::ofstream ofs(jsonPath);
    if (ofs) {
        ofs << metadataJson;
        ofs.close();
    }
}

} // namespace Irufemi
