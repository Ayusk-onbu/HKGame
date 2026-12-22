#include "EventTriggerComponent.h"
#include "DynamicObject.h"
#include "EventManager.h"
#include "DynamicObjectManager.h"
#include "Vector3.h"

void EventTriggerComponent::Initialize() {
	ResetTrigger();
	if (!onEnterEvent_.empty()) EventManager::GetInstance()->RegisterEventName(onEnterEvent_);
	if (!onStayEvent_.empty())  EventManager::GetInstance()->RegisterEventName(onStayEvent_);
	if (!onExitEvent_.empty())  EventManager::GetInstance()->RegisterEventName(onExitEvent_);
}

void EventTriggerComponent::ResetTrigger() {
	hasTriggered_ = false;
	wasInside_ = false;
	collidedThisFrame_ = false;
	lastCollidedTarget_ = nullptr;
	cooldownTimer_ = 0.0f;
	elapsedTimer_ = 0.0f;
}

bool EventTriggerComponent::IsTargetMatched(DynamicObject* other) const {
	if (!other) return false;
	if (targetNameFilter_.empty()) return true;
	return other->GetName() == targetNameFilter_;
}

void EventTriggerComponent::FireTrigger(const std::string& eventName, DynamicObject* target) {
	if (eventName.empty()) return;
	if (triggerOnce_ && hasTriggered_) return;
	if (cooldownTimer_ > 0.0f) return;

	DynamicEventPayload payload;
	if (master_) {
		Vector3 basePos = master_->GetWorldPosition();
		payload.Set("position", Add(basePos, payloadPositionOffset_));
		payload.Set("senderName", master_->GetName());
	}
	if (target) {
		payload.Set("targetName", target->GetName());
	}
	payload.Set("value", payloadValue_);
	if (!payloadText_.empty()) {
		payload.Set("text", payloadText_);
	}

	EventManager::GetInstance()->FireDynamicEvent(eventName, payload);

	hasTriggered_ = true;
	cooldownTimer_ = cooldown_;

	if (hideSelfOnTrigger_ && master_) {
		master_->SetActive(false);
	}
}

void EventTriggerComponent::OnCollision(DynamicObject* other, const Vector3& pushOut) {
	if (mode_ != TriggerConditionMode::OnCollision) return;
	if (!IsTargetMatched(other)) return;

	collidedThisFrame_ = true;
	lastCollidedTarget_ = other;
}

void EventTriggerComponent::Update(float deltaTime) {
	if (!master_ || !master_->IsActiveInHierarchy()) return;

	if (cooldownTimer_ > 0.0f) {
		cooldownTimer_ -= deltaTime;
	}

	// 1. 衝突トリガーモード（Enter / Stay / Exit の状態遷移を判定）
	if (mode_ == TriggerConditionMode::OnCollision) {
		if (collidedThisFrame_) {
			if (!wasInside_) {
				FireTrigger(onEnterEvent_, lastCollidedTarget_);
			}
			else {
				FireTrigger(onStayEvent_, lastCollidedTarget_);
			}
		}
		else if (wasInside_) {
			FireTrigger(onExitEvent_, lastCollidedTarget_);
			lastCollidedTarget_ = nullptr;
		}

		wasInside_ = collidedThisFrame_;
		collidedThisFrame_ = false;
	}
	// 2. 距離半径トリガーモード（コライダー無しで接近・離脱を検知）
	else if (mode_ == TriggerConditionMode::OnDistanceRadius) {
		DynamicObject* target = DynamicObjectManager::GetInstance()->FindObject(targetNameFilter_);
		if (target && target->IsActiveInHierarchy()) {
			Vector3 diff = Subtract(target->GetWorldPosition(), master_->GetWorldPosition());
			float dist = Length(diff);
			bool isInside = (dist <= triggerRadius_);

			if (isInside && !wasInside_) {
				FireTrigger(onEnterEvent_, target);
			}
			else if (isInside && wasInside_) {
				FireTrigger(onStayEvent_, target);
			}
			else if (!isInside && wasInside_) {
				FireTrigger(onExitEvent_, target);
			}
			wasInside_ = isInside;
		}
	}
	// 3. タイマートリガーモード（有効化から一定時間後に発火）
	else if (mode_ == TriggerConditionMode::OnTimer) {
		if (triggerOnce_ && hasTriggered_) return;
		elapsedTimer_ += deltaTime;
		if (elapsedTimer_ >= timerDuration_) {
			elapsedTimer_ = 0.0f;
			FireTrigger(onEnterEvent_, nullptr);
		}
	}
}

void EventTriggerComponent::DrawUI() {
#ifdef USE_IMGUI
	if (ImGui::TreeNode("Event Trigger Component")) {
		const char* modeNames[] = { "OnCollision", "OnDistanceRadius", "OnTimer" };
		int modeIdx = static_cast<int>(mode_);
		if (ImGui::Combo("Trigger Mode", &modeIdx, modeNames, IM_ARRAYSIZE(modeNames))) {
			mode_ = static_cast<TriggerConditionMode>(modeIdx);
			ResetTrigger();
		}

		char filterBuf[64], enterBuf[128], stayBuf[128], exitBuf[128], textBuf[128];
		std::snprintf(filterBuf, sizeof(filterBuf), "%s", targetNameFilter_.c_str());
		std::snprintf(enterBuf, sizeof(enterBuf), "%s", onEnterEvent_.c_str());
		std::snprintf(stayBuf, sizeof(stayBuf), "%s", onStayEvent_.c_str());
		std::snprintf(exitBuf, sizeof(exitBuf), "%s", onExitEvent_.c_str());
		std::snprintf(textBuf, sizeof(textBuf), "%s", payloadText_.c_str());

		if (mode_ != TriggerConditionMode::OnTimer) {
			if (ImGui::InputText("Target Name Filter", filterBuf, sizeof(filterBuf))) targetNameFilter_ = filterBuf;
		}
		if (mode_ == TriggerConditionMode::OnDistanceRadius) {
			ImGui::DragFloat("Trigger Radius", &triggerRadius_, 0.1f, 0.1f, 100.0f);
		}
		if (mode_ == TriggerConditionMode::OnTimer) {
			ImGui::DragFloat("Timer Duration", &timerDuration_, 0.1f, 0.05f, 60.0f);
		}

		ImGui::Separator();
		if (ImGui::InputText("On Enter / Fire Event", enterBuf, sizeof(enterBuf))) onEnterEvent_ = enterBuf;
		if (ImGui::InputText("On Stay Event", stayBuf, sizeof(stayBuf))) onStayEvent_ = stayBuf;
		if (ImGui::InputText("On Exit Event", exitBuf, sizeof(exitBuf))) onExitEvent_ = exitBuf;

		ImGui::Separator();
		ImGui::DragFloat3("Payload Pos Offset", &payloadPositionOffset_.x, 0.1f);
		ImGui::DragFloat("Payload Value", &payloadValue_, 1.0f);
		if (ImGui::InputText("Payload Text", textBuf, sizeof(textBuf))) payloadText_ = textBuf;

		ImGui::Checkbox("Trigger Once", &triggerOnce_);
		ImGui::Checkbox("Hide Self On Trigger", &hideSelfOnTrigger_);
		ImGui::DragFloat("Cooldown (sec)", &cooldown_, 0.05f, 0.0f, 10.0f);

		if (ImGui::Button("Test Fire Now")) {
			cooldownTimer_ = 0.0f;
			hasTriggered_ = false;
			FireTrigger(onEnterEvent_, nullptr);
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset State")) {
			ResetTrigger();
		}

		ImGui::TreePop();
	}
#endif
}

json EventTriggerComponent::Serialize() const {
	return {
		{"mode", static_cast<int>(mode_)},
		{"targetNameFilter", targetNameFilter_},
		{"onEnterEvent", onEnterEvent_},
		{"onStayEvent", onStayEvent_},
		{"onExitEvent", onExitEvent_},
		{"payloadPositionOffset", {payloadPositionOffset_.x, payloadPositionOffset_.y, payloadPositionOffset_.z}},
		{"payloadValue", payloadValue_},
		{"payloadText", payloadText_},
		{"triggerOnce", triggerOnce_},
		{"hideSelfOnTrigger", hideSelfOnTrigger_},
		{"cooldown", cooldown_},
		{"triggerRadius", triggerRadius_},
		{"timerDuration", timerDuration_}
	};
}

void EventTriggerComponent::Deserialize(const json& j) {
	mode_ = static_cast<TriggerConditionMode>(j.value("mode", 0));
	targetNameFilter_ = j.value("targetNameFilter", "Player");
	onEnterEvent_ = j.value("onEnterEvent", "OnAreaEnter");
	onStayEvent_ = j.value("onStayEvent", "");
	onExitEvent_ = j.value("onExitEvent", "");
	if (j.contains("payloadPositionOffset")) {
		payloadPositionOffset_ = { j["payloadPositionOffset"][0], j["payloadPositionOffset"][1], j["payloadPositionOffset"][2] };
	}
	payloadValue_ = j.value("payloadValue", 0.0f);
	payloadText_ = j.value("payloadText", "");
	triggerOnce_ = j.value("triggerOnce", false);
	hideSelfOnTrigger_ = j.value("hideSelfOnTrigger", false);
	cooldown_ = j.value("cooldown", 0.5f);
	triggerRadius_ = j.value("triggerRadius", 3.0f);
	timerDuration_ = j.value("timerDuration", 2.0f);

	Initialize();
}