#include "ForceField.h"
#include <algorithm>
#include "CameraSystem.h"

// ------------------------------------
// Gravity Force Field 
// ------------------------------------

void GravityForceField::Initialize(Fngine* fngine) {
	obj_ = std::make_unique<ModelObject>();
	obj_->textureName_ = "GridLine";
	obj_->modelName_ = "cube";
	obj_->Initialize(fngine);
}

void GravityForceField::ApplyForce(ParticleData* info) {
	float deltaTime = 1.0f / 60.0f;

	// 位置情報の取得
	Vector3 particlePos = info->worldTransform.GetTranslation();
	Vector3 fieldCenter = worldTransform_.GetTranslation();

	// Particleから場中心へのベクトル
	Vector3 direction = fieldCenter - particlePos;

	float distance = Length(direction);

	if (distance <= 0.0001f || distance > radius_) {
		return; // 影響範囲外
	}

	info->velocity.x += direction_.x * deltaTime;
	info->velocity.y += direction_.y * deltaTime;
	info->velocity.z += direction_.z * deltaTime;
}

void GravityForceField::DrawDebug() {
	if (isVisible_) {
		// 方向と大きさが分かるようにする
		obj_->worldTransform_.SetTranslation(worldTransform_.GetTranslation());
		obj_->worldTransform_.SetScale({ radius_ * 2.0f,radius_ * 2.0f ,radius_ * 2.0f });
		obj_->LocalToWorld();
		obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
		obj_->Draw(ObjectDrawType::WIREFRAME);
	}
}

void GravityForceField::DrawImGui() {
#ifdef USE_IMGUI
	worldTransform_.DrawImGui();
	ImGui::DragFloat3("Direction", &direction_.x);
	ImGui::DragFloat("radius", &radius_);
	if (ImGui::Button("IsView")) {
		isVisible_ = isVisible_ == true ? false : true;
	}
#endif
}

json GravityForceField::SaveData() {
	json data;
	data["name"] = name_;
	data["type"] = (int)type_;
	data["translation"] = {
			worldTransform_.GetTranslation().x,
			worldTransform_.GetTranslation().y,
			worldTransform_.GetTranslation().z
	};
	data["strength"] = strength_;
	data["radius"] = radius_;
	data["direction"] = {
		direction_.x,
		direction_.y,
		direction_.z
	};
	return data;
}

void GravityForceField::LoadData(const json& data) {
	name_ = data["name"];
	auto& pos = data["translation"];
	worldTransform_.SetTranslation({ pos[0],pos[1],pos[2] });
	strength_ = data["strength"];
	radius_ = data["radius"];
	auto& direction = data["direction"];
	direction_ = { direction[0],direction[1],direction[2] };
}

// ------------------------------------
// Point Force Field
// ------------------------------------

void PointForceField::Initialize(Fngine* fngine) {
	obj_ = std::make_unique<ModelObject>();
	obj_->modelName_ = "bullet";
	obj_->textureName_ = "GridLine";
	obj_->Initialize(fngine);
}

void PointForceField::ApplyForce(ParticleData* info) {
	// 位置情報の取得
	Vector3 particlePos = info->worldTransform.GetTranslation();
	Vector3 fieldCenter = worldTransform_.GetTranslation();

	// Particleから場中心へのベクトル
	Vector3 direction = fieldCenter - particlePos;

	float distance = Length(direction);

	if (distance <= 0.0001f || distance > radius_) {
		return; // 影響範囲外
	}

	// 正規化
	Vector3 normalizedDirection = direction / distance;

	// フォールオフ（距離で力を減衰）
	float falloff = std::pow(std::clamp((radius_ - distance) / radius_, 0.0f, 1.0f), 2.0f);

	float forceMagnitude = strength_ * falloff;

	// 加算
	info->velocity += normalizedDirection * forceMagnitude;
}

void PointForceField::DrawDebug() {
	if (isVisible_) {
		// 吸引は青、斥力は赤
		Vector4 color = (strength_ > 0) ? Vector4{ 0.0f,0.2f,1.0f,1.0f } : Vector4{ 1.0f,0.2f,0.0f,1.0f };
		// 方向と大きさが分かるようにする
		obj_->SetColor(color);
		obj_->worldTransform_.SetTranslation(worldTransform_.GetTranslation());
		obj_->worldTransform_.SetScale({ radius_,radius_ ,radius_ });
		obj_->LocalToWorld();
		obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
		obj_->Draw(ObjectDrawType::WIREFRAME);
	}
}

void PointForceField::DrawImGui() {
#ifdef USE_IMGUI
	worldTransform_.DrawImGui();
	ImGui::DragFloat("strength", &strength_);
	ImGui::DragFloat("radius", &radius_);
	if (ImGui::Button("IsView")) {
		isVisible_ = isVisible_ == true ? false : true;
	}
#endif
}

json PointForceField::SaveData() {
	json data;
	data["name"] = name_;
	data["type"] = (int)type_;
	data["translation"] = {
			worldTransform_.GetTranslation().x,
			worldTransform_.GetTranslation().y,
			worldTransform_.GetTranslation().z
	};
	data["strength"] = strength_;
	data["radius"] = radius_;
	return data;
}

void PointForceField::LoadData(const json& data) {
	name_ = data["name"];
	auto& pos = data["translation"];
	worldTransform_.SetTranslation({ pos[0],pos[1],pos[2] });
	strength_ = data["strength"];
	radius_ = data["radius"];
}
