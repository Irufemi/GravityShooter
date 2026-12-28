#pragma once
#include "Core/Utility/ErrorUtility.h"
#include "Core/Utility/Log.h"
#include <d3d12.h>
#include <wrl.h>
#include <algorithm>
#include <array>
#include <vector>
#include <cstdint>
#include <cassert>
#include <iostream>
#include <limits>
#include <string>
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DeferredResource.h"

namespace Irufemi {

/**
 * @class DynamicConstantBuffer
 * @brief エンジン全体で共有される巨大な定数バッファを管理するクラス
 * @details 数万オブジェクトの定数データを1つの ID3D12Resource で管理し、
 * 各オブジェクトにはインデックスのみを割り当てます。
 */
template <typename T> class DynamicConstantBuffer {
public:
    /// @brief 割り当て失敗・未割り当てを示す無効インデックス
    static constexpr uint32_t kInvalidIndex = (std::numeric_limits<uint32_t>::max)();

    /// @brief コンストラクタ・デストラクタ（破棄時に自動アンマップ）
    DynamicConstantBuffer() = default;
    ~DynamicConstantBuffer() {
        Unmap();
    }

    /// @brief コピー禁止
    DynamicConstantBuffer(const DynamicConstantBuffer&) = delete;
    DynamicConstantBuffer& operator=(const DynamicConstantBuffer&) = delete;

    /**
     * @brief バッファの初期化
     * @param dxCommon DirectX基盤
     * @param capacity 確保する最大要素数（例: 65536）
     */
    void Initialize(DirectXCommon* dxCommon, uint32_t capacity) {
        IRUFEMI_ASSERT(dxCommon != nullptr);
        dxCommon_ = dxCommon;
        capacity_ = capacity;
        inUse_.assign(capacity_, false);
        // 定数バッファは256バイトアライメント必須
        elementAlignedSize_ = (sizeof(T) + 255) & ~255;

        for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
            resources_[i] = dxCommon_->CreateBufferResource(elementAlignedSize_ * capacity_);
            HRESULT hr = resources_[i]->Map(0, nullptr, reinterpret_cast<void**>(&mappedRawData_[i]));
            ASSERT_IF_FAILED(hr);
        }
    }

    /**
     * @brief 完了したフェンスのインデックスを回収する
     */
    void GarbageCollect() {
        if (!dxCommon_ || !dxCommon_->GetFence() || pendingFree_.empty()) {
            return;
        }
        uint64_t completed = dxCommon_->GetFence()->GetCompletedValue();
        auto it = std::remove_if(pendingFree_.begin(), pendingFree_.end(), [this, completed](const PendingFree& p) {
            if (p.fence <= completed) {
                freeIndices_.push_back(p.index);
                return true;
            }
            return false;
        });
        pendingFree_.erase(it, pendingFree_.end());
    }

    /**
     * @brief 定数バッファの1ブロックを割り当てる
     * @return 割り当てられたインデックス
     */
    uint32_t Allocate() {
        GarbageCollect();
        if (!freeIndices_.empty()) {
            uint32_t index = freeIndices_.back();
            freeIndices_.pop_back();
            inUse_[index] = true;
            return index;
        }

        // 上限超過チェック (Graceful Degradation: 0番スロット破壊・二重解放を防ぐため無効インデックスを返却)
        if (nextIndex_ >= capacity_) {
            IRUFEMI_ASSERT(false && "DynamicConstantBuffer capacity exceeded!");
            Log::OutPutLog(std::cerr, "[DynamicConstantBuffer] Error: Capacity exceeded! capacity = " +
                                          std::to_string(capacity_) + "\n");
            return kInvalidIndex;
        }

        uint32_t index = nextIndex_++;
        inUse_[index] = true;

        // 使用率80%警告 (一度だけ通知)
        if (!warnedHighUsage_ && capacity_ > 0 && nextIndex_ >= (capacity_ * 8 / 10)) {
            warnedHighUsage_ = true;
            Log::OutPutLog(std::cerr, "[DynamicConstantBuffer] Warning: High buffer utilization detected (>80%): " +
                                          std::to_string(nextIndex_) + " / " + std::to_string(capacity_) + "\n");
        }

        return index;
    }

    /**
     * @brief 使用終わったインデックスを返却する
     * @param index 返却するインデックス
     */
    void Free(uint32_t index) {
        if (index == kInvalidIndex || index >= capacity_) {
            return;
        }
        IRUFEMI_ASSERT(inUse_[index] && "DynamicConstantBuffer double-free detected!");
        inUse_[index] = false;

        if (dxCommon_ && dxCommon_->GetFence()) {
            // GPU の実行完了を待ってから再利用する（インフライトデータ破壊防止）
            uint64_t safeFence = dxCommon_->GetCurrentFrameFenceValue();
            pendingFree_.push_back({safeFence, index});
        } else {
            freeIndices_.push_back(index);
        }
    }

    /**
     * @brief データを更新する
     * @param index 対象のインデックス
     * @param data 書き込むデータ
     * @param frameIndex 対象のフレームバッファ
     */
    void Update(uint32_t index, const T& data, uint32_t frameIndex) {
        if (index == kInvalidIndex) {
            return;
        }
        if (index >= capacity_ || frameIndex >= kMaxFramesInFlight) {
            IRUFEMI_ASSERT(false && "DynamicConstantBuffer::Update: Index out of bounds or buffer not allocated");
            return;
        }
        T* ptr = reinterpret_cast<T*>(mappedRawData_[frameIndex] + index * elementAlignedSize_);
        *ptr = data;
    }

    /**
     * @brief GPU仮想アドレスを取得する
     * @param index 対象のインデックス
     * @param frameIndex 対象のフレームバッファ
     * @return D3D12_GPU_VIRTUAL_ADDRESS
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetGPUVirtualAddress(uint32_t index, uint32_t frameIndex) const {
        if (index >= capacity_ || frameIndex >= kMaxFramesInFlight || !resources_[frameIndex]) {
            return 0;
        }
        return resources_[frameIndex]->GetGPUVirtualAddress() + index * elementAlignedSize_;
    }

    /** @name 診断・監視API */
    ///@{
    /** @brief バッファの最大収容要素数を取得する */
    uint32_t GetCapacity() const {
        return capacity_;
    }
    /** @brief 現在アクティブに割り当てられている要素数を取得する */
    uint32_t GetAllocatedCount() const {
        return nextIndex_ - static_cast<uint32_t>(freeIndices_.size());
    }
    /** @brief 現在利用可能な空き要素数を取得する */
    uint32_t GetFreeCount() const {
        return (capacity_ - nextIndex_) + static_cast<uint32_t>(freeIndices_.size());
    }
    ///@}

private:
    /**
     * @brief Unmap を実行する。
     */
    void Unmap() {
        for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
            if (resources_[i] && mappedRawData_[i]) {
                resources_[i]->Unmap(0, nullptr);
                mappedRawData_[i] = nullptr;
            }
        }
    }

private:
    /**
     * @struct PendingFree
     * @brief GPU実行完了後にフリーリストへ返却する動的定数バッファスロット情報
     */
    struct PendingFree {
        uint64_t fence = 0;
        uint32_t index = 0;
    };

    std::array<DeferredResource, kMaxFramesInFlight> resources_;
    std::array<uint8_t*, kMaxFramesInFlight> mappedRawData_ = {nullptr};
    std::vector<uint32_t> freeIndices_;
    std::vector<PendingFree> pendingFree_;
    std::vector<bool> inUse_;
    uint32_t nextIndex_ = 0;
    uint32_t capacity_ = 0;
    size_t elementAlignedSize_ = 0;
    DirectXCommon* dxCommon_ = nullptr;
    bool warnedHighUsage_ = false;
};

} // namespace Irufemi
