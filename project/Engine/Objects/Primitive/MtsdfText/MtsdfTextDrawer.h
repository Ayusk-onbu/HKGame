#pragma once
#include "Structures.h"
#include "WorldTransform.h"
#include "../Base/PrimitiveBaseModel.h"
#include "MtsdfAtlas.h"
#include <string>

// テキストの横揃え基準
enum class TextAlign {
    Left,   // 左揃え（指定座標が左端）
    Center, // 中央揃え（指定座標が横方向の中心・回転の軸に最適）
    Right   // 右揃え（指定座標が右端）
};

// GPU へ送る1文字分のインスタンスデータ (HLSLの StructuredBuffer と一致させる)
struct GlyphInstanceForGPU {
    Matrix4x4 WVP;
    Vector4 localRect;
    Vector4 uvRect;
    Vector4 color;
    Vector4 outlineColor;
    float outlineWidth;
    float padding[3];
};

// CPU 側で毎フレーム積む1文字分の描画データ
struct GlyphInstanceData {
    Matrix4x4 WVP;
    Vector4 localRect;
    Vector4 uvRect;
    Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
    Vector4 outlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    float outlineWidth = 0.0f;
    bool is3D = false; // true: 3Dワールド空間(深度テストあり), false: 2D UI(最前面)
};

enum class TextOutlinePreset {
    None,       // アウトラインなし（小さい文字・高密度テキスト・注釈向け）
    Thin,       // 細縁（通常のUIラベル・ステータス表示向け）
    Standard,   // 標準縁（ボタン・中見出し向け）
    Heavy,      // 極太縁（タイトルロゴ・強調ダメージ数値向け）
    Custom      // 手動指定
};

// テキスト描画オプション
struct TextDrawStyle {
    Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
    Vector4 outlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    float outlineWidth = 0.08f;
    float lineSpacing = 1.2f;

    // true の場合、fontSize が小さいときに自動でアウトラインを細く（13px以下でOFF）する
    bool autoScaleOutline = true;

    // --- プリセット生成ヘルパー ---
    static TextDrawStyle Flat(const Vector4& textColor = { 1, 1, 1, 1 }) {
        return { textColor, { 0, 0, 0, 0 }, -1.0f, 1.2f, false }; // 縁も影もなし
    }
    static TextDrawStyle NoOutline(const Vector4& textColor = { 1, 1, 1, 1 }) {
        return { textColor, { 0, 0, 0, 0 }, 0.0f, 1.2f, false };  // 縁なし・影のみ
    }
    static TextDrawStyle Thin(const Vector4& textColor = { 1, 1, 1, 1 }, const Vector4& outColor = { 0.04f, 0.04f, 0.05f, 0.90f }) {
        return { textColor, outColor, 0.045f, 1.2f, true };
    }
    static TextDrawStyle Standard(const Vector4& textColor = { 1, 1, 1, 1 }, const Vector4& outColor = { 0.03f, 0.03f, 0.04f, 0.95f }) {
        return { textColor, outColor, 0.11f, 1.2f, true };
    }
    static TextDrawStyle Heavy(const Vector4& textColor = { 1, 1, 1, 1 }, const Vector4& outColor = { 0.02f, 0.02f, 0.03f, 1.0f }) {
        return { textColor, outColor, 0.20f, 1.2f, true };
    }
};

class MtsdfTextDrawer : public PrimitiveBaseModel<GlyphInstanceForGPU, GlyphInstanceData> {
public:
    void Initialize(Fngine* engine, uint32_t numInstance) override;

    /// <summary>
    /// 使用するフォントファイルをロードして初期化する
    /// </summary>
    bool LoadFont(const std::string& fontFilePath, uint32_t atlasSize = 2048);

    /// <summary>
    /// 2Dスクリーン座標（左上原点 px）に UTF-8 文字列を描画予約する（斜め回転・揃え対応）
    /// </summary>
    /// <param name="rotationRad">回転角度（ラジアン、時計回り）</param>
    void DrawText2D(
        const std::string& utf8Text,
        const Vector2& position,
        float fontSize,
        const TextDrawStyle& style = {},
        float rotationRad = 0.0f,
        TextAlign align = TextAlign::Left
    );

    /// <summary>
    /// 3Dワールド空間に UTF-8 文字列を描画予約する（WorldTransform 指定版）
    /// </summary>
    /// <param name="fontSize">ワールド空間での1文字の基準高さ（例: 1.0f = 1m）</param>
    void DrawText3D(
        const std::string& utf8Text,
        const WorldTransform& worldTransform,
        float fontSize = 1.0f,
        const TextDrawStyle& style = {},
        TextAlign align = TextAlign::Center
    );

    /// <summary>
    /// 3Dワールド空間に UTF-8 文字列を描画予約する（ワールド行列直接指定版）
    /// </summary>
    void DrawText3D(
        const std::string& utf8Text,
        const Matrix4x4& worldMatrix,
        float fontSize = 1.0f,
        const TextDrawStyle& style = {},
        TextAlign align = TextAlign::Center
    );

    /// <summary>
    /// 画面解像度を設定する（デフォルト: 1280 x 720）
    /// </summary>
    void SetScreenSize(float width, float height);

    /// <summary>
    /// ドロップシャドウの有効/無効と見た目を設定する
    /// </summary>
    void SetDropShadow(bool enabled, const Vector4& color = { 0.0f, 0.0f, 0.0f, 0.5f }, const Vector2& uvOffset = { -0.0007f, -0.0007f });

    MtsdfAtlas& GetAtlas() { return atlas_; }

    /// <summary>
    /// 指定した文字列を描画したときの横幅（px / ワールド単位）を計測する
    /// </summary>
    float MeasureTextWidth(const std::string& utf8Text, float fontSize);

protected:
    // 3D(深度あり) -> 2D(最前面) の順に並ぶようソートし、2回のDrawInstancedで一括描画する
    void SortInstances() override;
    GlyphInstanceForGPU ConvertToGPUData(const GlyphInstanceData& data) override;

private:
    // 共通の文字列レイアウト＆インスタンス登録処理
    void AddTextInternal(
        const std::string& utf8Text,
        const Matrix4x4& wvp,
        float fontSize,
        const TextDrawStyle& style,
        TextAlign align,
        bool is3D
    );

    // 2Dの回転・平行移動・正射影を合成したWVP行列を作成
    Matrix4x4 Make2DWVP(const Vector2& position, float rotationRad) const;

private:
    struct TextGlobalCBData {
        float pxRange;
        float shadowEnabled;
        Vector2 shadowOffset;
        Vector4 shadowColor;
    };

    MtsdfAtlas atlas_;
    Vector2 screenSize_ = { 1280.0f, 720.0f };

    Microsoft::WRL::ComPtr<ID3D12Resource> globalCBResource_;
    TextGlobalCBData* globalCBData_ = nullptr;

    // ===============
    // 【 ImGui専用 】
    // ===============
public:
    static bool DrawTextStylePicker(const char* label, TextDrawStyle& style, float* fontSize = nullptr);

    static bool DrawTextStylePicker(
        const char* label,
        Vector4& textColor,
        Vector4& outlineColor,
        float& outlineWidth,
        float* fontSize = nullptr
    );
};