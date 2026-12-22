#pragma once
#include "Quaternion.h"
#include "Transform.h"
#include "Matrix4x4.h"

class WorldTransform
{
public:
	void Initialize();
	void LocalToWorld();
	Vector3 GetWorldPos() const;
	void LookAtToTarget(const Vector3& target);
	void LookAtToDirection(const Vector3& direction);
	void DrawImGui(const std::string& labelPrefix = "");

public:
	// --- Getters (すべて const 修飾・読み取り専用) ---
	const Vector3& GetScale() const { return transform_.scale_; }
	const Vector3& GetRotation() const { return transform_.rotation_; }
	const Vector3& GetTranslation() const { return transform_.translation_; }
	const Quaternion& GetQuaternion() const { return quaternion_; }
	const Transform& GetTransform() const { return transform_; }
	const Matrix4x4& GetMatWorld() const { return mat_; }
	const Matrix4x4* GetParent() const { return parent_; }
	bool IsDirty() const { return isDirty_; }
	Vector3 GetForwardVector() const;
	// @brief 地面と水平な右ベクトル
	Vector3 GetRightVector()const;
	// @brief キャラクタの傾きも適用した右ベクトル
	Vector3 GetLocalRightVector() const;

public:
	// --- Setters (自動で isDirty_ = true にする) ---
	void SetScale(const Vector3& scale);
	void SetRotation(const Vector3& rotation);
	void SetTranslation(const Vector3& translation);
	void SetQuaternion(const Quaternion& q);
	void SetTransform(const Transform& transform);
	void SetMatWorld(const Matrix4x4& mat) { mat_ = mat; }
	void SetParent(const Matrix4x4* parent) { parent_ = parent; isDirty_ = true; }
	void SetDirty(bool isDirty = true) { isDirty_ = isDirty; }

	// 座標加算用のヘルパー
	void AddTranslation(const Vector3& delta) {
		SetTranslation({
			transform_.translation_.x + delta.x,
			transform_.translation_.y + delta.y,
			transform_.translation_.z + delta.z
			});
	}

private:
	const Matrix4x4* parent_ = nullptr;
	Transform transform_{};
	Matrix4x4 mat_ = Matrix4x4::Make::Identity();
	bool isDirty_ = true;
	Quaternion quaternion_{};
};