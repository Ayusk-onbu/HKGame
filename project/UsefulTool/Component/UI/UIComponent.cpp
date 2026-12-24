#include "UIComponent.h"
#include "DynamicObject.h"
#include "../SRTAnimation/SRTAnimationComponent.h"
#include "DataBindingHub.h"
#include "EventManager.h"
#include "DynamicObjectManager.h"
#include "TextureManager.h"
#include "CameraSystem.h"
#include "InputManager.h"
#include "Chronos.h"
#include "MathUtils.h"
#include <algorithm>
#include <cmath>

namespace {
	// エディタ（ImGuiウィンドウ上）にマウスが乗っているか判定（Releaseでは常にfalse）
	bool IsMouseCapturedByEditor() {
#ifdef USE_IMGUI
		return ImGui::GetIO().WantCaptureMouse;
#else
		return false;
#endif
	}
}

// =========================================================
// UINavigationManager 実装
// =========================================================
void UINavigationManager::RegisterComponent(UIComponent* ui) {
	if (!ui) return;
	if (std::find(allComponents_.begin(), allComponents_.end(), ui) == allComponents_.end()) {
		allComponents_.push_back(ui);
	}
}

void UINavigationManager::UnregisterComponent(UIComponent* ui) {
	if (isDestroyed_ || this == nullptr) return;
	auto it = std::remove(allComponents_.begin(), allComponents_.end(), ui);
	allComponents_.erase(it, allComponents_.end());
	if (topHoveredUi_ == ui) {
		topHoveredUi_ = nullptr;
	}
}

void UINavigationManager::RegisterUI(int uiId, UIComponent* ui) {
	if (uiId >= 0 && ui) {
		uiMap_[uiId] = ui;
	}
}

void UINavigationManager::UnregisterUI(int uiId, UIComponent* ui) {
	if (isDestroyed_ || this == nullptr) {
		return;
	}

	auto it = uiMap_.find(uiId);
	if (it != uiMap_.end() && it->second == ui) {
		uiMap_.erase(it);
	}
	if (focusedUiId_ == uiId) {
		focusedUiId_ = -1;
	}
}

void UINavigationManager::SetFocusedId(int uiId) {
	if (focusedUiId_ == uiId) return;

	if (auto it = uiMap_.find(focusedUiId_); it != uiMap_.end() && it->second) {
		it->second->SetFocused(false);
	}

	focusedUiId_ = uiId;

	if (auto it = uiMap_.find(focusedUiId_); it != uiMap_.end() && it->second) {
		it->second->SetFocused(true);
		it->second->TriggerUISound(it->second->onFocusSound_);
	}
}

bool UINavigationManager::IsTopHovered(const UIComponent* ui) const {
	return (topHoveredUi_ != nullptr && topHoveredUi_ == ui);
}

std::vector<UIComponent*> UINavigationManager::GetChildUIComponents(DynamicObject* parentObj) const {
	std::vector<UIComponent*> result;
	if (!parentObj) return result;

	for (UIComponent* ui : allComponents_) {
		if (!ui || !ui->master_) continue;
		if (ui->master_->GetParent() == parentObj && ui->master_->IsActiveInHierarchy()) {
			result.push_back(ui);
		}
	}

	// uiId_ が設定されていれば ID 順で安定ソート
	std::stable_sort(result.begin(), result.end(), [](const UIComponent* a, const UIComponent* b) {
		return a->GetUIId() < b->GetUIId();
		});
	return result;
}

void UINavigationManager::EvaluateTopHoveredUI() {
	hasEvaluatedHover_ = true;
	topHoveredUi_ = nullptr;

	if (IsMouseCapturedByEditor()) {
		return;
	}

	int best2DLayer = INT_MIN;
	UIComponent* best2DUi = nullptr;

	float best3DDist = 1e30f;
	UIComponent* best3DUi = nullptr;

	for (UIComponent* ui : allComponents_) {
		if (!ui || !ui->master_ || !ui->master_->IsActiveInHierarchy()) continue;
		if (!ui->isSelectable_ && !ui->blockRaycast_) continue;
		if (ui->visualType_ == UIVisualType::MyGuiPanel) continue;
		if (ui->GetEffectiveAlpha() <= 0.001f) continue;

		if (ui->spaceMode_ == UISpaceMode::Screen2D || ui->projectWorldToScreen2D_) {
			if (ui->projectWorldToScreen2D_) {
				Vector2 dummy{};
				if (!ui->TryProjectWorldToScreen(dummy)) continue;
			}
			ComputedUIRect rect = ui->ComputeScreenRect();
			if (ui->CheckHit2D(rect.topLeft, rect.size)) {
				if (ui->layer_ >= best2DLayer) {
					best2DLayer = ui->layer_;
					best2DUi = ui;
				}
			}
		}
		else {
			Matrix4x4 effectiveMat = ui->BuildBillboardWorldMatrix(ui->master_->GetTransform().GetMatWorld());
			float hitDist = 0.0f;
			if (ui->CheckHit3D(effectiveMat, ui->size_, &hitDist)) {
				if (hitDist < best3DDist) {
					best3DDist = hitDist;
					best3DUi = ui;
				}
			}
		}
	}

	if (best2DUi) {
		topHoveredUi_ = best2DUi->isSelectable_ ? best2DUi : nullptr;
	}
	else if (best3DUi) {
		topHoveredUi_ = best3DUi->isSelectable_ ? best3DUi : nullptr;
	}
}

void UINavigationManager::UpdateNavigation() {
	// 1. 最前面マウスホバーUIを評価
	EvaluateTopHoveredUI();

	float dt = Chronos::GetInstance()->GetDeltaTime();
	if (navCooldown_ > 0.0f) {
		navCooldown_ -= dt;
	}

	// 2. アクティブかつ選択可能な最小IDのUIを自動フォーカス（未選択時や非表示化時）
	if (focusedUiId_ < 0 || uiMap_.find(focusedUiId_) == uiMap_.end() ||
		!uiMap_[focusedUiId_]->master_ || !uiMap_[focusedUiId_]->master_->IsActiveInHierarchy() ||
		uiMap_[focusedUiId_]->GetEffectiveAlpha() <= 0.001f) {
		int firstId = INT_MAX;
		for (auto& [id, ui] : uiMap_) {
			if (ui && ui->isSelectable_ && ui->master_ && ui->master_->IsActiveInHierarchy() &&
				ui->GetEffectiveAlpha() > 0.001f) {
				if (id < firstId) {
					firstId = id;
				}
			}
		}
		if (firstId != INT_MAX) {
			SetFocusedId(firstId);
		}
	}

	auto it = uiMap_.find(focusedUiId_);
	if (it == uiMap_.end() || !it->second) return;
	UIComponent* current = it->second;
	if (!current->master_ || !current->master_->IsActiveInHierarchy()) return;

	auto& key = InputManager::GetKey();
	auto& pad = InputManager::GetGamePad(0);
	auto& mouse = InputManager::GetMouse();

	// 3. 十字キー / WASD / スティックによる ID 遷移（およびスライダー・セレクター操作）
	if (navCooldown_ <= 0.0f) {
		int nextId = -1;
		bool moveLeft = key.PressedKey(DIK_LEFT) || key.PressedKey(DIK_A) || pad.IsPressed(XINPUT_GAMEPAD_DPAD_LEFT) || pad.GetLeftStickX() < -0.6f;
		bool moveRight = key.PressedKey(DIK_RIGHT) || key.PressedKey(DIK_D) || pad.IsPressed(XINPUT_GAMEPAD_DPAD_RIGHT) || pad.GetLeftStickX() > 0.6f;

		if (key.PressedKey(DIK_UP) || key.PressedKey(DIK_W) || pad.IsPressed(XINPUT_GAMEPAD_DPAD_UP) || pad.GetLeftStickY() > 0.6f) {
			nextId = current->navUpId_;
		}
		else if (key.PressedKey(DIK_DOWN) || key.PressedKey(DIK_S) || pad.IsPressed(XINPUT_GAMEPAD_DPAD_DOWN) || pad.GetLeftStickY() < -0.6f) {
			nextId = current->navDownId_;
		}
		else if (moveLeft) {
			if (current->isSlider_ && current->navLeftId_ < 0) {
				current->SetSliderValue(current->sliderValue_ - current->sliderStep_);
				current->TriggerUISound(current->onFocusSound_);
				navCooldown_ = 0.08f;
			}
			else if (current->isSelector_ && current->navLeftId_ < 0) {
				current->StepSelector(-1);
				current->TriggerUISound(current->onFocusSound_);
				navCooldown_ = 0.16f;
			}
			else {
				nextId = current->navLeftId_;
			}
		}
		else if (moveRight) {
			if (current->isSlider_ && current->navRightId_ < 0) {
				current->SetSliderValue(current->sliderValue_ + current->sliderStep_);
				current->TriggerUISound(current->onFocusSound_);
				navCooldown_ = 0.08f;
			}
			else if (current->isSelector_ && current->navRightId_ < 0) {
				current->StepSelector(+1);
				current->TriggerUISound(current->onFocusSound_);
				navCooldown_ = 0.16f;
			}
			else {
				nextId = current->navRightId_;
			}
		}

		if (nextId >= 0 && uiMap_.count(nextId)) {
			SetFocusedId(nextId);
			navCooldown_ = 0.18f;
		}
	}

	// 4. 決定入力（Enter / Space / パッドA）
	if (key.PressedKey(DIK_RETURN) || key.PressedKey(DIK_SPACE) || pad.IsPressed(XINPUT_GAMEPAD_A)) {
		current->TriggerClick();
	}

	// 5. キャンセル入力（ESC / BackSpace / パッドB / マウス右クリック）
	bool rightClickCancel = (!IsMouseCapturedByEditor() && mouse.IsButtonTrigger(1));
	if (key.PressedKey(DIK_ESCAPE) || key.PressedKey(DIK_BACK) || pad.IsPressed(XINPUT_GAMEPAD_B) || rightClickCancel) {
		current->TriggerUISound(current->onCancelSound_);
		EventManager::GetInstance()->FireDynamicEvent("UI_OnCancel");
	}
}

// =========================================================
// UIComponent ライフサイクル・基本操作
// =========================================================
UIComponent::~UIComponent() {
	auto* nav = UINavigationManager::GetInstance();
	nav->UnregisterComponent(this);
	if (isSelectable_ && uiId_ >= 0) {
		nav->UnregisterUI(uiId_, this);
	}
}

void UIComponent::Initialize() {
	auto* nav = UINavigationManager::GetInstance();
	nav->RegisterComponent(this);
	if (isSelectable_ && uiId_ >= 0) {
		nav->RegisterUI(uiId_, this);
	}
}

void UIComponent::SetUIId(int id) {
	if (uiId_ == id) return;
	if (isSelectable_ && uiId_ >= 0) {
		UINavigationManager::GetInstance()->UnregisterUI(uiId_, this);
	}
	uiId_ = id;
	if (isSelectable_ && uiId_ >= 0) {
		UINavigationManager::GetInstance()->RegisterUI(uiId_, this);
	}
}

void UIComponent::SetFocused(bool focused) {
	if (isFocused_ != focused) {
		isFocused_ = focused;
		if (isFocused_) {
			focusAnimTimer_ = 0.0f;
		}
	}
}

void UIComponent::TriggerClick() {
	// セレクターモード時は押下で次の選択肢へ循環
	if (isSelector_) {
		StepSelector(+1);
	}

	TriggerUISound(onClickSound_);

	if (!onClickEventName_.empty()) {
		EventManager::GetInstance()->FireDynamicEvent(onClickEventName_);
	}
	if (!hideFolderOnClick_.empty()) {
		DynamicObjectManager::GetInstance()->SetFolderActive(hideFolderOnClick_, false);
	}
	if (!showFolderOnClick_.empty()) {
		DynamicObjectManager::GetInstance()->SetFolderActive(showFolderOnClick_, true);
	}
	if (focusIdAfterClick_ >= 0) {
		UINavigationManager::GetInstance()->SetFocusedId(focusIdAfterClick_);
	}
}

void UIComponent::TriggerUISound(const std::string& soundName) const {
	if (soundName.empty()) return;
	DynamicEventPayload payload;
	payload.Set("sound", soundName);
	EventManager::GetInstance()->FireDynamicEvent("UI_PlaySound", payload);
}

void UIComponent::SetSliderValue(float val) {
	float clamped = std::clamp(val, sliderMin_, sliderMax_);
	if (std::abs(clamped - sliderValue_) > 0.0001f) {
		sliderValue_ = clamped;
		float range = sliderMax_ - sliderMin_;
		fillAmount_ = (range > 0.0001f) ? ((sliderValue_ - sliderMin_) / range) : 0.0f;
		delayedFillAmount_ = fillAmount_;

		const std::string& outKey = !sliderOutputBindKey_.empty() ? sliderOutputBindKey_ : valueBindKey_;
		if (!outKey.empty()) {
			DataBindingHub::GetInstance()->TrySetValue(outKey, sliderValue_);
		}
		if (!onValueChangedEvent_.empty()) {
			DynamicEventPayload payload;
			payload.Set("value", sliderValue_);
			EventManager::GetInstance()->FireDynamicEvent(onValueChangedEvent_, payload);
		}
	}
}

void UIComponent::SetSelectorIndex(int index) {
	if (selectorOptions_.empty()) {
		selectorIndex_ = 0;
		return;
	}
	int count = static_cast<int>(selectorOptions_.size());
	int wrapped = ((index % count) + count) % count;
	selectorIndex_ = wrapped;

	if (!selectorOutputBindKey_.empty()) {
		DataBindingHub::GetInstance()->SetValue(selectorOutputBindKey_, static_cast<float>(selectorIndex_));
	}
	if (!onValueChangedEvent_.empty()) {
		DynamicEventPayload payload;
		payload.Set("index", static_cast<float>(selectorIndex_));
		payload.Set("option", selectorOptions_[selectorIndex_]);
		EventManager::GetInstance()->FireDynamicEvent(onValueChangedEvent_, payload);
	}
}

void UIComponent::StepSelector(int delta) {
	SetSelectorIndex(selectorIndex_ + delta);
}

std::string UIComponent::GetCurrentSelectorOption() const {
	if (selectorOptions_.empty()) return "";
	int idx = std::clamp(selectorIndex_, 0, static_cast<int>(selectorOptions_.size()) - 1);
	return selectorOptions_[idx];
}

// =========================================================
// アルファ伝播 ＆ フェード演出
// =========================================================
void UIComponent::SetAlpha(float alpha) {
	alpha_ = std::clamp(alpha, 0.0f, 1.0f);
	fadeTargetAlpha_ = alpha_;
	fadeSpeed_ = 0.0f;
	deactivateOnFadeOut_ = false;
}

float UIComponent::GetEffectiveAlpha() const {
	float total = std::clamp(alpha_, 0.0f, 1.0f);
	DynamicObject* curr = master_ ? master_->GetParent() : nullptr;
	while (curr) {
		if (auto* parentUI = curr->GetComponent<UIComponent>()) {
			total *= std::clamp(parentUI->alpha_, 0.0f, 1.0f);
		}
		curr = curr->GetParent();
	}
	return total;
}

void UIComponent::FadeIn(float duration) {
	if (master_ && !master_->IsActiveInHierarchy()) {
		master_->SetActive(true);
	}
	fadeTargetAlpha_ = 1.0f;
	deactivateOnFadeOut_ = false;
	if (duration <= 0.0001f) {
		alpha_ = 1.0f;
		fadeSpeed_ = 0.0f;
	}
	else {
		fadeSpeed_ = 1.0f / duration;
	}
}

void UIComponent::FadeOut(float duration, bool deactivateOnComplete) {
	fadeTargetAlpha_ = 0.0f;
	deactivateOnFadeOut_ = deactivateOnComplete;
	if (duration <= 0.0001f) {
		alpha_ = 0.0f;
		fadeSpeed_ = 0.0f;
		if (deactivateOnFadeOut_ && master_) {
			master_->SetActive(false);
		}
	}
	else {
		fadeSpeed_ = 1.0f / duration;
	}
}

void UIComponent::UpdateFadeAnimation(float deltaTime) {
	if (fadeSpeed_ <= 0.0f) return;

	if (alpha_ < fadeTargetAlpha_) {
		alpha_ = (std::min)(fadeTargetAlpha_, alpha_ + fadeSpeed_ * deltaTime);
	}
	else if (alpha_ > fadeTargetAlpha_) {
		alpha_ = (std::max)(fadeTargetAlpha_, alpha_ - fadeSpeed_ * deltaTime);
	}

	if (std::abs(alpha_ - fadeTargetAlpha_) <= 0.0001f) {
		alpha_ = fadeTargetAlpha_;
		fadeSpeed_ = 0.0f;
		if (deactivateOnFadeOut_ && alpha_ <= 0.0001f && master_) {
			master_->SetActive(false);
		}
	}
}

Vector4 UIComponent::ApplyAlpha(const Vector4& color, float alpha) {
	return { color.x, color.y, color.z, color.w * alpha };
}

// =========================================================
// レイアウト計算（9点アンカー・ピボット・3D→2D投影・自動整列）
// =========================================================
Vector2 UIComponent::GetAnchorNormalized(UIAnchor anchor) {
	int idx = static_cast<int>(anchor);
	int col = idx % 3; // 0:Left, 1:Center, 2:Right
	int row = idx / 3; // 0:Top,  1:Middle, 2:Bottom
	return { col * 0.5f, row * 0.5f };
}

bool UIComponent::TryProjectWorldToScreen(Vector2& outScreenPos) const {
	if (!master_) return false;
	auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
	if (!camera) return false;

	const Matrix4x4& worldMat = master_->GetTransform().GetMatWorld();
	Vector3 worldPos{
		worldMat.m[3][0] + worldProjectionOffset_.x,
		worldMat.m[3][1] + worldProjectionOffset_.y,
		worldMat.m[3][2] + worldProjectionOffset_.z
	};

	Matrix4x4 viewProj = Matrix4x4::Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix());
	Vector4 clip = Matrix4x4::Transform(viewProj, Vector4{ worldPos.x, worldPos.y, worldPos.z, 1.0f });

	if (clip.w <= 0.001f) {
		return false; // カメラの背後
	}

	float ndcX = clip.x / clip.w;
	float ndcY = clip.y / clip.w;

	outScreenPos.x = (ndcX + 1.0f) * 0.5f * 1280.0f;
	outScreenPos.y = (1.0f - ndcY) * 0.5f * 720.0f;
	return true;
}

Matrix4x4 UIComponent::BuildBillboardWorldMatrix(const Matrix4x4& rawWorldMat) const {
	if (billboardMode_ == World3DBillboardMode::None) {
		return rawWorldMat;
	}

	auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
	if (!camera) {
		return rawWorldMat;
	}

	Vector3 pos{ rawWorldMat.m[3][0], rawWorldMat.m[3][1], rawWorldMat.m[3][2] };
	Vector3 scale{
		Length(Vector3{ rawWorldMat.m[0][0], rawWorldMat.m[0][1], rawWorldMat.m[0][2] }),
		Length(Vector3{ rawWorldMat.m[1][0], rawWorldMat.m[1][1], rawWorldMat.m[1][2] }),
		Length(Vector3{ rawWorldMat.m[2][0], rawWorldMat.m[2][1], rawWorldMat.m[2][2] })
	};

	// ※ Camera の座標取得関数名（GetTranslate() / GetPosition() 等）に合わせてください
	Vector3 camPos = camera->GetTranslation();
	Vector3 toCam = camPos - pos;

	if (billboardMode_ == World3DBillboardMode::YAxisBillboard) {
		toCam.y = 0.0f;
	}

	if (LengthSquared(toCam) < 1e-6f) {
		return rawWorldMat;
	}

	// ローカル -Z 面がカメラを向くように基底ベクトルを構築
	Vector3 forward = Normalize(toCam);
	Vector3 upHint{ 0.0f, 1.0f, 0.0f };
	if (std::abs(Dot(forward, upHint)) > 0.999f) {
		upHint = { 0.0f, 0.0f, 1.0f };
	}
	Vector3 right = Normalize(CrossProduct(upHint, forward));
	Vector3 up = CrossProduct(forward, right);

	Matrix4x4 out = Matrix4x4::Make::Identity();
	out.m[0][0] = right.x * scale.x;   out.m[0][1] = right.y * scale.x;   out.m[0][2] = right.z * scale.x;
	out.m[1][0] = up.x * scale.y;      out.m[1][1] = up.y * scale.y;      out.m[1][2] = up.z * scale.y;
	out.m[2][0] = -forward.x * scale.z; out.m[2][1] = -forward.y * scale.z; out.m[2][2] = -forward.z * scale.z;
	out.m[3][0] = pos.x;               out.m[3][1] = pos.y;               out.m[3][2] = pos.z;
	return out;
}

ComputedUIRect UIComponent::ComputeScreenRect(const Vector2& screenSize) const {
	ComputedUIRect out{};
	out.size = size_;

	// 3D座標→2D投影HUDモードの場合
	if (projectWorldToScreen2D_) {
		Vector2 projected{};
		if (TryProjectWorldToScreen(projected)) {
			out.anchorOrigin = projected;
			out.pivotPoint = projected;
			out.topLeft = {
				projected.x - size_.x * pivot_.x,
				projected.y - size_.y * pivot_.y
			};
			out.bottomRight = {
				out.topLeft.x + size_.x,
				out.topLeft.y + size_.y
			};
		}
		return out;
	}

	Vector2 parentTopLeft{ 0.0f, 0.0f };
	Vector2 parentSize = screenSize;

	if (master_ && master_->GetParent()) {
		if (auto* parentUI = master_->GetParent()->GetComponent<UIComponent>()) {
			ComputedUIRect parentRect = parentUI->ComputeScreenRect(screenSize);
			parentTopLeft = parentRect.topLeft;
			parentSize = parentRect.size;
		}
		else {
			const Vector3& pPos = master_->GetParent()->GetTransform().GetTranslation();
			parentTopLeft = { pPos.x, pPos.y };
		}
	}

	Vector2 normAnchor = GetAnchorNormalized(anchor_);
	out.anchorOrigin = {
		parentTopLeft.x + parentSize.x * normAnchor.x,
		parentTopLeft.y + parentSize.y * normAnchor.y
	};

	Vector3 localPos = master_ ? master_->GetTransform().GetTranslation() : Vector3{ 0.0f, 0.0f, 0.0f };
	out.pivotPoint = {
		out.anchorOrigin.x + localPos.x,
		out.anchorOrigin.y + localPos.y
	};

	out.topLeft = {
		out.pivotPoint.x - size_.x * pivot_.x,
		out.pivotPoint.y - size_.y * pivot_.y
	};
	out.bottomRight = {
		out.topLeft.x + size_.x,
		out.topLeft.y + size_.y
	};

	return out;
}

void UIComponent::ApplyChildAutoLayout() {
	if (layoutType_ == UILayoutType::None || !master_) return;

	std::vector<UIComponent*> children = UINavigationManager::GetInstance()->GetChildUIComponents(master_);
	if (children.empty()) return;

	float cursorX = layoutPadding_.x;
	float cursorY = layoutPadding_.y;
	float rowMaxHeight = 0.0f;
	int colCount = (std::max)(1, layoutGridColumns_);

	for (size_t i = 0; i < children.size(); ++i) {
		UIComponent* child = children[i];
		if (!child || !child->master_) continue;

		if (layoutType_ == UILayoutType::Grid && i > 0 && (static_cast<int>(i) % colCount == 0)) {
			cursorX = layoutPadding_.x;
			cursorY += rowMaxHeight + layoutSpacing_.y;
			rowMaxHeight = 0.0f;
		}

		// 親の左上基準で綺麗に並べる
		child->anchor_ = UIAnchor::TopLeft;
		child->pivot_ = { 0.0f, 0.0f };
		Vector3 oldPos = child->master_->GetTransform().GetTranslation();
		child->master_->GetTransform().SetTranslation({ cursorX, cursorY, oldPos.z });

		if (layoutType_ == UILayoutType::Vertical) {
			cursorY += child->size_.y + layoutSpacing_.y;
		}
		else if (layoutType_ == UILayoutType::Horizontal) {
			cursorX += child->size_.x + layoutSpacing_.x;
		}
		else if (layoutType_ == UILayoutType::Grid) {
			cursorX += child->size_.x + layoutSpacing_.x;
			rowMaxHeight = (std::max)(rowMaxHeight, child->size_.y);
		}
	}

	// ナビゲーションIDの自動結線
	if (layoutAutoNavLink_) {
		for (size_t i = 0; i < children.size(); ++i) {
			UIComponent* curr = children[i];
			if (!curr->isSelectable_) continue;

			if (layoutType_ == UILayoutType::Vertical) {
				curr->navUpId_ = (i > 0) ? children[i - 1]->uiId_ : -1;
				curr->navDownId_ = (i + 1 < children.size()) ? children[i + 1]->uiId_ : -1;
			}
			else if (layoutType_ == UILayoutType::Horizontal) {
				curr->navLeftId_ = (i > 0) ? children[i - 1]->uiId_ : -1;
				curr->navRightId_ = (i + 1 < children.size()) ? children[i + 1]->uiId_ : -1;
			}
			else if (layoutType_ == UILayoutType::Grid) {
				int idx = static_cast<int>(i);
				curr->navLeftId_ = (idx % colCount > 0) ? children[i - 1]->uiId_ : -1;
				curr->navRightId_ = ((idx % colCount) + 1 < colCount && i + 1 < children.size()) ? children[i + 1]->uiId_ : -1;
				curr->navUpId_ = (idx - colCount >= 0) ? children[i - colCount]->uiId_ : -1;
				curr->navDownId_ = (i + colCount < children.size()) ? children[i + colCount]->uiId_ : -1;
			}
		}
	}
}

uint32_t UIComponent::ResolveTextureIndex() const {
	if (textureName_.empty()) {
		return UINT32_MAX;
	}
	const auto& tex = TextureManager::GetInstance()->GetTexture(textureName_);
	return tex.GetSrvIndex();
}

std::string UIComponent::ResolveDisplayText() const {
	std::string resolved = DataBindingHub::GetInstance()->FormatString(textTemplate_);
	if (!isSelector_) {
		return resolved;
	}

	std::string opt = GetCurrentSelectorOption();
	std::string formattedOpt = selectorShowArrows_ ? ("< " + opt + " >") : opt;

	// "{option}" プレースホルダがあれば置換、なければ末尾に連結
	const std::string token = "{option}";
	size_t pos = resolved.find(token);
	if (pos != std::string::npos) {
		resolved.replace(pos, token.length(), formattedOpt);
		return resolved;
	}
	if (resolved.empty()) {
		return formattedOpt;
	}
	return resolved + " " + formattedOpt;
}

// =========================================================
// 毎フレーム更新（入力判定・バインド同期・DrawManager予約）
// =========================================================
void UIComponent::UpdateGaugeFromBinding(float deltaTime) {
	auto* hub = DataBindingHub::GetInstance();
	if (isSlider_) {
		// ドラッグ中以外かつ valueBindKey_ 指定時だけ、外部データから表示を同期（イベント再発火なし）
		if (!isDraggingSlider_ && !valueBindKey_.empty() && hub->HasKey(valueBindKey_)) {
			float bound = std::clamp(hub->GetFloat(valueBindKey_, sliderValue_), sliderMin_, sliderMax_);
			if (std::abs(bound - sliderValue_) > 0.0001f) {
				sliderValue_ = bound;
				float range = sliderMax_ - sliderMin_;
				fillAmount_ = (range > 0.0001f) ? ((sliderValue_ - sliderMin_) / range) : 0.0f;
				delayedFillAmount_ = fillAmount_;
			}
		}
	}
	else {
		if (!valueBindKey_.empty() && !maxValueBindKey_.empty()) {
			float curr = hub->GetFloat(valueBindKey_, 0.0f);
			float maxVal = hub->GetFloat(maxValueBindKey_, 1.0f);
			fillAmount_ = (maxVal > 0.0001f) ? std::clamp(curr / maxVal, 0.0f, 1.0f) : 0.0f;
		}
		else if (!valueBindKey_.empty()) {
			fillAmount_ = std::clamp(hub->GetFloat(valueBindKey_, fillAmount_), 0.0f, 1.0f);
		}
	}

	// 遅延追従ゲージの更新
	if (!useDelayedGauge_ || isSlider_) {
		delayedFillAmount_ = fillAmount_;
		delayedGaugeTimer_ = 0.0f;
		return;
	}

	if (fillAmount_ >= delayedFillAmount_) {
		// 回復時は遅延バーも即座に追従
		delayedFillAmount_ = fillAmount_;
		delayedGaugeTimer_ = 0.0f;
	}
	else {
		if (delayedGaugeTimer_ > 0.0f) {
			delayedGaugeTimer_ -= deltaTime;
		}
		else {
			delayedFillAmount_ = (std::max)(fillAmount_, delayedFillAmount_ - delayedGaugeSpeed_ * deltaTime);
		}
	}
}

bool UIComponent::CheckHit2D(const Vector2& topLeft, const Vector2& boxSize) const {
	if (IsMouseCapturedByEditor()) {
		return false;
	}
	Vector2 m = InputManager::GetMouse().GetClientPosition();
	return (m.x >= topLeft.x && m.x <= topLeft.x + boxSize.x &&
		m.y >= topLeft.y && m.y <= topLeft.y + boxSize.y);
}

bool UIComponent::CheckHit3D(const Matrix4x4& worldMat, const Vector2& worldSize, float* outDistance) const {
	if (IsMouseCapturedByEditor()) {
		return false;
	}

	auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
	if (!camera) {
		return false;
	}

	// 既存の MathUtils::CalculateRayFromScreen と Matrix4x4 を使用
	Matrix4x4 viewProj = Matrix4x4::Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix());
	Matrix4x4 invViewProj = Matrix4x4::Inverse(viewProj);
	Vector2 m = InputManager::GetMouse().GetClientPosition();

	// ※ Camera の座標取得関数名（GetTranslate() / GetPosition() 等）に合わせてください
	Ray ray = MathUtils::CalculateRayFromScreen(m.x, m.y, 1280.0f, 720.0f, invViewProj, camera->GetTranslation());

	Matrix4x4 invWorld = Matrix4x4::Inverse(worldMat);

	Vector4 localOrigin4 = Matrix4x4::Transform(invWorld, Vector4{ ray.origin.x, ray.origin.y, ray.origin.z, 1.0f });
	if (std::abs(localOrigin4.w) > 1e-6f) {
		localOrigin4.x /= localOrigin4.w;
		localOrigin4.y /= localOrigin4.w;
		localOrigin4.z /= localOrigin4.w;
	}
	Vector4 localDir4 = Matrix4x4::Transform(invWorld, Vector4{ ray.direction.x, ray.direction.y, ray.direction.z, 0.0f });

	if (std::abs(localDir4.z) < 1e-6f) {
		return false;
	}

	float t = -localOrigin4.z / localDir4.z;
	if (t < 0.0f) {
		return false;
	}

	float hitX = localOrigin4.x + localDir4.x * t;
	float hitY = localOrigin4.y + localDir4.y * t;

	if (std::abs(hitX) <= worldSize.x * 0.5f && std::abs(hitY) <= worldSize.y * 0.5f) {
		if (outDistance) {
			Vector4 hitWorld4 = Matrix4x4::Transform(worldMat, Vector4{ hitX, hitY, 0.0f, 1.0f });
			Vector3 hitWorld{ hitWorld4.x, hitWorld4.y, hitWorld4.z };
			*outDistance = Length(hitWorld - ray.origin);
		}
		return true;
	}
	return false;
}

void UIComponent::ProcessPointerInput2D(const ComputedUIRect& rect) {
	auto* nav = UINavigationManager::GetInstance();
	auto& mouse = InputManager::GetMouse();

	wasHovered_ = isHovered_;
	if (nav->HasEvaluatedHover()) {
		isHovered_ = isSelectable_ && nav->IsTopHovered(this);
	}
	else {
		isHovered_ = isSelectable_ && CheckHit2D(rect.topLeft, rect.size);
	}

	if (isHovered_ && !wasHovered_ && uiId_ >= 0) {
		nav->SetFocusedId(uiId_);
	}

	if (isSlider_ && isSelectable_) {
		UpdateSliderInteraction(rect);
		isPressed_ = isDraggingSlider_;
		return;
	}

	if (isSelectable_ && isHovered_ && !IsMouseCapturedByEditor()) {
		if (mouse.IsButtonTrigger(0)) {
			isPressed_ = true;
			if (uiId_ >= 0) {
				nav->SetFocusedId(uiId_);
			}
			TriggerClick();
		}
		else if (!mouse.IsButtonPress(0)) {
			isPressed_ = false;
		}
	}
	else if (!mouse.IsButtonPress(0)) {
		isPressed_ = false;
	}
}

void UIComponent::ProcessPointerInput3D(const Matrix4x4& effectiveWorldMat) {
	auto* nav = UINavigationManager::GetInstance();
	auto& mouse = InputManager::GetMouse();

	wasHovered_ = isHovered_;
	if (nav->HasEvaluatedHover()) {
		isHovered_ = isSelectable_ && nav->IsTopHovered(this);
	}
	else {
		isHovered_ = isSelectable_ && CheckHit3D(effectiveWorldMat, size_);
	}

	if (isHovered_ && !wasHovered_ && uiId_ >= 0) {
		nav->SetFocusedId(uiId_);
	}

	if (isSelectable_ && isHovered_ && !IsMouseCapturedByEditor()) {
		if (mouse.IsButtonTrigger(0)) {
			isPressed_ = true;
			if (uiId_ >= 0) {
				nav->SetFocusedId(uiId_);
			}
			TriggerClick();
		}
		else if (!mouse.IsButtonPress(0)) {
			isPressed_ = false;
		}
	}
	else if (!mouse.IsButtonPress(0)) {
		isPressed_ = false;
	}
}

void UIComponent::Update(float deltaTime) {
	UpdateFadeAnimation(deltaTime);
	ApplyChildAutoLayout();

	float effectiveAlpha = GetEffectiveAlpha();
	if (effectiveAlpha <= 0.001f) {
		isHovered_ = false;
		isPressed_ = false;
		return;
	}

	if (visualType_ == UIVisualType::Gauge) {
		float prevFill = fillAmount_;
		UpdateGaugeFromBinding(deltaTime);
		// ダメージを受けて減った瞬間に遅延タイマーをセット
		if (useDelayedGauge_ && !isSlider_ && fillAmount_ < prevFill - 0.0001f) {
			delayedGaugeTimer_ = delayedGaugeDelay_;
		}
	}

	if (spaceMode_ == UISpaceMode::Screen2D || projectWorldToScreen2D_) {
		if (projectWorldToScreen2D_) {
			Vector2 projected{};
			if (!TryProjectWorldToScreen(projected) && hideWhenBehindCamera_) {
				isHovered_ = false;
				isPressed_ = false;
				return;
			}
		}

		ComputedUIRect rect = ComputeScreenRect();
		ProcessPointerInput2D(rect);

		if (IsFocusedOrHovered()) {
			focusAnimTimer_ += deltaTime;
		}

		RenderScreen2D(rect, effectiveAlpha);
	}
	else {
		if (!master_) return;
		Matrix4x4 effectiveMat = BuildBillboardWorldMatrix(master_->GetTransform().GetMatWorld());
		ProcessPointerInput3D(effectiveMat);

		if (IsFocusedOrHovered()) {
			focusAnimTimer_ += deltaTime;
		}

		RenderWorld3D(effectiveAlpha);
	}
}

void UIComponent::UpdateSliderInteraction(const ComputedUIRect& rect) {
	auto& mouse = InputManager::GetMouse();
	bool captured = IsMouseCapturedByEditor();

	if (isHovered_ && !captured && mouse.IsButtonTrigger(0)) {
		isDraggingSlider_ = true;
		if (uiId_ >= 0) {
			UINavigationManager::GetInstance()->SetFocusedId(uiId_);
		}
	}

	if (isDraggingSlider_) {
		if (mouse.IsButtonPress(0)) {
			float mouseX = mouse.GetClientPosition().x;
			float ratio = (rect.size.x > 1.0f) ? ((mouseX - rect.topLeft.x) / rect.size.x) : 0.0f;
			ratio = std::clamp(ratio, 0.0f, 1.0f);
			SetSliderValue(sliderMin_ + (sliderMax_ - sliderMin_) * ratio);
		}
		else {
			isDraggingSlider_ = false;
		}
	}
}

// =========================================================
// 2D スクリーン空間描画（UiQuadDrawer ＆ MtsdfTextDrawer）
// =========================================================
void UIComponent::RenderScreen2D(const ComputedUIRect& rect, float effectiveAlpha) {
	Vector4 activeColor = normalColor_;
	if (isPressed_) {
		activeColor = pressedColor_;
	}
	else if (isFocused_) {
		activeColor = selectedColor_;
	}
	else if (isHovered_) {
		activeColor = hoverColor_;
	}

	switch (visualType_) {
	case UIVisualType::QuadOnly:
		DrawQuadOrSprite2D(rect, activeColor, false, effectiveAlpha);
		break;

	case UIVisualType::SpriteOnly:
		DrawQuadOrSprite2D(rect, activeColor, true, effectiveAlpha);
		break;

	case UIVisualType::TextOnly:
		DrawText2DContent(rect, effectiveAlpha);
		break;

	case UIVisualType::Composite:
		DrawQuadOrSprite2D(rect, activeColor, false, effectiveAlpha);
		DrawText2DContent(rect, effectiveAlpha);
		break;

	case UIVisualType::Gauge:
		DrawGauge2D(rect, gaugeFillColor_, effectiveAlpha);
		DrawText2DContent(rect, effectiveAlpha);
		break;

	case UIVisualType::MyGuiPanel:
		DrawMyGuiPanelContent(rect, effectiveAlpha);
		break;
	}

	if (visualType_ != UIVisualType::MyGuiPanel &&
		IsFocusedOrHovered() &&
		focusFrameStyle_ != FocusFrameStyle::None) {
		DrawFocusOutline2D(rect, effectiveAlpha);
	}
}

void UIComponent::DrawQuadOrSprite2D(const ComputedUIRect& rect, const Vector4& activeColor, bool isSpriteOnly, float effectiveAlpha) {
	auto* quadDrawer = DrawManager::GetInstance()->GetQuadDrawer();
	if (!quadDrawer) return;

	UiQuadStyle style{};
	style.color = ApplyAlpha(activeColor, effectiveAlpha);
	style.colorBottom = ApplyAlpha(isSpriteOnly ? activeColor : bottomColor_, effectiveAlpha);
	style.borderColor = ApplyAlpha(borderColor_, effectiveAlpha);
	style.cornerRadius = isSpriteOnly ? 0.0f : cornerRadius_;
	style.borderWidth = isSpriteOnly ? 0.0f : borderWidth_;
	style.textureIndex = ResolveTextureIndex();
	style.uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };

	quadDrawer->DrawQuad2D(
		rect.topLeft,
		rect.size,
		style,
		0.0f,
		UiPivot::TopLeft,
		layer_
	);
}

void UIComponent::DrawGauge2D(const ComputedUIRect& rect, const Vector4& activeColor, float effectiveAlpha) {
	auto* quadDrawer = DrawManager::GetInstance()->GetQuadDrawer();
	if (!quadDrawer) return;

	// 1. ゲージ背景（空領域）
	UiQuadStyle bgStyle{};
	bgStyle.color = ApplyAlpha(gaugeBgColor_, effectiveAlpha);
	bgStyle.colorBottom = ApplyAlpha(gaugeBgColor_, effectiveAlpha);
	bgStyle.borderColor = ApplyAlpha(borderColor_, effectiveAlpha);
	bgStyle.cornerRadius = cornerRadius_;
	bgStyle.borderWidth = borderWidth_;
	bgStyle.textureIndex = UINT32_MAX;
	quadDrawer->DrawQuad2D(rect.topLeft, rect.size, bgStyle, 0.0f, UiPivot::TopLeft, layer_);

	auto drawBarSegment = [&](float amount, const Vector4& barColor, uint32_t texIdx, int drawLayer) {
		float clamped = std::clamp(amount, 0.0f, 1.0f);
		if (clamped <= 0.0001f) return;

		Vector2 fillPos = rect.topLeft;
		Vector2 fillSize = rect.size;
		Vector4 uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };

		switch (fillDirection_) {
		case UIFillDirection::LeftToRight:
			fillSize.x = rect.size.x * clamped;
			uvRect.z = clamped;
			break;
		case UIFillDirection::RightToLeft:
			fillSize.x = rect.size.x * clamped;
			fillPos.x = rect.bottomRight.x - fillSize.x;
			uvRect.x = 1.0f - clamped;
			break;
		case UIFillDirection::BottomToTop:
			fillSize.y = rect.size.y * clamped;
			fillPos.y = rect.bottomRight.y - fillSize.y;
			uvRect.y = 1.0f - clamped;
			break;
		case UIFillDirection::TopToBottom:
			fillSize.y = rect.size.y * clamped;
			uvRect.w = clamped;
			break;
		}

		UiQuadStyle fillStyle{};
		fillStyle.color = ApplyAlpha(barColor, effectiveAlpha);
		fillStyle.colorBottom = ApplyAlpha(barColor, effectiveAlpha);
		fillStyle.borderColor = { 0.0f, 0.0f, 0.0f, 0.0f };
		fillStyle.cornerRadius = cornerRadius_;
		fillStyle.borderWidth = 0.0f;
		fillStyle.textureIndex = texIdx;
		fillStyle.uvRect = uvRect;

		quadDrawer->DrawQuad2D(fillPos, fillSize, fillStyle, 0.0f, UiPivot::TopLeft, drawLayer);
		};

	// 2. 遅延追従ゲージ（ダメージ赤バー）
	if (useDelayedGauge_ && !isSlider_ && delayedFillAmount_ > fillAmount_ + 0.0001f) {
		drawBarSegment(delayedFillAmount_, delayedGaugeColor_, UINT32_MAX, layer_ + 1);
	}

	// 3. メインゲージ本体
	drawBarSegment(fillAmount_, activeColor, ResolveTextureIndex(), layer_ + 2);
}

void UIComponent::DrawFocusOutline2D(const ComputedUIRect& rect, float effectiveAlpha) {
	auto* quadDrawer = DrawManager::GetInstance()->GetQuadDrawer();
	if (!quadDrawer) return;

	float pulse = (focusPulseSpeed_ > 0.01f)
		? (0.5f + 0.5f * std::sin(focusAnimTimer_ * focusPulseSpeed_))
		: 1.0f;

	float pressShrink = isPressed_ ? -2.0f : 0.0f;
	float dynamicOffset = focusOutlineOffset_ + pulse * 2.5f + pressShrink;
	Vector4 col = focusOutlineColor_;
	col.w *= (0.55f + 0.45f * pulse) * effectiveAlpha;

	float x0 = rect.topLeft.x - dynamicOffset;
	float y0 = rect.topLeft.y - dynamicOffset;
	float x1 = rect.bottomRight.x + dynamicOffset;
	float y1 = rect.bottomRight.y + dynamicOffset;

	// 1. 全周四角枠（FullRect / DoubleFrame）
	if (focusFrameStyle_ == FocusFrameStyle::FullRect || focusFrameStyle_ == FocusFrameStyle::DoubleFrame) {
		float w = (focusFrameStyle_ == FocusFrameStyle::DoubleFrame) ? (focusOutlineWidth_ * 0.5f) : focusOutlineWidth_;
		UiQuadStyle frameStyle{};
		frameStyle.color = { 0.0f, 0.0f, 0.0f, 0.0f };
		frameStyle.colorBottom = { 0.0f, 0.0f, 0.0f, 0.0f };
		frameStyle.borderColor = col;
		frameStyle.borderWidth = w;
		frameStyle.cornerRadius = cornerRadius_ + 2.0f;
		frameStyle.textureIndex = UINT32_MAX;

		quadDrawer->DrawQuad2D(
			{ x0, y0 },
			{ x1 - x0, y1 - y0 },
			frameStyle,
			0.0f,
			UiPivot::TopLeft,
			layer_ + 10
		);
	}

	// 2. 四隅のL字ブラケット（CornerBrackets / DoubleFrame）
	if (focusFrameStyle_ == FocusFrameStyle::CornerBrackets || focusFrameStyle_ == FocusFrameStyle::DoubleFrame) {
		float bx0 = (focusFrameStyle_ == FocusFrameStyle::DoubleFrame) ? (x0 - 3.0f) : x0;
		float by0 = (focusFrameStyle_ == FocusFrameStyle::DoubleFrame) ? (y0 - 3.0f) : y0;
		float bx1 = (focusFrameStyle_ == FocusFrameStyle::DoubleFrame) ? (x1 + 3.0f) : x1;
		float by1 = (focusFrameStyle_ == FocusFrameStyle::DoubleFrame) ? (y1 + 3.0f) : y1;

		float lenX = (std::min)(focusBracketLength_, (bx1 - bx0) * 0.4f);
		float lenY = (std::min)(focusBracketLength_, (by1 - by0) * 0.4f);
		float thick = focusOutlineWidth_;

		UiQuadStyle barStyle{};
		barStyle.color = col;
		barStyle.colorBottom = col;
		barStyle.borderWidth = 0.0f;
		barStyle.cornerRadius = 0.0f;
		barStyle.textureIndex = UINT32_MAX;

		int bracketLayer = layer_ + 11;

		// 左上 ┏
		quadDrawer->DrawQuad2D({ bx0, by0 }, { lenX, thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);
		quadDrawer->DrawQuad2D({ bx0, by0 + thick }, { thick, lenY - thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);

		// 右上 ┓
		quadDrawer->DrawQuad2D({ bx1 - lenX, by0 }, { lenX, thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);
		quadDrawer->DrawQuad2D({ bx1 - thick, by0 + thick }, { thick, lenY - thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);

		// 左下 ┗
		quadDrawer->DrawQuad2D({ bx0, by1 - thick }, { lenX, thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);
		quadDrawer->DrawQuad2D({ bx0, by1 - lenY }, { thick, lenY - thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);

		// 右下 ┛
		quadDrawer->DrawQuad2D({ bx1 - lenX, by1 - thick }, { lenX, thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);
		quadDrawer->DrawQuad2D({ bx1 - thick, by1 - lenY }, { thick, lenY - thick }, barStyle, 0.0f, UiPivot::TopLeft, bracketLayer);
	}
}

void UIComponent::DrawText2DContent(const ComputedUIRect& rect, float effectiveAlpha) {
	auto* textDrawer = DrawManager::GetInstance()->GetTextDrawer();
	if (!textDrawer) return;

	std::string resolvedText = ResolveDisplayText();
	if (resolvedText.empty()) return;

	int lineCount = 1 + static_cast<int>(std::count(resolvedText.begin(), resolvedText.end(), '\n'));
	float totalTextHeight = fontSize_ * static_cast<float>(lineCount);

	float textX = rect.topLeft.x + textOffset_.x;
	if (textAlign_ == TextAlign::Center) {
		textX = (rect.topLeft.x + rect.bottomRight.x) * 0.5f + textOffset_.x;
	}
	else if (textAlign_ == TextAlign::Right) {
		textX = rect.bottomRight.x + textOffset_.x;
	}
	float textY = (rect.topLeft.y + rect.bottomRight.y) * 0.5f - totalTextHeight * 0.5f + textOffset_.y;

	TextDrawStyle style{};
	style.color = ApplyAlpha(textColor_, effectiveAlpha);
	style.outlineColor = ApplyAlpha(textOutlineColor_, effectiveAlpha);
	style.outlineWidth = textOutlineWidth_;

	textDrawer->DrawText2D(resolvedText, { textX, textY }, fontSize_, style, 0.0f, textAlign_);
}

void UIComponent::DrawMyGuiPanelContent(const ComputedUIRect& rect, float effectiveAlpha) {
#ifdef USE_IMGUI
	ImGui::SetNextWindowPos(ImVec2(rect.topLeft.x, rect.topLeft.y), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(rect.size.x, (std::min)(rect.size.y, myGuiMaxHeight_)), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(effectiveAlpha);

	ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;
	if (myGuiNoTitleBar_) {
		winFlags |= ImGuiWindowFlags_NoTitleBar;
	}

	ImGui::PushID(this);
	std::string title = textTemplate_.empty() ? "Panel##MyGuiPanel" : (textTemplate_ + "##MyGuiPanel");
	if (ImGui::Begin(title.c_str(), nullptr, winFlags)) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(textColor_.x, textColor_.y, textColor_.z, textColor_.w * effectiveAlpha));
		for (const auto& line : myGuiTextLines_) {
			std::string resolved = DataBindingHub::GetInstance()->FormatString(line);
			ImGui::TextWrapped("%s", resolved.c_str());
		}
		ImGui::PopStyleColor();
	}
	ImGui::End();
	ImGui::PopID();
#else
	(void)rect; (void)effectiveAlpha;
#endif
}

// =========================================================
// 3D ワールド空間描画（UiQuadDrawer / SpriteModel / MtsdfTextDrawer）
// =========================================================
void UIComponent::RenderWorld3D(float effectiveAlpha) {
	if (!master_) return;

	Vector4 activeColor = normalColor_;
	if (isPressed_) {
		activeColor = pressedColor_;
	}
	else if (isFocused_) {
		activeColor = selectedColor_;
	}
	else if (isHovered_) {
		activeColor = hoverColor_;
	}

	const auto& worldTransform = master_->GetTransform();
	Matrix4x4 worldMat = BuildBillboardWorldMatrix(worldTransform.GetMatWorld());

	// プレート / スプライト / ゲージ描画
	if (visualType_ == UIVisualType::SpriteOnly) {
		if (auto* spriteModel = DrawManager::GetInstance()->GetSpriteModel(); spriteModel && !textureName_.empty()) {
			SpriteInstanceData sp{};
			sp.worldTransform = worldTransform;
			sp.worldTransform.SetMatWorld(worldMat); // ビルボード計算済みのワールド行列をセット
			sp.color = ApplyAlpha(activeColor, effectiveAlpha);
			sp.textureName = textureName_;
			sp.anchorType = SPRITE_ANCHOR_TYPE::Middle;
			sp.viewType = SPRITE_VIEW_TYPE::Object;
			sp.size = size_;
			spriteModel->AddInstance(sp);
		}
	}
	else if (visualType_ == UIVisualType::QuadOnly || visualType_ == UIVisualType::Composite) {
		if (auto* quadDrawer = DrawManager::GetInstance()->GetQuadDrawer()) {
			UiQuadStyle style{};
			style.color = ApplyAlpha(activeColor, effectiveAlpha);
			style.colorBottom = ApplyAlpha(bottomColor_, effectiveAlpha);
			style.borderColor = ApplyAlpha(borderColor_, effectiveAlpha);
			style.cornerRadius = cornerRadius_;
			style.borderWidth = borderWidth_;
			style.textureIndex = ResolveTextureIndex();
			quadDrawer->DrawQuad3D(worldMat, size_, style, UiPivot::Center, layer_);
		}
	}
	else if (visualType_ == UIVisualType::Gauge) {
		if (auto* quadDrawer = DrawManager::GetInstance()->GetQuadDrawer()) {
			UiQuadStyle bgStyle{};
			bgStyle.color = ApplyAlpha(gaugeBgColor_, effectiveAlpha);
			bgStyle.colorBottom = ApplyAlpha(gaugeBgColor_, effectiveAlpha);
			bgStyle.borderColor = ApplyAlpha(borderColor_, effectiveAlpha);
			bgStyle.cornerRadius = cornerRadius_;
			bgStyle.borderWidth = borderWidth_;
			quadDrawer->DrawQuad3D(worldMat, size_, bgStyle, UiPivot::Center, layer_);

			auto drawBar3D = [&](float amount, const Vector4& col, uint32_t texIdx, float zOff, int drawLayer) {
				float clamped = std::clamp(amount, 0.0f, 1.0f);
				if (clamped <= 0.0001f) return;

				Vector2 fillSize = { size_.x * clamped, size_.y };
				float offsetX = -(size_.x - fillSize.x) * 0.5f;
				Matrix4x4 offsetMat = Matrix4x4::Make::Translate({ offsetX, 0.0f, zOff });
				Matrix4x4 fillWorld = Matrix4x4::Multiply(offsetMat, worldMat);

				UiQuadStyle fillStyle{};
				fillStyle.color = ApplyAlpha(col, effectiveAlpha);
				fillStyle.colorBottom = ApplyAlpha(col, effectiveAlpha);
				fillStyle.borderWidth = 0.0f;
				fillStyle.cornerRadius = cornerRadius_;
				fillStyle.textureIndex = texIdx;
				fillStyle.uvRect = { 0.0f, 0.0f, clamped, 1.0f };
				quadDrawer->DrawQuad3D(fillWorld, fillSize, fillStyle, UiPivot::Center, drawLayer);
				};

			if (useDelayedGauge_ && !isSlider_ && delayedFillAmount_ > fillAmount_ + 0.0001f) {
				drawBar3D(delayedFillAmount_, delayedGaugeColor_, UINT32_MAX, -0.0015f, layer_ + 1);
			}
			drawBar3D(fillAmount_, gaugeFillColor_, ResolveTextureIndex(), -0.003f, layer_ + 2);
		}
	}

	// 2. 3D テキスト描画
	if (visualType_ == UIVisualType::TextOnly || visualType_ == UIVisualType::Composite || visualType_ == UIVisualType::Gauge) {
		if (auto* textDrawer = DrawManager::GetInstance()->GetTextDrawer()) {
			std::string resolvedText = ResolveDisplayText();
			if (!resolvedText.empty()) {
				TextDrawStyle style{};
				style.color = ApplyAlpha(textColor_, effectiveAlpha);
				style.outlineColor = ApplyAlpha(textOutlineColor_, effectiveAlpha);
				style.outlineWidth = textOutlineWidth_;

				Matrix4x4 textOffsetMat = Matrix4x4::Make::Translate({ textOffset_.x, textOffset_.y - fontSize_ * 0.25f, -0.005f });
				Matrix4x4 textWorld = Matrix4x4::Multiply(textOffsetMat, worldMat);
				textDrawer->DrawText3D(resolvedText, textWorld, fontSize_, style, textAlign_);
			}
		}
	}
}

// =========================================================
// Inspector UI（DrawUI）
// =========================================================
void UIComponent::DrawUI() {
#ifdef USE_IMGUI
	ImGui::PushID(this);

	const char* spaceModes[] = { "Screen2D (Ortho)", "World3D (Perspective)" };
	int spaceIdx = static_cast<int>(spaceMode_);
	if (ImGui::Combo("Space Mode", &spaceIdx, spaceModes, IM_ARRAYSIZE(spaceModes))) {
		spaceMode_ = static_cast<UISpaceMode>(spaceIdx);
	}

	if (spaceMode_ == UISpaceMode::World3D) {
		ImGui::Checkbox("Project World -> Screen2D HUD", &projectWorldToScreen2D_);
		if (projectWorldToScreen2D_) {
			ImGui::DragFloat3("World Offset", &worldProjectionOffset_.x, 0.05f);
			ImGui::Checkbox("Hide Behind Camera", &hideWhenBehindCamera_);
		}
		else {
			const char* bbModes[] = { "None", "Full Billboard", "Y-Axis Billboard" };
			int bbIdx = static_cast<int>(billboardMode_);
			if (ImGui::Combo("Billboard Mode", &bbIdx, bbModes, IM_ARRAYSIZE(bbModes))) {
				billboardMode_ = static_cast<World3DBillboardMode>(bbIdx);
			}
		}
	}

	const char* visualTypes[] = {
		"QuadOnly (Bg / Border / Texture)",
		"SpriteOnly (Texture Focus)",
		"TextOnly (MTSDF Text Only)",
		"Composite (Bg + Text Button/Label)",
		"Gauge (Current / Max Bar)",
		"MyGuiPanel (Scrollable Window)"
	};
	int visIdx = static_cast<int>(visualType_);
	if (ImGui::Combo("Visual Type", &visIdx, visualTypes, IM_ARRAYSIZE(visualTypes))) {
		visualType_ = static_cast<UIVisualType>(visIdx);
	}

	bool is2DRender = (spaceMode_ == UISpaceMode::Screen2D || projectWorldToScreen2D_);
	ImGui::DragFloat2("Size", &size_.x, is2DRender ? 1.0f : 0.05f, 0.01f, 4096.0f);
	ImGui::DragInt("Layer", &layer_, 1, -100, 500);
	ImGui::SliderFloat("Alpha (Propagates)", &alpha_, 0.0f, 1.0f, "%.2f");

	if (!is2DRender && visualType_ == UIVisualType::MyGuiPanel) {
		ImGui::DragFloat("3D Pixel Scale", &pixelScale3D_, 0.0005f, 0.0001f, 0.1f, "%.4f");
	}

	if (visualType_ != UIVisualType::TextOnly && visualType_ != UIVisualType::MyGuiPanel) {
		if (TextureManager::GetInstance()->DrawTexturePicker("Texture", textureName_)) {
			if (!textureName_.empty() && is2DRender) {
				size_ = TextureManager::GetInstance()->GetTexture(textureName_).GetSize();
			}
		}
	}

	if (is2DRender) {
		if (ImGui::TreeNodeEx("Anchor & Pivot", ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* anchorIcons[9] = {
				"TL", "TC", "TR",
				"ML", " C", "MR",
				"BL", "BC", "BR"
			};
			ImGui::TextUnformatted("Anchor:");
			ImGui::SameLine();
			ImGui::BeginGroup();
			for (int i = 0; i < 9; ++i) {
				if (i % 3 != 0) ImGui::SameLine(0.0f, 3.0f);
				bool isCurr = (static_cast<int>(anchor_) == i);
				if (isCurr) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.80f, 0.60f, 0.22f, 1.0f));
				if (ImGui::Button(anchorIcons[i], ImVec2(28.0f, 24.0f))) {
					anchor_ = static_cast<UIAnchor>(i);
				}
				if (isCurr) ImGui::PopStyleColor();
			}
			ImGui::EndGroup();

			ImGui::DragFloat2("Pivot", &pivot_.x, 0.05f, 0.0f, 1.0f, "%.2f");
			ImGui::SameLine();
			if (ImGui::SmallButton("Center")) { pivot_ = { 0.5f, 0.5f }; }
			ImGui::SameLine();
			if (ImGui::SmallButton("TopLeft")) { pivot_ = { 0.0f, 0.0f }; }
			ImGui::TreePop();
		}

		if (ImGui::TreeNode("Auto Child Layout")) {
			const char* layoutModes[] = { "None (Manual)", "Vertical", "Horizontal", "Grid" };
			int lIdx = static_cast<int>(layoutType_);
			if (ImGui::Combo("Layout Type", &lIdx, layoutModes, IM_ARRAYSIZE(layoutModes))) {
				layoutType_ = static_cast<UILayoutType>(lIdx);
			}
			if (layoutType_ != UILayoutType::None) {
				ImGui::DragFloat2("Padding", &layoutPadding_.x, 1.0f, 0.0f, 500.0f);
				ImGui::DragFloat2("Spacing", &layoutSpacing_.x, 1.0f, -100.0f, 500.0f);
				if (layoutType_ == UILayoutType::Grid) {
					ImGui::InputInt("Grid Columns", &layoutGridColumns_);
				}
				ImGui::Checkbox("Auto Link Nav IDs", &layoutAutoNavLink_);
			}
			ImGui::TreePop();
		}
	}

	if (visualType_ != UIVisualType::TextOnly && visualType_ != UIVisualType::MyGuiPanel) {
		if (ImGui::TreeNode("Colors & Border")) {
			ImGui::ColorEdit4("Normal Color", &normalColor_.x);
			if (visualType_ != UIVisualType::SpriteOnly) {
				ImGui::ColorEdit4("Bottom Color", &bottomColor_.x);
				ImGui::ColorEdit4("Border Color", &borderColor_.x);
				ImGui::DragFloat("Border Width", &borderWidth_, 0.1f, 0.0f, 20.0f);
				ImGui::DragFloat("Corner Radius", &cornerRadius_, 0.5f, 0.0f, 100.0f);
			}
			ImGui::ColorEdit4("Hover Color", &hoverColor_.x);
			ImGui::ColorEdit4("Selected Color", &selectedColor_.x);
			ImGui::ColorEdit4("Pressed Color", &pressedColor_.x);
			ImGui::TreePop();
		}
	}

	if (visualType_ == UIVisualType::Gauge) {
		if (ImGui::TreeNodeEx("Gauge Settings (Current / Max)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::SliderFloat("Preview Fill", &fillAmount_, 0.0f, 1.0f, "%.3f");
			const char* fillDirs[] = { "Left -> Right", "Right -> Left", "Bottom -> Top", "Top -> Bottom" };
			int dirIdx = static_cast<int>(fillDirection_);
			if (ImGui::Combo("Fill Direction", &dirIdx, fillDirs, IM_ARRAYSIZE(fillDirs))) {
				fillDirection_ = static_cast<UIFillDirection>(dirIdx);
			}
			ImGui::ColorEdit4("Gauge Fill Color", &gaugeFillColor_.x);
			ImGui::ColorEdit4("Gauge Empty Bg", &gaugeBgColor_.x);
			DataBindingHub::GetInstance()->DrawKeyPicker("Current Bind Key", valueBindKey_);
			DataBindingHub::GetInstance()->DrawKeyPicker("Max Bind Key", maxValueBindKey_);

			ImGui::Separator();
			ImGui::Checkbox("Delayed Damage Gauge (Red Bar)", &useDelayedGauge_);
			if (useDelayedGauge_) {
				ImGui::ColorEdit4("Delayed Color", &delayedGaugeColor_.x);
				ImGui::DragFloat("Delay Sec", &delayedGaugeDelay_, 0.02f, 0.0f, 3.0f);
				ImGui::DragFloat("Catchup Speed", &delayedGaugeSpeed_, 0.1f, 0.1f, 10.0f);
			}

			ImGui::Separator();
			ImGui::Checkbox("Interactive Slider Mode", &isSlider_);
			if (isSlider_) {
				ImGui::DragFloat("Slider Value", &sliderValue_, 0.01f, sliderMin_, sliderMax_);
				ImGui::DragFloat("Min", &sliderMin_, 0.1f);
				ImGui::DragFloat("Max", &sliderMax_, 0.1f);
				ImGui::DragFloat("Step", &sliderStep_, 0.01f, 0.001f, 100.0f);
				DataBindingHub::GetInstance()->DrawKeyPicker("Output Bind Key", sliderOutputBindKey_);
				EventManager::GetInstance()->DrawEventPicker("On Value Changed", onValueChangedEvent_);
			}
			ImGui::TreePop();
		}
	}

	if (visualType_ == UIVisualType::MyGuiPanel) {
		if (ImGui::TreeNodeEx("MyGuiPanel Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat("Max Height", &myGuiMaxHeight_, 2.0f, 40.0f, 1080.0f);
			ImGui::Checkbox("Hide Title Bar", &myGuiNoTitleBar_);

			if (ImGui::SmallButton("+ Add Text Line")) {
				myGuiTextLines_.push_back("New Line");
			}
			for (size_t i = 0; i < myGuiTextLines_.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));
				char lineBuf[256]{};
				strncpy_s(lineBuf, myGuiTextLines_[i].c_str(), sizeof(lineBuf) - 1);
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30.0f);
				if (ImGui::InputText("##Line", lineBuf, sizeof(lineBuf))) {
					myGuiTextLines_[i] = lineBuf;
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("X")) {
					myGuiTextLines_.erase(myGuiTextLines_.begin() + i);
					ImGui::PopID();
					break;
				}
				ImGui::PopID();
			}
			ImGui::TreePop();
		}
	}

	if (visualType_ != UIVisualType::MyGuiPanel && is2DRender) {
		if (ImGui::TreeNode("Focus Outline Frame")) {
			const char* frameModes[] = {
				"None",
				"Full Rect",
				"Corner Brackets (L-Shape)",
				"Double Frame (Rect + Brackets)"
			};
			int modeIdx = static_cast<int>(focusFrameStyle_);
			if (ImGui::Combo("Frame Style", &modeIdx, frameModes, IM_ARRAYSIZE(frameModes))) {
				focusFrameStyle_ = static_cast<FocusFrameStyle>(modeIdx);
			}

			if (focusFrameStyle_ != FocusFrameStyle::None) {
				ImGui::ColorEdit4("Focus Color", &focusOutlineColor_.x);
				ImGui::DragFloat("Outer Offset", &focusOutlineOffset_, 0.5f, -10.0f, 40.0f, "%.1f px");
				ImGui::DragFloat("Line Thickness", &focusOutlineWidth_, 0.2f, 0.5f, 12.0f, "%.1f px");
				if (focusFrameStyle_ != FocusFrameStyle::FullRect) {
					ImGui::DragFloat("Bracket Length", &focusBracketLength_, 0.5f, 4.0f, 80.0f, "%.1f px");
				}
				ImGui::DragFloat("Pulse Speed", &focusPulseSpeed_, 0.2f, 0.0f, 15.0f);
			}
			ImGui::TreePop();
		}
	}

	if (ImGui::TreeNode("Navigation, Selector, Events & SE")) {
		bool selectable = isSelectable_;
		if (ImGui::Checkbox("Is Selectable", &selectable)) {
			if (selectable && !isSelectable_ && uiId_ >= 0) {
				UINavigationManager::GetInstance()->RegisterUI(uiId_, this);
			}
			else if (!selectable && isSelectable_ && uiId_ >= 0) {
				UINavigationManager::GetInstance()->UnregisterUI(uiId_, this);
			}
			isSelectable_ = selectable;
		}
		ImGui::Checkbox("Block Raycast (Behind UI)", &blockRaycast_);

		int editId = uiId_;
		if (ImGui::InputInt("UI ID", &editId)) {
			SetUIId(editId);
		}
		ImGui::InputInt("Nav Up ID", &navUpId_);
		ImGui::InputInt("Nav Down ID", &navDownId_);
		ImGui::InputInt("Nav Left ID", &navLeftId_);
		ImGui::InputInt("Nav Right ID", &navRightId_);

		ImGui::Separator();
		ImGui::Checkbox("Toggle / Selector Mode", &isSelector_);
		if (isSelector_) {
			if (ImGui::SmallButton("Preset: ON / OFF")) {
				selectorOptions_ = { "OFF", "ON" };
				SetSelectorIndex(0);
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("+ Add Option")) {
				selectorOptions_.push_back("Option");
			}
			ImGui::Checkbox("Show < > Arrows", &selectorShowArrows_);

			int editOptIdx = selectorIndex_;
			if (ImGui::InputInt("Current Index", &editOptIdx)) {
				SetSelectorIndex(editOptIdx);
			}
			for (size_t i = 0; i < selectorOptions_.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));
				char optBuf[128]{};
				strncpy_s(optBuf, selectorOptions_[i].c_str(), sizeof(optBuf) - 1);
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30.0f);
				if (ImGui::InputText("##Opt", optBuf, sizeof(optBuf))) {
					selectorOptions_[i] = optBuf;
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("X") && selectorOptions_.size() > 1) {
					selectorOptions_.erase(selectorOptions_.begin() + i);
					SetSelectorIndex(selectorIndex_);
					ImGui::PopID();
					break;
				}
				ImGui::PopID();
			}
			DataBindingHub::GetInstance()->DrawKeyPicker("Selector Output Key", selectorOutputBindKey_);
		}

		ImGui::Separator();
		EventManager::GetInstance()->DrawEventPicker("On Click Event", onClickEventName_);

		char hideBuf[64]{}, showBuf[64]{};
		strncpy_s(hideBuf, hideFolderOnClick_.c_str(), sizeof(hideBuf) - 1);
		strncpy_s(showBuf, showFolderOnClick_.c_str(), sizeof(showBuf) - 1);
		if (ImGui::InputText("Hide Folder", hideBuf, sizeof(hideBuf))) hideFolderOnClick_ = hideBuf;
		if (ImGui::InputText("Show Folder", showBuf, sizeof(showBuf))) showFolderOnClick_ = showBuf;
		ImGui::InputInt("Focus ID After Click", &focusIdAfterClick_);

		ImGui::Separator();
		auto* music = Music::GetInstance();
		music->DrawSEPicker("Focus SE", onFocusSound_);
		music->DrawSEPicker("Click SE", onClickSound_);
		music->DrawSEPicker("Cancel SE", onCancelSound_);
		ImGui::TreePop();
	}

	if (visualType_ != UIVisualType::QuadOnly && visualType_ != UIVisualType::SpriteOnly) {
		if (ImGui::TreeNodeEx("Text Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			char textBuf[256]{};
			strncpy_s(textBuf, textTemplate_.c_str(), sizeof(textBuf) - 1);
			if (ImGui::InputText("Text Template", textBuf, sizeof(textBuf))) {
				textTemplate_ = textBuf;
			}
			DataBindingHub::GetInstance()->DrawKeyPicker("Insert Variable", textTemplate_, true);

			MtsdfTextDrawer::DrawTextStylePicker("Text Style", textColor_, textOutlineColor_, textOutlineWidth_, &fontSize_);

			if (visualType_ != UIVisualType::MyGuiPanel) {
				ImGui::DragFloat2("Text Offset", &textOffset_.x, is2DRender ? 0.5f : 0.02f);
				const char* aligns[] = { "Left", "Center", "Right" };
				int alignIdx = static_cast<int>(textAlign_);
				if (ImGui::Combo("Text Align", &alignIdx, aligns, IM_ARRAYSIZE(aligns))) {
					textAlign_ = static_cast<TextAlign>(alignIdx);
				}
			}
			ImGui::TreePop();
		}
	}

	ImGui::PopID();
#endif
}

// =========================================================
// JSON シリアライズ / デシリアライズ
// =========================================================
json UIComponent::Serialize() const {
	return {
		{ "spaceMode", static_cast<int>(spaceMode_) },
		{ "visualType", static_cast<int>(visualType_) },
		{ "uiId", uiId_ },
		{ "navUpId", navUpId_ },
		{ "navDownId", navDownId_ },
		{ "navLeftId", navLeftId_ },
		{ "navRightId", navRightId_ },
		{ "isSelectable", isSelectable_ },
		{ "blockRaycast", blockRaycast_ },
		{ "onClickEventName", onClickEventName_ },
		{ "hideFolderOnClick", hideFolderOnClick_ },
		{ "showFolderOnClick", showFolderOnClick_ },
		{ "focusIdAfterClick", focusIdAfterClick_ },
		{ "onFocusSound", onFocusSound_ },
		{ "onClickSound", onClickSound_ },
		{ "onCancelSound", onCancelSound_ },
		{ "anchor", static_cast<int>(anchor_) },
		{ "pivot", { pivot_.x, pivot_.y } },
		{ "size", { size_.x, size_.y } },
		{ "layer", layer_ },
		{ "pixelScale3D", pixelScale3D_ },
		{ "layoutType", static_cast<int>(layoutType_) },
		{ "layoutPadding", { layoutPadding_.x, layoutPadding_.y } },
		{ "layoutSpacing", { layoutSpacing_.x, layoutSpacing_.y } },
		{ "layoutGridColumns", layoutGridColumns_ },
		{ "layoutAutoNavLink", layoutAutoNavLink_ },
		{ "alpha", alpha_ },
		{ "billboardMode", static_cast<int>(billboardMode_) },
		{ "projectWorldToScreen2D", projectWorldToScreen2D_ },
		{ "worldProjectionOffset", { worldProjectionOffset_.x, worldProjectionOffset_.y, worldProjectionOffset_.z } },
		{ "hideWhenBehindCamera", hideWhenBehindCamera_ },
		{ "textureName", textureName_ },
		{ "normalColor", { normalColor_.x, normalColor_.y, normalColor_.z, normalColor_.w } },
		{ "bottomColor", { bottomColor_.x, bottomColor_.y, bottomColor_.z, bottomColor_.w } },
		{ "hoverColor", { hoverColor_.x, hoverColor_.y, hoverColor_.z, hoverColor_.w } },
		{ "selectedColor", { selectedColor_.x, selectedColor_.y, selectedColor_.z, selectedColor_.w } },
		{ "pressedColor", { pressedColor_.x, pressedColor_.y, pressedColor_.z, pressedColor_.w } },
		{ "borderColor", { borderColor_.x, borderColor_.y, borderColor_.z, borderColor_.w } },
		{ "cornerRadius", cornerRadius_ },
		{ "borderWidth", borderWidth_ },
		{ "focusFrameStyle", static_cast<int>(focusFrameStyle_) },
		{ "focusOutlineColor", { focusOutlineColor_.x, focusOutlineColor_.y, focusOutlineColor_.z, focusOutlineColor_.w } },
		{ "focusOutlineOffset", focusOutlineOffset_ },
		{ "focusOutlineWidth", focusOutlineWidth_ },
		{ "focusBracketLength", focusBracketLength_ },
		{ "focusPulseSpeed", focusPulseSpeed_ },
		{ "textTemplate", textTemplate_ },
		{ "fontSize", fontSize_ },
		{ "textOffset", { textOffset_.x, textOffset_.y } },
		{ "textAlign", static_cast<int>(textAlign_) },
		{ "textColor", { textColor_.x, textColor_.y, textColor_.z, textColor_.w } },
		{ "textOutlineColor", { textOutlineColor_.x, textOutlineColor_.y, textOutlineColor_.z, textOutlineColor_.w } },
		{ "textOutlineWidth", textOutlineWidth_ },
		{ "fillAmount", fillAmount_ },
		{ "fillDirection", static_cast<int>(fillDirection_) },
		{ "valueBindKey", valueBindKey_ },
		{ "maxValueBindKey", maxValueBindKey_ },
		{ "gaugeFillColor", { gaugeFillColor_.x, gaugeFillColor_.y, gaugeFillColor_.z, gaugeFillColor_.w } },
		{ "gaugeBgColor", { gaugeBgColor_.x, gaugeBgColor_.y, gaugeBgColor_.z, gaugeBgColor_.w } },
		{ "useDelayedGauge", useDelayedGauge_ },
		{ "delayedGaugeDelay", delayedGaugeDelay_ },
		{ "delayedGaugeSpeed", delayedGaugeSpeed_ },
		{ "delayedGaugeColor", { delayedGaugeColor_.x, delayedGaugeColor_.y, delayedGaugeColor_.z, delayedGaugeColor_.w } },
		{ "isSlider", isSlider_ },
		{ "sliderValue", sliderValue_ },
		{ "sliderMin", sliderMin_ },
		{ "sliderMax", sliderMax_ },
		{ "sliderStep", sliderStep_ },
		{ "sliderOutputBindKey", sliderOutputBindKey_ },
		{ "onValueChangedEvent", onValueChangedEvent_ },
		{ "isSelector", isSelector_ },
		{ "selectorOptions", selectorOptions_ },
		{ "selectorIndex", selectorIndex_ },
		{ "selectorShowArrows", selectorShowArrows_ },
		{ "selectorOutputBindKey", selectorOutputBindKey_ },
		{ "myGuiMaxHeight", myGuiMaxHeight_ },
		{ "myGuiNoTitleBar", myGuiNoTitleBar_ },
		{ "myGuiTextLines", myGuiTextLines_ }
	};
}

void UIComponent::Deserialize(const json& j) {
	auto readVec2 = [&](const char* key, Vector2& out) {
		if (j.contains(key) && j[key].is_array() && j[key].size() >= 2) {
			out = { j[key][0].get<float>(), j[key][1].get<float>() };
		}
		};
	auto readVec3 = [&](const char* key, Vector3& out) {
		if (j.contains(key) && j[key].is_array() && j[key].size() >= 3) {
			out = { j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>() };
		}
		};
	auto readVec4 = [&](const char* key, Vector4& out) {
		if (j.contains(key) && j[key].is_array() && j[key].size() >= 4) {
			out = { j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>(), j[key][3].get<float>() };
		}
		};

	spaceMode_ = static_cast<UISpaceMode>(j.value("spaceMode", static_cast<int>(spaceMode_)));
	visualType_ = static_cast<UIVisualType>(j.value("visualType", static_cast<int>(visualType_)));

	int newId = j.value("uiId", uiId_);
	bool newSelectable = j.value("isSelectable", isSelectable_);
	if (isSelectable_ && uiId_ >= 0) {
		UINavigationManager::GetInstance()->UnregisterUI(uiId_, this);
	}
	uiId_ = newId;
	isSelectable_ = newSelectable;
	if (isSelectable_ && uiId_ >= 0) {
		UINavigationManager::GetInstance()->RegisterUI(uiId_, this);
	}
	blockRaycast_ = j.value("blockRaycast", blockRaycast_);

	navUpId_ = j.value("navUpId", navUpId_);
	navDownId_ = j.value("navDownId", navDownId_);
	navLeftId_ = j.value("navLeftId", navLeftId_);
	navRightId_ = j.value("navRightId", navRightId_);

	onClickEventName_ = j.value("onClickEventName", onClickEventName_);
	hideFolderOnClick_ = j.value("hideFolderOnClick", hideFolderOnClick_);
	showFolderOnClick_ = j.value("showFolderOnClick", showFolderOnClick_);
	focusIdAfterClick_ = j.value("focusIdAfterClick", focusIdAfterClick_);

	onFocusSound_ = j.value("onFocusSound", onFocusSound_);
	onClickSound_ = j.value("onClickSound", onClickSound_);
	onCancelSound_ = j.value("onCancelSound", onCancelSound_);

	anchor_ = static_cast<UIAnchor>(j.value("anchor", static_cast<int>(anchor_)));
	readVec2("pivot", pivot_);
	readVec2("size", size_);
	layer_ = j.value("layer", layer_);
	pixelScale3D_ = j.value("pixelScale3D", pixelScale3D_);

	layoutType_ = static_cast<UILayoutType>(j.value("layoutType", static_cast<int>(layoutType_)));
	readVec2("layoutPadding", layoutPadding_);
	readVec2("layoutSpacing", layoutSpacing_);
	layoutGridColumns_ = j.value("layoutGridColumns", layoutGridColumns_);
	layoutAutoNavLink_ = j.value("layoutAutoNavLink", layoutAutoNavLink_);

	alpha_ = j.value("alpha", alpha_);
	fadeTargetAlpha_ = alpha_;

	billboardMode_ = static_cast<World3DBillboardMode>(j.value("billboardMode", static_cast<int>(billboardMode_)));
	projectWorldToScreen2D_ = j.value("projectWorldToScreen2D", projectWorldToScreen2D_);
	readVec3("worldProjectionOffset", worldProjectionOffset_);
	hideWhenBehindCamera_ = j.value("hideWhenBehindCamera", hideWhenBehindCamera_);

	textureName_ = j.value("textureName", textureName_);
	readVec4("normalColor", normalColor_);
	readVec4("bottomColor", bottomColor_);
	readVec4("hoverColor", hoverColor_);
	readVec4("selectedColor", selectedColor_);
	readVec4("pressedColor", pressedColor_);
	readVec4("borderColor", borderColor_);
	cornerRadius_ = j.value("cornerRadius", cornerRadius_);
	borderWidth_ = j.value("borderWidth", borderWidth_);

	focusFrameStyle_ = static_cast<FocusFrameStyle>(j.value("focusFrameStyle", static_cast<int>(focusFrameStyle_)));
	readVec4("focusOutlineColor", focusOutlineColor_);
	focusOutlineOffset_ = j.value("focusOutlineOffset", focusOutlineOffset_);
	focusOutlineWidth_ = j.value("focusOutlineWidth", focusOutlineWidth_);
	focusBracketLength_ = j.value("focusBracketLength", focusBracketLength_);
	focusPulseSpeed_ = j.value("focusPulseSpeed", focusPulseSpeed_);

	textTemplate_ = j.value("textTemplate", textTemplate_);
	fontSize_ = j.value("fontSize", fontSize_);
	readVec2("textOffset", textOffset_);
	textAlign_ = static_cast<TextAlign>(j.value("textAlign", static_cast<int>(textAlign_)));
	readVec4("textColor", textColor_);
	readVec4("textOutlineColor", textOutlineColor_);
	textOutlineWidth_ = j.value("textOutlineWidth", textOutlineWidth_);

	fillAmount_ = j.value("fillAmount", fillAmount_);
	delayedFillAmount_ = fillAmount_;
	fillDirection_ = static_cast<UIFillDirection>(j.value("fillDirection", static_cast<int>(fillDirection_)));
	valueBindKey_ = j.value("valueBindKey", valueBindKey_);
	maxValueBindKey_ = j.value("maxValueBindKey", maxValueBindKey_);
	readVec4("gaugeFillColor", gaugeFillColor_);
	readVec4("gaugeBgColor", gaugeBgColor_);

	useDelayedGauge_ = j.value("useDelayedGauge", useDelayedGauge_);
	delayedGaugeDelay_ = j.value("delayedGaugeDelay", delayedGaugeDelay_);
	delayedGaugeSpeed_ = j.value("delayedGaugeSpeed", delayedGaugeSpeed_);
	readVec4("delayedGaugeColor", delayedGaugeColor_);

	isSlider_ = j.value("isSlider", isSlider_);
	sliderValue_ = j.value("sliderValue", sliderValue_);
	sliderMin_ = j.value("sliderMin", sliderMin_);
	sliderMax_ = j.value("sliderMax", sliderMax_);
	sliderStep_ = j.value("sliderStep", sliderStep_);
	sliderOutputBindKey_ = j.value("sliderOutputBindKey", sliderOutputBindKey_);
	onValueChangedEvent_ = j.value("onValueChangedEvent", onValueChangedEvent_);

	isSelector_ = j.value("isSelector", isSelector_);
	if (j.contains("selectorOptions") && j["selectorOptions"].is_array()) {
		selectorOptions_.clear();
		for (const auto& item : j["selectorOptions"]) {
			selectorOptions_.push_back(item.get<std::string>());
		}
	}
	selectorIndex_ = j.value("selectorIndex", selectorIndex_);
	selectorShowArrows_ = j.value("selectorShowArrows", selectorShowArrows_);
	selectorOutputBindKey_ = j.value("selectorOutputBindKey", selectorOutputBindKey_);

	myGuiMaxHeight_ = j.value("myGuiMaxHeight", myGuiMaxHeight_);
	myGuiNoTitleBar_ = j.value("myGuiNoTitleBar", myGuiNoTitleBar_);
	if (j.contains("myGuiTextLines") && j["myGuiTextLines"].is_array()) {
		myGuiTextLines_.clear();
		for (const auto& item : j["myGuiTextLines"]) {
			myGuiTextLines_.push_back(item.get<std::string>());
		}
	}
}