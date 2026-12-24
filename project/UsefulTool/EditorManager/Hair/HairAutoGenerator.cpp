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
    float DotV(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    Vector3 CrossV(const Vector3& a, const Vector3& b) {
        return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    }
    float LenSqV(const Vector3& v) { return DotV(v, v); }
    float LenV(const Vector3& v) { return std::sqrt(LenSqV(v)); }

    Vector3 NormV(const Vector3& v, const Vector3& fallback = { 0.0f, -1.0f, 0.0f }) {
        float lSq = LenSqV(v);
        if (lSq < 1e-8f) return fallback;
        return MulV(v, 1.0f / std::sqrt(lSq));
    }

    Vector3 LerpV(const Vector3& a, const Vector3& b, float t) {
        return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
    }

    Vector3 PushOutFromHeadSphere(const Vector3& pos, const Vector3& headCenter, float minRadius) {
        Vector3 rel = SubV(pos, headCenter);
        float dist = LenV(rel);
        if (dist < minRadius && dist > 1e-5f) {
            return AddV(headCenter, MulV(rel, minRadius / dist));
        }
        return pos;
    }

    struct LocalBasis {
        Vector3 S; // 横 (Right/Left tangent)
        Vector3 N; // 法線外向き (Outward)
        Vector3 F; // 毛流れ (Flow)
    };

    LocalBasis BuildScalpBasis(const ScalpVertex& rootPoint) {
        const Vector3 N = NormV(rootPoint.normal, { 0.0f, 1.0f, 0.0f });
        Vector3 fProj = SubV(rootPoint.flowDirection, MulV(N, DotV(rootPoint.flowDirection, N)));
        if (LenSqV(fProj) < 1e-6f) {
            Vector3 fb = (rootPoint.zoneId == HairZoneId::Bangs)
                ? Vector3{ 0.0f, -0.2f, 1.0f }
            : Vector3{ 0.0f, -0.2f, -1.0f };
            fProj = SubV(fb, MulV(N, DotV(fb, N)));
            if (LenSqV(fProj) < 1e-6f) {
                Vector3 fb2 = { 1.0f, 0.0f, 0.0f };
                fProj = SubV(fb2, MulV(N, DotV(fb2, N)));
            }
        }
        const Vector3 F = NormV(fProj, { 0.0f, -1.0f, 0.0f });
        const Vector3 S = NormV(CrossV(N, F), { 1.0f, 0.0f, 0.0f });
        return { S, N, F };
    }

    Vector3 ExpandDir(const LocalBasis& b, const Vector3& local) {
        return AddV(AddV(MulV(b.S, local.x), MulV(b.N, local.y)), MulV(b.F, local.z));
    }

    // Hermite 区間評価 (broken handle 対応: seg0 終端 = t0End, seg1 始端 = t1Start)
    struct GuideHermiteControl {
        bool    useMidPoint = true;
        Vector3 rootPos{};
        Vector3 midPos{};
        Vector3 tipPos{};
        Vector3 rootOutDir{};
        Vector3 midInDir{};
        Vector3 midOutDir{};
        Vector3 tipInDir{};
    };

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

    void SampleHermiteUniform(
        const GuideHermiteControl& ctrl,
        const Vector3& headCenter,
        float minHeadRadius,
        uint32_t outCount,
        std::vector<Vector3>& outPositions)
    {
        constexpr int kDensePerSegment = 16;
        const int segCount = ctrl.useMidPoint ? 2 : 1;

        std::vector<Vector3> densePts;
        std::vector<float> arcLen;
        densePts.reserve(segCount * kDensePerSegment + 1);
        arcLen.reserve(segCount * kDensePerSegment + 1);

        for (int s = 0; s < segCount; ++s) {
            const Vector3& p0 = (s == 0) ? ctrl.rootPos : ctrl.midPos;
            const Vector3& t0 = (s == 0) ? ctrl.rootOutDir : ctrl.midOutDir;
            const Vector3& p1 = (!ctrl.useMidPoint || s == 1) ? ctrl.tipPos : ctrl.midPos;
            const Vector3& t1 = (!ctrl.useMidPoint || s == 1) ? ctrl.tipInDir : ctrl.midInDir;

            const int startStep = (s == 0) ? 0 : 1;
            for (int k = startStep; k <= kDensePerSegment; ++k) {
                float u = static_cast<float>(k) / static_cast<float>(kDensePerSegment);
                Vector3 pt = EvalCubicHermite(p0, t0, p1, t1, u);
                if (!(s == 0 && k == 0)) {
                    pt = PushOutFromHeadSphere(pt, headCenter, minHeadRadius);
                }
                arcLen.push_back(densePts.empty() ? 0.0f : (arcLen.back() + LenV(SubV(pt, densePts.back()))));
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
            while (cursor + 1 < arcLen.size() && arcLen[cursor + 1] < targetDist) ++cursor;
            if (cursor + 1 >= arcLen.size()) {
                outPositions[i] = densePts.back();
                continue;
            }
            float span = arcLen[cursor + 1] - arcLen[cursor];
            float alpha = (span > 1e-6f) ? ((targetDist - arcLen[cursor]) / span) : 0.0f;
            outPositions[i] = LerpV(densePts[cursor], densePts[cursor + 1], alpha);
        }
    }

    ZoneStyleSetting MakeZone(
        float length, float underRatio, float density,
        float rootRad, float tipRad, float waveAmp, float waveFreq,
        float rootLift, float midOutward, float tipOutward, float tipCurl, float headSweepZ)
    {
        ZoneStyleSetting z{};
        z.enabled = true;
        z.length = length;
        z.underLengthRatio = underRatio;
        z.densityScale = density;
        z.rootRadius = rootRad;
        z.tipRadius = tipRad;
        z.waveAmplitude = waveAmp;
        z.waveFrequency = waveFreq;
        z.hermite.rootOut = { 0.0f, rootLift, 0.70f };
        z.hermite.midPos = { 0.0f, midOutward, 0.48f };
        z.hermite.midIn = { 0.0f, 0.0f, 0.80f };
        z.hermite.midOut = { 0.0f, 0.0f, 0.80f };
        z.hermite.tipPos = { 0.0f, tipOutward, 0.98f };
        // 正の tipCurl = 内巻き（-N 向きへ入る）
        z.hermite.tipIn = { 0.0f, -tipCurl, 0.80f };
        z.hermite.headSweepZ = headSweepZ;
        return z;
    }
}

// ============================================================================
//  ZoneHermiteTemplate <-> MathUtils::Spline::Node<Vector3> 変換
// ============================================================================
std::vector<MathUtils::Spline::Node<Vector3>> ZoneHermiteTemplate::ToSplineNodes() const {
    using Node = MathUtils::Spline::Node<Vector3>;
    std::vector<Node> out;

    Node n0({ 0.0f, 0.0f, 0.0f });
    n0.position = { 0.0f, 0.0f, 0.0f };
    n0.tangentIn = { 0.0f, 0.0f, 0.0f };
    n0.tangentOut = rootOut;
    out.push_back(n0);

    if (pointMode != HermitePointMode::TwoPoint) {
        Node n1(midPos);
        n1.position = midPos;
        n1.tangentIn = SubV(midPos, midIn);
        n1.tangentOut = AddV(midPos, breakMidHandles ? midOut : midIn);
        out.push_back(n1);
    }

    Node n2(tipPos);
    n2.position = tipPos;
    n2.tangentIn = SubV(tipPos, tipIn);
    n2.tangentOut = tipPos;
    out.push_back(n2);
    return out;
}

void ZoneHermiteTemplate::FromSplineNodes(const std::vector<MathUtils::Spline::Node<Vector3>>& nodes) {
    if (nodes.size() < 2) return;
    const Vector3 origin = nodes.front().position;
    rootOut = SubV(nodes.front().tangentOut, origin);

    if (nodes.size() >= 3) {
        pointMode = HermitePointMode::ThreePoint;
        const auto& m = nodes[1];
        midPos = SubV(m.position, origin);
        midIn = SubV(m.position, m.tangentIn);
        midOut = SubV(m.tangentOut, m.position);
        breakMidHandles = (LenSqV(SubV(midIn, midOut)) > 1e-6f);
    }
    else {
        pointMode = HermitePointMode::TwoPoint;
    }

    const auto& tip = nodes.back();
    tipPos = SubV(tip.position, origin);
    tipIn = SubV(tip.position, tip.tangentIn);
}

// ============================================================================
//  プリセット群
// ============================================================================
HairStyleRecipe HairStyleRecipe::CreatePresetBob() {
    HairStyleRecipe r{};
    r.partRatioX = 0.015f;
    r.partStrength = 0.40f;
    r.gravityInfluence = 0.20f;
    r.targetGuideCount = 64;
    r.targetChildStrandCount = 3000;
    r.childVertexCount = 32;
    r.childClumpForce = 0.35f;
    r.childTwistAngle = 0.0f;
    r.childNoise = 0.015f;

    r.zones[0] = MakeZone(0.11f, 0.90f, 1.0f, 0.013f, 0.002f, 0.002f, 4.0f, 0.30f, 0.08f, 0.04f, 0.45f, 0.08f);
    r.zones[1] = MakeZone(0.17f, 0.85f, 1.0f, 0.013f, 0.002f, 0.003f, 4.0f, 0.25f, 0.08f, 0.02f, 0.50f, 0.20f);
    r.zones[2] = MakeZone(0.19f, 0.88f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f, 0.40f, 0.14f, 0.02f, 0.55f, 0.08f);
    r.zones[3] = MakeZone(0.19f, 0.88f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f, 0.40f, 0.14f, 0.02f, 0.55f, 0.08f);
    r.zones[4] = MakeZone(0.24f, 0.95f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f, 0.55f, 0.18f, 0.05f, 0.40f, 0.00f);
    r.zones[5] = MakeZone(0.20f, 0.82f, 1.0f, 0.014f, 0.002f, 0.003f, 4.0f, 0.45f, 0.16f, 0.02f, 0.55f, -0.05f);
    r.zones[6] = MakeZone(0.11f, 0.75f, 0.9f, 0.012f, 0.002f, 0.002f, 4.0f, 0.12f, 0.04f, 0.02f, 0.60f, 0.10f);
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetLong() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.12f;
    r.zones[1].length = 0.28f;
    r.zones[2].length = 0.42f; r.zones[2].hermite.tipIn.y = -0.20f;
    r.zones[3].length = 0.42f; r.zones[3].hermite.tipIn.y = -0.20f;
    r.zones[4].length = 0.48f; r.zones[4].hermite.tipIn.y = -0.15f;
    r.zones[5].length = 0.46f; r.zones[5].hermite.tipIn.y = -0.20f;
    r.zones[6].length = 0.36f; r.zones[6].hermite.tipIn.y = -0.25f;
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetShortWolf() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.10f;
    r.zones[1].length = 0.16f; r.zones[1].hermite.headSweepZ = 0.28f;
    r.zones[2].length = 0.15f; r.zones[2].underLengthRatio = 0.55f;
    r.zones[3].length = 0.15f; r.zones[3].underLengthRatio = 0.55f;
    r.zones[4].length = 0.17f; r.zones[4].hermite.rootOut.y = 0.70f;
    r.zones[5].length = 0.19f; r.zones[5].underLengthRatio = 0.90f;
    r.zones[6].length = 0.22f; r.zones[6].hermite.tipIn.y = 0.55f; // 外ハネ
    return r;
}

HairStyleRecipe HairStyleRecipe::CreatePresetTwinTail() {
    HairStyleRecipe r = CreatePresetBob();
    r.zones[0].length = 0.11f;
    r.zones[1].length = 0.20f;
    r.zones[2].length = 0.35f;
    r.zones[3].length = 0.35f;
    r.zones[4].length = 0.38f;
    r.zones[5].length = 0.36f;
    r.zones[6].length = 0.12f;

    r.tiePoints[0] = { true, {  0.105f, 0.13f, -0.04f }, 0.90f, 0.32f, 0.035f, HairSideFlag::Left };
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

// ============================================================================
//  1本のガイドカーブ生成（正規化 Hermite テンプレート → ローカル基底へそのまま展開）
// ============================================================================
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
    const auto& h = zSet.hermite;
    const float layerScale = (rootPoint.subLayer == HairSubLayer::Under) ? zSet.underLengthRatio : 1.0f;
    const float totalLength = (std::max)(0.015f, zSet.length * rootPoint.lengthMultiplier * layerScale);

    const LocalBasis basis = BuildScalpBasis(rootPoint);
    const Vector3 gravityDir = { 0.0f, -1.0f, 0.0f };
    const Vector3 headForward = { 0.0f, 0.0f, 1.0f };
    const float minHeadRadius = scalpConfig.headRadius + 0.004f;

    // 分け目（前髪・トップ・顔まわりのみ）
    Vector3 partBias = { 0.0f, 0.0f, 0.0f };
    if (rootPoint.zoneId == HairZoneId::Bangs ||
        rootPoint.zoneId == HairZoneId::Top ||
        rootPoint.zoneId == HairZoneId::FaceFraming)
    {
        float dx = rootPoint.position.x - recipe.partRatioX;
        float frontFade = std::clamp((rootPoint.position.z + 0.04f) / 0.08f, 0.0f, 1.0f);
        float w = std::exp(-std::abs(dx) * 35.0f) * recipe.partStrength * frontFade;
        partBias.x = ((dx >= 0.0f) ? 1.0f : -1.0f) * w * 0.50f * totalLength;
    }

    const float sweepDist = std::clamp(h.headSweepZ, -1.0f, 1.0f) * totalLength;
    const float gravDist = recipe.gravityInfluence * totalLength;

    GuideHermiteControl ctrl{};
    if (h.pointMode == HermitePointMode::TwoPoint)        ctrl.useMidPoint = false;
    else if (h.pointMode == HermitePointMode::ThreePoint) ctrl.useMidPoint = true;
    else                                                  ctrl.useMidPoint = (totalLength >= 0.14f);
    ctrl.rootPos = rootPoint.position;

    // 結い上げポイント（ツインテール／ポニーテール）
    const HairTiePoint* matchedTie = nullptr;
    if (rootPoint.zoneId != HairZoneId::Bangs && rootPoint.zoneId != HairZoneId::FaceFraming) {
        for (int t = 0; t < 2; ++t) {
            if (!recipe.tiePoints[t].active) continue;
            if (recipe.tiePoints[t].targetSide == HairSideFlag::Center ||
                recipe.tiePoints[t].targetSide == rootPoint.side) {
                matchedTie = &recipe.tiePoints[t];
                break;
            }
        }
    }

    if (matchedTie) {
        ctrl.useMidPoint = true;
        Vector3 naturalMid = AddV(ctrl.rootPos, MulV(ExpandDir(basis, h.midPos), totalLength));
        ctrl.midPos = LerpV(naturalMid, matchedTie->localPosition, std::clamp(matchedTie->pullStrength, 0.0f, 1.0f));
        ctrl.midPos = PushOutFromHeadSphere(ctrl.midPos, scalpConfig.headCenter, minHeadRadius);

        Vector3 outH = SubV(ctrl.midPos, scalpConfig.headCenter);
        outH.y = 0.0f;
        outH = NormV(outH, basis.N);
        Vector3 tailDir = NormV(AddV(MulV(gravityDir, 0.90f), MulV(outH, 0.15f + matchedTie->tailSpread * 3.0f)), gravityDir);
        ctrl.tipPos = AddV(ctrl.midPos, MulV(tailDir, matchedTie->tailDropLength));

        const float d01 = LenV(SubV(ctrl.midPos, ctrl.rootPos));
        const float d12 = LenV(SubV(ctrl.tipPos, ctrl.midPos));
        Vector3 toTieDir = NormV(SubV(ctrl.midPos, ctrl.rootPos), basis.F);
        Vector3 midTangent = NormV(AddV(toTieDir, tailDir), gravityDir);

        ctrl.rootOutDir = MulV(NormV(AddV(ExpandDir(basis, h.rootOut), toTieDir), toTieDir), d01 * 0.80f);
        ctrl.midInDir = MulV(midTangent, d01 * 0.70f);
        ctrl.midOutDir = MulV(midTangent, d12 * 0.70f);
        ctrl.tipInDir = MulV(ExpandDir(basis, h.tipIn), d12);
    }
    else if (ctrl.useMidPoint) {
        // 3点テンプレートをそのまま (S, N, F) 基底で展開
        const float midT = std::clamp(h.midPos.z, 0.05f, 0.95f);
        ctrl.midPos = AddV(ctrl.rootPos, MulV(ExpandDir(basis, h.midPos), totalLength));
        ctrl.midPos = AddV(ctrl.midPos, AddV(MulV(headForward, sweepDist * midT), MulV(gravityDir, gravDist * midT * midT)));
        ctrl.midPos = AddV(ctrl.midPos, MulV(partBias, 0.6f));
        ctrl.midPos = PushOutFromHeadSphere(ctrl.midPos, scalpConfig.headCenter, minHeadRadius);

        ctrl.tipPos = AddV(ctrl.rootPos, MulV(ExpandDir(basis, h.tipPos), totalLength));
        ctrl.tipPos = AddV(ctrl.tipPos, AddV(MulV(headForward, sweepDist), MulV(gravityDir, gravDist)));
        ctrl.tipPos = AddV(ctrl.tipPos, partBias);
        ctrl.tipPos = PushOutFromHeadSphere(ctrl.tipPos, scalpConfig.headCenter, minHeadRadius);

        const float d01 = LenV(SubV(ctrl.midPos, ctrl.rootPos));
        const float d12 = LenV(SubV(ctrl.tipPos, ctrl.midPos));
        const Vector3& mOut = h.breakMidHandles ? h.midOut : h.midIn;

        ctrl.rootOutDir = MulV(ExpandDir(basis, h.rootOut), d01);
        ctrl.midInDir = MulV(ExpandDir(basis, h.midIn), d01);
        ctrl.midOutDir = MulV(ExpandDir(basis, mOut), d12);
        ctrl.tipInDir = MulV(ExpandDir(basis, h.tipIn), d12);
    }
    else {
        // 2点テンプレート展開（P0 -> P2）
        ctrl.tipPos = AddV(ctrl.rootPos, MulV(ExpandDir(basis, h.tipPos), totalLength));
        ctrl.tipPos = AddV(ctrl.tipPos, AddV(MulV(headForward, sweepDist), MulV(gravityDir, gravDist)));
        ctrl.tipPos = AddV(ctrl.tipPos, partBias);
        ctrl.tipPos = PushOutFromHeadSphere(ctrl.tipPos, scalpConfig.headCenter, minHeadRadius);

        const float d01 = LenV(SubV(ctrl.tipPos, ctrl.rootPos));
        ctrl.rootOutDir = MulV(ExpandDir(basis, h.rootOut), d01);
        ctrl.tipInDir = MulV(ExpandDir(basis, h.tipIn), d01);
    }

    std::vector<Vector3> sampledLocal;
    SampleHermiteUniform(ctrl, scalpConfig.headCenter, minHeadRadius, count, sampledLocal);

    for (uint32_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(count - 1);
        const Vector3& localPos = sampledLocal[i];

        Vector4 w4 = Matrix4x4::Transform(characterMatrix, { localPos.x, localPos.y, localPos.z, 1.0f });
        Vector3 worldPos = (std::abs(w4.w) > 1e-6f)
            ? Vector3{ w4.x / w4.w, w4.y / w4.w, w4.z / w4.w }
        : Vector3{ w4.x, w4.y, w4.z };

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