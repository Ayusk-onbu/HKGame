#pragma once
#include "Component.h"
#include "Easing.h"
#include <string>
#include <unordered_map>
#include <vector>
#include <cstdint>

struct SRTAnimationClip {
	std::string stateName = "Idle";      // 場面名（"Idle", "Enter", "Exit", "Selected", "Pressed" 等）
	std::string triggerEventName = "";   // このイベントが発火したら自動でこのアニメに切り替わる

	// アニメーション開始値と終了値（useRelativeOffset=true なら初期基準SRTからの加算値）
	bool useRelativeOffset = true;
	Vector3 startScale = { 0.0f, 0.0f, 0.0f };
	Vector3 endScale = { 0.0f, 0.0f, 0.0f };

	Vector3 startRotation = { 0.0f, 0.0f, 0.0f };
	Vector3 endRotation = { 0.0f, 0.0f, 0.0f };

	Vector3 startPosition = { 0.0f, 0.0f, 0.0f };
	Vector3 endPosition = { 0.0f, 0.0f, 0.0f };

	Vector4 startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 endColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool animateColor = false;

	float duration = 0.35f;              // 再生時間（秒）
	float delay = 0.0f;                  // 開始遅延（秒）
	EASINGTYPE easeType = EASINGTYPE::OutCubic;

	bool isLoop = false;                 // ループ再生（待機中の浮遊・脈動など）
	bool isPingPong = false;             // 往復再生（0 -> 1 -> 0）
	bool hideObjectOnEnd = false;        // 再生終了時に親DynamicObjectを自動でOFFにする（Exit演出やダメージ表示用）
	std::string nextStateOnEnd = "";     // 再生終了後に自動遷移する場面名（例: "Enter" -> "Idle"）
};

class SRTAnimationComponent : public Component {
public:
	SRTAnimationComponent() = default;
	~SRTAnimationComponent() override;

	void Initialize() override;
	void Update(float deltaTime) override;
	void DrawUI() override;
	std::string GetComponentName() const override { return "SRTAnimationComponent"; }
	json Serialize() const override;
	void Deserialize(const json& j) override;

	// 基準SRT（アニメーションの原点）を記録・更新
	void CaptureBaseTransform();

	// クリップ登録・再生
	void AddOrUpdateClip(const SRTAnimationClip& clip);
	void PlayState(const std::string& stateName, bool forceRestart = true);
	void Stop() { isPlaying_ = false; }

	const std::string& GetCurrentState() const { return currentState_; }
	const Vector4& GetAnimatedColor() const { return currentColor_; }
	bool HasColorAnimation() const { return hasColorAnim_; }

private:
	void RebindAllEvents();
	void ClearSubscriptions();

private:
	// 基準となるローカルSRT
	Vector3 baseScale_ = { 1.0f, 1.0f, 1.0f };
	Vector3 baseRotation_ = { 0.0f, 0.0f, 0.0f };
	Vector3 basePosition_ = { 0.0f, 0.0f, 0.0f };
	bool baseCaptured_ = false;

	// 場面名 -> アニメーションクリップ（無制限に追加可能）
	std::unordered_map<std::string, SRTAnimationClip> clips_;
	std::vector<std::pair<std::string, uint64_t>> eventSubscriptions_;

	std::string defaultState_ = "Idle";
	std::string currentState_ = "";
	float timer_ = 0.0f;
	bool isPlaying_ = false;

	Vector4 currentColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool hasColorAnim_ = false;
};