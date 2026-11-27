#include "CameraController.h"
#include "Camera.h"
#include "InputManager.h"
#include "ImGuiManager.h"
#include "DrawManager.h"

#include <algorithm>

void DebugCameraController::Update(Camera& camera)
{
	float panSpeed = 0.005f * camera.GetRadius();

	// Zoom
	camera.AddRadius(-InputManager::GetMouse().GetWheel() * panSpeed * 0.1f);

	// 視点の移動
	if (InputManager::GetKey().PressKey(DIK_LSHIFT) && InputManager::GetMouse().IsButtonPress(2)) {
		Vector3 right = camera.CalculateRight();
		Vector3 up = camera.CalculateUp();
		Vector2 delta = InputManager::GetMouse().getDelta();

		Vector3 move = {
			(-right.x * delta.x + up.x * delta.y) * panSpeed,
			(-right.y * delta.x + up.y * delta.y) * panSpeed,
			(-right.z * delta.x + up.z * delta.y) * panSpeed
		};
		camera.AddTargetPos(move);
	}

	// 視点の回転（clampはSetTheta内で自動実行される）
	if (InputManager::GetMouse().IsButtonPress(2) && !InputManager::GetKey().PressKey(DIK_LSHIFT)) {
		camera.AddTheta(InputManager::GetMouse().getDelta().y * 0.1f);
		camera.AddPhi(-InputManager::GetMouse().getDelta().x * 0.1f);
	}

	// 座標と行列を一括更新
	camera.UpdateSphericalTransform(false);

	// ImGui操作用（一時変数で受けてSetter経由で戻す）
	Vector3 xAxis = camera.GetXAxis();
	Vector3 yAxis = camera.GetYAxis();
	Vector3 zAxis = camera.GetZAxis();
	float radius = camera.GetRadius();
	float theta = camera.GetTheta();
	float phi = camera.GetPhi();

	ImGuiManager::GetInstance()->Text("camera");
	ImGuiManager::GetInstance()->DrawDrag("xAxis", xAxis);
	ImGuiManager::GetInstance()->DrawDrag("yAxis", yAxis);
	ImGuiManager::GetInstance()->DrawDrag("zAxis", zAxis);
	ImGuiManager::GetInstance()->DrawDrag("radius", radius);
	camera.SetRadius(radius);
	ImGuiManager::GetInstance()->DrawDrag("theta", theta);
	camera.SetTheta(theta);
	ImGuiManager::GetInstance()->DrawDrag("phi", phi);
	camera.SetPhi(phi);

#ifdef USE_IMGUI
	WorldTransform worldTransform;
	worldTransform.Initialize();
	worldTransform.set_.Translation(camera.GetTargetPos());
	worldTransform.set_.Scale(Vector3(0.125f, 0.125f, 0.125f));
	worldTransform.LocalToWorld();
	DrawManager::GetInstance()->GetSphere()->AddInstance({ worldTransform, {1.0f,0.0f,0.0f,1.0f} });
#endif
}