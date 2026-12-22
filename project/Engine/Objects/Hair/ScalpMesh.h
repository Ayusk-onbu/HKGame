#pragma once
#include "Structures.h"
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "TextureManager.h"

// ============================================================================
//  頭皮ブロックID定義（全7ブロック）
// ============================================================================
enum class HairZoneId : uint8_t {
    Bangs = 0,       // 赤   (255,   0,   0) : 前髪
    FaceFraming = 1, // 黄   (255, 255,   0) : 顔まわり・もみあげ
    Side_Left = 2,   // 緑   (  0, 255,   0) : 左サイド
    Side_Right = 3,  // 水色 (  0, 255, 255) : 右サイド
    Top = 4,         // 青   (  0,   0, 255) : トップ
    Back = 5,        // 紫   (255,   0, 255) : バック
    Nape = 6,        // 白   (255, 255, 255) : 襟足・アンダー
    Count = 7,
    None = 255       // 黒   (  0,   0,   0) : 発毛なし
};
// ============================================================================
//  内部サブ階層（カット理論：2セクション ＆ 左右）
// ============================================================================
enum class HairSubLayer : uint8_t {
    Over = 0, // ハチ上・後頭部中央〜上（外側に被さる髪・ボリューム/レイヤー層）
    Under = 1  // ハチ下・後頭部下（耳上ツーブロック・首元くびれ層）
};

enum class HairSideFlag : uint8_t {
    Center = 0,
    Left = 1,
    Right = 2
};

struct ScalpSegmentationConfig {
    float headRadius = 0.11f;
    Vector3 headCenter = { 0.0f,0.08f,0.0f };
};

// ============================================================================
//  頭皮頂点データ（スカルプメッシュの1頂点）
// ============================================================================
struct ScalpVertex {
    Vector3 position{};
    Vector3 normal{};
    Vector2 uv{};
    Vector3 flowDirection{};

    HairZoneId zoneId = HairZoneId::None;
    HairSubLayer subLayer = HairSubLayer::Over;
    HairSideFlag side = HairSideFlag::Center;

    float density = 1.0f; // 発毛密度マスク (0.0 = 生えない / 1.0 = 最大密度)
    float lengthMultiplier = 1.0f; // 部位ごとの長さ係数（生え際産毛などを短くする用）
};

// ============================================================================
//  頭皮ポリゴン（三角形：子ストランドの重心座標サンプリング用）
// ============================================================================
struct ScalpTriangle {
    uint32_t i0 = 0;
    uint32_t i1 = 0;
    uint32_t i2 = 0;
    Vector3 faceNormal{};
    float area = 0.0f;
};

// ============================================================================
//  発毛専用クラス（ScalpMesh）
// ============================================================================
class ScalpMesh {
public:
    ScalpMesh() = default;
    ~ScalpMesh() = default;

    /// <summary>
    /// 既存キャラクターメッシュ（頂点・法線・UV・インデックス）とセクション分けテクスチャから構築
    /// </summary>
    bool BuildFromModelAndTexture(
        const std::vector<Vector3>& positions,
        const std::vector<Vector3>& normals,
        const std::vector<Vector2>& uvs,
        const std::vector<uint32_t>& indices,
        const Texture* sectionTexture,
        const ScalpSegmentationConfig& config
    );

    /// <summary>
    /// 三角形上の重心座標(u, v, w)から正確な表面座標・面法線・セクションIDをサンプリングする
    /// </summary>
    ScalpVertex SamplePointOnTriangle(uint32_t triIndex, float u, float v, float w) const;

    /// <summary>
    /// UV座標からセクションIDと密度(Alpha)を判定する（Blenderでの色塗り判定）
    /// </summary>
    HairZoneId EvaluateZoneFromUV(const Vector2& uv, float& outDensity) const;

    const std::vector<ScalpVertex>& GetVertices() const { return vertices_; }
    const std::vector<ScalpTriangle>& GetTriangles() const { return triangles_; }
    const ScalpSegmentationConfig& GetConfig() const { return config_; }
    float GetTotalArea() const { return totalArea_; }

    static Vector4 GetZoneDebugColor(HairZoneId zoneId, HairSubLayer layer = HairSubLayer::Over);

private:
    ScalpSegmentationConfig config_{};
    std::vector<ScalpVertex> vertices_;
    std::vector<ScalpTriangle> triangles_;
    const Texture* sectionTex_ = nullptr;
    float totalArea_ = 0.0f;
};