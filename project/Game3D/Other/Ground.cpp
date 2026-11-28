#include "Ground.h"

void Ground::Initialize(Fngine* fngine) {
	obj_ = std::make_unique<ModelObject>();
	obj_->modelName_ = "ground";
	obj_->textureName_ = "Legends_Ground";
	obj_->Initialize(fngine);
}

void Ground::Update() {

}

void Ground::Draw() {
	ImGuiManager::GetInstance()->DrawDrag("Ground:Shininess", obj_->materialData_->shininess);
	obj_->LocalToWorld();
	obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
	obj_->Draw();
}

void ConvenienceModel::Initialize(Fngine* fngine,const std::string& modelName,const std::string& textureName) {
	obj_ = std::make_unique<ModelObject>();
	obj_->modelName_ = modelName.c_str();
	obj_->textureName_ = textureName.c_str();
	obj_->Initialize(fngine);
}

void ConvenienceModel::Update() {
#ifdef USE_IMGUI
	if (ImGui::TreeNode(obj_->modelName_.c_str())) {
		obj_->worldTransform_.DrawImGui();
		ImGui::TreePop();
	}
#endif//USEIMGUI
}

void ConvenienceModel::Draw() {
	obj_->worldTransform_.SetDirty(true);
	obj_->LocalToWorld();
	obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
	obj_->Draw();
}

void AnimModel::Initialize(Fngine* fngine, const std::string& modelName, const std::string& textureName, const std::string& filePath, const std::string& fileName) {
	obj_ = std::make_unique<ModelObject>();
	obj_->modelName_ = modelName.c_str();
	obj_->textureName_ = textureName.c_str();
	obj_->Initialize(fngine);

	animation_ = std::make_unique<Animation>();
	animation_->LoadAnimationFile(filePath.c_str(), fileName.c_str());
	animation_->SetIsLoop(true);

	skeleton_ = std::make_unique<Skeleton>();
	skeleton_->CreateSkeleton(obj_->GetNode());

	obj_->skinCluster_.Create(fngine, *skeleton_, obj_->GetModelData());
}

void AnimModel::Update() {
	obj_->worldTransform_.SetDirty(true);
	animation_->TimeFlow();
	animation_->ApplyAnimation(*skeleton_.get());
	skeleton_->Update();
	obj_->skinCluster_.Update(*skeleton_);
}

void AnimModel::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::TreeNode(obj_->modelName_.c_str())) {
		obj_->worldTransform_.DrawImGui();
		Matrix4x4 mat = obj_->worldTransform_.GetMatWorld();
		for (int i = 0; i < 4; ++i) {
			ImGui::DragFloat4(
				(std::string("Matrix") + " [" + std::to_string(i) + "]").c_str(),
				&mat.m[i][0]
			);
		}
		for (int i = 0; i < 4; ++i) {
			ImGui::DragFloat4(
				(std::string("Skeleton") + " [" + std::to_string(i) + "]").c_str(),
				&skeleton_->joints_[0].skeletonSpaceMatrix.m[i][0]
			);
		}
		ImGui::TreePop();
	}
#endif//USE_IMGUI
}

void AnimModel::Draw() {
	obj_->worldTransform_.SetDirty(true);
	obj_->LocalToWorld();
	Matrix4x4 result = obj_->worldTransform_.GetMatWorld();
	if (skeleton_ && !skeleton_->joints_.empty()) {
		for (const auto& joint : skeleton_->joints_) {
			result = Matrix4x4::Multiply(result, joint.skeletonSpaceMatrix);
		}
	}
	obj_->worldTransform_.SetMatWorld(result);
	obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
	obj_->Draw();
}

void Anim2Model::Initialize(Fngine* fngine, const std::string& modelName, const std::string& textureName, const std::string& filePath, const std::string& fileName) {
	obj_ = std::make_unique<ModelObject>();
	obj_->modelName_ = modelName.c_str();
	obj_->textureName_ = textureName.c_str();
	obj_->Initialize(fngine);

	animation_ = std::make_unique<Animation>();
	animation_->LoadAnimationFile(filePath.c_str(), fileName.c_str());
	animation_->SetIsLoop(true);

	skeleton_ = std::make_unique<Skeleton>();
	skeleton_->CreateSkeleton(obj_->GetNode());

	obj_->skinCluster_.Create(fngine, *skeleton_, obj_->GetModelData());
}

void Anim2Model::Update() {
	obj_->worldTransform_.SetDirty(true);
	animation_->TimeFlow();
	animation_->ApplyAnimation(*skeleton_.get());
	skeleton_->Update();
	obj_->skinCluster_.Update(*skeleton_);
}

void Anim2Model::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::TreeNode(obj_->modelName_.c_str())) {
		obj_->worldTransform_.DrawImGui();
		Matrix4x4 mat = obj_->worldTransform_.GetMatWorld();
		for (int i = 0; i < 4; ++i) {
			ImGui::DragFloat4(
				(std::string("Matrix") + " [" + std::to_string(i) + "]").c_str(),
				&mat.m[i][0]
			);
		}
		for (int i = 0; i < 4; ++i) {
			ImGui::DragFloat4(
				(std::string("Skeleton") + " [" + std::to_string(i) + "]").c_str(),
				&skeleton_->joints_[0].skeletonSpaceMatrix.m[i][0]
			);
		}
		ImGui::TreePop();
	}
#endif//USE_IMGUI
}

void Anim2Model::Draw() {
	obj_->worldTransform_.SetDirty(true);
	obj_->LocalToWorld();
	obj_->SetWVPData(CameraSystem::GetInstance()->GetActiveCamera()->DrawCamera(obj_->worldTransform_.GetMatWorld()));
	obj_->Draw(ObjectDrawType::Animation);
}