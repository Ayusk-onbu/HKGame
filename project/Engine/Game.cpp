#include "Game.h"
#include "Hair/IHair.h"
#include "MyGui.h"

void Game::Initialize() {
	fngine_ = std::make_unique<Fngine>();
	winApp_ = std::make_unique<WinApp>();
	scene_ = std::make_unique<SceneDirector>();
	fngine_->Initialize();
	GlobalVariables::GetInstance()->LoadFiles();
	scene_->SetUpFngine(*fngine_);
	scene_->Initialize(SceneType::Title);
}

void Game::Run() {
	if (winApp_->ProcessMessage()) {
		endRequest_ = true;
	}

	ImGuiManager::GetInstance()->BeginFrame();
	InputManager::Update();
	
	MyGuiInput guiInput{};
	guiInput.mousePos = InputManager::GetMouse().GetClientPosition();
	guiInput.mouseDown = InputManager::GetMouse().IsButtonPress(0);
	guiInput.mouseTriggered = InputManager::GetMouse().IsButtonTrigger(0);
	guiInput.mouseReleased = InputManager::GetMouse().IsButtonRelease(0);
	guiInput.wheelDelta = InputManager::GetMouse().GetWheel() * 0.1f;

	// 3D空間UI用の情報をセット
	guiInput.screenSize = { 1280.0f, 720.0f };
	auto* activeCam = CameraSystem::GetInstance()->GetActiveCamera();
	if (activeCam) {
		guiInput.viewMatrix = activeCam->GetViewMatrix();
		guiInput.projectionMatrix = activeCam->GetProjectionMatrix();
	}

	MyGui::GetInstance()->BeginFrame(guiInput);

	GlobalVariables::GetInstance()->Update();

	fngine_->BeginOSRFrame();
	scene_->Update();
	scene_->ImGui();

	MyGui::GetInstance()->EndFrame();

	scene_->Draw();
	fngine_->EndOSRFrame();

	fngine_->BeginFrame();
	ImGuiManager::GetInstance()->DrawAll();
	fngine_->EndFrame();
}

void Game::Finalize() {
	scene_.reset();
	fngine_.reset();
}