#include "GameOver.h"
#include "CameraSystem.h"
#include "SceneDirector.h"

void GameOverScene::Initialize() {
}

void GameOverScene::Update() {
	if (InputManager::IsJump()) {
		isTrans_ = true;
	}

	if (isTrans_) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	}
}

void GameOverScene::Draw() {
}