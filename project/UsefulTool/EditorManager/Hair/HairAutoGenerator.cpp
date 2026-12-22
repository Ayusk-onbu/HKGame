#include "HairAutoGenerator.h"
#include <random>
#include <cmath>
#include <algorithm>
#include <limits>
#include <numbers>

namespace {
    Vector3 AddV(const Vector3& a, const Vector3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    Vector3 SubV(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    Vector3 MulV(const Vector3& v, float s) { return { v.x * s, v.y * s, v.z * s }; }
    float LenSqV(const Vector3& v) { return v.x * v.x + v.y * v.y + v.z * v.z; }
    float LenV(const Vector3& v) { return std::sqrt(LenSqV(v)); }

    Vector3 NormV(const Vector3& v, const Vector3& fallback = { 0.0f, -1.0f, 0.0f }) {
        float lSq = LenSqV(v);
        if (lSq < 1e-8f) return fallback;
        float inv = 1.0f / std::sqrt(lSq);
        return { v.x * inv, v.y * inv, v.z * inv };
    }

    Vector3 LerpV(const Vector3& a, const Vector3& b, float t) {
        return {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t
        };
    }

    Vector3 PushOutFromHeadSphere(const Vector3& pos, const Vector3& headCenter, float minRadius) {
        Vector3 rel = SubV(pos, headCenter);
        float dist = LenV(rel);
        if (dist < minRadius && dist > 1e-5f) {
            Vector3 dir = MulV(rel, 1.0f / dist);
            return AddV(headCenter, MulV(dir, minRadius));
        }
        return pos;
    }

    // 名前付き Hermite 制御データ（2点モード / 3点モード共通）
    struct GuideHermiteControl {
        bool    useMidPoint = true;

        // 通過点（どこを通るか）
        Vector3 rootPos{};      // P0: 根元（頭皮固定）
        Vector3 midPos{};       // P1: 中間（膨らみ・前後流しの経由点）
        Vector3 tipPos{};       // P2: 毛先（最終着地点）

        // 方向ハンドル（どの向きに出て／入るか）
        Vector3 rootLiftDir{};  // T0: 根元の立ち上がり方向（スケール込み）
        Vector3 midFlowDir{};   // T1: 中間の毛流れ方向（スケール込み）
        Vector3 tipCurlDir{};   // T2: 毛先のカール方向（スケール込み）
    };

    // 3次 Hermite 補間 (u: 0.0 〜 1.0)
    Vector3 EvalCubicHermite(
        const Vector3& p0, const Vector3& t0,
        const Vector3& p1, const Vector3& t1,
        float u)
    {
        const float u2 = u * u;
        const float u3 = u2 * u;
        const float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
        const float h10 = u3 - 2.0f * u2 + u;
        const float h01 = -2.0f * u3 + 3.0f * u2;
        const float h11 = u3 - u2;

        return {
            h00 * p0.x + h10 * t0.x + h01 * p1.x + h11 * t1.x,
            h00 * p0.y + h10 * t0.y + h01 * p1.y + h11 * t1.y,
            h00 * p0.z + h10 * t0.z + h01 * p1.z + h11 * t1.z
        };
    }

    // Hermite 曲線を密にサンプルし、等間隔（弧長基準）で outCount 個にリサンプリングする
    void SampleHermiteUniform(
        const GuideHermiteControl& ctrl,
        const Vector3& headCenter,
        float minHeadRadius,
        uint32_t outCount,
        std::vector<Vector3>& outPositions)
    {
        constexpr int kDensePerSegment = 16;
        const int segCount = ctrl.useMidPoint ? 2 : 1;
        const int denseCount = segCount * kDensePerSegment + 1;

        std::vector<Vector3> densePts;
        densePts.reserve(denseCount);
        std::vector<float> arcLen;
        arcLen.reserve(denseCount);

        for (int s = 0; s < segCount; ++s) {
            const Vector3& p0 = (s == 0) ? ctrl.rootPos : ctrl.midPos;
            const Vector3& t0 = (s == 0) ? ctrl.rootLiftDir : ctrl.midFlowDir;
            const Vector3& p1 = (!ctrl.useMidPoint || s == 1) ? ctrl.tipPos : ctrl.midPos;
            const Vector3& t1 = (!ctrl.useMidPoint || s == 1) ? ctrl.tipCurlDir : ctrl.midFlowDir;

            const int startStep = (s == 0) ? 0 : 1;
            for (int k = startStep; k <= kDensePerSegment; ++k) {
                float u = static_cast<float>(k) / static_cast<float>(kDensePerSegment);
                Vector3 pt = EvalCubicHermite(p0, t0, p1, t1, u);

                // 根元(idx 0)以外は頭球の内側に入らないよう押し出す
                if (!(s == 0 && k == 0)) {
                    pt = PushOutFromHeadSphere(pt, headCenter, minHeadRadius);
                }

                if (densePts.empty()) {
                    arcLen.push_back(0.0f);
                }
                else {
                    arcLen.push_back(arcLen.back() + LenV(SubV(pt, densePts.back())));
                }
                densePts.push_back(pt);
            }
        }

        const float totalArc = arcLen.back();
        outPositions.resize(outCount);
        outPositions[0] = densePts.front();

        if (totalArc < 1e-6f || outCount < 2) {
            for (uint32_t i = 1; i < outCount; ++i) outPositions[i] = densePts.back();
            return;
        }

        size_t cursor = 0;
        for (uint32_t i = 1; i < outCount; ++i) {
            float targetDist = totalArc * (static_cast<float>(i) / static_cast<float>(outCount - 1));
            while (cursor + 1 < arcLen.size() && arcLen[cursor + 1] < targetDist) {
                ++cursor;
            }
            if (cursor + 1 >= arcLen.size()) {
                outPositions[i] = densePts.back();
                continue;
            }
            float span = arcLen[cursor + 1] - arcLen[cursor];
            float alpha = (span > 1e-6f) ? ((targetDist - arcLen[cursor]) / span) : 0.0f;
            outPositions[i] = LerpV(densePts[cursor], densePts[cursor + 1], alpha);
        }
    }
}

// ============================================================================
//  プリセット群（7ブロックのバランス調整済みテンプレート）
// ============================================================================
HairStyleRecipe HairStyleRecipe::CreatePresetBob() {
    HairStyleRecipe r{};
    r.partRatioX = 0.015f;
    r.partStrength = 0.40f;
    r.targetGuideCount = 64;
    r.targetChildStrandCount = 3000;
    r.childVertexCount = 32;
    r.childClumpForce = 0.35f;
    r.childTwistAngle = 0.0f;
    r.childNoise = 0.015f;

    // 0: Bangs (前髪：目の上ぱっつん〜やや流し)
    r.zones[0] = { true, 0.11f, 0.90f, 0.012f, 0.28f,  0.08f, 1.0f, 0.013f, 0.002f, 0.002f, 4.0f };
    // 1: FaceFraming (顔まわり：顎ラインの姫・レイヤー)
    r.zones[1] = { true, 0.17f, 0.85f, 0.010f, 0.32f,  0.25f, 1.0f, 0.013f, 0.002f, 0.003f, 4.0f };
    // 2: Side_Left (左サイド：内巻きボブ)
    r.zones[2] = { true, 0.19f, 0.88f, 0.018f, 0.35f,  0.10f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f };
    // 3: Side_Right (右サイド：内巻きボブ)
    r.zones[3] = { true, 0.19f, 0.88f, 0.018f, 0.35f,  0.10f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f };
    // 4: Top (トップ：頭頂部から被さる丸み)
    r.zones[4] = { true, 0.24f, 0.95f, 0.022f, 0.25f,  0.00f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f };
    // 5: Back (バック：後頭部の丸みグラデーション)
    r.zones[5] = { true, 0.20f, 0.82f, 0.020f, 0.35f, -0.05f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f };
    // 6: Nape (襟足：首に沿うタイトな収まり)
    r.zones[6] = { true, 0.11f, 0.75f, 0.005f, 0.40f,  0.15f, 0.9f, 0.012f, 0.002f, 0.002f, 4.0f };
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetLong() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.12f;
    r.zones[1].length = 0.28f;
    r.zones[2].length = 0.42f; r.zones[2].curlStrength = 0.12f;
    r.zones[3].length = 0.42f; r.zones[3].curlStrength = 0.12f;
    r.zones[4].length = 0.48f; r.zones[4].curlStrength = 0.10f;
    r.zones[5].length = 0.46f; r.zones[5].curlStrength = 0.12f;
    r.zones[6].length = 0.36f; r.zones[6].curlStrength = 0.15f;
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetShortWolf() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.10f;
    r.zones[1].length = 0.16f; r.zones[1].forwardSweep = 0.30f;
    r.zones[2].length = 0.15f; r.zones[2].underLengthRatio = 0.55f; // ツーブロック風タイト
    r.zones[3].length = 0.15f; r.zones[3].underLengthRatio = 0.55f;
    r.zones[4].length = 0.17f; r.zones[4].volume = 0.028f;
    r.zones[5].length = 0.19f; r.zones[5].underLengthRatio = 0.90f;
    r.zones[6].length = 0.22f; r.zones[6].curlStrength = -0.35f; // 襟足外ハネ
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetTwinTail() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.11f;
    r.zones[1].length = 0.20f; // 触角ヘアを残す
    r.zones[2].length = 0.35f;
    r.zones[3].length = 0.35f;
    r.zones[4].length = 0.38f;
    r.zones[5].length = 0.36f;
    r.zones[6].length = 0.12f;

    // 左ツインテール結び目
    r.tiePoints[0] = { true, {  0.105f, 0.13f, -0.04f }, 0.90f, 0.32f, 0.035f, HairSideFlag::Left };
    // 右ツインテール結び目
    r.tiePoints[1] = { true, { -0.105f, 0.13f, -0.04f }, 0.90f, 0.32f, 0.035f, HairSideFlag::Right };
    return r;
}

// ============================================================================
//  自動発毛メイン処理
// ============================================================================
void HairAutoGenerator::GenerateAll(
    Hair* hairSystem,
    const ScalpMesh& scalp,
    const HairStyleRecipe& recipe,
    uint32_t randomSeed) {

    if (!hairSystem) return;
    const auto& triangles = scalp.GetTriangles();
    if (triangles.empty() || scalp.GetTotalArea() <= 1e-8f) return;

    auto* cpuGuideData = hairSystem->GetCPUGuideData();
    auto* guideInfoData = hairSystem->GetCPUGuideInfoData();
    auto* hairConfig = hairSystem->GetCPUGuideConfig();
    auto* childStrandData = hairSystem->GetCPUChildStrandData();
    auto* strandInfoData = hairSystem->GetCPUStrandInfoData();
    auto* segmentData = hairSystem->GetCPUSegmentData();

    if (!cpuGuideData || !guideInfoData || !hairConfig || !childStrandData || !strandInfoData) return;

    const uint32_t maxGuideSlots = hairSystem->GetCPUGuideInfoCount();
    const uint32_t maxGuideVertices = hairSystem->GetCPUGuideCount();
    const uint32_t maxStrandSlots = hairSystem->GetCPUStrandInfoCount();
    const uint32_t maxStrandVertices = (hairConfig->pointPerStrand > 0)
        ? (maxStrandSlots * hairConfig->pointPerStrand)
        : (maxStrandSlots * 32u);

    std::memset(guideInfoData, 0, sizeof(GuideCurve::GuideInfo) * maxGuideSlots);
    std::memset(strandInfoData, 0, sizeof(Strands::StrandInfo) * maxStrandSlots);

    constexpr size_t kZoneCount = static_cast<size_t>(HairZoneId::Count);

    // ------------------------------------------------------------------------
    // STEP 0: 三角形ポリゴンを7セクションごとに分類し、セクション別面積分布を構築
    // ------------------------------------------------------------------------
    std::array<std::vector<uint32_t>, kZoneCount> zoneTriIndices;
    std::array<std::vector<double>, kZoneCount> zoneTriWeights;

    for (uint32_t tIdx = 0; tIdx < static_cast<uint32_t>(triangles.size()); ++tIdx) {
        const auto& tri = triangles[tIdx];
        ScalpVertex centerSample = scalp.SamplePointOnTriangle(tIdx, 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f);

        HairZoneId zone = centerSample.zoneId;
        if (zone == HairZoneId::None) {
            const auto& verts = scalp.GetVertices();
            if (verts[tri.i0].zoneId != HairZoneId::None) zone = verts[tri.i0].zoneId;
            else if (verts[tri.i1].zoneId != HairZoneId::None) zone = verts[tri.i1].zoneId;
            else if (verts[tri.i2].zoneId != HairZoneId::None) zone = verts[tri.i2].zoneId;
        }

        if (zone != HairZoneId::None && static_cast<size_t>(zone) < kZoneCount) {
            size_t z = static_cast<size_t>(zone);
            zoneTriIndices[z].push_back(tIdx);
            zoneTriWeights[z].push_back(static_cast<double>(tri.area));
        }
    }

    std::mt19937 rng(randomSeed);
    std::uniform_real_distribution<float> uni01(0.0f, 1.0f);

    // ------------------------------------------------------------------------
    // STEP 1: セクションごとに指定本数分のガイド根元をサンプリング
    // ------------------------------------------------------------------------
    std::vector<GeneratedGuideRoot> generatedRoots;
    generatedRoots.reserve(maxGuideSlots);

    float minDistSq = recipe.minGuideDistance * recipe.minGuideDistance;

    for (size_t z = 0; z < kZoneCount; ++z) {
        if (generatedRoots.size() >= maxGuideSlots) break;
        if (zoneTriIndices[z].empty()) continue;

        const auto& zoneSetting = recipe.zones[z];
        if (!zoneSetting.enabled || zoneSetting.guideCount == 0 || zoneSetting.densityScale <= 0.01f) {
            continue;
        }

        HairZoneId targetZone = static_cast<HairZoneId>(z);
        std::discrete_distribution<size_t> localTriDist(zoneTriWeights[z].begin(), zoneTriWeights[z].end());

        uint32_t targetForZone = (std::min)(
            zoneSetting.guideCount,
            maxGuideSlots - static_cast<uint32_t>(generatedRoots.size())
            );

        uint32_t createdInZone = 0;
        uint32_t attempts = 0;
        const uint32_t maxAttempts = (std::max)(targetForZone * 60u, 120u);

        while (createdInZone < targetForZone && attempts < maxAttempts) {
            ++attempts;

            size_t localIdx = localTriDist(rng);
            uint32_t triIdx = zoneTriIndices[z][localIdx];

            float r1 = std::sqrt(uni01(rng));
            float r2 = uni01(rng);
            float u = 1.0f - r1;
            float v = r1 * (1.0f - r2);
            float w = r1 * r2;

            ScalpVertex sample = scalp.SamplePointOnTriangle(triIdx, u, v, w);
            if (sample.zoneId != targetZone) continue;

            float effectiveDensity = sample.density * zoneSetting.densityScale;
            if (effectiveDensity <= 0.01f || uni01(rng) > effectiveDensity) continue;

            // 後半の試行では最小距離制約を段階的に緩和し、狭いセクションでも指定本数を確保
            float relax = 1.0f;
            if (attempts > (maxAttempts * 3) / 4) relax = 0.15f;
            else if (attempts > maxAttempts / 2) relax = 0.5f;

            bool tooClose = false;
            for (const auto& existing : generatedRoots) {
                if (existing.scalpPoint.zoneId != targetZone) continue;
                if (LenSqV(SubV(existing.scalpPoint.position, sample.position)) < minDistSq * relax) {
                    tooClose = true;
                    break;
                }
            }
            if (tooClose) continue;

            uint32_t gIdx = static_cast<uint32_t>(generatedRoots.size());
            generatedRoots.push_back({ gIdx, sample });
            ++createdInZone;
        }
    }

    // ------------------------------------------------------------------------
    // STEP 2: 各セクションの頂点数でガイドカーブを構築しバッファへ書き込み
    // ------------------------------------------------------------------------
    std::vector<GuideCurve::ControllerPoint> singleCurve;
    singleCurve.reserve(64);

    uint32_t writeVertexCursor = 0;
    uint32_t actualGuideCount = 0;
    uint32_t maxUsedGuideVerts = 2;

    for (const auto& gRoot : generatedRoots) {
        const auto& zoneSetting = recipe.zones[static_cast<size_t>(gRoot.scalpPoint.zoneId)];
        uint32_t secGuideVerts = (zoneSetting.guideVertexCount >= 2)
            ? zoneSetting.guideVertexCount
            : recipe.guideVertexCount;
        secGuideVerts = std::clamp(secGuideVerts, 2u, 64u);

        if (writeVertexCursor + secGuideVerts > maxGuideVertices) {
            break;
        }

        BuildSingleGuideCurve(
            gRoot.scalpPoint,
            scalp.GetConfig(),
            recipe,
            hairSystem->characterMatrix_,
            secGuideVerts,
            singleCurve
        );

        guideInfoData[actualGuideCount].vertexStartIndex = writeVertexCursor;
        guideInfoData[actualGuideCount].vertexCount = secGuideVerts;

        for (uint32_t p = 0; p < secGuideVerts; ++p) {
            cpuGuideData[writeVertexCursor + p] = singleCurve[p];
        }

        writeVertexCursor += secGuideVerts;
        maxUsedGuideVerts = (std::max)(maxUsedGuideVerts, secGuideVerts);
        ++actualGuideCount;
    }

    generatedRoots.resize(actualGuideCount);
    hairConfig->pointPerGuide = maxUsedGuideVerts;
    hairConfig->numGuides = actualGuideCount;

    if (generatedRoots.empty()) {
        hairConfig->numStrands = 0.0f;
        hairSystem->RequestNotifyUpdate();
        hairSystem->MarkGuideTopologyDirty();
        return;
    }

    // ------------------------------------------------------------------------
    // STEP 3: セクションごとに指定本数・指定頂点数の子ストランドを生成
    // ------------------------------------------------------------------------
    uint32_t createdStrands = 0;
    uint32_t currentStrandVertexOffset = 0;
    uint32_t currentSegmentOffset = 0;
    uint32_t maxUsedStrandVerts = 2;

    auto crossV = [](const Vector3& a, const Vector3& b) -> Vector3 {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
        };
    auto dotV = [](const Vector3& a, const Vector3& b) -> float {
        return a.x * b.x + a.y * b.y + a.z * b.z;
        };

    for (size_t z = 0; z < kZoneCount; ++z) {
        if (createdStrands >= maxStrandSlots) break;
        if (zoneTriIndices[z].empty()) continue;

        const auto& zoneSetting = recipe.zones[z];
        if (!zoneSetting.enabled || zoneSetting.childStrandCount == 0 || zoneSetting.densityScale <= 0.01f) {
            continue;
        }

        HairZoneId targetZone = static_cast<HairZoneId>(z);

        // このセクションに属する有効ガイドが1本以上存在するか確認
        uint32_t zoneGuideCount = 0;
        for (const auto& g : generatedRoots) {
            if (g.scalpPoint.zoneId == targetZone) {
                ++zoneGuideCount;
            }
        }
        if (zoneGuideCount == 0) continue;

        uint32_t secChildVerts = (zoneSetting.childVertexCount >= 2)
            ? zoneSetting.childVertexCount
            : recipe.childVertexCount;
        secChildVerts = std::clamp(secChildVerts, 2u, 128u);

        std::discrete_distribution<size_t> localTriDist(zoneTriWeights[z].begin(), zoneTriWeights[z].end());

        uint32_t targetStrandsForZone = (std::min)(
            zoneSetting.childStrandCount,
            maxStrandSlots - createdStrands
            );

        uint32_t createdInZone = 0;
        uint32_t strandAttempts = 0;
        const uint32_t maxStrandAttempts = (std::max)(targetStrandsForZone * 20u, 100u);

        while (createdInZone < targetStrandsForZone && strandAttempts < maxStrandAttempts) {
            ++strandAttempts;

            if (currentStrandVertexOffset + secChildVerts > maxStrandVertices) {
                break;
            }

            size_t localIdx = localTriDist(rng);
            uint32_t triIdx = zoneTriIndices[z][localIdx];

            float r1 = std::sqrt(uni01(rng));
            float r2 = uni01(rng);
            float u = 1.0f - r1;
            float v = r1 * (1.0f - r2);
            float w = r1 * r2;

            ScalpVertex sample = scalp.SamplePointOnTriangle(triIdx, u, v, w);
            if (sample.zoneId != targetZone) continue;

            float effectiveDensity = sample.density * zoneSetting.densityScale;
            if (effectiveDensity <= 0.01f || uni01(rng) > effectiveDensity) continue;

            uint32_t parentIds[3] = { 0, 0, 0 };
            float parentWeights[3] = { 1.0f, 0.0f, 0.0f };
            FindNearest3Guides(sample.position, targetZone, generatedRoots, parentIds, parentWeights);

            Vector3 blendedPos = { 0.0f, 0.0f, 0.0f };
            Vector3 blendedTangent = { 0.0f, 0.0f, 0.0f };

            for (int b = 0; b < 3; ++b) {
                if (parentWeights[b] <= 0.0f) continue;
                uint32_t gStart = guideInfoData[parentIds[b]].vertexStartIndex;
                uint32_t gCount = guideInfoData[parentIds[b]].vertexCount;

                const Vector3& p1 = cpuGuideData[gStart + 0].position;
                const Vector3& p2 = cpuGuideData[gStart + (gCount > 1 ? 1 : 0)].position;
                Vector3 tan0 = MulV(SubV(p2, p1), 0.5f);

                blendedPos = AddV(blendedPos, MulV(p1, parentWeights[b]));
                blendedTangent = AddV(blendedTangent, MulV(tan0, parentWeights[b]));
            }

            Vector3 tangent = NormV(blendedTangent, { 0.0f, -1.0f, 0.0f });
            Vector3 arbitraryUp = { 0.0f, 1.0f, 0.0f };
            if (std::abs(dotV(tangent, arbitraryUp)) > 0.95f) {
                arbitraryUp = { 1.0f, 0.0f, 0.0f };
            }
            Vector3 normal = NormV(crossV(tangent, arbitraryUp), { 1.0f, 0.0f, 0.0f });
            Vector3 binormal = crossV(tangent, normal);

            Vector4 sampleLocal4 = { sample.position.x, sample.position.y, sample.position.z, 1.0f };
            Vector4 sampleWorld4 = Matrix4x4::Transform(hairSystem->characterMatrix_, sampleLocal4);
            Vector3 sampleWorldPos = (std::abs(sampleWorld4.w) > 1e-6f)
                ? Vector3{ sampleWorld4.x / sampleWorld4.w, sampleWorld4.y / sampleWorld4.w, sampleWorld4.z / sampleWorld4.w }
            : Vector3{ sampleWorld4.x, sampleWorld4.y, sampleWorld4.z };

            Vector3 deltaFromGuideRoot = SubV(sampleWorldPos, blendedPos);
            Vector2 rootOffset = {
                dotV(deltaFromGuideRoot, normal),
                dotV(deltaFromGuideRoot, binormal)
            };

            Strands::ChildStrand& child = childStrandData[createdStrands];
            child.parentGuideIds[0] = parentIds[0];
            child.parentGuideIds[1] = parentIds[1];
            child.parentGuideIds[2] = parentIds[2];
            child.blendMode = (zoneGuideCount >= 3) ? 1u : 0u;

            child.weights[0] = parentWeights[0];
            child.weights[1] = parentWeights[1];
            child.weights[2] = parentWeights[2];
            child.lengthScale = std::clamp(sample.lengthMultiplier * (0.92f + uni01(rng) * 0.16f), 0.3f, 1.3f);

            child.offset = rootOffset;
            child.twistAngle = recipe.childTwistAngle;
            child.clumpForce = recipe.childClumpForce;

            /*child.seed = createdStrands;
            child.waveAmplitude = zoneSetting.waveAmplitude;
            child.waveFrequency = zoneSetting.waveFrequency;
            child.noise = recipe.childNoise;*/

            child.seed = 0;
            child.waveAmplitude = 0.0f;
            child.waveFrequency = 0.0f;
            child.noise = 0.0f;

            Strands::StrandInfo& sInfo = strandInfoData[createdStrands];
            sInfo.vertexStartIndex = currentStrandVertexOffset;
            sInfo.vertexCount = secChildVerts;
            sInfo.aabbStartIndex = currentSegmentOffset;

            if (segmentData) {
                for (uint32_t j = 0; j + 1 < secChildVerts; ++j) {
                    Strands::SegmentData& seg = segmentData[currentSegmentOffset + j];
                    seg.v0_Index = currentStrandVertexOffset + j;
                    seg.v1_Index = currentStrandVertexOffset + j + 1;
                }
            }

            currentStrandVertexOffset += secChildVerts;
            currentSegmentOffset += (secChildVerts - 1);
            maxUsedStrandVerts = (std::max)(maxUsedStrandVerts, secChildVerts);
            ++createdStrands;
            ++createdInZone;
        }
    }

    hairConfig->pointPerStrand = maxUsedStrandVerts;
    hairConfig->numStrands = static_cast<float>(createdStrands);

    hairSystem->RequestNotifyUpdate();
    hairSystem->MarkGuideTopologyDirty();
}

void HairAutoGenerator::BuildSingleGuideCurve(
    const ScalpVertex& rootPoint,
    const ScalpSegmentationConfig& scalpConfig,
    const HairStyleRecipe& recipe,
    const Matrix4x4& characterMatrix,
    uint32_t pointsPerGuide,
    std::vector<GuideCurve::ControllerPoint>& outPoints) const
{
    outPoints.clear();
    const uint32_t count = std::clamp(pointsPerGuide, 2u, 64u);
    outPoints.resize(count);

    const auto& zSet = recipe.zones[static_cast<size_t>(rootPoint.zoneId)];
    const float layerScale = (rootPoint.subLayer == HairSubLayer::Under) ? zSet.underLengthRatio : 1.0f;
    const float totalLength = (std::max)(0.015f, zSet.length * rootPoint.lengthMultiplier * layerScale);

    const Vector3 localRoot = rootPoint.position;
    const Vector3 localNormal = NormV(rootPoint.normal, { 0.0f, 1.0f, 0.0f });
    const Vector3 gravityDir = { 0.0f, -1.0f, 0.0f };

    // 頭頂部でも真上に反転しない安定した接線毛流れを作る
    Vector3 flowRaw = rootPoint.flowDirection;
    float dotUp = flowRaw.x * localNormal.x + flowRaw.y * localNormal.y + flowRaw.z * localNormal.z;
    if (dotUp > 0.7f || LenSqV(flowRaw) < 1e-6f) {
        // 頭頂部付近は前髪なら前、それ以外は後ろ方向へ逃がす
        flowRaw = (rootPoint.zoneId == HairZoneId::Bangs)
            ? Vector3{ 0.0f, -0.2f, 1.0f }
        : Vector3{ 0.0f, -0.2f, -1.0f };
    }
    const Vector3 baseFlow = NormV(flowRaw, gravityDir);

    // 分け目は前髪・トップ・顔まわり周辺だけに限定し、後ろ髪・襟足を割らない
    float partWeight = 0.0f;
    if (rootPoint.zoneId == HairZoneId::Bangs ||
        rootPoint.zoneId == HairZoneId::Top ||
        rootPoint.zoneId == HairZoneId::FaceFraming)
    {
        float partDeltaX = localRoot.x - recipe.partRatioX;
        float frontFade = std::clamp((localRoot.z + 0.04f) / 0.08f, 0.0f, 1.0f);
        partWeight = std::exp(-std::abs(partDeltaX) * 35.0f) * recipe.partStrength * frontFade;
        // 符号付き方向
        partWeight *= (partDeltaX >= 0.0f) ? 1.0f : -1.0f;
    }

    // --- 各スライダーを直感的な値へ正規化 ---
    // volume を「根本の立ち上がり (0.0 〜 1.0)」として扱う（負値でも頭内に刺さらないようクランプ）
    // ※ CreatePresetBob の 0.012〜0.028 でも効くよう仮スケール。UI側を 0〜1 に揃えたら * 25.0f を外す
    const float rootLift = std::clamp(zSet.volume * 25.0f, 0.0f, 1.0f);
    // forwardSweep: + で前方向、- で後ろ方向
    const float sweep = std::clamp(zSet.forwardSweep, -1.0f, 1.0f);
    // curlStrength: + で内巻き、- で外ハネ（既存 HairAutoGenerator.h の定義に準拠）
    const float curl = std::clamp(zSet.curlStrength, -0.6f, 0.6f);

    const Vector3 sweepDir = { 0.0f, 0.0f, sweep * 0.70f };
    const Vector3 partDir = { partWeight * 0.55f, 0.0f, 0.0f };

    const float minHeadRadius = scalpConfig.headRadius + 0.004f;

    // ------------------------------------------------------------
    //  Hermite 制御点（名前付き 2〜3点）の構築
    // ------------------------------------------------------------
    GuideHermiteControl ctrl{};
    ctrl.useMidPoint = (totalLength >= 0.14f); // 短い前髪・襟足は2点でシンプルに
    ctrl.rootPos = localRoot;

    // 1. 根元の立ち上がり方向（法線は rootLift 分だけ、残りは接線毛流れへ）
    Vector3 rootUnitDir = NormV(
        AddV(
            AddV(MulV(localNormal, 0.12f + rootLift * 0.85f), MulV(baseFlow, 1.0f - rootLift * 0.4f)),
            AddV(MulV(sweepDir, 0.5f), partDir)
        ),
        baseFlow
    );

    if (ctrl.useMidPoint) {
        const float firstLen = totalLength * 0.48f;
        const float secondLen = totalLength * 0.52f;

        // 2. 中間点（P1）：根元から持ち上げて頭表面の外側に置く
        Vector3 midDir = NormV(
            AddV(
                AddV(MulV(baseFlow, 0.70f), MulV(gravityDir, 0.45f * recipe.gravityInfluence)),
                AddV(MulV(localNormal, 0.08f + rootLift * 0.25f), AddV(sweepDir, MulV(partDir, 0.6f)))
            ),
            gravityDir
        );
        ctrl.midPos = AddV(ctrl.rootPos, MulV(midDir, firstLen));
        ctrl.midPos = PushOutFromHeadSphere(ctrl.midPos, scalpConfig.headCenter, minHeadRadius + rootLift * 0.012f);

        // 3. 毛先点（P2）：中間点から重力＋前後流し＋カールへ伸ばす
        Vector3 toHeadCenter = SubV(scalpConfig.headCenter, ctrl.midPos);
        toHeadCenter.y = 0.0f;
        Vector3 inwardDir = NormV(toHeadCenter, MulV(localNormal, -1.0f));

        Vector3 tipStepDir = NormV(
            AddV(
                AddV(MulV(gravityDir, 0.85f), MulV(sweepDir, 0.55f)),
                MulV(inwardDir, curl * 0.65f)
            ),
            gravityDir
        );
        ctrl.tipPos = AddV(ctrl.midPos, MulV(tipStepDir, secondLen));
        ctrl.tipPos = PushOutFromHeadSphere(ctrl.tipPos, scalpConfig.headCenter, minHeadRadius);

        // 接線（ハンドル）の長さは区間長の 0.75〜0.90 倍に抑えてループ・折れを防止
        const float d01 = LenV(SubV(ctrl.midPos, ctrl.rootPos));
        const float d12 = LenV(SubV(ctrl.tipPos, ctrl.midPos));

        Vector3 chordFlow = NormV(SubV(ctrl.tipPos, ctrl.rootPos), gravityDir);
        Vector3 tipUnitDir = NormV(AddV(gravityDir, MulV(inwardDir, curl * 1.45f)), gravityDir);

        ctrl.rootLiftDir = MulV(rootUnitDir, d01 * 0.80f);
        ctrl.midFlowDir = MulV(chordFlow, (d01 + d12) * 0.45f);
        ctrl.tipCurlDir = MulV(tipUnitDir, d12 * 0.85f);
    }
    else {
        // 2点構成（前髪・ショート・襟足）
        Vector3 toHeadCenter = SubV(scalpConfig.headCenter, localRoot);
        toHeadCenter.y = 0.0f;
        Vector3 inwardDir = NormV(toHeadCenter, MulV(localNormal, -1.0f));

        Vector3 tipDir = NormV(
            AddV(
                AddV(MulV(baseFlow, 0.60f), MulV(gravityDir, 0.60f * recipe.gravityInfluence)),
                AddV(AddV(sweepDir, MulV(partDir, 0.8f)), MulV(inwardDir, curl * 0.55f))
            ),
            gravityDir
        );
        ctrl.tipPos = AddV(ctrl.rootPos, MulV(tipDir, totalLength));
        ctrl.tipPos = PushOutFromHeadSphere(ctrl.tipPos, scalpConfig.headCenter, minHeadRadius);

        const float d01 = LenV(SubV(ctrl.tipPos, ctrl.rootPos));
        Vector3 tipUnitDir = NormV(AddV(gravityDir, MulV(inwardDir, curl * 1.35f)), gravityDir);

        ctrl.rootLiftDir = MulV(rootUnitDir, d01 * 0.80f);
        ctrl.tipCurlDir = MulV(tipUnitDir, d01 * 0.80f);
    }

    // ------------------------------------------------------------
    //  等間隔リサンプリング → ControllerPoint へ書き込み
    // ------------------------------------------------------------
    std::vector<Vector3> sampledLocal;
    SampleHermiteUniform(ctrl, scalpConfig.headCenter, minHeadRadius, count, sampledLocal);

    for (uint32_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(count - 1);
        const Vector3& localPos = sampledLocal[i];

        Vector4 local4 = { localPos.x, localPos.y, localPos.z, 1.0f };
        Vector4 world4 = Matrix4x4::Transform(characterMatrix, local4);
        Vector3 worldPos = (std::abs(world4.w) > 1e-6f)
            ? Vector3{ world4.x / world4.w, world4.y / world4.w, world4.z / world4.w }
        : Vector3{ world4.x, world4.y, world4.z };

        GuideCurve::ControllerPoint pt{};
        pt.homePosition = localPos;
        pt.position = worldPos;
        pt.velocity = { 0.0f, 0.0f, 0.0f };
        pt.radius = zSet.rootRadius * (1.0f - t) + zSet.tipRadius * t;
        pt.color = {
            recipe.rootColor.x * (1.0f - t) + recipe.tipColor.x * t,
            recipe.rootColor.y * (1.0f - t) + recipe.tipColor.y * t,
            recipe.rootColor.z * (1.0f - t) + recipe.tipColor.z * t
        };
        pt.physicsWeight = (i == 0) ? 0.0f : std::clamp(0.15f + 0.85f * std::pow(t, 0.85f), 0.0f, 1.0f);
        pt.nextToLength = (i + 1 < count) ? LenV(SubV(sampledLocal[i + 1], localPos)) : 0.0f;

        outPoints[i] = pt;
    }
}

void HairAutoGenerator::FindNearest3Guides(
    const Vector3& rootPos,
    HairZoneId zoneId,
    const std::vector<GeneratedGuideRoot>& guideRoots,
    uint32_t outIndices[3],
    float outWeights[3]) const {

    struct Candidate {
        uint32_t index = 0;
        float distSq = (std::numeric_limits<float>::max)();
        bool valid = false;
    };
    Candidate best[3];

    for (const auto& g : guideRoots) {
        // 同一セクション以外のガイドは完全に除外（異セクション混在を防止）
        if (g.scalpPoint.zoneId != zoneId) {
            continue;
        }

        float dSq = LenSqV(SubV(g.scalpPoint.position, rootPos));
        if (dSq < best[0].distSq) {
            best[2] = best[1];
            best[1] = best[0];
            best[0] = { g.guideIndex, dSq, true };
        }
        else if (dSq < best[1].distSq) {
            best[2] = best[1];
            best[1] = { g.guideIndex, dSq, true };
        }
        else if (dSq < best[2].distSq) {
            best[2] = { g.guideIndex, dSq, true };
        }
    }

    // 同セクションのガイドが1本もない場合の安全フォールバック
    if (!best[0].valid) {
        float minAnyDistSq = (std::numeric_limits<float>::max)();
        uint32_t fallbackIdx = 0;
        for (const auto& g : guideRoots) {
            float dSq = LenSqV(SubV(g.scalpPoint.position, rootPos));
            if (dSq < minAnyDistSq) {
                minAnyDistSq = dSq;
                fallbackIdx = g.guideIndex;
            }
        }
        outIndices[0] = fallbackIdx; outWeights[0] = 1.0f;
        outIndices[1] = fallbackIdx; outWeights[1] = 0.0f;
        outIndices[2] = fallbackIdx; outWeights[2] = 0.0f;
        return;
    }

    float wSum = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (best[i].valid) {
            outIndices[i] = best[i].index;
            float invDist = 1.0f / (std::sqrt(best[i].distSq) + 1e-4f);
            outWeights[i] = invDist * invDist;
            wSum += outWeights[i];
        }
        else {
            // 見つかった同セクションのガイド（1〜2本）だけで完結させる
            outIndices[i] = best[0].index;
            outWeights[i] = 0.0f;
        }
    }

    if (wSum > 1e-6f) {
        for (int i = 0; i < 3; ++i) {
            outWeights[i] /= wSum;
        }
    }
}