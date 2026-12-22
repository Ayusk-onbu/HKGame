#pragma once
#include "Structures.h"

float ClosestDistanceRaySegment(
    const Vector3& rayOrigin,
    const Vector3& rayDir,
    const Vector3& segA,
    const Vector3& segB,
    float& outRayT,
    Vector3& outSegPoint);

struct Ray {
    Vector3 origin;// 発射位置
    Vector3 direction;// 進む方向：スピード
    Vector3 inverseDirection;// 逆数：計算で使う
    Ray(Vector3 origin, Vector3 direction) {
        this->origin = origin;
        this->direction = direction;
        // 割り算を掛け算にするための事前計算
        inverseDirection = Vector3(
            1.0f / direction.x,
            1.0f / direction.y,
            1.0f / direction.z
        );
    }

	float ClosestDistanceSegment(const Vector3& segA, const Vector3& segB, float& outRayT, Vector3& outSegPoint) {
		return ClosestDistanceRaySegment(origin, direction, segA, segB, outRayT, outSegPoint);
	}
};