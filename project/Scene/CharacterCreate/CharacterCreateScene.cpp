#include "CharacterCreateScene.h"
#include "SceneDirector.h"
#include "DynamicObjectManager.h"
#include "../../InGame/DynamicObject/Character/Player/Player.h"
#include "EventManager.h"
#include "Chronos.h"

CharacterCreateScene::~CharacterCreateScene() {

}

void CharacterCreateScene::Initialize() {
	// タイトル画面用のフォルダ群（背景・ロゴ・Start/Optionボタン等）を一括読込
	DynamicObjectManager::GetInstance()->LoadSceneFromDirectory("Assets/Scenes/MakeScene", p_fngine_);

	// キャラクター生成（既存の仕組みに合わせて）
	player_ = std::make_unique<Player>();
	player_->Initialize(p_fngine_, false);

	// このシーン専用の変数として HairGuideEditor を生成
	hairEditor_ = std::make_unique<HairGuideEditor>(player_->GetHair());

	auto* ev = EventManager::GetInstance();
	startEventId_ = ev->Subscribe("MakeScene_OnStartGame", [this](const DynamicEventPayload&) {
		hasRequestedNextScene_ = true; // フェード開始フラグを立てる
		});

	// キャラクリUIのロード・DataBindingHub / EventManager 登録もここで完結
	// LoadHairEditorUI();
	CameraSystem::GetInstance()->SetActiveCamera("DebugCamera");
}

void CharacterCreateScene::Update() {
	float deltaTime = Chronos::GetInstance()->GetDeltaTime();

	DynamicObjectManager::GetInstance()->Update();

	player_->Update(1.0f / 60.0f);

	if (hairEditor_) {
		hairEditor_->Update();
	}

	if (hasRequestedNextScene_) {
		toGameTimer_ += deltaTime;
		if (toGameTimer_ > 1.0f) {
			p_sceneDirector_->RequestChangeScene(SceneType::Game);
		}
	}
}

void CharacterCreateScene::Draw() {
	DynamicObjectManager::GetInstance()->Draw();
	player_->Draw();
}