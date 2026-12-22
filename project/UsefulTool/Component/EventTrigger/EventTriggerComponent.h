#pragma once
#include "Component.h"
#include <string>

enum class TriggerConditionMode {
	OnCollision,      // コライダー衝突時（Enter / Stay / Exit）
	OnDistanceRadius, // 指定ターゲットが半径以内に入った時（コライダー不要の距離トリガー）
	OnTimer           // オブジェクト有効化から一定時間経過時
};

class EventTriggerComponent : public Component {
public:
	EventTriggerComponent() = default;
	~EventTriggerComponent() override = default;

	void Initialize() override;
	void Update(float deltaTime) override;
	void OnCollision(DynamicObject* other, const Vector3& pushOut) override;
	void DrawUI() override;

	std::string GetComponentName() const override { return "EventTriggerComponent"; }
	json Serialize() const override;
	void Deserialize(const json& j) override;

	// 外部やインスペクタから手動で発火・リセット
	void FireTrigger(const std::string& eventName, DynamicObject* target = nullptr);
	void ResetTrigger();

	// 設定パラメータ
	TriggerConditionMode mode_ = TriggerConditionMode::OnCollision;
	std::string targetNameFilter_ = "Player"; // 空文字なら全オブジェクトに反応

	// 発火するイベント名（空欄なら発火しない）
	std::string onEnterEvent_ = "OnAreaEnter";
	std::string onStayEvent_ = "";
	std::string onExitEvent_ = "";

	// ペイロードに載せる追加データ（UI出現位置やテキスト・数値に自動反映可能）
	Vector3 payloadPositionOffset_ = { 0.0f, 1.5f, 0.0f };
	float payloadValue_ = 0.0f;
	std::string payloadText_ = "";

	// 動作オプション
	bool triggerOnce_ = false;        // 1回だけ発火して以降は発火しないか
	bool hideSelfOnTrigger_ = false;  // 発火後に自身のDynamicObjectをOFFにするか
	float cooldown_ = 0.5f;           // 再発火までのクールダウン（秒）

	// DistanceRadius / Timer モード用パラメータ
	float triggerRadius_ = 3.0f;
	float timerDuration_ = 2.0f;

private:
	bool IsTargetMatched(DynamicObject* other) const;

private:
	bool hasTriggered_ = false;
	bool wasInside_ = false;
	bool collidedThisFrame_ = false;
	DynamicObject* lastCollidedTarget_ = nullptr;

	float cooldownTimer_ = 0.0f;
	float elapsedTimer_ = 0.0f;
};