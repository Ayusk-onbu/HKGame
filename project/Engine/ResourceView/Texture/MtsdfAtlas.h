#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include <deque>
#include <d3d12.h>
#include <wrl.h>
#include "ShaderResourceView.h"
#include "MtsdfFont.h"

/// <summary>
/// アトラス上に登録済みの1文字分の描画情報（UV座標＋レイアウトメトリクス）
/// </summary>
struct CachedGlyph {
    char32_t codepoint = 0;
    bool isWhitespace = false;

    // アトラス上のUV座標 (0.0 ~ 1.0)
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;

    // 描画レイアウト用メトリクス (1.0 EM = 基準フォントサイズ)
    float advance = 0.0f;
    float planeLeft = 0.0f;
    float planeBottom = 0.0f;
    float planeRight = 0.0f;
    float planeTop = 0.0f;
};

/// <summary>
/// MTSDF グリフを動的にパッキングし、DirectX 12 テクスチャへ転送するアトラス管理クラス
/// </summary>
class MtsdfAtlas {
public:
    MtsdfAtlas() = default;
    ~MtsdfAtlas();

    MtsdfAtlas(const MtsdfAtlas&) = delete;
    MtsdfAtlas& operator=(const MtsdfAtlas&) = delete;

    /// <summary>
    /// アトラス用テクスチャと SRV を初期化する
    /// </summary>
    /// <param name="device">ID3D12Device*</param>
    /// <param name="fontFilePath">TTF/OTF フォントパス</param>
    /// <param name="atlasSize">アトラスの縦横解像度 (推奨: 2048)</param>
    /// <param name="glyphScale">1文字あたりの生成解像度 (推奨: 48.0)</param>
    /// <param name="pxRange">距離場の幅 px (推奨: 6.0)</param>
    bool Initialize(
        ID3D12Device* device,
        const std::string& fontFilePath,
        uint32_t atlasSize = 2048,
        double glyphScale = 48.0,
        double pxRange = 6.0
    );

    /// <summary>
    /// リソースと SRV スロットを解放する
    /// </summary>
    void Finalize();

    /// <summary>
    /// 指定文字のキャッシュを取得する（未登録ならその場で生成し、アップロード予約に入れる）
    /// </summary>
    const CachedGlyph* GetOrAddGlyph(char32_t codepoint);

    /// <summary>
    /// 文字列内の全文字を事前にキャッシュ登録する（ロード時の一括登録用）
    /// </summary>
    void PreloadText(const std::string& utf8Text);

    /// <summary>
    /// 未転送の文字データをまとめて GPU テクスチャへコピーするコマンドを積む
    /// （フレームの描画コマンド記録中、かつ描画パスに入る前に毎フレーム呼ぶ）
    /// </summary>
    void FlushUploads(ID3D12GraphicsCommandList* commandList);

    // --- 描画・シェーダー連携用ゲッター ---
    D3D12_GPU_DESCRIPTOR_HANDLE GetHandleGPU() const { return srvAllocation_.gpu; }
    uint32_t GetSrvIndex() const { return srvAllocation_.index; }
    uint32_t GetAtlasSize() const { return atlasSize_; }
    float GetPxRange() const { return static_cast<float>(font_.GetPxRange()); }
    const FontMetricsData& GetFontMetrics() const { return font_.GetMetrics(); }

private:
    struct PendingUpload {
        GlyphData glyph;
        uint32_t dstX = 0;
        uint32_t dstY = 0;
    };

    // Shelf（棚）パッキングで空き領域を確保する
    bool AllocateAtlasSpace(uint32_t width, uint32_t height, uint32_t& outX, uint32_t& outY);

private:
    ID3D12Device* device_ = nullptr;
    MtsdfFont font_;

    Microsoft::WRL::ComPtr<ID3D12Resource> atlasResource_;
    SRVAllocation srvAllocation_{};

    uint32_t atlasSize_ = 2048;
    uint32_t padding_ = 2; // 隣接文字とのバイリニア補間混入を防ぐ隙間(px)

    // Shelf パッキング用カーソル
    uint32_t cursorX_ = 0;
    uint32_t cursorY_ = 0;
    uint32_t currentRowHeight_ = 0;

    // 文字キャッシュとアップロード待ちキュー
    std::unordered_map<char32_t, CachedGlyph> glyphCache_;
    std::vector<PendingUpload> pendingUploads_;

    // GPU実行完了前にUploadバッファが破棄されるのを防ぐ遅延解放キュー
    std::deque<Microsoft::WRL::ComPtr<ID3D12Resource>> uploadBufferHistory_;
    static constexpr size_t kMaxUploadHistory = 4;
};