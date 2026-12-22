#pragma once
#include "../../../../InGame/DynamicObject/Magic/Magic.h"
#include "Component.h"
#include <unordered_set>
#include <vector>

import Hermite;

class MagicProjectileComponent : public Component {
public:
    MagicProjectileComponent() = default;
    virtual ~MagicProjectileComponent() = default;

    // 発射時に ResolvedBulletContext をぶち込んで初期化！
    void Setup(const ResolvedBulletContext& ctx);

    void Update(float deltaTime) override;
    void DrawUI() override {}
    std::string GetComponentName() const override { return "MagicProjectileComponent"; }
    json Serialize() const override { return json::object(); }
    void Deserialize(const json&) override {}

    // 衝突時（ColliderComponent のコールバックや当たり判定ループから呼ぶ）
    void OnHitObject(DynamicObject* hitObject);

private:
    void LoadTrajectoryFromJson(const std::string& jsonPath);
    Vector3 TransformLocalSplineToWorld(const Vector3& localPoint) const;

private:
    ResolvedBulletContext ctx_;
    std::vector<MathUtils::Spline::Node<Vector3>> splineNodes_;

    Vector3 spawnOrigin_{ 0.0f, 0.0f, 0.0f };
    Vector3 spawnForward_{ 0.0f, 0.0f, 1.0f };
    Vector3 spawnRight_{ 1.0f, 0.0f, 0.0f };

    float elapsedTime_ = 0.0f;
    float hitRadius_ = 0.8f; // 簡易距離判定用の半径（Collider併用時はそちらも可）
    bool isFinished_ = false;

    // 貫通(isPiercing = true)時に同じ敵へ多段ヒットするのを防ぐ履歴
    std::unordered_set<DynamicObject*> hitHistory_;
};