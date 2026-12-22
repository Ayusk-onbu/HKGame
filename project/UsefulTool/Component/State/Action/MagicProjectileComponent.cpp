#include "MagicProjectileComponent.h"
#include "DynamicObject.h"
#include "DynamicObjectManager.h"
#include "../../Status/Status.h"
#include <fstream>
#include <algorithm>
#include <cmath>

void MagicProjectileComponent::Setup(const ResolvedBulletContext& ctx) {
    ctx_ = ctx;
    elapsedTime_ = 0.0f;
    isFinished_ = false;
    hitHistory_.clear();

    if (ctx_.caster) {
        const Matrix4x4& mat = ctx_.caster->GetTransform().GetMatWorld();
        spawnForward_ = Normalize(Vector3{ mat.m[2][0], 0.0f, mat.m[2][2] });
        spawnRight_ = Normalize(Vector3{ mat.m[0][0], 0.0f, mat.m[0][2] });
        Vector3 casterPos = ctx_.caster->GetWorldPosition();
        spawnOrigin_ = {
            casterPos.x + spawnForward_.x * 1.0f,
            casterPos.y + 1.0f,
            casterPos.z + spawnForward_.z * 1.0f
        };
    }

    if (master_) {
        master_->GetTransform().SetTranslation(spawnOrigin_);
        master_->GetTransform().LookAtToDirection(spawnForward_);
    }

    // 軌道JSONが指定されていれば読み込む
    if (!ctx_.trajectoryPath.empty()) {
        LoadTrajectoryFromJson(ctx_.trajectoryPath);
    }

    // 即時発動（Selfバフなど）の場合は生成した瞬間に効果を適用して終了
    if (ctx_.behaviorType == BehaviorType::Instant && ctx_.targetType == TargetType::Self) {
        if (ctx_.caster) {
            OnHitObject(ctx_.caster);
        }
        isFinished_ = true;
    }
}

void MagicProjectileComponent::LoadTrajectoryFromJson(const std::string& jsonPath) {
    std::ifstream ifs(jsonPath);
    if (!ifs.is_open()) return;

    json j;
    ifs >> j;
    if (j.is_array()) {
        splineNodes_ = MathUtils::Spline::DeserializeNodes<Vector3>(j);
    }
    else if (j.contains("nodes")) {
        splineNodes_ = MathUtils::Spline::DeserializeNodes<Vector3>(j["nodes"]);
    }
}

Vector3 MagicProjectileComponent::TransformLocalSplineToWorld(const Vector3& localPoint) const {
    // スプラインのローカル座標 (X:横揺れ, Y:高さ, Z:前方距離) を発射者の向きに合わせてワールド変換
    return Vector3{
        spawnOrigin_.x + spawnRight_.x * localPoint.x + spawnForward_.x * localPoint.z,
        spawnOrigin_.y + localPoint.y,
        spawnOrigin_.z + spawnRight_.z * localPoint.x + spawnForward_.z * localPoint.z
    };
}

void MagicProjectileComponent::Update(float deltaTime) {
    if (!master_ || isFinished_) return;

    elapsedTime_ += deltaTime;
    float duration = (std::max)(0.05f, ctx_.arrivalTime);
    float t = std::clamp(elapsedTime_ / duration, 0.0f, 1.0f);

    Vector3 prevPos = master_->GetWorldPosition();
    Vector3 nextPos = prevPos;

    // 1. 軌道計算（エルミートスプライン or 直進）
    if (splineNodes_.size() >= 2) {
        Vector3 localPt = MathUtils::Spline::GetPointSpline(splineNodes_, t);
        nextPos = TransformLocalSplineToWorld(localPt);
    }
    else {
        // スプライン未設定時は前方へ直進（15m/s）
        float speed = 15.0f;
        nextPos = {
            prevPos.x + spawnForward_.x * speed * deltaTime,
            prevPos.y + spawnForward_.y * speed * deltaTime,
            prevPos.z + spawnForward_.z * speed * deltaTime
        };
    }

    // 2. ホーミング補正（ターゲットの現在位置へ引き寄せる）
    if (ctx_.isHoming && ctx_.target) {
        Vector3 targetPos = ctx_.target->GetWorldPosition();
        targetPos.y += 1.0f; // 胴体中心を狙う
        // 進行度 t が進むほどターゲット位置へ収束（後半ほど必中軌道になる）
        float homingBlend = t * t;
        nextPos.x = nextPos.x * (1.0f - homingBlend) + targetPos.x * homingBlend;
        nextPos.y = nextPos.y * (1.0f - homingBlend) + targetPos.y * homingBlend;
        nextPos.z = nextPos.z * (1.0f - homingBlend) + targetPos.z * homingBlend;
    }

    // 3. 座標と進行方向への回転を更新
    Vector3 moveVec = Subtract(nextPos, prevPos);
    if (LengthSquared(moveVec) > 0.00001f) {
        master_->GetTransform().LookAtToDirection(Normalize(moveVec));
    }
    master_->GetTransform().SetTranslation(nextPos);

    // 4. ヒット判定（ターゲットとの距離チェック。既存Colliderを使う場合はそちらからも OnHitObject ）
    if (ctx_.target && ctx_.target != ctx_.caster) {
        Vector3 targetCenter = ctx_.target->GetWorldPosition();
        targetCenter.y += 1.0f;
        if (Length(Subtract(targetCenter, nextPos)) <= hitRadius_) {
            OnHitObject(ctx_.target);
        }
    }

    // 5. 到達時間(arrivalTime)経過で消滅
    if (t >= 1.0f || isFinished_) {
        master_->SetActive(false); // または DynamicObjectManager から破棄
    }
}

void MagicProjectileComponent::OnHitObject(DynamicObject* hitObject) {
    if (!hitObject || isFinished_) return;
    if (hitObject == ctx_.caster && ctx_.targetType != TargetType::Self) return;

    // すでにヒット済みの対象ならスキップ
    if (hitHistory_.find(hitObject) != hitHistory_.end()) return;
    hitHistory_.insert(hitObject);

    // StatusComponent へ精霊由来の属性ダメージとバフ・デバフを適用！
    if (auto* status = hitObject->GetComponent<StatusComponent>()) {
        if (ctx_.targetType == TargetType::Self) {
            // 自分対象なら回復（負のダメージ or 専用回復処理）＋バフ付与
            status->TakeDamage(-ctx_.finalPower, Element::None);
        }
        else {
            status->TakeDamage(ctx_.finalPower, ctx_.finalElement);
        }

        for (const auto& effect : ctx_.mergedEffects) {
            status->AddEffect(effect);
        }
    }

    // 貫通しない（isPiercing == false）なら1体当たった時点で弾を消す
    if (!ctx_.isPiercing) {
        isFinished_ = true;
        if (master_) {
            master_->SetActive(false);
        }
    }
}