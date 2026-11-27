#include "CameraController.h"
#include "Camera.h"
#include "InputManager.h"
#include "Easing.h"
#include <algorithm>

void GameCameraController::Update(Camera& camera) {
	panSpeed_ = 0.005f * camera.GetRadius();

	// Zoom
	camera.AddRadius(-InputManager::GetMouse().GetWheel() * panSpeed_ * 0.1f);

	// 視点の移動
	if (InputManager::GetKey().PressKey(DIK_LSHIFT) && InputManager::GetMouse().IsButtonPress(2)) {
		Vector3 right = camera.CalculateRight();
		Vector3 up = camera.CalculateUp();
		Vector2 delta = InputManager::GetMouse().getDelta();

		Vector3 move = {
			(-right.x * delta.x + up.x * delta.y) * panSpeed_,
			(-right.y * delta.x + up.y * delta.y) * panSpeed_,
			(-right.z * delta.x + up.z * delta.y) * panSpeed_
		};
		camera.AddTargetPos(move);
	}

	// 視点の回転
	if (1/*もしロックオン状態では無ければを追加する*/) {
		float stickX = InputManager::GetGamePad(0).GetRightStickX();
		if (std::abs(stickX) > 0.15f) {
			camera.AddPhi(-stickX);
		}
	}

	camera.SetTheta(8.0f); // 元のコードで theta = Deg2Rad(8) にしていた箇所

	// イージング付きで座標と行列を一括更新
	camera.UpdateSphericalTransform(true, 0.35f);
}