#include "GameScene.h"
#include "ImGuiManager.h"
#include "CameraSystem.h"
#include "SceneDirector.h"
#include "Hair/IHair.h"
#include "DynamicObjectManager.h"
#include "Chronos.h"
#include "CollisionManager.h"
#include "EventManager.h"
#include "../../UsefulTool/EditorManager/Map/SceneEditor.h"

GameScene::GameScene()
	: player_(std::make_unique<Player>()),
	  skyBox_(std::make_unique<SkyBox>())
{

}

GameScene::~GameScene() {
	EventManager::GetInstance()->Unsubscribe("Game_ToTitle", toTitleId_);
}

void GameScene::Initialize() {
	//CameraSystem::GetInstance()->SetActiveCamera("GameCamera");
	CameraSystem::GetInstance()->SetActiveCamera("DebugCamera");

	DynamicObjectManager::GetInstance()->LoadSceneFromDirectory("Assets/Scenes/GameScene", p_fngine_);

	player_->Initialize(p_fngine_);

	toGameTimer_ = 0.0f;
	// Fade関係のUI

	skyBox_->Initialize(p_fngine_, "rostock_laage_airport_4k");

	// ポーズ関係のUI
	pause_ = std::make_unique<UIContainer>();
	pause_->Initialize(p_fngine_);
	pause_->LoadbyFile("PauseBackUI");

	playGuide_ = std::make_unique<UIContainer>();
	playGuide_->Initialize(p_fngine_);
	playGuide_->LoadbyFile("PlayGuide");
	playGuide_->Play({ {"PlayGuide","PlayGuideFadeInAnim"} }, false);

	grassField_ = std::make_unique<GrassField>();
	grassField_->Initialize(p_fngine_, 5000, "RevealTex_Circle");

	column_ = std::make_unique<ColumnInstance>();

	gpuParticle_ = std::make_unique<GPUParticleSystem>();
	gpuParticle_->Initialize(p_fngine_, 1024);

	sceneMap_ = std::make_unique<SceneMap>();
	sceneMap_->Initialize();

	sceneMap_->LoadFromFile("Assets/Data/Map/TestScene4.json", p_fngine_);

	toTitleId_ = EventManager::GetInstance()->Subscribe("Game_ToTitle", [this](const DynamicEventPayload&) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	});
}

void GameScene::Update(){
	//float deltaTime = Chronos::GetInstance()->GetDeltaTime();
	//float deltaTime = Chronos::GetInstance()->GetGameDeltaTime();
	float deltaTime = 1.0f / 60.0f;
	if (playGuide_->IsEnd() == true) {
		playGuide_->Play({ {"PlayGuide","PlayGuideFadeInAnim"} }, false);
	}

	DynamicObjectManager::GetInstance()->Update();

	if (notGame_) {
		notGame_ = false;
		toGameTimer_ += deltaTime;
		FirstFade(toGameTimer_);
		/*if (boss_->StartCutscene(toGameTimer_)) {
			notGame_ = false;
		}*/
		ImGuiManager::GetInstance()->Text("Not Game");
	}
	else {
		// 中身をclear
		CollisionManager::GetInstance()->Begin();

		// -----------------

		player_->Update(deltaTime);

		sceneMap_->Update();

		CollisionCheck();

		ToScene();

		//grassField_->Update();

		//column_->Update();

		gpuParticle_->Update(deltaTime);

		//particle_->Update();
	}

	if (InputManager::GetKey().PressKey(DIK_ESCAPE)) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	}
}

void GameScene::DrawDepthPrePass() {

}

void GameScene::Draw() {

	skyBox_->Draw();

	player_->Draw();

	DynamicObjectManager::GetInstance()->Draw();
	//particle_->Draw();
	gpuParticle_->Draw();
	//playUI_->Draw();
	// Fade
	//fadeUp_->Draw();
	//fadeDown_->Draw();
	// UI
	//purposeUI_->Draw();
	//p_fngine_->hair_->Update(1.0f / 60.0f, player_->GetHeadMatrix());
}

void GameScene::CollisionCheck() {
	// 動的な物体 と 動的な物体の当たり判定をCheck!
	CollisionManager::GetInstance()->CheckAllCollisions();
}

void GameScene::ToScene() {
	if (toSceneTimer_ < 3.0f) {
		// timeを0にして使う
	}
}

void GameScene::ToClearScene() {
	toSceneTimer_ += 1.0f / 60.0f;

	if (toSceneTimer_ > 3.0f) {
		p_sceneDirector_->RequestChangeScene(SceneType::Clear);
		return;
	}
}

void GameScene::ToGameOverScene() {
	toSceneTimer_ += 1.0f / 60.0f;

	if (toSceneTimer_ > 3.0f) {
		p_sceneDirector_->RequestChangeScene(SceneType::GameOver);
	}
}

void GameScene::FirstFade(float time) {
	if (time < 0.2f) {
		// 開ける
	}
	else if (time < 3.0f && time > 2.0f) {
		// timeを0にして使う
	}
	float alpha = 1.0f;
	alpha = Easing_Float(1.0f, 0.0f, toGameTimer_, 3.0f, EASINGTYPE::None);
}

void GameScene::PauseUpdate() {
	playGuide_->UpdateAnimation(1.0f / 60.0f);

	if (InputManager::GetGamePad(0).IsPressed(XINPUT_GAMEPAD_Y)) {
		p_sceneDirector_->RequestChangeScene(SceneType::Title);
	}
}

void GameScene::PauseDraw() {
	player_->Draw();

	pause_->Draw();
	playGuide_->Draw();
}