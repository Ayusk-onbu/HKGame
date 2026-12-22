#include "HairStylingBrush.h"
#include "Ray/Ray.h"
#include <cmath>
#include <algorithm>
#include <limits>
#include <cstring>

namespace {
    Vector3 Sub(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    //Vector3 Add(const Vector3& a, const Vector3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    Vector3 Mul(const Vector3& a, float s) { return { a.x * s, a.y * s, a.z * s }; }
    float DotV(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    float LenSq(const Vector3& v) { return DotV(v, v); }
    float Len(const Vector3& v) { return std::sqrt(LenSq(v)); }

    Vector3 Norm(const Vector3& v) {
        float l = Len(v);
        if (l < 1e-6f) return { 0.0f, 0.0f, 0.0f };
        return { v.x / l, v.y / l, v.z / l };
    }

    Vector3 TransformPoint(const Matrix4x4& mat, const Vector3& p) {
        Vector4 v4 = Matrix4x4::Transform(mat, { p.x, p.y, p.z, 1.0f });
        if (std::abs(v4.w) > 1e-6f) {
            return { v4.x / v4.w, v4.y / v4.w, v4.z / v4.w };
        }
        return { v4.x, v4.y, v4.z };
    }

    float DistPointToSegmentSq(const Vector3& p, const Vector3& a, const Vector3& b, float& outT) {
        Vector3 ab = Sub(b, a);
        float lenSq = LenSq(ab);
        if (lenSq < 1e-10f) {
            outT = 0.0f;
            return LenSq(Sub(p, a));
        }
        outT = std::clamp(DotV(Sub(p, a), ab) / lenSq, 0.0f, 1.0f);
        Vector3 proj = Add(a, Mul(ab, outT));
        return LenSq(Sub(p, proj));
    }
}

void HairStylingBrush::ClearHistory() {
    undoStack_.clear();
    redoStack_.clear();
}

void HairStylingBrush::RecordUndoSnapshot(Hair* hairSystem) {
    if (!hairSystem) return;
    HairBrushSnapshot snap{};
    uint32_t ptCnt = hairSystem->GetCPUGuideCount();
    uint32_t infoCnt = hairSystem->GetCPUGuideInfoCount();
    auto* pts = hairSystem->GetCPUGuideData();
    auto* infos = hairSystem->GetCPUGuideInfoData();
    if (pts && ptCnt > 0) snap.points.assign(pts, pts + ptCnt);
    if (infos && infoCnt > 0) snap.guideInfos.assign(infos, infos + infoCnt);

    undoStack_.push_back(std::move(snap));
    if (undoStack_.size() > kMaxHistory) {
        undoStack_.erase(undoStack_.begin());
    }
    redoStack_.clear();
}

void HairStylingBrush::ApplySnapshot(Hair* hairSystem, const HairBrushSnapshot& snapshot) {
    if (!hairSystem) return;
    uint32_t ptCnt = (std::min)(hairSystem->GetCPUGuideCount(), static_cast<uint32_t>(snapshot.points.size()));
    uint32_t infoCnt = (std::min)(hairSystem->GetCPUGuideInfoCount(), static_cast<uint32_t>(snapshot.guideInfos.size()));
    auto* pts = hairSystem->GetCPUGuideData();
    auto* infos = hairSystem->GetCPUGuideInfoData();

    if (pts && ptCnt > 0) {
        std::copy(snapshot.points.begin(), snapshot.points.begin() + ptCnt, pts);
    }
    if (infos && infoCnt > 0) {
        std::copy(snapshot.guideInfos.begin(), snapshot.guideInfos.begin() + infoCnt, infos);
    }
    hairSystem->RequestNotifyUpdate();
    hairSystem->MarkGuideTopologyDirty();
}

bool HairStylingBrush::Undo(Hair* hairSystem) {
    if (!hairSystem || undoStack_.empty()) return false;

    HairBrushSnapshot current{};
    uint32_t ptCnt = hairSystem->GetCPUGuideCount();
    uint32_t infoCnt = hairSystem->GetCPUGuideInfoCount();
    current.points.assign(hairSystem->GetCPUGuideData(), hairSystem->GetCPUGuideData() + ptCnt);
    current.guideInfos.assign(hairSystem->GetCPUGuideInfoData(), hairSystem->GetCPUGuideInfoData() + infoCnt);
    redoStack_.push_back(std::move(current));

    HairBrushSnapshot prev = std::move(undoStack_.back());
    undoStack_.pop_back();
    ApplySnapshot(hairSystem, prev);
    return true;
}

bool HairStylingBrush::Redo(Hair* hairSystem) {
    if (!hairSystem || redoStack_.empty()) return false;

    HairBrushSnapshot current{};
    uint32_t ptCnt = hairSystem->GetCPUGuideCount();
    uint32_t infoCnt = hairSystem->GetCPUGuideInfoCount();
    current.points.assign(hairSystem->GetCPUGuideData(), hairSystem->GetCPUGuideData() + ptCnt);
    current.guideInfos.assign(hairSystem->GetCPUGuideInfoData(), hairSystem->GetCPUGuideInfoData() + infoCnt);
    undoStack_.push_back(std::move(current));

    HairBrushSnapshot next = std::move(redoStack_.back());
    redoStack_.pop_back();
    ApplySnapshot(hairSystem, next);
    return true;
}

bool HairStylingBrush::RaycastHairGuides(
    Hair* hairSystem,
    const Vector3& rayOrigin,
    const Vector3& rayDir,
    Vector3& outWorldHit,
    Vector3& outRayPlaneNormal) const 
{
    if (!hairSystem) return false;
    auto* pts = hairSystem->GetCPUGuideData();
    auto* infos = hairSystem->GetCPUGuideInfoData();
    auto* cfg = hairSystem->GetCPUGuideConfig();
    if (!pts || !infos || !cfg) return false;

    Vector3 dir = Norm(rayDir);
    if (LenSq(dir) < 1e-6f) return false;

    uint32_t numGuides = (std::min)(cfg->numGuides, hairSystem->GetCPUGuideInfoCount());
    float bestRayT = FLT_MAX;
    bool hit = false;
    Vector3 bestPoint{};

    const float pickTolerance = (std::max)(0.015f, config_.radius * 0.6f);

    for (uint32_t g = 0; g < numGuides; ++g) {
        const auto& info = infos[g];
        if (info.vertexCount < 2) continue;

        for (uint32_t i = 0; i + 1 < info.vertexCount; ++i) {
            Vector3 segA = pts[info.vertexStartIndex + i].position;
            Vector3 segB = pts[info.vertexStartIndex + i + 1].position;

            float rayT = 0.0f;
            Vector3 segPt{};
            float dist = ClosestDistanceRaySegment(rayOrigin, dir, segA, segB, rayT, segPt);
            if (dist <= pickTolerance && rayT > 0.01f && rayT < bestRayT) {
                bestRayT = rayT;
                bestPoint = segPt;
                hit = true;
            }
        }
    }

    if (hit) {
        outWorldHit = bestPoint;
        outRayPlaneNormal = Mul(dir, -1.0f);
    }
    return hit;
}

bool HairStylingBrush::UpdateBrush(
    Hair* hairSystem,
    const ScalpSegmentationConfig& scalpConfig,
    const Vector3& rayOrigin,
    const Vector3& rayDir,
    bool isMouseDown,
    bool isMousePressed,
    bool isMouseReleased) 
{
    // 髪そのものが存在するかをチェック
    if (!hairSystem) return false;

	// ボタンを押していない時は、ブラシの状態をリセットする
    if (isMouseReleased || !isMouseDown) {
        if (isStroking_) {
            // ホバーフラグをリセット
            isStroking_ = false;
            // 髪の構造が変わったことを通知
            hairSystem->RequestNotifyUpdate();
            if (config_.mode == HairBrushMode::Cut) {
                // 頂点の数が変更したことも通知
                hairSystem->MarkGuideTopologyDirty();
            }
        }
    }
    // Rayの準備：方向の正規化
    Vector3 dir = Norm(rayDir);

    // もし何もしていなかったら
    if (!isStroking_) {
        Vector3 hitPos{}, planeN{};
        // 髪の毛とRayの交差判定を行う(Rayとカプセル)
        hasHoverHit_ = RaycastHairGuides(hairSystem, rayOrigin, dir, hitPos, planeN);

        // もし交差していたら
        if (hasHoverHit_) {
            // 交差した位置を取得
            brushWorldPos_ = hitPos;
            // 交差した法線を取得(この平面上をストローク中は動ける)
            strokePlaneNormal_ = planeN;
        }
    }
    else {
        // ストローク中の処理

        float denom = DotV(dir, strokePlaneNormal_);
        if (std::abs(denom) > 1e-5f) {
            float t = DotV(Sub(brushWorldPos_, rayOrigin), strokePlaneNormal_) / denom;
            if (t > 0.01f) {
                Vector3 nextPos = Add(rayOrigin, Mul(dir, t));
                Vector3 deltaWorld = Sub(nextPos, prevBrushWorldPos_);
                brushWorldPos_ = nextPos;
                prevBrushWorldPos_ = nextPos;

                if (config_.mode == HairBrushMode::Cut) {
                    ApplyScissorsCut(hairSystem, brushWorldPos_);
                }
                else {
                    ApplyBrushDeformation(hairSystem, scalpConfig, brushWorldPos_, deltaWorld);
                }
            }
        }
        return true;
    }

    if (isMousePressed && hasHoverHit_) {
        isStroking_ = true;
        prevBrushWorldPos_ = brushWorldPos_;
        RecordUndoSnapshot(hairSystem);

        if (config_.mode == HairBrushMode::Cut) {
            ApplyScissorsCut(hairSystem, brushWorldPos_);
            // カットはストロークの対象外(バリカンとかなら対象)
            isStroking_ = false;
        }
    }

    return isStroking_;
}

void HairStylingBrush::ApplyBrushDeformation(
    Hair* hairSystem,
    const ScalpSegmentationConfig& scalpConfig,
    const Vector3& worldCenter,
    const Vector3& worldDelta) {

    auto* pts = hairSystem->GetCPUGuideData();
    auto* infos = hairSystem->GetCPUGuideInfoData();
    auto* cfg = hairSystem->GetCPUGuideConfig();
    if (!pts || !infos || !cfg) return;

    const Matrix4x4& charMat = hairSystem->characterMatrix_;
    Matrix4x4 invCharMat = Matrix4x4::Inverse(charMat);

    Vector3 localCenter = TransformPoint(invCharMat, worldCenter);
    Vector3 localDelta = Sub(
        TransformPoint(invCharMat, Add(worldCenter, worldDelta)),
        localCenter
    );

    const int passCount = config_.symmetryX ? 2 : 1;
    uint32_t numGuides = (std::min)(cfg->numGuides, hairSystem->GetCPUGuideInfoCount());
    const float r = (std::max)(0.005f, config_.radius);
    const float rSq = r * r;

    for (int pass = 0; pass < passCount; ++pass) {
        Vector3 center = localCenter;
        Vector3 delta = localDelta;
        if (pass == 1) {
            center.x = -center.x;
            delta.x = -delta.x;
        }

        for (uint32_t g = 0; g < numGuides; ++g) {
            const auto& info = infos[g];
            if (info.vertexCount < 2) continue;

            std::vector<float> origSegLen(info.vertexCount - 1, 0.01f);
            for (uint32_t i = 0; i + 1 < info.vertexCount; ++i) {
                origSegLen[i] = Len(Sub(pts[info.vertexStartIndex + i + 1].position, pts[info.vertexStartIndex + i].position));
            }

            bool guideModified = false;

            for (uint32_t i = 0; i < info.vertexCount; ++i) {
                if (i == 0 && config_.lockRoot) continue;

                uint32_t idx = info.vertexStartIndex + i;
                Vector3 pLocal = TransformPoint(invCharMat, pts[idx].position);

                Vector3 diff = Sub(pLocal, center);
                float dSq = LenSq(diff);
                if (dSq > rSq) continue;

                float dist = std::sqrt(dSq);
                float t = 1.0f - (dist / r);
                float falloff = t * t * (3.0f - 2.0f * t) * config_.strength;

                float tipWeight = static_cast<float>(i) / static_cast<float>(info.vertexCount - 1);
                falloff *= (0.25f + 0.75f * tipWeight);

                Vector3 newLocal = pLocal;

                switch (config_.mode) {
                case HairBrushMode::Comb: {
                    newLocal = Add(newLocal, Mul(delta, falloff));
                    break;
                }
                case HairBrushMode::Smooth: {
                    if (i > 0 && i + 1 < info.vertexCount) {
                        Vector3 prevL = TransformPoint(invCharMat, pts[idx - 1].position);
                        Vector3 nextL = TransformPoint(invCharMat, pts[idx + 1].position);
                        Vector3 avg = Mul(Add(prevL, nextL), 0.5f);
                        newLocal = Add(newLocal, Mul(Sub(avg, newLocal), falloff * 0.65f));
                    }
                    break;
                }
                case HairBrushMode::Volume: {
                    Vector3 radial = Sub(newLocal, scalpConfig.headCenter);
                    radial.y *= 0.35f;
                    Vector3 outDir = Norm(radial);
                    newLocal = Add(newLocal, Mul(outDir, falloff * r * 0.25f));
                    break;
                }
                case HairBrushMode::Pinch: {
                    Vector3 toCenter = Sub(center, newLocal);
                    newLocal = Add(newLocal, Mul(toCenter, falloff * 0.35f));
                    break;
                }
                default:
                    break;
                }

                // 頭蓋骨めり込み防止
                Vector3 fromHead = Sub(newLocal, scalpConfig.headCenter);
                float distFromHead = Len(fromHead);
                float minHeadDist = scalpConfig.headRadius + 0.003f;
                if (distFromHead < minHeadDist && distFromHead > 1e-6f) {
                    newLocal = Add(scalpConfig.headCenter, Mul(Norm(fromHead), minHeadDist));
                }

                // ★ position = ワールド座標、homePosition = ローカル座標 に分離
                pts[idx].position = TransformPoint(charMat, newLocal);
                pts[idx].homePosition = newLocal;
                guideModified = true;
            }

            if (guideModified && config_.preserveLength) {
                EnforceGuideSegmentLengths(pts, info, origSegLen);
                // ★ 長さ拘束後のワールド座標からも homePosition（ローカル座標）を再計算
                for (uint32_t i = 0; i < info.vertexCount; ++i) {
                    uint32_t idx = info.vertexStartIndex + i;
                    pts[idx].homePosition = TransformPoint(invCharMat, pts[idx].position);
                }
            }
        }
    }

    hairSystem->RequestNotifyUpdate();
}

void HairStylingBrush::EnforceGuideSegmentLengths(
    GuideCurve::ControllerPoint* points,
    const GuideCurve::GuideInfo& info,
    const std::vector<float>& originalSegmentLengths) {

    for (uint32_t i = 0; i + 1 < info.vertexCount; ++i) {
        Vector3 p0 = points[info.vertexStartIndex + i].position;
        Vector3 p1 = points[info.vertexStartIndex + i + 1].position;
        Vector3 dir = Norm(Sub(p1, p0));
        if (LenSq(dir) < 1e-6f) {
            dir = { 0.0f, -1.0f, 0.0f };
        }
        float segLen = (i < originalSegmentLengths.size()) ? originalSegmentLengths[i] : 0.01f;
        Vector3 constrained = Add(p0, Mul(dir, segLen));
        points[info.vertexStartIndex + i + 1].position = constrained;
        points[info.vertexStartIndex + i].nextToLength = segLen;
    }
}

void HairStylingBrush::ApplyScissorsCut(Hair* hairSystem, const Vector3& worldCenter) {
    // 髪の情報を取得
    auto* pts = hairSystem->GetCPUGuideData();
    auto* infos = hairSystem->GetCPUGuideInfoData();
    auto* cfg = hairSystem->GetCPUGuideConfig();
    if (!pts || !infos || !cfg) return;

    // 髪の追従先の情報を取得
    const Matrix4x4& charMat = hairSystem->characterMatrix_;
    Matrix4x4 invCharMat = Matrix4x4::Inverse(charMat);
    // カット位置をローカル座標に変換
    Vector3 localCenter = TransformPoint(invCharMat, worldCenter);

    const int passCount = config_.symmetryX ? 2 : 1;
    uint32_t numGuides = (std::min)(cfg->numGuides, hairSystem->GetCPUGuideInfoCount());
    const float radius = (std::max)(0.005f, config_.radius * 0.75f);
    const float rSq = radius * radius;

    bool anyCut = false;

    for (int pass = 0; pass < passCount; ++pass) {
        Vector3 center = localCenter;
        if (pass == 1) center.x = -center.x;

        for (uint32_t g = 0; g < numGuides; ++g) {
            auto& info = infos[g];
            // 最低でも２頂点あればカットできる
            if (info.vertexCount < 2) continue;

            for (uint32_t i = 0; i + 1 < info.vertexCount; ++i) {
                uint32_t idxA = info.vertexStartIndex + i;
                uint32_t idxB = info.vertexStartIndex + i + 1;

                const Vector3& aLocal = pts[idxA].homePosition;
                const Vector3& bLocal = pts[idxB].homePosition;

                float segT = 0.0f;
                if (DistPointToSegmentSq(center, aLocal, bLocal, segT) <= rSq) {
                    // 長さ0の極小セグメント防止（i==0のとき根元に最低限の長さを残す）
                    float minT = (i == 0) ? 0.15f : 0.02f;
                    segT = std::clamp(segT, minT, 1.0f);

                    // Directionはそのままに長さだけを短くする
                    Vector3 cutLocal = Add(aLocal, Mul(Sub(bLocal, aLocal), segT));
                    Vector3 cutWorld = TransformPoint(charMat, cutLocal);

                    // ★ ここに「切った髪が落ちていく表現」を入れるなら、
                    //   info.vertexCount を変える前に [cutWorld, pts[idxB].position ... 末尾] を保存！

                    // 毛先側(idxB)を切断位置へ移動し、それ以降を外す
                    pts[idxB].homePosition = cutLocal;
                    pts[idxB].position = cutWorld;
                    pts[idxB].velocity = { 0.0f, 0.0f, 0.0f };
                    pts[idxB].radius = 0.0006f;
                    pts[idxB].nextToLength = 0.0f;

                    pts[idxA].nextToLength = Len(Sub(cutLocal, aLocal));

                    info.vertexCount = i + 2;
                    anyCut = true;
                    break;
                }
            }
        }
    }

    if (anyCut) {
        hairSystem->RequestNotifyUpdate();
        hairSystem->MarkGuideTopologyDirty();
    }
}