#pragma once
#include "Component.h"
#include "Engine/Objects/DrawManager.h"
#include "MyGui.h"
#include <string>
#include <vector>
#include <unordered_map>

enum class UISpaceMode {
	Screen2D, // 2Dスクリーン空間（Ortho）
	World3D   // 3Dワールド空間（Perspective）
};

enum class UIVisualType {
	QuadOnly,     // UiQuadDrawer（単色・グラデーション・角丸・枠線・テクスチャ）
	SpriteOnly,   // SpriteModel / 枠なしテクスチャ表示
	TextOnly,     // MtsdfTextDrawer（文字のみ・データバインディング対応）
	Composite,    // 背景Quad/Texture ＋ テキスト（ボタンや枠付きラベル）
	Gauge,        // バインド値 (current / max) に応じて伸縮するHP/時間ゲージ
	MyGuiPanel    // MyGui のウィンドウ＆スクロール機能を使用
};

// 9点アンカー基準位置（親UIまたは画面全体のどこを原点にするか）
enum class UIAnchor : int {
	TopLeft = 0, TopCenter = 1, TopRight = 2,
	MiddleLeft = 3, Center = 4, MiddleRight = 5,
	BottomLeft = 6, BottomCenter = 7, BottomRight = 8
};

// 選択・ホバー時のフォーカスアウトライン枠スタイル
enum class FocusFrameStyle : int {
	None = 0,           // なし
	FullRect = 1,       // 全周四角枠
	CornerBrackets = 2, // 四隅のL字ブラケット（┏ ┓ ┗ ┛）
	DoubleFrame = 3     // 全周細枠 ＋ 四隅ブラケット（ワイルズ風）
};

// ゲージ（UIVisualType::Gauge）の伸縮方向
enum class UIFillDirection : int {
	LeftToRight = 0,
	RightToLeft = 1,
	BottomToTop = 2,
	TopToBottom = 3
};

// World3D のカメラ正面向き（ビルボード）モード
enum class World3DBillboardMode : int {
	None = 0,          // 回転しない（ワールド配置のまま）
	FullBillboard = 1, // カメラに完全正面向き
	YAxisBillboard = 2 // Y軸回転のみカメラ向き（看板・頭上バー向け）
};

// 子UIの自動整列レイアウトモード
enum class UILayoutType : int {
	None = 0,       // 手動配置
	Vertical = 1,   // 縦並び
	Horizontal = 2, // 横並び
	Grid = 3        // グリッド（折り返し）配置
};

// アンカー＆ピボット解決済みの2Dスクリーン矩形データ
struct ComputedUIRect {
	Vector2 topLeft{ 0.0f, 0.0f };
	Vector2 bottomRight{ 0.0f, 0.0f };
	Vector2 size{ 0.0f, 0.0f };
	Vector2 anchorOrigin{ 0.0f, 0.0f }; // アンカー基準点（スクリーン座標）
	Vector2 pivotPoint{ 0.0f, 0.0f };   // ピボット基準点（スクリーン座標）
};

class UIComponent;

// =========================================================
// UI間のフォーカス移動（ID 1 -> ID 2）とマウス/パッド入力を統括するハブ
// =========================================================
class UINavigationManager : public ISingleton<UINavigationManager> {
public:
	friend ISingleton<UINavigationManager>;
	~UINavigationManager() { isDestroyed_ = true; }

public:
	void RegisterComponent(UIComponent* ui);
	void UnregisterComponent(UIComponent* ui);

	void RegisterUI(int uiId, UIComponent* ui);
	void UnregisterUI(int uiId, UIComponent* ui);

	// 毎フレーム入力を評価（マウス最前面ヒット判定、十字キー/スティック遷移、決定、キャンセル）
	void UpdateNavigation();

	void SetFocusedId(int uiId);
	int GetFocusedId() const { return focusedUiId_; }

	// 最前面でマウスホバーされているUIか判定（UpdateNavigation呼び出し済みの場合）
	bool IsTopHovered(const UIComponent* ui) const;
	bool HasEvaluatedHover() const { return hasEvaluatedHover_; }

	// 指定した親オブジェクト直下の子UIComponent一覧を取得
	std::vector<UIComponent*> GetChildUIComponents(DynamicObject* parentObj) const;

private:
	void EvaluateTopHoveredUI();

private:
	std::vector<UIComponent*> allComponents_;
	std::unordered_map<int, UIComponent*> uiMap_;
	UIComponent* topHoveredUi_ = nullptr;
	bool hasEvaluatedHover_ = false;
	int focusedUiId_ = -1;
	float navCooldown_ = 0.0f;
	bool isDestroyed_ = false;
};

// =========================================================
// DynamicObject にアタッチする統合 UI コンポーネント
// =========================================================
class UIComponent : public Component {
	friend class UINavigationManager;

public:
	UIComponent() = default;
	~UIComponent() override;

	void Initialize() override;
	void Update(float deltaTime) override;
	void DrawUI() override;
	std::string GetComponentName() const override { return "UIComponent"; }
	json Serialize() const override;
	void Deserialize(const json& j) override;

	// --- 外部・イベントからの操作 ---
	void TriggerClick();
	void SetFocused(bool focused);
	bool IsFocused() const { return isFocused_; }
	bool IsHovered() const { return isHovered_; }
	bool IsPressed() const { return isPressed_; }
	bool IsFocusedOrHovered() const { return isFocused_ || isHovered_; }

	// --- フェード・アルファ制御（親から子へ自動伝播） ---
	void SetAlpha(float alpha);
	float GetAlpha() const { return alpha_; }
	float GetEffectiveAlpha() const;
	void FadeIn(float duration = 0.25f);
	void FadeOut(float duration = 0.25f, bool deactivateOnComplete = false);

	// --- レイアウト計算（アンカー＆ピボット解決済み矩形を取得） ---
	ComputedUIRect ComputeScreenRect(const Vector2& screenSize = { 1280.0f, 720.0f }) const;

	// --- アクセサ（コード・エディタギズモ連携用） ---
	UISpaceMode GetSpaceMode() const { return spaceMode_; }
	void SetSpaceMode(UISpaceMode mode) { spaceMode_ = mode; }

	UIVisualType GetVisualType() const { return visualType_; }
	void SetVisualType(UIVisualType type) { visualType_ = type; }

	int GetUIId() const { return uiId_; }
	void SetUIId(int id);

	bool IsSelectable() const { return isSelectable_; }
	void SetSelectable(bool selectable) { isSelectable_ = selectable; }

	Vector2 GetSize() const { return size_; }
	void SetSize(const Vector2& size) { size_ = size; }

	UIAnchor GetAnchor() const { return anchor_; }
	void SetAnchor(UIAnchor anchor) { anchor_ = anchor; }

	Vector2 GetPivot() const { return pivot_; }
	void SetPivot(const Vector2& pivot) { pivot_ = pivot; }

	int GetLayer() const { return layer_; }
	void SetLayer(int layer) { layer_ = layer; }

	const std::string& GetTextureName() const { return textureName_; }
	void SetTextureName(const std::string& name) { textureName_ = name; }

	const std::string& GetTextTemplate() const { return textTemplate_; }
	void SetTextTemplate(const std::string& text) { textTemplate_ = text; }

	// スライダー操作
	bool IsSlider() const { return isSlider_; }
	float GetSliderValue() const { return sliderValue_; }
	void SetSliderValue(float val);

	// トグル / セレクター操作
	bool IsSelector() const { return isSelector_; }
	int GetSelectorIndex() const { return selectorIndex_; }
	void SetSelectorIndex(int index);
	void StepSelector(int delta);
	std::string GetCurrentSelectorOption() const;

private:
	// --- 空間別描画ルート（DrawManager経由でエンジンの描画キューへ登録） ---
	void RenderScreen2D(const ComputedUIRect& rect, float effectiveAlpha);
	void RenderWorld3D(float effectiveAlpha);

	// --- パーツ別描画サブルーチン ---
	void DrawQuadOrSprite2D(const ComputedUIRect& rect, const Vector4& activeColor, bool isSpriteOnly, float effectiveAlpha);
	void DrawGauge2D(const ComputedUIRect& rect, const Vector4& activeColor, float effectiveAlpha);
	void DrawFocusOutline2D(const ComputedUIRect& rect, float effectiveAlpha);
	void DrawText2DContent(const ComputedUIRect& rect, float effectiveAlpha);
	void DrawMyGuiPanelContent(const ComputedUIRect& rect, float effectiveAlpha);

	// --- 判定・入力・アニメーション・レイアウトヘルパー ---
	uint32_t ResolveTextureIndex() const;
	std::string ResolveDisplayText() const;
	bool TryProjectWorldToScreen(Vector2& outScreenPos) const;
	Matrix4x4 BuildBillboardWorldMatrix(const Matrix4x4& rawWorldMat) const;

	bool CheckHit2D(const Vector2& topLeft, const Vector2& boxSize) const;
	bool CheckHit3D(const Matrix4x4& worldMat, const Vector2& worldSize, float* outDistance = nullptr) const;
	void ProcessPointerInput2D(const ComputedUIRect& rect);
	void ProcessPointerInput3D(const Matrix4x4& effectiveWorldMat);

	void UpdateFadeAnimation(float deltaTime);
	void UpdateGaugeFromBinding(float deltaTime);
	void UpdateSliderInteraction(const ComputedUIRect& rect);
	void ApplyChildAutoLayout();
	void TriggerUISound(const std::string& soundName) const;

	// アンカーの正規化座標 (0.0 ~ 1.0) を取得
	static Vector2 GetAnchorNormalized(UIAnchor anchor);
	static Vector4 ApplyAlpha(const Vector4& color, float alpha);

private:
	// === 基本空間・ビジュアルモード ===
	UISpaceMode spaceMode_ = UISpaceMode::Screen2D;
	UIVisualType visualType_ = UIVisualType::Composite;

	// === ID ＆ ナビゲーション遷移 ===
	int uiId_ = 0;               // 自身のID（例: 1）
	int navUpId_ = -1;           // 上入力で飛ぶID
	int navDownId_ = -1;         // 下入力で飛ぶID（例: 2）
	int navLeftId_ = -1;         // 左入力で飛ぶID
	int navRightId_ = -1;        // 右入力で飛ぶID
	bool isSelectable_ = false;  // ボタン/選択可能UIか
	bool blockRaycast_ = true;   // true で背後のUIへのマウスクリック通過を防ぐ

	// === 押下時のアクション（コードレス遷移・イベント発火） ===
	std::string onClickEventName_ = "";      // 押したら発火するイベント（例: "OpenOption"）
	std::string hideFolderOnClick_ = "";     // 押したら非表示にするフォルダ（例: "TitleMenu"）
	std::string showFolderOnClick_ = "";     // 押したら表示するフォルダ（例: "OptionMenu"）
	int focusIdAfterClick_ = -1;             // 押した後にフォーカスを移す先のID

	// === 操作音（SE）フック ===
	std::string onFocusSound_ = "SE_UI_Cursor";
	std::string onClickSound_ = "SE_UI_Decide";
	std::string onCancelSound_ = "SE_UI_Cancel";

	// === レイアウト・アンカー・ピボット・サイズ ===
	UIAnchor anchor_ = UIAnchor::TopLeft;
	Vector2 pivot_ = { 0.0f, 0.0f };         // (0,0)=左上, (0.5,0.5)=中心, (1,1)=右下
	Vector2 size_ = { 240.0f, 56.0f };       // 2Dならpx、3Dならワールド単位(m)
	int layer_ = 1;
	float pixelScale3D_ = 0.005f;            // MyGuiPanel 3D時のスケール

	// === 自動整列レイアウト（親UIとして子UIを自動配置） ===
	UILayoutType layoutType_ = UILayoutType::None;
	Vector2 layoutPadding_ = { 12.0f, 12.0f };
	Vector2 layoutSpacing_ = { 10.0f, 10.0f };
	int layoutGridColumns_ = 4;
	bool layoutAutoNavLink_ = true;

	// === アルファ（不透明度）伝播 ＆ フェード演出 ===
	float alpha_ = 1.0f;
	float fadeTargetAlpha_ = 1.0f;
	float fadeSpeed_ = 0.0f;
	bool deactivateOnFadeOut_ = false;

	// === World3D ビルボード ＆ 3D→2D投影HUD ===
	World3DBillboardMode billboardMode_ = World3DBillboardMode::None;
	bool projectWorldToScreen2D_ = false;
	Vector3 worldProjectionOffset_ = { 0.0f, 1.5f, 0.0f };
	bool hideWhenBehindCamera_ = true;

	// === テクスチャ・Quad設定（UiQuadDrawer / SpriteModel） ===
	std::string textureName_ = "";           // 空なら単色Quad、指定ありならテクスチャ表示
	Vector4 normalColor_ = { 0.15f, 0.20f, 0.28f, 0.90f };
	Vector4 bottomColor_ = { 0.10f, 0.14f, 0.20f, 0.95f };
	Vector4 hoverColor_ = { 0.28f, 0.42f, 0.62f, 0.98f };
	Vector4 selectedColor_ = { 0.85f, 0.55f, 0.15f, 1.00f };
	Vector4 pressedColor_ = { 0.62f, 0.38f, 0.08f, 1.00f };
	Vector4 borderColor_ = { 0.60f, 0.70f, 0.85f, 1.00f };
	float cornerRadius_ = 6.0f;
	float borderWidth_ = 1.5f;

	// === 選択時フォーカスアウトライン枠（FullRect / CornerBrackets / DoubleFrame） ===
	FocusFrameStyle focusFrameStyle_ = FocusFrameStyle::DoubleFrame;
	Vector4 focusOutlineColor_ = { 0.98f, 0.82f, 0.38f, 1.0f };
	float focusOutlineOffset_ = 5.0f;        // 本体からの外側余白 (px)
	float focusOutlineWidth_ = 2.0f;         // 枠線の太さ (px)
	float focusBracketLength_ = 14.0f;       // 四隅L字ブラケットの長さ (px)
	float focusPulseSpeed_ = 4.5f;           // 呼吸アニメーション速度 (0で固定)
	float focusAnimTimer_ = 0.0f;

	// === テキスト設定（MtsdfTextDrawer + DataBindingHub 自動展開） ===
	std::string textTemplate_ = "Sample UI";
	float fontSize_ = 22.0f;
	Vector2 textOffset_ = { 0.0f, 0.0f };
	TextAlign textAlign_ = TextAlign::Center;
	Vector4 textColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 textOutlineColor_ = { 0.0f, 0.0f, 0.0f, 1.0f };
	float textOutlineWidth_ = 0.12f;

	// === ゲージ用バインディングキー ＆ 遅延追従赤ゲージ ===
	float fillAmount_ = 1.0f;                          // 現在の割合 (0.0 ~ 1.0)
	UIFillDirection fillDirection_ = UIFillDirection::LeftToRight;
	std::string valueBindKey_ = "Player.HP";
	std::string maxValueBindKey_ = "Player.MaxHP";
	Vector4 gaugeFillColor_ = { 0.20f, 0.80f, 0.35f, 1.0f };
	Vector4 gaugeBgColor_ = { 0.04f, 0.04f, 0.05f, 0.80f };

	bool useDelayedGauge_ = true;                      // ダメージ時の遅延追従ゲージ有効化
	float delayedFillAmount_ = 1.0f;
	float delayedGaugeDelay_ = 0.30f;                  // 追従開始までの遅延時間 (秒)
	float delayedGaugeTimer_ = 0.0f;
	float delayedGaugeSpeed_ = 1.8f;                   // 追従速度 (割合/秒)
	Vector4 delayedGaugeColor_ = { 0.88f, 0.18f, 0.18f, 0.95f };

	// === インタラクティブスライダー ===
	bool isSlider_ = false;                            // true で左右キー・ドラッグ操作可能なスライダー化
	float sliderValue_ = 1.0f;
	float sliderMin_ = 0.0f;
	float sliderMax_ = 1.0f;
	float sliderStep_ = 0.05f;
	std::string sliderOutputBindKey_ = "";             // 変更値を書き込む DataBindingHub キー
	std::string onValueChangedEvent_ = "";             // 値変更時に発火するイベント名

	// === トグル（ON/OFF）＆ セレクター（左右切替オプション） ===
	bool isSelector_ = false;                          // true で選択肢切替モード化
	std::vector<std::string> selectorOptions_ = { "OFF", "ON" };
	int selectorIndex_ = 0;
	bool selectorShowArrows_ = true;                   // "< ON >" のように矢印を表示するか
	std::string selectorOutputBindKey_ = "";           // 選択インデックスを書き込むキー

	// === MyGuiPanel 連携用（スクロール対応） ===
	float myGuiMaxHeight_ = 300.0f;
	bool myGuiNoTitleBar_ = false;
	std::vector<std::string> myGuiTextLines_;          // スクロール表示するテキスト行リスト

	// === 内部ランタイム状態 ===
	bool isHovered_ = false;
	bool isFocused_ = false;
	bool isPressed_ = false;
	bool isDraggingSlider_ = false;
	bool wasHovered_ = false;
};