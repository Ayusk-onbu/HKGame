#pragma once
#include "Structures.h"
#include "WorldTransform.h"
#include "Engine/Objects/DrawManager.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

// ウィンドウの見た目・挙動フラグ（| で複数組み合わせ可能）
enum class MyGuiWindowFlags : uint32_t {
    None = 0,
    NoTitleBar = 1 << 0, // 上部のタイトルバーを非表示（フチなし上端）
    NoBorder = 1 << 1, // 外周の枠線を非表示
    NoBackground = 1 << 2, // 背景パネルを非表示（HUDや完全透明枠用）
    NoMove = 1 << 3  // ドラッグ移動を禁止（ゲーム内UI固定用）
};

inline MyGuiWindowFlags operator|(MyGuiWindowFlags a, MyGuiWindowFlags b) {
    return static_cast<MyGuiWindowFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline bool HasFlag(MyGuiWindowFlags flags, MyGuiWindowFlags target) {
    return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(target)) != 0;
}

/// <summary>
/// 毎フレーム MyGui に渡す入力データ
/// </summary>
struct MyGuiInput {
    Vector2 mousePos = { 0.0f, 0.0f };       // マウス座標（左上原点 px）
    float wheelDelta = 0.0f;                 // マウスホイール回転量（上回転で正、下回転で負）
    bool mouseDown = false;                  // 左クリック押しっぱなし
    bool mouseTriggered = false;             // 左クリック押した瞬間
    bool mouseReleased = false;              // 左クリック離した瞬間

    // 3D 空間 UI のマウス判定用（BeginWindow3D を使う場合にセット）
    Vector2 screenSize = { 1280.0f, 720.0f };
    Matrix4x4 viewMatrix = Matrix4x4::Make::Identity();
    Matrix4x4 projectionMatrix = Matrix4x4::Make::Identity();
};

/// <summary>
/// UI全体のカラーテーマ設定
/// </summary>
struct MyGuiTheme {
    // ウィンドウ背景（縦グラデーション ＋ オプションテクスチャ）
    Vector4 windowBgTop = { 0.10f, 0.12f, 0.16f, 0.90f };
    Vector4 windowBgBottom = { 0.08f, 0.10f, 0.14f, 0.92f };
    Vector4 windowBorder = { 0.32f, 0.38f, 0.48f, 0.95f };
    float windowCornerRadius = 6.0f;
    float windowBorderWidth = 1.5f;
    uint32_t windowBgTexture = UINT32_MAX;

    // タイトルバー
    Vector4 titleBarBgTop = { 0.18f, 0.26f, 0.38f, 0.96f };
    Vector4 titleBarBgBottom = { 0.14f, 0.20f, 0.30f, 0.96f };
    Vector4 titleBarActive = { 0.24f, 0.36f, 0.54f, 0.98f };

    // ボタン
    Vector4 buttonNormalTop = { 0.22f, 0.26f, 0.34f, 0.95f };
    Vector4 buttonNormalBottom = { 0.17f, 0.20f, 0.27f, 0.95f };
    Vector4 buttonHovered = { 0.30f, 0.42f, 0.60f, 0.98f };
    Vector4 buttonActive = { 0.18f, 0.52f, 0.82f, 1.00f };
    float widgetCornerRadius = 4.0f;

    // スライダー・ゲージ
    Vector4 sliderTrack = { 0.07f, 0.09f, 0.12f, 0.95f };
    Vector4 sliderFill = { 0.24f, 0.56f, 0.88f, 0.95f };
    Vector4 sliderGrab = { 0.85f, 0.90f, 0.98f, 1.00f };

    // テキスト
    Vector4 textColor = { 0.95f, 0.96f, 0.98f, 1.00f };
    Vector4 textOutlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    float textOutlineWidth = 0.0f;

    static MyGuiTheme Default() {
        return MyGuiTheme{};
    }

    static MyGuiTheme Japanese(uint32_t washiTextureIndex = UINT32_MAX) {
        MyGuiTheme t{};
        bool useTexture = washiTextureIndex != UINT32_MAX;
        t.windowBgTop = useTexture ? Vector4{ 0.95f, 0.92f, 0.85f, 0.94f } : Vector4{ 0.08f, 0.09f, 0.13f, 0.94f };
        t.windowBgBottom = useTexture ? Vector4{ 0.85f, 0.80f, 0.72f, 0.96f } : Vector4{ 0.04f, 0.05f, 0.08f, 0.96f };
        t.windowBorder = { 0.82f, 0.68f, 0.30f, 0.98f };
        t.windowCornerRadius = 2.0f;
        t.windowBorderWidth = 2.0f;
        t.windowBgTexture = washiTextureIndex;

        t.titleBarBgTop = { 0.14f, 0.18f, 0.26f, 0.98f };
        t.titleBarBgBottom = { 0.09f, 0.12f, 0.18f, 0.98f };
        t.titleBarActive = { 0.22f, 0.28f, 0.40f, 1.00f };

        t.buttonNormalTop = { 0.16f, 0.16f, 0.20f, 0.95f };
        t.buttonNormalBottom = { 0.11f, 0.11f, 0.14f, 0.95f };
        t.buttonHovered = { 0.76f, 0.22f, 0.18f, 0.96f };
        t.buttonActive = { 0.90f, 0.32f, 0.22f, 1.00f };
        t.widgetCornerRadius = 2.0f;

        t.sliderTrack = { 0.06f, 0.06f, 0.08f, 0.95f };
        t.sliderFill = { 0.82f, 0.64f, 0.24f, 0.98f };
        t.sliderGrab = { 0.96f, 0.92f, 0.82f, 1.00f };

        if (useTexture) {
            t.textColor = { 0.10f, 0.09f, 0.08f, 1.00f };
            t.textOutlineWidth = 0.35f;
            t.textOutlineColor = { 1.00f, 1.00f, 1.00f, 0.9f };
        }
        else {
            t.textColor = { 0.96f, 0.94f, 0.88f, 1.00f };
            t.textOutlineColor = { 0.05f, 0.04f, 0.03f, 0.9f };
            t.textOutlineWidth = 0.06f;
        }
        return t;
    }
};

/// <summary>
/// Releaseビルドでも動作する ImGui 代替 兼 2D/3D ゲーム内UIシステム
/// </summary>
class MyGui {
public:
    static MyGui* GetInstance() {
        static MyGui instance;
        return &instance;
    }

    void BeginFrame(const MyGuiInput& input);
    void EndFrame();
    void SetTheme(const MyGuiTheme& theme) { theme_ = theme; }

    // ==========================================
    //  2D ウィンドウ制御（スクリーンUI・斜めUI）
    // ==========================================
    bool BeginWindow(
        const std::string& title,
        const Vector2& defaultPos = { 40.0f, 40.0f },
        float width = 300.0f,
        float rotationRad = 0.0f,
        MyGuiWindowFlags flags = MyGuiWindowFlags::None,
        float maxHeight = 640.0f
    );

    // ==========================================
    //  3D ウィンドウ制御（ワールド空間UI・看板・浮遊パネル）
    // ==========================================
    bool BeginWindow3D(
        const std::string& title,
        const WorldTransform& worldTransform,
        float widthPx = 300.0f,
        float pixelScale = 0.005f,
        MyGuiWindowFlags flags = MyGuiWindowFlags::None
    );

    bool BeginWindow3D(
        const std::string& title,
        const Matrix4x4& worldMatrix,
        float widthPx = 300.0f,
        float pixelScale = 0.005f,
        MyGuiWindowFlags flags = MyGuiWindowFlags::None
    );

    void EndWindow();

    // ==========================================
    //  ウィジェット（2D / 3D 共通）
    // ==========================================
    void Text(const std::string& text, const Vector4& color = { -1.0f, -1.0f, -1.0f, -1.0f });
    void Separator();
    bool Button(const std::string& label, const Vector2& size = { 0.0f, 28.0f });
    bool Checkbox(const std::string& label, bool* value);
    bool SliderFloat(const std::string& label, float* value, float minVal, float maxVal, const char* format = "%.2f");
    void ProgressBar(float fraction, const std::string& overlayText = "", float height = 20.0f);

    void SetScrollToBottom(bool autoFollowOnly = true);
    void TextLinesClipped(const std::vector<std::pair<std::string, Vector4>>& lines);
    bool IsWindowHovered()const;
    Vector2 GetWindowPos() const;
    void SetWindowPos(const Vector2& pos);

    // レイアウト制御
    void SameLine(float offsetFromStartX = 0.0f, float spacing = -1.0f);
    bool CollapsingHeader(const std::string& label, bool defaultOpen = true);

    // 数値・整数・ベクトル入力
    bool SliderInt(const std::string& label, int* value, int minVal, int maxVal);
    bool DragFloat(const std::string& label, float* value, float speed = 0.01f, float minVal = 0.0f, float maxVal = 0.0f, const char* format = "%.3f");
    bool DragFloat2(const std::string& label, float values[2], float speed = 0.01f, float minVal = 0.0f, float maxVal = 0.0f, const char* format = "%.3f");
    bool DragFloat3(const std::string& label, float values[3], float speed = 0.01f, float minVal = 0.0f, float maxVal = 0.0f, const char* format = "%.3f");

    // カラーピッカー（色プレビュー ＋ 折りたたみRGBスライダー ＋ ワンクリック髪色パレット）
    bool ColorEdit3(const std::string& label, float col[3], bool showPresets = true);

    // ドロップダウン選択
    bool Combo(const std::string& label, int* currentItem, const std::vector<std::string>& items);

    // テクスチャ画像表示（表示のみ）
    void Image(
        uint32_t textureIndex,
        const Vector2& size = { 0.0f, 100.0f },
        const Vector4& tintColor = { 1.0f, 1.0f, 1.0f, 1.0f },
        const Vector4& uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }
    );

    // クリックできる画像ボタン（ゲーム内アイコン選択・キャラメイクサムネイル用）
    bool ImageButton(
        const std::string& idStr,
        uint32_t textureIndex,
        const Vector2& size = { 64.0f, 64.0f },
        const Vector4& tintColor = { 1.0f, 1.0f, 1.0f, 1.0f },
        const Vector4& uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }
    );

    bool WantCaptureMouse() const { return wantCaptureMouse_; }
    MyGuiTheme& GetTheme() { return theme_; }

private:
    MyGui() = default;

    struct WindowState {
        Vector2 pos = { 40.0f, 40.0f };
        float lastHeight = 120.0f;
        float contentHeight = 120.0f;
        float scrollY = 0.0f;
        bool isCollapsed = false;
        bool isDragging = false;
        Vector2 dragOffset = { 0.0f, 0.0f };
        bool autoScroll = true;
        bool isHovered = false;
    };

    struct DeferredPopupQuad {
        Vector2 localPos;
        Vector2 size;
        UiQuadStyle style;
    };

    struct DeferredPopupText {
        std::string text;
        Vector2 localPos;
        float fontSize = 15.0f;
        TextDrawStyle style;
        TextAlign align = TextAlign::Left;
    };

    uint32_t HashId(const std::string& str) const;

    // 座標変換・ヒット判定（2D / 3D 自動切り替え）
    Vector2 GetCurrentWindowLocalMouse() const;
    bool IsLocalRectHovered(const Vector2& localPos, const Vector2& size, bool isScrollableContent = true) const;
    Vector2 WindowLocalToScreen2D(const Vector2& localPos) const;

    // 3D パネル上のローカル座標からワールド行列を生成
    Matrix4x4 Make3DElementWorldMatrix(const Vector2& localTopLeft, float zOffset) const;

    // 2D / 3D 共通の描画ヘルパー
    void DrawPanelQuad(const Vector2& localPos, const Vector2& size, const UiQuadStyle& style, int layer = 1, bool isScrollableContent = true);
    void DrawPanelText(const std::string& textStr, const Vector2& localPos, float fontSize, const TextDrawStyle& style, TextAlign align = TextAlign::Left, int layer = 2, bool isScrollableContent = true);

    Vector2 GetCursorPos() const;
    void AdvanceCursor(float itemWidth, float itemHeight);

private:
    MyGuiInput input_{};
    MyGuiTheme theme_{};

    std::unordered_map<uint32_t, WindowState> windows_;

    uint32_t activeWidgetId_ = 0;
    uint32_t hoveredWidgetId_ = 0;
    bool wantCaptureMouse_ = false;

    // 現在構築中のウィンドウコンテキスト
    bool inWindow_ = false;
    bool is3DWindow_ = false;
    uint32_t currentWindowId_ = 0;
    WindowState* currentWindow_ = nullptr;
    float currentWindowWidth_ = 300.0f;
    float currentMaxHeight_ = 640.0f;
    float currentHeaderOffset_ = 0.0f;
    float currentRotation_ = 0.0f;
    float cursorY_ = 0.0f;
    bool isMouseConsumed_ = false;

    // SameLine 用カーソル状態
    float cursorX_ = kPadding;
    float prevItemEndX_ = kPadding;
    float prevItemTopY_ = 0.0f;
    float prevItemBottomY_ = 0.0f;
    bool isSameLine_ = false;

    // DragFloat 用状態
    float dragStartMouseX_ = 0.0f;
    float dragStartValue_ = 0.0f;

    // 折りたたみヘッダー・コンボボックスの開閉状態
    std::unordered_map<uint32_t, bool> openStates_;
    uint32_t activeComboId_ = 0;
    std::vector<DeferredPopupQuad> popupQuads_;
    std::vector<DeferredPopupText> popupTexts_;

    // 3D ウィンドウ用コンテキスト
    Matrix4x4 currentWorldMatrix_ = Matrix4x4::Make::Identity();
    float currentPixelScale_ = 0.005f;
    bool has3DMouseHit_ = false;
    Vector2 cached3DLocalMouse_ = { -99999.0f, -99999.0f };

    static constexpr float kTitleBarHeight = 28.0f;
    static constexpr float kPadding = 10.0f;
    static constexpr float kItemSpacing = 6.0f;
    static constexpr float kFontSize = 17.0f;
};