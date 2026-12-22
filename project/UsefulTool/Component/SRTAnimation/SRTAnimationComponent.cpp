#include "SRTAnimationComponent.h"
#include "DynamicObject.h"
#include "EventManager.h"
#include <algorithm>
#include <cmath>

SRTAnimationComponent::~SRTAnimationComponent() {
	ClearSubscriptions();
}

void SRTAnimationComponent::ClearSubscriptions() {
	auto* ev = EventManager::GetInstance();
	for (auto& [evName, id] : eventSubscriptions_) {
		ev->Unsubscribe(evName, id);
	}
	eventSubscriptions_.clear();
}

void SRTAnimationComponent::Initialize() {
	if (master_ && !baseCaptured_) {
		CaptureBaseTransform();
	}
}

void SRTAnimationComponent::CaptureBaseTransform() {
	if (!master_) return;
	baseScale_ = master_->GetTransform().GetScale();
	baseRotation_ = master_->GetTransform().GetRotation();
	basePosition_ = master_->GetTransform().GetTranslation();
	baseCaptured_ = true;
}

void SRTAnimationComponent::AddOrUpdateClip(const SRTAnimationClip& clip) {
	clips_[clip.stateName] = clip;
	RebindAllEvents();
}

void SRTAnimationComponent::RebindAllEvents() {
	ClearSubscriptions();
	auto* ev = EventManager::GetInstance();

	for (const auto& [stateName, clip] : clips_) {
		if (!clip.triggerEventName.empty()) {
			ev->RegisterEventName(clip.triggerEventName);
			uint64_t id = ev->Subscribe(clip.triggerEventName, [this, stateName](const DynamicEventPayload&) {
				if (master_ && !master_->IsActive()) {
					master_->SetActive(true);
				}
				PlayState(stateName, true);
				});
			eventSubscriptions_.emplace_back(clip.triggerEventName, id);
		}
	}
}

void SRTAnimationComponent::PlayState(const std::string& stateName, bool forceRestart) {
	auto it = clips_.find(stateName);
	if (it == clips_.end()) return;

	if (!baseCaptured_ && master_) {
		CaptureBaseTransform();
	}

	if (!forceRestart && currentState_ == stateName && isPlaying_) {
		return;
	}

	currentState_ = stateName;
	timer_ = 0.0f;
	isPlaying_ = true;
}

void SRTAnimationComponent::Update(float deltaTime) {
	if (!master_) return;
	if (!baseCaptured_) {
		CaptureBaseTransform();
	}

	// 初回起動時にデフォルトステートがあれば自動再生
	if (currentState_.empty() && !defaultState_.empty() && clips_.count(defaultState_)) {
		PlayState(defaultState_, true);
	}

	if (!isPlaying_ || currentState_.empty()) return;

	auto it = clips_.find(currentState_);
	if (it == clips_.end()) return;
	const SRTAnimationClip& clip = it->second;

	timer_ += deltaTime;
	if (timer_ < clip.delay) return;

	float activeTime = timer_ - clip.delay;
	float dur = (std::max)(0.0001f, clip.duration);
	float rawProgress = activeTime / dur;
	bool finished = false;

	if (clip.isLoop) {
		if (clip.isPingPong) {
			float cycle = std::fmod(rawProgress, 2.0f);
			rawProgress = (cycle <= 1.0f) ? cycle : (2.0f - cycle);
		}
		else {
			rawProgress = std::fmod(rawProgress, 1.0f);
		}
	}
	else {
		if (rawProgress >= 1.0f) {
			rawProgress = 1.0f;
			finished = true;
		}
	}

	// 既存の Easing 関数を利用して SRT を補間
	Vector3 s = Easing(clip.startScale, clip.endScale, rawProgress, 1.0f, clip.easeType);
	Vector3 r = Easing(clip.startRotation, clip.endRotation, rawProgress, 1.0f, clip.easeType);
	Vector3 t = Easing(clip.startPosition, clip.endPosition, rawProgress, 1.0f, clip.easeType);

	if (clip.useRelativeOffset) {
		master_->SetScale({ baseScale_.x + s.x, baseScale_.y + s.y, baseScale_.z + s.z });
		master_->SetRotation({ baseRotation_.x + r.x, baseRotation_.y + r.y, baseRotation_.z + r.z });
		master_->SetPosition({ basePosition_.x + t.x, basePosition_.y + t.y, basePosition_.z + t.z });
	}
	else {
		master_->SetScale(s);
		master_->SetRotation(r);
		master_->SetPosition(t);
	}

	hasColorAnim_ = clip.animateColor;
	if (clip.animateColor) {
		currentColor_ = Easing(clip.startColor, clip.endColor, rawProgress, 1.0f, clip.easeType);
	}

	if (finished) {
		isPlaying_ = false;
		if (clip.hideObjectOnEnd) {
			master_->SetActive(false);
		}
		else if (!clip.nextStateOnEnd.empty()) {
			PlayState(clip.nextStateOnEnd, true);
		}
	}
}

void SRTAnimationComponent::DrawUI() {
#ifdef USE_IMGUI
	if (ImGui::TreeNode("SRT Animation Component")) {
		ImGui::Text("Current State: %s (%s)", currentState_.c_str(), isPlaying_ ? "Playing" : "Stopped");

		if (ImGui::Button("Capture Current SRT as Base")) {
			CaptureBaseTransform();
		}

		// 新規場面（ステート）の自由追加
		static char newStateBuf[64] = "Enter";
		ImGui::InputText("New Scene/State Name", newStateBuf, sizeof(newStateBuf));
		ImGui::SameLine();
		if (ImGui::Button("+ Add State")) {
			SRTAnimationClip newClip;
			newClip.stateName = newStateBuf;
			AddOrUpdateClip(newClip);
		}

		ImGui::Separator();

		for (auto& [stateName, clip] : clips_) {
			ImGui::PushID(stateName.c_str());
			if (ImGui::TreeNode(stateName.c_str())) {
				if (ImGui::Button("Preview Play")) {
					PlayState(stateName, true);
				}

				char nextBuf[64];
				std::snprintf(nextBuf, sizeof(nextBuf), "%s", clip.nextStateOnEnd.c_str());
				
				EventManager::GetInstance()->DrawEventPicker("Trigger Event", clip.triggerEventName);
		
				ImGui::InputText("Next State On End", nextBuf, sizeof(nextBuf));
				clip.nextStateOnEnd = nextBuf;

				ImGui::Checkbox("Relative Offset", &clip.useRelativeOffset);
				ImGui::DragFloat("Duration", &clip.duration, 0.05f, 0.01f, 10.0f);
				ImGui::DragFloat("Delay", &clip.delay, 0.05f, 0.0f, 10.0f);

				int easeIdx = static_cast<int>(clip.easeType);
				if (ImGui::SliderInt("Easing Type ID", &easeIdx, 0, static_cast<int>(EASINGTYPE::InOutBounce))) {
					clip.easeType = static_cast<EASINGTYPE>(easeIdx);
				}

				ImGui::DragFloat3("Start Pos", &clip.startPosition.x, 0.5f);
				ImGui::DragFloat3("End Pos", &clip.endPosition.x, 0.5f);
				ImGui::DragFloat3("Start Rot", &clip.startRotation.x, 0.05f);
				ImGui::DragFloat3("End Rot", &clip.endRotation.x, 0.05f);
				ImGui::DragFloat3("Start Scale", &clip.startScale.x, 0.05f);
				ImGui::DragFloat3("End Scale", &clip.endScale.x, 0.05f);

				ImGui::Checkbox("Animate Color/Alpha", &clip.animateColor);
				if (clip.animateColor) {
					ImGui::ColorEdit4("Start Color", &clip.startColor.x);
					ImGui::ColorEdit4("End Color", &clip.endColor.x);
				}

				ImGui::Checkbox("Loop", &clip.isLoop);
				ImGui::Checkbox("PingPong", &clip.isPingPong);
				ImGui::Checkbox("Hide Object On End", &clip.hideObjectOnEnd);

				ImGui::TreePop();
			}
			ImGui::PopID();
		}

		ImGui::TreePop();
	}
#endif
}

json SRTAnimationComponent::Serialize() const {
	json j;
	j["defaultState"] = defaultState_;
	j["baseScale"] = { baseScale_.x, baseScale_.y, baseScale_.z };
	j["baseRotation"] = { baseRotation_.x, baseRotation_.y, baseRotation_.z };
	j["basePosition"] = { basePosition_.x, basePosition_.y, basePosition_.z };

	json clipsJson = json::array();
	for (const auto& [name, c] : clips_) {
		clipsJson.push_back({
			{"stateName", c.stateName},
			{"triggerEventName", c.triggerEventName},
			{"useRelativeOffset", c.useRelativeOffset},
			{"startScale", {c.startScale.x, c.startScale.y, c.startScale.z}},
			{"endScale", {c.endScale.x, c.endScale.y, c.endScale.z}},
			{"startRotation", {c.startRotation.x, c.startRotation.y, c.startRotation.z}},
			{"endRotation", {c.endRotation.x, c.endRotation.y, c.endRotation.z}},
			{"startPosition", {c.startPosition.x, c.startPosition.y, c.startPosition.z}},
			{"endPosition", {c.endPosition.x, c.endPosition.y, c.endPosition.z}},
			{"startColor", {c.startColor.x, c.startColor.y, c.startColor.z, c.startColor.w}},
			{"endColor", {c.endColor.x, c.endColor.y, c.endColor.z, c.endColor.w}},
			{"animateColor", c.animateColor},
			{"duration", c.duration},
			{"delay", c.delay},
			{"easeType", static_cast<int>(c.easeType)},
			{"isLoop", c.isLoop},
			{"isPingPong", c.isPingPong},
			{"hideObjectOnEnd", c.hideObjectOnEnd},
			{"nextStateOnEnd", c.nextStateOnEnd}
			});
	}
	j["clips"] = clipsJson;
	return j;
}

void SRTAnimationComponent::Deserialize(const json& j) {
	if (j.contains("defaultState")) defaultState_ = j["defaultState"].get<std::string>();
	if (j.contains("baseScale")) {
		baseScale_ = { j["baseScale"][0], j["baseScale"][1], j["baseScale"][2] };
		baseCaptured_ = true;
	}
	if (j.contains("baseRotation")) {
		baseRotation_ = { j["baseRotation"][0], j["baseRotation"][1], j["baseRotation"][2] };
	}
	if (j.contains("basePosition")) {
		basePosition_ = { j["basePosition"][0], j["basePosition"][1], j["basePosition"][2] };
	}

	clips_.clear();
	if (j.contains("clips") && j["clips"].is_array()) {
		for (const auto& cj : j["clips"]) {
			SRTAnimationClip c;
			c.stateName = cj.value("stateName", "Idle");
			c.triggerEventName = cj.value("triggerEventName", "");
			c.useRelativeOffset = cj.value("useRelativeOffset", true);
			if (cj.contains("startScale")) c.startScale = { cj["startScale"][0], cj["startScale"][1], cj["startScale"][2] };
			if (cj.contains("endScale")) c.endScale = { cj["endScale"][0], cj["endScale"][1], cj["endScale"][2] };
			if (cj.contains("startRotation")) c.startRotation = { cj["startRotation"][0], cj["startRotation"][1], cj["startRotation"][2] };
			if (cj.contains("endRotation")) c.endRotation = { cj["endRotation"][0], cj["endRotation"][1], cj["endRotation"][2] };
			if (cj.contains("startPosition")) c.startPosition = { cj["startPosition"][0], cj["startPosition"][1], cj["startPosition"][2] };
			if (cj.contains("endPosition")) c.endPosition = { cj["endPosition"][0], cj["endPosition"][1], cj["endPosition"][2] };
			if (cj.contains("startColor")) c.startColor = { cj["startColor"][0], cj["startColor"][1], cj["startColor"][2], cj["startColor"][3] };
			if (cj.contains("endColor")) c.endColor = { cj["endColor"][0], cj["endColor"][1], cj["endColor"][2], cj["endColor"][3] };
			c.animateColor = cj.value("animateColor", false);
			c.duration = cj.value("duration", 0.35f);
			c.delay = cj.value("delay", 0.0f);
			c.easeType = static_cast<EASINGTYPE>(cj.value("easeType", 0));
			c.isLoop = cj.value("isLoop", false);
			c.isPingPong = cj.value("isPingPong", false);
			c.hideObjectOnEnd = cj.value("hideObjectOnEnd", false);
			c.nextStateOnEnd = cj.value("nextStateOnEnd", "");
			clips_[c.stateName] = c;
		}
	}
	RebindAllEvents();
}