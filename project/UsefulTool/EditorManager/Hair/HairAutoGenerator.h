#pragma once
#include "Hair/ScalpMesh.h"
#include "Hair/IHair.h"
#include <array>
#include <vector>
#include <cstdint>

// ============================================================================
//  ブロック（ID 0〜6）ごとの個別カット・スタイリング設定
// ============================================================================
struct ZoneStyleSetting {
    bool enabled = true;            // false にするとそのブロックから生やさない（ツーブロック刈り上げ等）
    float length = 0.18f;           // 基本の長さ（m）
    float underLengthRatio = 0.85f; // Under層（ハチ下・後頭部下）の長さ比率（段差・グラデーション制御）
    float volume = 0.0f;          // 立ち上がり・膨らみ量（m）
    float curlStrength = 0.15f;     // 毛先カール強度（正: 内巻き / 負: 外ハネ）
    float forwardSweep = 0.0f;      // 前後への引き出し（正: 前方へ流す / 負: 後方へ流す、耳かけ等）
    float densityScale = 1.0f;      // このブロックの密度倍率（前髪シースルー調整など）
    float rootRadius = 0.0002f;      // ガイド根元の太さ
    float tipRadius = 0.0001f;       // ガイド毛先の太さ
    float waveAmplitude = 0.003f;   // 子ストランドのうねり強さ
    float waveFrequency = 4.0f;     // 子ストランドのうねり細かさ
    uint32_t guideVertexCount = 16;
    uint32_t childVertexCount = 64;
    uint32_t guideCount = 30;       // ガイドの本数
    uint32_t childStrandCount = 2000;// 子髪の本数
};

// ============================================================================
//  2. 仮想結い上げポイント（ポニーテール・ツインテール・お団子用）
// ============================================================================
struct HairTiePoint {
    bool active = false;
    Vector3 localPosition = { 0.0f, 0.10f, -0.13f }; // 結び目のローカル座標
    float pullStrength = 0.85f;                      // 結び目への収束強度 (0.0~1.0)
    float tailDropLength = 0.25f;                    // 結び目から垂れ下がる長さ
    float tailSpread = 0.03f;                        // 結び目以降の毛先の広がり
    HairSideFlag targetSide = HairSideFlag::Center;  // Center: 全頭, Left/Right: ツインテール用
};

// ============================================================================
//  3. 髪型全体のスタイリングレシピ（保存・プリセット切り替え対応）
// ============================================================================
struct HairStyleRecipe {
    std::array<ZoneStyleSetting, static_cast<size_t>(HairZoneId::Count)> zones{};

    // 全体共通パラメータ
    float partRatioX = 0.0f;          // 分け目X座標（0.0: センター分け, +0.03: 左分け, -0.03: 右分け）
    float partStrength = 0.45f;       // 分け目の左右への割り開き強さ
    float gravityInfluence = 0.75f;   // 重力による垂れ下がり係数

    // 髪色グラデーション
    Vector3 rootColor = { 0.12f, 0.08f, 0.06f };
    Vector3 tipColor = { 0.42f, 0.28f, 0.20f };

    // 自動生成本数・頂点数設定
    uint32_t targetGuideCount = 64;         // 自動生成するガイド本数
    uint32_t guideVertexCount = 16;         // ガイド1本あたりの頂点数
    float minGuideDistance = 0.018f;        // ガイド同士の最小間隔（ポアソンディスク距離）
    uint32_t targetChildStrandCount = 3000; // 自動生成する子ストランド総数
    uint32_t childVertexCount = 32;         // 子ストランド1本あたりの頂点数
    float childClumpForce = 0.35f;          // 束感の強さ (clumpForce)
    float childTwistAngle = 0.0f;           // ねじれの大きさ (twistAngle, ラジアン)
    float childNoise = 0.02f;               // アホ毛・ばらつき (noise)

    // 結い上げポイント（最大2箇所：index 0 = ポニーテール or 左ツイン、index 1 = 右ツイン）
    HairTiePoint tiePoints[2]{};

    // --- プリセット生成ヘルパー ---
    static HairStyleRecipe CreatePresetBob();
    static HairStyleRecipe CreatePresetLong();
    static HairStyleRecipe CreatePresetShortWolf();
    static HairStyleRecipe CreatePresetTwinTail();
};

// ============================================================================
//  4. 自動発毛ジェネレータークラス（ScalpMesh → Hair システムへ一括生成）
// ============================================================================
class HairAutoGenerator {
public:
    HairAutoGenerator() = default;
    ~HairAutoGenerator() = default;

    /// <summary>
    /// ScalpMesh と HairStyleRecipe から、Guide・ChildStrand・StrandInfo・SegmentData を一括自動生成して Hair へ反映する
    /// </summary>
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

    /// <summary>
    /// 1本のガイドカーブ（ControllerPoint列）をカット理論・骨格衝突回避・結い上げを反映して構築する
    /// </summary>
    void BuildSingleGuideCurve(
        const ScalpVertex& rootInfo,
        const ScalpSegmentationConfig& scalpConfig,
        const HairStyleRecipe& recipe,
        const Matrix4x4& characterMatrix,
        uint32_t pointPerGuide,
        std::vector<GuideCurve::ControllerPoint>& outPoints
    ) const;

    /// <summary>
    /// 頭皮上の任意の点に対して、最も近い3本のガイドとブレンドウェイト（合計1.0）を計算する
    /// </summary>
    void FindNearest3Guides(
        const Vector3& rootPos,
        HairZoneId zoneId,
        const std::vector<GeneratedGuideRoot>& guideRoots,
        uint32_t outIndices[3],
        float outWeights[3]
    ) const;
};