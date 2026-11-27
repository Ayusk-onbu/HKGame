#pragma once
#include "Structures.h"
#include "Quaternion.h"
#include "CameraController.h"

#include <vector>
#include <memory>

struct Projection {
	float fovY;// 画角
	float aspectRatio;// アスペクト比
	float nearClip;// 手前の面
	float farClip;// 奥の面
};

struct PerView {
	Matrix4x4 viewProjection;
	Matrix4x4 billboardMatrix;
};

class Camera
{
public:
	Camera();
public:
	void Initialize();
	void Update();
	Matrix4x4 DrawCamera(const Matrix4x4& world);
	Matrix4x4 DrawUI(const Matrix4x4& world);

public:
	Vector3 CalculateRight();
	Vector3 CalculateUp();
	void AddControllers(CameraType cameraTypes);
	void UpdateSphericalTransform(bool useEasing = false, float easingTime = 0.35f);
public:
	float GetTheta() const { return theta_; }
	float GetPhi() const { return phi_; }
	float GetRadius() const { return radius_; }
	const Vector3& GetTranslation() const { return translation_; }
	const Vector3& GetTargetPos() const { return targetPos_; }
	const Vector3& GetUp() const { return up_; }
	const Vector3& GetXAxis() const { return xAxis_; }
	const Vector3& GetYAxis() const { return yAxis_; }
	const Vector3& GetZAxis() const { return zAxis_; }
	const Projection& GetProjection() const { return projection_; }
	const Matrix4x4& GetViewProjectionMatrix() const { return viewProjectionMatrix_; }
	Matrix4x4 GetViewMatrix() const { return worldMat_; }
	Matrix4x4 GetProjectionMatrix() const {
		return Matrix4x4::Make::PerspectiveFov(
			projection_.fovY,
			projection_.aspectRatio,
			projection_.nearClip,
			projection_.farClip
		);
	}
public:
	void SetTheta(float theta);
	void SetPhi(float phi) { phi_ = phi; }
	void SetRadius(float rad);
	void SetTargetPos(const Vector3& pos) { targetPos_ = pos; }
	void SetTranslation(const Vector3& pos) { translation_ = pos; }
	void SetProjection(const Projection& proj) { projection_ = proj; }

	// 相対移動・回転用のヘルパー
	void AddTheta(float deltaTheta) { SetTheta(theta_ + deltaTheta); }
	void AddPhi(float deltaPhi) { phi_ += deltaPhi; }
	void AddRadius(float deltaRad) { SetRadius(radius_ + deltaRad); }
	void AddTargetPos(const Vector3& deltaPos) {
		targetPos_.x += deltaPos.x;
		targetPos_.y += deltaPos.y;
		targetPos_.z += deltaPos.z;
	}

private:
	void AddController(CameraType cameraType);
public:

	// 追従対象
	Vector3 targetPos_;
	// 何こいつ
	Matrix4x4 worldMat_;
	// ワールドを軸とした上
	Vector3 up_;
	// カメラの軸たち
	Vector3 xAxis_;
	Vector3 yAxis_;
	Vector3 zAxis_;

private:
	float theta_;// X軸回転
	float phi_;// Y軸回転
	float radius_;// targetまでの距離

	// Scale
	Vector3 scale_;
	// x,y,z軸周りのローカル回転角
	Vector3 rotation_ = { 0,0,0 };
	// ローカル座標
	Vector3 translation_ = { 0,0,-50 };


	Projection projection_;
	Matrix4x4 viewProjectionMatrix_;

	std::vector<std::unique_ptr<CameraController>>controllers_;
	CameraType useControllerType_;
};

