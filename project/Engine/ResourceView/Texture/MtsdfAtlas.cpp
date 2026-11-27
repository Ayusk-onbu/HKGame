#include "MtsdfAtlas.h"
#include "SRVManager.h"
#include "ResourceFunc.h"
#include "externals/DirectXTex/d3dx12.h"
#include <cassert>
#include <cstring>

MtsdfAtlas::~MtsdfAtlas() {
    Finalize();
}

bool MtsdfAtlas::Initialize(
    ID3D12Device* device,
    const std::string& fontFilePath,
    uint32_t atlasSize,
    double glyphScale,
    double pxRange) {
    assert(device != nullptr);
    Finalize();

    device_ = device;
    atlasSize_ = atlasSize;

    // 1. フォントファイルのロード
    if (!font_.Load(fontFilePath, glyphScale, pxRange)) {
        return false;
    }

    // 2. アトラス用テクスチャリソースの作成（リニア RGBA8 / ミップなし）
    D3D12_RESOURCE_DESC texDesc{};
    texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    texDesc.Width = atlasSize_;
    texDesc.Height = atlasSize_;
    texDesc.DepthOrArraySize = 1;
    texDesc.MipLevels = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; // 距離場なので絶対に _SRGB にしない
    texDesc.SampleDesc.Count = 1;
    texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    texDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    HRESULT hr = device_->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &texDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, // 初期状態はシェーダー読み取り可能状態
        nullptr,
        IID_PPV_ARGS(&atlasResource_)
    );
    if (FAILED(hr)) {
        return false;
    }
    atlasResource_->SetName(L"MtsdfFontAtlas");

    // 3. SRVManager からデスクリプタスロットを確保して SRV を作成
    srvAllocation_ = SRVManager::GetInstance()->Allocate();

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MipLevels = 1;
    srvDesc.Texture2D.MostDetailedMip = 0;

    device_->CreateShaderResourceView(atlasResource_.Get(), &srvDesc, srvAllocation_.cpu);

    return true;
}

void MtsdfAtlas::Finalize() {
    if (srvAllocation_.IsValid()) {
        SRVManager::GetInstance()->Free(srvAllocation_.index);
        srvAllocation_ = SRVAllocation{};
    }
    uploadBufferHistory_.clear();
    pendingUploads_.clear();
    glyphCache_.clear();
    atlasResource_.Reset();
    font_.Unload();

    cursorX_ = 0;
    cursorY_ = 0;
    currentRowHeight_ = 0;
}

const CachedGlyph* MtsdfAtlas::GetOrAddGlyph(char32_t codepoint) {
    // すでにキャッシュ済みならそれを返す
    auto it = glyphCache_.find(codepoint);
    if (it != glyphCache_.end()) {
        return &it->second;
    }

    // 未登録なら CPU 側で MTSDF ビットマップを生成
    GlyphData generated;
    if (!font_.GenerateGlyph(codepoint, generated)) {
        return nullptr;
    }

    CachedGlyph cached{};
    cached.codepoint = codepoint;
    cached.isWhitespace = generated.isWhitespace;
    cached.advance = static_cast<float>(generated.advance);
    cached.planeLeft = static_cast<float>(generated.planeLeft);
    cached.planeBottom = static_cast<float>(generated.planeBottom);
    cached.planeRight = static_cast<float>(generated.planeRight);
    cached.planeTop = static_cast<float>(generated.planeTop);

    // 空白文字（スペース等）以外はアトラス上の座標を確保してアップロード待ちへ積む
    if (!generated.isWhitespace) {
        uint32_t dstX = 0;
        uint32_t dstY = 0;
        if (!AllocateAtlasSpace(static_cast<uint32_t>(generated.width), static_cast<uint32_t>(generated.height), dstX, dstY)) {
            assert(false && "MTSDF Font Atlas is full!");
            return nullptr;
        }

        const float invAtlas = 1.0f / static_cast<float>(atlasSize_);
        cached.u0 = static_cast<float>(dstX) * invAtlas;
        cached.v0 = static_cast<float>(dstY) * invAtlas;
        cached.u1 = static_cast<float>(dstX + generated.width) * invAtlas;
        cached.v1 = static_cast<float>(dstY + generated.height) * invAtlas;

        PendingUpload upload{};
        upload.glyph = std::move(generated);
        upload.dstX = dstX;
        upload.dstY = dstY;
        pendingUploads_.push_back(std::move(upload));
    }

    auto [insertedIt, _] = glyphCache_.emplace(codepoint, cached);
    return &insertedIt->second;
}

void MtsdfAtlas::PreloadText(const std::string& utf8Text) {
    auto codepoints = MtsdfFont::DecodeUtf8(utf8Text);
    for (char32_t cp : codepoints) {
        if (cp == U'\n' || cp == U'\r') continue;
        GetOrAddGlyph(cp);
    }
}

bool MtsdfAtlas::AllocateAtlasSpace(uint32_t width, uint32_t height, uint32_t& outX, uint32_t& outY) {
    uint32_t paddedW = width + padding_;
    uint32_t paddedH = height + padding_;

    // 右端を超える場合は次の行（棚）へ折り返す
    if (cursorX_ + paddedW > atlasSize_) {
        cursorX_ = 0;
        cursorY_ += currentRowHeight_;
        currentRowHeight_ = 0;
    }

    // 下端を超える場合は満杯
    if (cursorY_ + paddedH > atlasSize_) {
        return false;
    }

    outX = cursorX_;
    outY = cursorY_;

    cursorX_ += paddedW;
    if (paddedH > currentRowHeight_) {
        currentRowHeight_ = paddedH;
    }

    return true;
}

void MtsdfAtlas::FlushUploads(ID3D12GraphicsCommandList* commandList) {
    // 過去のフレームの Upload バッファを一定数残して自動解放
    while (uploadBufferHistory_.size() >= kMaxUploadHistory) {
        uploadBufferHistory_.pop_front();
    }

    if (pendingUploads_.empty() || !commandList || !atlasResource_) {
        return;
    }

    // 1. 全文字分の必要な Upload バッファ合計サイズを計算
    //    - 1行のバイト数(RowPitch)は 256B アライメント
    //    - 各文字の配置開始位置(Offset)は 512B アライメント
    struct UploadLayout {
        size_t offset = 0;
        uint32_t rowPitch = 0;
    };
    std::vector<UploadLayout> layouts(pendingUploads_.size());

    size_t totalBytes = 0;
    for (size_t i = 0; i < pendingUploads_.size(); ++i) {
        const auto& g = pendingUploads_[i].glyph;
        // 512バイト境界へ切り上げ
        totalBytes = (totalBytes + (D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1))
            & ~(static_cast<size_t>(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) - 1);

        // 256バイト境界へ切り上げ
        uint32_t unalignedRowPitch = static_cast<uint32_t>(g.width) * 4;
        uint32_t alignedRowPitch = (unalignedRowPitch + (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1))
            & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);

        layouts[i].offset = totalBytes;
        layouts[i].rowPitch = alignedRowPitch;

        totalBytes += static_cast<size_t>(alignedRowPitch) * g.height;
    }

    // 2. Upload ヒープバッファを作成し、CPU側からピクセルデータを書き込む
    Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer = CreateBufferResource(device_, totalBytes);
    uploadBuffer->SetName(L"MtsdfAtlasUploadBuffer");

    uint8_t* mappedData = nullptr;
    D3D12_RANGE readRange{ 0, 0 };
    HRESULT hr = uploadBuffer->Map(0, &readRange, reinterpret_cast<void**>(&mappedData));
    assert(SUCCEEDED(hr));

    for (size_t i = 0; i < pendingUploads_.size(); ++i) {
        const auto& g = pendingUploads_[i].glyph;
        const auto& layout = layouts[i];
        const uint32_t srcRowBytes = static_cast<uint32_t>(g.width) * 4;

        uint8_t* dstBase = mappedData + layout.offset;
        const uint8_t* srcBase = g.rgbaPixels.data();

        for (int y = 0; y < g.height; ++y) {
            std::memcpy(dstBase + static_cast<size_t>(y) * layout.rowPitch,
                srcBase + static_cast<size_t>(y) * srcRowBytes,
                srcRowBytes);
        }
    }
    uploadBuffer->Unmap(0, nullptr);

    // 3. アトラスリソースを GENERIC_READ -> COPY_DEST へ遷移
    auto barrierToCopy = CD3DX12_RESOURCE_BARRIER::Transition(
        atlasResource_.Get(),
        D3D12_RESOURCE_STATE_GENERIC_READ,
        D3D12_RESOURCE_STATE_COPY_DEST
    );
    commandList->ResourceBarrier(1, &barrierToCopy);

    // 4. 各文字の領域をアトラス上の指定座標へコピー
    for (size_t i = 0; i < pendingUploads_.size(); ++i) {
        const auto& item = pendingUploads_[i];
        const auto& layout = layouts[i];

        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        footprint.Offset = layout.offset;
        footprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        footprint.Footprint.Width = static_cast<UINT>(item.glyph.width);
        footprint.Footprint.Height = static_cast<UINT>(item.glyph.height);
        footprint.Footprint.Depth = 1;
        footprint.Footprint.RowPitch = layout.rowPitch;

        CD3DX12_TEXTURE_COPY_LOCATION dstLoc(atlasResource_.Get(), 0);
        CD3DX12_TEXTURE_COPY_LOCATION srcLoc(uploadBuffer.Get(), footprint);

        commandList->CopyTextureRegion(&dstLoc, item.dstX, item.dstY, 0, &srcLoc, nullptr);
    }

    // 5. アトラスリソースを COPY_DEST -> GENERIC_READ へ戻す
    auto barrierToRead = CD3DX12_RESOURCE_BARRIER::Transition(
        atlasResource_.Get(),
        D3D12_RESOURCE_STATE_COPY_DEST,
        D3D12_RESOURCE_STATE_GENERIC_READ
    );
    commandList->ResourceBarrier(1, &barrierToRead);

    // Uploadバッファを履歴に退避し、待機リストをクリア
    uploadBufferHistory_.push_back(std::move(uploadBuffer));
    pendingUploads_.clear();
}