#include "WorldTransform.h"
#include "ImGuiManager.h"

void WorldTransform::Initialize() {
	transform_.Initialize();
	quaternion_.Initialize();
	mat_ = Matrix4x4::Make::Identity();
	parent_ = nullptr;
	isDirty_ = true;
}

void WorldTransform::DrawImGui(const std::string& labelPrefix) {
#ifdef USE_IMGUI
	Vector3 pos = transform_.translation_;
	Vector3 rot = transform_.rotation_;
	Vector3 scale = transform_.scale_;

	if (ImGui::DragFloat3((labelPrefix + "Pos").c_str(), &pos.x, 0.1f)) {
		SetTranslation(pos);
	}
	if (ImGui::DragFloat3((labelPrefix + "Rot").c_str(), &rot.x, 0.05f)) {
		SetRotation(rot); // ここでクォータニオン更新と isDirty_ = true が自動で走る！
	}
	if (ImGui::DragFloat3((labelPrefix + "Scale").c_str(), &scale.x, 0.05f)) {
		SetScale(scale);
	}
#endif
}

Vector3 WorldTransform::GetForwardVector() const {
	Vector3 forward = { 0.0f, 0.0f, 1.0f };
	return Quaternion::RotateVector(forward, quaternion_);
}

Vector3 WorldTransform::GetRightVector() const {
	Vector3 globalUp = { 0.0f, 1.0f, 0.0f };
	Vector3 forward = GetForwardVector();

	// 真上または真下を向いていて外積がゼロになるのを防ぐ
	if (std::abs(forward.y) > 0.999f) {
		return Quaternion::RotateVector({ 1.0f, 0.0f, 0.0f }, quaternion_);
	}

	return Normalize(CrossProduct(globalUp, forward));
}

Vector3 WorldTransform::GetLocalRightVector() const {
	Vector3 right = { 1.0f, 0.0f, 0.0f };
	return Quaternion::RotateVector(right, quaternion_);
}

void WorldTransform::SetScale(const Vector3& scale) {
	transform_.scale_ = scale;
	isDirty_ = true;
}

void WorldTransform::SetRotation(const Vector3& rotation) {
	transform_.rotation_ = rotation;
	quaternion_ = Quaternion::MakeRotateXYZ(rotation);
	isDirty_ = true;
}

void WorldTransform::SetTranslation(const Vector3& translation) {
	transform_.translation_ = translation;
	isDirty_ = true;
}

void WorldTransform::SetQuaternion(const Quaternion& q) {
	quaternion_ = q;
	isDirty_ = true;
}

void WorldTransform::SetTransform(const Transform& transform) {
	transform_ = transform;
	quaternion_ = Quaternion::MakeRotateXYZ(transform.rotation_);
	isDirty_ = true;
}

void WorldTransform::LocalToWorld() {
	// 親がいる場合は親の行列が毎フレーム動く可能性があるため再計算する
	if (!isDirty_ && parent_ == nullptr) {
		return;
	}

	Matrix4x4 scaleMat = Matrix4x4::Make::Scale(transform_.scale_);
	Matrix4x4 rotationMat = Quaternion::MakeRotateMatrix(quaternion_);
	Matrix4x4 translateMat = Matrix4x4::Make::Translate(transform_.translation_);

	// S * R * T
	mat_ = Matrix4x4::Multiply(scaleMat, rotationMat);
	mat_ = Matrix4x4::Multiply(mat_, translateMat);

	if (parent_) {
		mat_ = Matrix4x4::Multiply(mat_, *parent_);
	}

	isDirty_ = false;
}

Vector3 WorldTransform::GetWorldPos() const {
	return { mat_.m[3][0], mat_.m[3][1], mat_.m[3][2] };
}

void WorldTransform::LookAtToTarget(const Vector3& target) {
	Vector3 globalUp = { 0.0f, 1.0f, 0.0f };
	Vector3 forward = target - GetWorldPos();
	if (Length(forward) < 1e-6f) {
		return;
	}

	Vector3 newForward = Normalize(forward);
	Vector3 newRight = Normalize(CrossProduct(globalUp, newForward));
	Vector3 newUp = CrossProduct(newForward, newRight);

	Quaternion q = Quaternion::MakeFromBasis(newRight, newUp, newForward);
	SetQuaternion(Quaternion::Slerp(quaternion_, q, 0.1f));
}

void WorldTransform::LookAtToDirection(const Vector3& direction) {
	if (Length(direction) < 1e-6f) {
		return;
	}

	Vector3 globalUp = { 0.0f, 1.0f, 0.0f };
	Vector3 newForward = Normalize(direction);
	Vector3 newRight = Normalize(CrossProduct(globalUp, newForward));
	Vector3 newUp = CrossProduct(newForward, newRight);

	Quaternion q = Quaternion::MakeFromBasis(newRight, newUp, newForward);
	SetQuaternion(Quaternion::Slerp(quaternion_, q, 0.1f));
}

