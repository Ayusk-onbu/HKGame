#pragma once
#include "Scene.h"
#include "Collider.h"
#include "Quaternion.h"
#include "Particle.h"
#include "UIContainer.h"
#include "../../InGame/DynamicObject/Character/Player/Player.h"
#include "../../InGame/Map/SceneMap.h"

import Hermite;
using namespace MathUtils;

class TestScene
	: public Scene
{
public:
	TestScene() = default;
	~TestScene()override;
public:

	// =================================
	// Override Functions
	// =================================

	void Initialize() override;
	void Update() override;
	void Draw() override;
	void PauseUpdate()override;
	void PauseDraw()override;
	bool CanPause()const override { return true; }

private:
	std::unique_ptr<Player>testPlayer_;
};

