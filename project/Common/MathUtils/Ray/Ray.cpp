#include "Ray.h"

float ClosestDistanceRaySegment(
    const Vector3& rayOrigin,
    const Vector3& rayDir,
    const Vector3& segA,
    const Vector3& segB,
    float& outRayT,
    Vector3& outSegPoint) {

    Vector3 u = rayDir;
    Vector3 v = Subtract(segB, segA);
    Vector3 w = Subtract(rayOrigin, segA);

    float a = Dot(u, u);
    float b = Dot(u, v);
    float c = Dot(v, v);
    float d = Dot(u, w);
    float e = Dot(v, w);
    float D = a * c - b * b;

    float sN = D, sD = D;
    float tN = D, tD = D;

    if (D < 1e-7f) {
        sN = 0.0f;
        sD = 1.0f;
        tN = e;
        tD = c;
    }
    else {
        sN = (b * e - c * d);
        tN = (a * e - b * d);
        if (sN < 0.0f) {
            sN = 0.0f;
            tN = e;
            tD = c;
        }
    }

    if (tN < 0.0f) {
        tN = 0.0f;
        sN = (std::max)(0.0f, -d);
        sD = a;
    }
    else if (tN > tD) {
        tN = tD;
        sN = (std::max)(0.0f, -d + b);
        sD = a;
    }

    outRayT = (std::abs(sN) < 1e-7f) ? 0.0f : (sN / sD);
    float tc = (std::abs(tN) < 1e-7f) ? 0.0f : (tN / tD);

    Vector3 ptOnRay = Add(rayOrigin, Multiply(outRayT, u));
    outSegPoint = Add(segA, Multiply(tc, v));
    return Length(Subtract(ptOnRay, outSegPoint));
}