#include "TitleScene.h"
#include "SceneDirector.h"
#include "DynamicObjectManager.h"
#include "EventManager.h"
#include "Chronos.h"

TitleScene::~TitleScene() {
	EventManager::GetInstance()->Unsubscribe("Title_OnStartGame", startEventId_);
}

void TitleScene::Initialize() {
	// タイトル画面用のフォルダ群（背景・ロゴ・Start/Optionボタン等）を一括読込
	DynamicObjectManager::GetInstance()->LoadSceneFromDirectory("Assets/Scenes/TitleSceneDemo", p_fngine_);
	
	// ボタンの OnClick Event 名とシーン遷移を紐付け（UI側のボタン設定と名前を合わせるだけ）
	auto* ev = EventManager::GetInstance();
	startEventId_ = ev->Subscribe("Title_OnStartGame", [this](const DynamicEventPayload&) {
		hasRequestedNextScene_ = true; // フェード開始フラグを立てる
	});

	toGameTimer_ = 0.0f;
}

void TitleScene::Update() {
	float deltaTime = Chronos::GetInstance()->GetDeltaTime();

	// ボタンの待機アニメ・選択時拡大・押下演出・十字キー移動はすべて自動実行
	DynamicObjectManager::GetInstance()->Update();

	if (hasRequestedNextScene_) {
		toGameTimer_ += deltaTime;
		if (toGameTimer_ > 1.0f) {
			p_sceneDirector_->RequestChangeScene(SceneType::CharacterCreate);
		}
	}
}

void TitleScene::Draw() {
	DynamicObjectManager::GetInstance()->Draw();
}