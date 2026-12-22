#pragma once
#include "Scene.h"
#include "Collider.h"
#include "Quaternion.h"
#include "Particle.h"

class TitleScene
	:public Scene
{
public:
	TitleScene() = default;
	~TitleScene()override;
public:
	void Initialize()override;
	void Update()override;
	void Draw()override;
private:
	float toGameTimer_ = 0.0f;

	uint64_t startEventId_ = 0;
};

class TitleSceneBuilder {
public:
	// タイトル画面一式を生成・構築（シーン初期化時に1回呼ぶ）
	static void Build();

	// 毎フレーム更新（Press Any Button の任意キー検知 & フェード連携用）
	static void Update();

private:
	static void RegisterEvents();
	static bool isMenuOpened_;
	static bool isOptionOpened_;
};