#include "TestScene.h"
#include "SceneDirector.h"
#include "ImGuiManager.h"
#include "CameraSystem.h"
#include "UIHEditor.h"
#include "CollisionManager.h"
#include "DynamicObjectManager.h"
#include "../../UsefulTool/EditorManager/Map/SceneEditor.h"

import MotionManager;

// ================================
// Override Functions
// ================================

TestScene::~TestScene() {
	
}

void TestScene::Initialize() {
	// タイトル画面用のフォルダ群（背景・ロゴ・Start/Optionボタン等）を一括読込
	DynamicObjectManager::GetInstance()->LoadSceneFromDirectory("Assets/Scenes/TestScene", p_fngine_);
	
	CameraSystem::GetInstance()->SetActiveCamera("DebugCamera");
	// 初期化処理

	testPlayer_ = std::make_unique<Player>();
	testPlayer_->Initialize(p_fngine_,false);
}

void TestScene::Update() {

	CollisionManager::GetInstance()->Begin();

	testPlayer_->Update(1.0f / 60.0f);

	DynamicObjectManager::GetInstance()->Update();

	CollisionManager::GetInstance()->CheckAllCollisions();

	/*if (InputManager::IsJump()) {
		hasRequestedNextScene_ = true;
	}*/

	if (hasRequestedNextScene_) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	}
}

void TestScene::Draw() {
	
	testPlayer_->Draw();

	DynamicObjectManager::GetInstance()->Draw();
	//p_fngine_->ChangeOSRsDSVHandleType(DSV_HANDLE_TYPE::ReadOnly);
}

void TestScene::PauseUpdate() {

}

void TestScene::PauseDraw() {
	MotionEditor::GetInstance()->NodeImGui();

	//Draw();
	DynamicObjectManager::GetInstance()->Draw();
}