#include "CameraController.h"
#include "Camera.h"
#include <algorithm>
#include "Easing.h"

void NormalCameraController::Update(Camera& camera) {

	camera.SetTranslation(camera.GetTargetPos());
	camera.UpdateSphericalTransform(false);
}