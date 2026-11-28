#include "ClearScene.h"
#include "CameraSystem.h"
#include "SceneDirector.h"

void ClearScene::Initialize() {
}

void ClearScene::Update() {
	if (InputManager::IsJump()) {
		isTrans_ = true;
	}

	if (isTrans_) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	}
}

void ClearScene::Draw() {
}