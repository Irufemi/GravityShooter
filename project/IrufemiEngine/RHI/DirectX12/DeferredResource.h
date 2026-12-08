#pragma once

#include <cstddef>
#include <d3d12.h>
#include <utility>
#include <wrl.h>

namespace Irufemi {

class DirectXCommon;

/**
 * @class DeferredResource
 * @brief GPU フェンス完了後まで ID3D12Resource の解放を自動遅延する RAII スマートハンドル
 * @details デストラクタ・再代入・Reset() のすべてで自動的に DirectXCommon::ReleaseAfterFence() へ
 *          所有権を移譲するため、各レンダリングクラスでの手動遅延解放コードおよび解放漏れを根絶します。
 *          サイズは ComPtr<ID3D12Resource> と同じ 8 バイト（ゼロオーバーヘッド）。
 *          ※SwapChain バックバッファのように ResizeBuffers 前の即時解放が必須なリソースには使用せず、
 *            通常の ComPtr<ID3D12Resource> を明示的に使用してください。
 */
class DeferredResource {
public:
    /**
     * @brief 遅延解放先の DirectXCommon インスタンスを登録・解除する（DirectXCommon の Initialize / Finalize 専用）
     * @param[in] dxCommon 登録先（終了時は nullptr）
     */
    static void SetReleaseSink(DirectXCommon* dxCommon) noexcept;

    /**
     * @brief 現在登録されている遅延解放先を取得する
     */
    static DirectXCommon* GetReleaseSink() noexcept;

    DeferredResource() noexcept = default;
    DeferredResource(std::nullptr_t) noexcept {}
    DeferredResource(Microsoft::WRL::ComPtr<ID3D12Resource> resource) noexcept : resource_(std::move(resource)) {}
    explicit DeferredResource(ID3D12Resource* resource) noexcept : resource_(resource) {}

    ~DeferredResource() {
        Reset();
    }

    // 所有権を一意に保つためコピー禁止・ムーブ専用
    DeferredResource(const DeferredResource&) = delete;
    DeferredResource& operator=(const DeferredResource&) = delete;

    DeferredResource(DeferredResource&& other) noexcept = default;

    DeferredResource& operator=(DeferredResource&& other) noexcept {
        if (this != &other) {
            Reset();
            resource_ = std::move(other.resource_);
        }
        return *this;
    }

    DeferredResource& operator=(Microsoft::WRL::ComPtr<ID3D12Resource> resource) noexcept {
        if (resource_.Get() != resource.Get()) {
            Reset();
            resource_ = std::move(resource);
        }
        return *this;
    }

    DeferredResource& operator=(ID3D12Resource* resource) noexcept {
        if (resource_.Get() != resource) {
            Reset();
            resource_ = resource;
        }
        return *this;
    }

    DeferredResource& operator=(std::nullptr_t) noexcept {
        Reset();
        return *this;
    }

    /**
     * @brief 保持中のリソースを遅延解放キューへ移譲して空にする
     */
    void Reset() noexcept;

    /**
     * @brief 旧リソースを遅延解放した上で新規受け取り用のアドレスを返す
     */
    ID3D12Resource** ReleaseAndGetAddressOf() noexcept {
        Reset();
        return resource_.GetAddressOf();
    }

    ID3D12Resource* Get() const noexcept {
        return resource_.Get();
    }

    ID3D12Resource* operator->() const noexcept {
        return resource_.Get();
    }

    const Microsoft::WRL::ComPtr<ID3D12Resource>& GetComPtr() const noexcept {
        return resource_;
    }

    explicit operator bool() const noexcept {
        return resource_ != nullptr;
    }

    bool operator==(std::nullptr_t) const noexcept {
        return resource_ == nullptr;
    }

    bool operator!=(std::nullptr_t) const noexcept {
        return resource_ != nullptr;
    }

private:
    Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
};

} // namespace Irufemi
