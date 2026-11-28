#pragma once
#include "Structures.h"
#include "AABB.h"
#include "BVH.h"

#include <functional>

enum COLLISIONATTRIBUTE : int {
	COL_None = 0,               // 特になし
	COL_Player = 1 << 0,        // 
	COL_Enemy = 1 << 1,         // 
	COL_Player_Attack = 1 << 2, // 
	COL_Enemy_Attack = 1 << 3,  //
	COL_Ground = 1 << 4,        // 
	COL_Static_Map = 1 << 5,    // 動かないマップ
	COL_ICE = 1 << 6,           // 氷（滑る床など）
};

enum class ColliderShape {
	Convex,
	Sphere,
	Capsule,
	Triangle
};

class Collider
{
public:
	using CollisionCallBack = std::function<void(Collider*, const Vector3& outPush)>;

	Collider() = default;
	virtual ~Collider() = default;

public:
	virtual void OnCollision(Collider* other, const Vector3& outPush) {
		if (enableHitHistory_) {
			if (std::find(hitHistory_.begin(), hitHistory_.end(), other) != hitHistory_.end()) {
				return; // 既に当たっているので無視！
			}
			// 新しい相手なら履歴に追加
			hitHistory_.push_back(other);
		}

		// 履歴チェックを抜けた場合のみ、コールバック（ダメージ処理など）を呼ぶ
		if (onCollisionCallBack_) {
			onCollisionCallBack_(other, outPush);
		}
	}

	// --- 各形状に合わせてAABBを再計算する純粋仮想関数 ---
	virtual void UpdateAABB() = 0;

	// なにかしたい処理があればここに書く
	virtual void Update() {}

	// --- 形状判定用 ---
	virtual ColliderShape GetShapeType() const = 0;
	virtual Vector3 FindFurthestPoint(Vector3 direction) const = 0;

public:
	/////////////////////////////////
	///   Get・Set
	/////////////////////////////////
	virtual Matrix4x4 GetWorldMatrix() const { return Matrix4x4::Make::Identity(); }

	const Vector3& GetWorldPosition() const noexcept { return worldPosition_; }
	void SetWorldPosition(const Vector3& pos) { worldPosition_ = pos; }

	const AABB& GetAABB() const noexcept { return aabb_; }
	void SetAABB(const AABB& aabb) { aabb_ = aabb; }

	uint32_t GetMyType() const noexcept { return collisionAttribute_; }
	void SetMyType(uint32_t type) { collisionAttribute_ = type; }

	uint32_t GetYourType() const noexcept { return collisionMask_; }
	void SetYourType(uint32_t type) { collisionMask_ = type; }

	void SetModelName(const std::string& name) { colliderModelName_ = name; }
	const std::string& GetModelName() const { return colliderModelName_; }

	virtual const BVH* GetBVH() const;

	// コールバック登録用セッター
	void SetOnCollisionCallback(CollisionCallBack callback) { onCollisionCallBack_ = std::move(callback); }

	// 持ち主（PlayerやEnemyなど）を登録・取得するための関数
	void SetUserData(void* userData) { userData_ = userData; }
	void* GetUserData() const { return userData_; }

	// 履歴をリセットする関数（時間経過やアニメーションで呼ぶ）
	void ClearHitHistory() { hitHistory_.clear(); }
	void SetEnableHitHistory(bool enable) { enableHitHistory_ = enable; }

private:
	// すべて private に隠蔽（派生クラスからもアクセッサ経由で操作する）
	AABB aabb_{};
	Vector3 worldPosition_ = { 0.0f, 0.0f, 0.0f };
	std::string colliderModelName_;

	uint32_t collisionAttribute_ = 0xffffffff;
	uint32_t collisionMask_ = 0xffffffff;

	CollisionCallBack onCollisionCallBack_ = nullptr;
	void* userData_ = nullptr;

	bool enableHitHistory_ = false;
	std::vector<Collider*> hitHistory_;
};

class MeshCollider : public Collider
{
public:
	MeshCollider() {
		worldMatrix_ = std::make_unique<Matrix4x4>();
		*worldMatrix_ = Matrix4x4::Make::Identity();
	}
	virtual ~MeshCollider() = default;

public:
	ColliderShape GetShapeType() const override { return ColliderShape::Convex; }

	Vector3 FindFurthestPoint(Vector3 direction) const override {
		Vector3 maxPoint{};
		float maxDistance = -FLT_MAX;

		for (const Vector3& vertex : worldVertices_) {
			float distance = Dot(vertex, direction);
			if (distance > maxDistance) {
				maxDistance = distance;
				maxPoint = vertex;
			}
		}
		return maxPoint;
	}

	// GJKに必要な頂点データ
	void SetVertices(const std::vector<Vector3>& vertices) {
		vertices_ = vertices;
		CalculateLocalAABB();
	}
	const std::vector<Vector3>& GetVertices() const { return vertices_; }
	void ClearVertices() {
		vertices_.clear();
		worldVertices_.clear();
		localAABB_ = AABB{};
	}

	// 基底クラスの SetAABB() を使用して更新
	void UpdateAABB() override {
		SetAABB(AABB::TransformAABB(localAABB_, *worldMatrix_));
	}
	void Update() override;

public:
	void SetWorldMatrix(const Matrix4x4& mat) { *worldMatrix_ = mat; }
	Matrix4x4 GetWorldMatrix() const override { return *worldMatrix_; }

private:
	void CalculateLocalAABB() {
		if (vertices_.empty()) return;

		Vector3 minLocal = vertices_[0];
		Vector3 maxLocal = vertices_[0];

		for (size_t i = 1; i < vertices_.size(); ++i) {
			minLocal.x = (std::min)(minLocal.x, vertices_[i].x);
			minLocal.y = (std::min)(minLocal.y, vertices_[i].y);
			minLocal.z = (std::min)(minLocal.z, vertices_[i].z);

			maxLocal.x = (std::max)(maxLocal.x, vertices_[i].x);
			maxLocal.y = (std::max)(maxLocal.y, vertices_[i].y);
			maxLocal.z = (std::max)(maxLocal.z, vertices_[i].z);
		}

		localAABB_.min = minLocal;
		localAABB_.max = maxLocal;
	}

private:
	std::vector<Vector3> vertices_;
	std::vector<Vector3> worldVertices_;
	std::unique_ptr<Matrix4x4> worldMatrix_;
	AABB localAABB_{};
};

class TriangleCollider : public Collider {
public:
	TriangleCollider(const PhysicsTriangle& tri) : triangle_(tri) {
		// 基底クラスのアクセッサ経由で初期化
		SetAABB(triangle_.GetAABB());
		SetMyType(COL_Static_Map);
	}
	virtual ~TriangleCollider() = default;

	ColliderShape GetShapeType() const override { return ColliderShape::Triangle; }

	Vector3 FindFurthestPoint(Vector3 direction) const override {
		Vector3 maxPoint = triangle_.v0;
		float maxDistance = Dot(triangle_.v0, direction);

		float dist1 = Dot(triangle_.v1, direction);
		if (dist1 > maxDistance) { maxDistance = dist1; maxPoint = triangle_.v1; }

		float dist2 = Dot(triangle_.v2, direction);
		if (dist2 > maxDistance) { maxDistance = dist2; maxPoint = triangle_.v2; }

		return maxPoint;
	}

	void UpdateAABB() override {
		SetAABB(triangle_.GetAABB());
	}
	void Update() override {}

private:
	PhysicsTriangle triangle_;
};

class BVHCollider : public Collider {
public:
	BVHCollider() = default;
	virtual ~BVHCollider() = default;

	ColliderShape GetShapeType() const override { return ColliderShape::Triangle; }

	// 基底クラスの SetAABB() を使用して更新
	void UpdateAABB() override {
		if (const BVH* bvh = GetBVH()) {
			if (bvh->GetRoot()) {
				SetAABB(AABB::TransformAABB(bvh->GetRoot()->bounds, worldMatrix_));
			}
		}
	}

	void Update() override {}

	Vector3 FindFurthestPoint(Vector3 direction) const override { return {}; }

	void SetWorldMatrix(const Matrix4x4& mat) { worldMatrix_ = mat; }
	Matrix4x4 GetWorldMatrix() const override { return worldMatrix_; }

private:
	Matrix4x4 worldMatrix_ = Matrix4x4::Make::Identity();
};