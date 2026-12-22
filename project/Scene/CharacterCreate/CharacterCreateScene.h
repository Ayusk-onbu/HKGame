#pragma once
#include "Scene.h"
#include "../UsefulTool/EditorManager/Hair/HairEditor.h"
#include <memory>

class Player;

class CharacterCreateScene : public Scene {
public:
	CharacterCreateScene() = default;
	~CharacterCreateScene()override;
public:
	void Initialize() override;
	void Update() override;
	void Draw() override;

private:
	std::unique_ptr<Player> player_ = nullptr;
	std::unique_ptr<HairGuideEditor> hairEditor_;

	uint64_t startEventId_ = 0;

	float toGameTimer_ = 0.0f;
};