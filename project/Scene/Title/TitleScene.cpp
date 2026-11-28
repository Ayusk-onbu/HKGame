#include "TitleScene.h"
#include "SceneDirector.h"

TitleScene::~TitleScene() {}

void TitleScene::Initialize() {
	// 初期化処理

	// [ タイトル画面 ]
	titles_ = std::make_unique<UIContainer>();
	titles_->Initialize(p_fngine_);
	titles_->LoadbyFile("TestContainer");
	std::unordered_map<std::string, std::string>animMap = {
		{"TestContainer","TitleStay"},
		{"container : firstContainer","RandS"},
		{"element : firstElement","RandS"}
	};
	titles_->Play(animMap);
	// [ フェード ]

	toGameTimer_ = 0.0f;
}

void TitleScene::Update() {
	// 初期化処理
	titles_->UpdateAnimation(1.0f / 60.0f);
	if (titles_->AllEnded()) {
		std::unordered_map<std::string, std::string>animMap = {
		{"TestContainer","Stay"},
		{"container : firstContainer","TitleStay"},
		{"element : firstElement","RandS"}
		};
		titles_->Play(animMap);
	}

	// [ シーン遷移処理 ] 
	if (InputManager::IsJump()) {
		hasRequestedNextScene_ = true;
	}
	if (hasRequestedNextScene_) {
		toGameTimer_ += 1.0f / 60.0f;
		float alpha = 0.0f;
		float endTime = 2.0f;
		alpha = Easing_Float(0.0f, 1.0f, toGameTimer_, endTime, EASINGTYPE::InSine);
		if (toGameTimer_ > endTime) {
			p_sceneDirector_->RequestChangeScene(SceneType::Game);
		}
	}
}

void TitleScene::Draw() {
	// 描画処理 
	titles_->Draw();
}