#pragma once
#include "Hair/ScalpMesh.h"
#include "Hair/IHair.h"
#include <array>
#include <vector>
#include <cstdint>
#include <json.hpp>
import Hermite;

// ============================================================================
//  1. 1本の正規化 Hermite カーブテンプレート（長さ 1.0 基準）
//     座標軸: x = S (横 / Lateral), y = N (法線・立ち上がり / Outward), z = F (毛流れ / Flow)
//     接線ベクトルは評価時に区間長(d01, d12)を掛けるため、位置を動かしても破綻・ループしない
// ============================================================================
enum class HermitePointMode : uint8_t {
    Auto = 0,       // 長さ 0.14m 以上で 3点、未満で 2点
    TwoPoint = 1,   // P0 -> P2 のみ（前髪・ショート向け）
    ThreePoint = 2  // P0 -> P1 -> P2（中間膨らみ・S字向け）
};

struct ZoneHermiteTemplate {
    HermitePointMode pointMode = HermitePointMode::Auto;
    bool breakMidHandles = false; // false: 中間で C1 連続 / true: midIn と midOut を独立

    // P0: 根元（常に {0, 0, 0} に固定） / T0: 根元から出る接線
    Vector3 rootOut{ 0.0f, 0.35f, 0.70f };

    // P1: 中間点（3点時のみ使用） / T1: 中間を通る接線
    Vector3 midPos{ 0.0f, 0.10f, 0.48f };
    Vector3 midIn{ 0.0f, 0.00f, 0.80f };
    Vector3 midOut{ 0.0f, 0.00f, 0.80f };

    // P2: 毛先位置 / T2: 毛先に入る接線（tipIn.y < 0 で内巻き、> 0 で外ハネ）
    Vector3 tipPos{ 0.0f, 0.02f, 0.98f };
    Vector3 tipIn{ 0.0f, -0.45f, 0.80f };

    // Head 空間の前後流し（全頭統一で +Z 前 / -Z 後）
    float headSweepZ = 0.0f; // -1.0 ~ 1.0

    // 既存 HermiteEditor (MathUtils::Spline::Node<Vector3>) との相互変換
    // ※ HermiteEditor.cpp のハンドル描画仕様に合わせ tangentIn/Out を「端点座標」として変換
    std::vector<MathUtils::Spline::Node<Vector3>> ToSplineNodes() const;
    void FromSplineNodes(const std::vector<MathUtils::Spline::Node<Vector3>>& nodes);
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    ZoneHermiteTemplate,
    pointMode, breakMidHandles,
    rootOut, midPos, midIn, midOut, tipPos, tipIn, headSweepZ
)

// ============================================================================
//  2. ブロック（ID 0〜6）ごとの個別カット・スタイリング設定
// ============================================================================
struct ZoneStyleSetting {
    bool enabled = true;            // false にするとそのブロックから生やさない
    float length = 0.18f;           // 基本の長さ（m）
    float underLengthRatio = 0.85f; // Under層の長さ比率
    float densityScale = 1.0f;      // このブロックの密度倍率
    float rootRadius = 0.0002f;     // ガイド根元の太さ
    float tipRadius = 0.0001f;      // ガイド毛先の太さ
    float waveAmplitude = 0.003f;   // 子ストランドのうねり強さ
    float waveFrequency = 4.0f;     // 子ストランドのうねり細かさ
    uint32_t guideVertexCount = 16;
    uint32_t childVertexCount = 64;
    uint32_t guideCount = 30;
    uint32_t childStrandCount = 2000;

    ZoneHermiteTemplate hermite{};  // ← 形状制御はこれに一本化
};

// ============================================================================
//  3. 仮想結い上げポイント（ポニーテール・ツインテール用）
// ============================================================================
struct HairTiePoint {
    bool active = false;
    Vector3 localPosition = { 0.0f, 0.10f, -0.13f };
    float pullStrength = 0.85f;
    float tailDropLength = 0.25f;
    float tailSpread = 0.03f;
    HairSideFlag targetSide = HairSideFlag::Center;
};

// ============================================================================
//  4. 髪型全体のスタイリングレシピ
// ============================================================================
struct HairStyleRecipe {
    std::array<ZoneStyleSetting, static_cast<size_t>(HairZoneId::Count)> zones{};

    float partRatioX = 0.0f;
    float partStrength = 0.45f;
    float gravityInfluence = 0.20f; // Hermite主導のため控えめに

    Vector3 rootColor = { 0.12f, 0.08f, 0.06f };
    Vector3 tipColor = { 0.42f, 0.28f, 0.20f };

    uint32_t targetGuideCount = 64;
    uint32_t guideVertexCount = 16;
    float minGuideDistance = 0.018f;
    uint32_t targetChildStrandCount = 3000;
    uint32_t childVertexCount = 32;
    float childClumpForce = 0.35f;
    float childTwistAngle = 0.0f;
    float childNoise = 0.02f;

    HairTiePoint tiePoints[2]{};

    static HairStyleRecipe CreatePresetBob();
    static HairStyleRecipe CreatePresetLong();
    static HairStyleRecipe CreatePresetShortWolf();
    static HairStyleRecipe CreatePresetTwinTail();
};

// ============================================================================
//  5. 自動発毛ジェネレーター
// ============================================================================
class HairAutoGenerator {
public:
    HairAutoGenerator() = default;
    ~HairAutoGenerator() = default;

    void GenerateAll(
        Hair* hairSystem,
        const ScalpMesh& scalp,
        const HairStyleRecipe& recipe,
        uint32_t randomSeed = 12345
    );

private:
    struct GeneratedGuideRoot {
        uint32_t guideIndex = 0;
        ScalpVertex scalpPoint{};
    };

    void BuildSingleGuideCurve(
        const ScalpVertex& rootInfo,
        const ScalpSegmentationConfig& scalpConfig,
        const HairStyleRecipe& recipe,
        const Matrix4x4& characterMatrix,
        uint32_t pointPerGuide,
        std::vector<GuideCurve::ControllerPoint>& outPoints
    ) const;

    void FindNearest3Guides(
        const Vector3& rootPos,
        HairZoneId zoneId,
        const std::vector<GeneratedGuideRoot>& guideRoots,
        uint32_t outIndices[3],
        float outWeights[3]
    ) const;
};