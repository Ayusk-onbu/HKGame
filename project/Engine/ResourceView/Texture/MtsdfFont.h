#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace msdfgen {
	class FreetypeHandle;
	class FontHandle;
}

// 1文字文のMTSDF生成結果とレイアウト情報
struct GlyphData {
    char32_t codepoint = 0;         // Unicode コードポイント (UTF-32)
    bool isWhitespace = false;      // スペース等の空白文字か（trueならテクスチャ書き込み不要）

    // --- テクスチャ転送用データ ---
    int width = 0;                  // 生成された画像の幅 (px)
    int height = 0;                 // 生成された画像の高さ (px)
    std::vector<uint8_t> rgbaPixels;// RGBA8 ピクセル配列 (DirectX12用に上下反転済み)

    // --- 描画レイアウト用メトリクス (1.0 EM = 基準フォントサイズ で正規化済み) ---
    double advance = 0.0;           // 次の文字へカーソルを進める横幅
    double planeLeft = 0.0;         // 現在のカーソルXからの左端オフセット
    double planeBottom = 0.0;       // ベースラインからの下端オフセット
    double planeRight = 0.0;        // 現在のカーソルXからの右端オフセット
    double planeTop = 0.0;          // ベースラインからの上端オフセット
};

// フォント全体の縦方向メトリクス
struct FontMetricsData {
    double ascender = 0.0;          // ベースラインから上端までの高さ
    double descender = 0.0;         // ベースラインから下端までの深さ（通常は負の値）
    double lineHeight = 0.0;        // 1行の高さ（改行時のY移動量）
};

class MtsdfFont {
public:
    MtsdfFont() = default;
    ~MtsdfFont();

    // コピー禁止
    MtsdfFont(const MtsdfFont&) = delete;
    MtsdfFont& operator=(const MtsdfFont&) = delete;

    /// <summary>
    /// TTF / OTF フォントファイルを読み込む
    /// </summary>
    /// <param name="fontFilePath">フォントファイルのパス (例: "Resources/Fonts/NotoSansJP-Regular.ttf")</param>
    /// <param name="glyphScale">1文字あたりの基準生成解像度 (推奨: 40.0 ~ 48.0)</param>
    /// <param name="pxRange">距離場の幅 px (縁取りを太くしたい場合は 6.0 ~ 8.0)</param>
    bool Load(const std::string& fontFilePath, double glyphScale = 48.0, double pxRange = 6.0);

    /// <summary>
    /// リソースの解放
    /// </summary>
    void Unload();

    /// <summary>
    /// 指定した1文字 (UTF-32) の MTSDF データを生成する
    /// </summary>
    bool GenerateGlyph(char32_t codepoint, GlyphData& outGlyph) const;

    /// <summary>
    /// UTF-8 文字列を UTF-32 (char32_t) の配列に変換するヘルパー
    /// </summary>
    static std::vector<char32_t> DecodeUtf8(const std::string& utf8Text);

    const FontMetricsData& GetMetrics() const { return metrics_; }
    double GetPxRange() const { return pxRange_; }

private:
    msdfgen::FreetypeHandle* ftHandle_ = nullptr;
    msdfgen::FontHandle* fontHandle_ = nullptr;

    FontMetricsData metrics_{};
    double glyphScale_ = 48.0;
    double pxRange_ = 6.0;
};