#include "ScalpMesh.h"
#include <numbers>
#include <array>

namespace {
    struct ZoneColorDef {
        HairZoneId zone;
        float r, g, b;
    };

    // Blenderで塗り分ける7セクションの基準RGB色 (0.0 ~ 1.0)
    constexpr std::array<ZoneColorDef, 7> kZoneColorPalette = { {
        { HairZoneId::Bangs,       1.0f, 0.0f, 0.0f }, // 赤: 前髪
        { HairZoneId::FaceFraming, 1.0f, 1.0f, 0.0f }, // 黄: 顔まわり
        { HairZoneId::Side_Left,   0.0f, 1.0f, 0.0f }, // 緑: 左サイド
        { HairZoneId::Side_Right,  0.0f, 1.0f, 1.0f }, // 水色: 右サイド
        { HairZoneId::Top,         0.0f, 0.0f, 1.0f }, // 青: トップ
        { HairZoneId::Back,        1.0f, 0.0f, 1.0f }, // 紫: バック
        { HairZoneId::Nape,        1.0f, 1.0f, 1.0f }, // 白: 襟足・アンダー
    } };
}

HairZoneId ScalpMesh::EvaluateZoneFromUV(const Vector2& uv, float& outDensity) const {
    outDensity = 0.0f;
    if (!sectionTex_) return HairZoneId::None;

    Vector4 rgba = sectionTex_->SampleColorCPU(uv.x, uv.y);

    // 黒（無色）または透明なら発毛対象外
    float brightness = (std::max)({ rgba.x, rgba.y, rgba.z });
    if (brightness < 0.25f || rgba.w < 0.05f) {
        return HairZoneId::None;
    }

    // 境界で多少色が混ざっていても最も近い7色にスナップ
    HairZoneId bestZone = HairZoneId::None;
    float minDistSq = 999.0f;
    for (const auto& entry : kZoneColorPalette) {
        float dr = rgba.x - entry.r;
        float dg = rgba.y - entry.g;
        float db = rgba.z - entry.b;
        float distSq = dr * dr + dg * dg + db * db;
        if (distSq < minDistSq) {
            minDistSq = distSq;
            bestZone = entry.zone;
        }
    }

    outDensity = rgba.w;
    return bestZone;
}

bool ScalpMesh::BuildFromModelAndTexture(
    const std::vector<Vector3>& positions,
    const std::vector<Vector3>& normals,
    const std::vector<Vector2>& uvs,
    const std::vector<uint32_t>& indices,
    const Texture* sectionTexture,
    const ScalpSegmentationConfig& config) {

    config_ = config;
    sectionTex_ = sectionTexture;
    vertices_.clear();
    triangles_.clear();
    totalArea_ = 0.0f;

    if (positions.empty() || uvs.size() != positions.size() || indices.size() < 3 || !sectionTex_) {
        return false;
    }

    auto computeSideFlag = [&](HairZoneId zone, float posX) -> HairSideFlag {
        if (zone == HairZoneId::Side_Left) return HairSideFlag::Left;
        if (zone == HairZoneId::Side_Right) return HairSideFlag::Right;
        float relX = posX - config_.headCenter.x;
        if (relX > 0.005f) return HairSideFlag::Left;
        if (relX < -0.005f) return HairSideFlag::Right;
        return HairSideFlag::Center;
        };

    vertices_.resize(positions.size());
    for (size_t i = 0; i < positions.size(); ++i) {
        ScalpVertex sv{};
        sv.position = positions[i];
        sv.normal = (i < normals.size()) ? Normalize(normals[i]) : Vector3{ 0.0f, 1.0f, 0.0f };
        sv.uv = uvs[i];

        float dens = 0.0f;
        sv.zoneId = EvaluateZoneFromUV(sv.uv, dens);
        sv.density = dens;
        sv.subLayer = (sv.zoneId == HairZoneId::Nape) ? HairSubLayer::Under : HairSubLayer::Over;
        sv.side = computeSideFlag(sv.zoneId, sv.position.x);
        sv.lengthMultiplier = 1.0f;

        Vector3 down = { 0.0f, -1.0f, 0.0f };
        float dDotN = Dot(down, sv.normal);
        Vector3 tangentDown = Subtract(down, Multiply(dDotN, sv.normal));
        sv.flowDirection = (LengthSquared(tangentDown) > 1e-6f) ? Normalize(tangentDown) : sv.normal;

        vertices_[i] = sv;
    }

    // 三角形のうち「セクション色が塗られているポリゴン」だけを抽出
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        uint32_t i0 = indices[i];
        uint32_t i1 = indices[i + 1];
        uint32_t i2 = indices[i + 2];
        if (i0 >= vertices_.size() || i1 >= vertices_.size() || i2 >= vertices_.size()) continue;

        Vector2 uvCenter = {
            (uvs[i0].x + uvs[i1].x + uvs[i2].x) / 3.0f,
            (uvs[i0].y + uvs[i1].y + uvs[i2].y) / 3.0f
        };
        float dCenter = 0.0f;
        HairZoneId zCenter = EvaluateZoneFromUV(uvCenter, dCenter);

        bool hasPaint =
            (vertices_[i0].zoneId != HairZoneId::None) ||
            (vertices_[i1].zoneId != HairZoneId::None) ||
            (vertices_[i2].zoneId != HairZoneId::None) ||
            (zCenter != HairZoneId::None);

        if (!hasPaint) continue;

        Vector3 e1 = Subtract(positions[i1], positions[i0]);
        Vector3 e2 = Subtract(positions[i2], positions[i0]);
        Vector3 cross = CrossProduct(e1, e2);
        float len = Length(cross);
        float area = len * 0.5f;
        if (area <= 1e-9f) continue;

        ScalpTriangle tri{};
        tri.i0 = i0;
        tri.i1 = i1;
        tri.i2 = i2;
        tri.faceNormal = Multiply(1.0f / len, cross);
        tri.area = area;

        triangles_.push_back(tri);
        totalArea_ += area;
    }

    return !triangles_.empty();
}

ScalpVertex ScalpMesh::SamplePointOnTriangle(uint32_t triIndex, float u, float v, float w) const {
    const auto& tri = triangles_[triIndex];
    const auto& v0 = vertices_[tri.i0];
    const auto& v1 = vertices_[tri.i1];
    const auto& v2 = vertices_[tri.i2];

    ScalpVertex out{};
    out.position = {
        v0.position.x * u + v1.position.x * v + v2.position.x * w,
        v0.position.y * u + v1.position.y * v + v2.position.y * w,
        v0.position.z * u + v1.position.z * v + v2.position.z * w
    };

    Vector3 interpNormal = {
        v0.normal.x * u + v1.normal.x * v + v2.normal.x * w,
        v0.normal.y * u + v1.normal.y * v + v2.normal.y * w,
        v0.normal.z * u + v1.normal.z * v + v2.normal.z * w
    };
    out.normal = (LengthSquared(interpNormal) > 1e-6f) ? Normalize(interpNormal) : tri.faceNormal;

    out.uv = {
        v0.uv.x * u + v1.uv.x * v + v2.uv.x * w,
        v0.uv.y * u + v1.uv.y * v + v2.uv.y * w
    };

    float dens = 0.0f;
    out.zoneId = EvaluateZoneFromUV(out.uv, dens);
    out.density = dens;
    out.subLayer = (out.zoneId == HairZoneId::Nape) ? HairSubLayer::Under : HairSubLayer::Over;

    if (out.zoneId == HairZoneId::Side_Left) {
        out.side = HairSideFlag::Left;
    }
    else if (out.zoneId == HairZoneId::Side_Right) {
        out.side = HairSideFlag::Right;
    }
    else {
        float relX = out.position.x - config_.headCenter.x;
        if (relX > 0.005f) out.side = HairSideFlag::Left;
        else if (relX < -0.005f) out.side = HairSideFlag::Right;
        else out.side = HairSideFlag::Center;
    }

    out.lengthMultiplier = 1.0f;

    Vector3 down = { 0.0f, -1.0f, 0.0f };
    float dDotN = Dot(down, out.normal);
    Vector3 tangentDown = Subtract(down, Multiply(dDotN, out.normal));
    out.flowDirection = (LengthSquared(tangentDown) > 1e-6f) ? Normalize(tangentDown) : out.normal;

    return out;
}

Vector4 ScalpMesh::GetZoneDebugColor(HairZoneId zoneId, HairSubLayer) {
    switch (zoneId) {
    case HairZoneId::Bangs:       return { 1.0f, 0.1f, 0.1f, 1.0f };
    case HairZoneId::FaceFraming: return { 1.0f, 1.0f, 0.1f, 1.0f };
    case HairZoneId::Side_Left:   return { 0.1f, 1.0f, 0.1f, 1.0f };
    case HairZoneId::Side_Right:  return { 0.1f, 1.0f, 1.0f, 1.0f };
    case HairZoneId::Top:         return { 0.2f, 0.4f, 1.0f, 1.0f };
    case HairZoneId::Back:        return { 1.0f, 0.1f, 1.0f, 1.0f };
    case HairZoneId::Nape:        return { 0.95f, 0.95f, 0.95f, 1.0f };
    default:                      return { 0.2f, 0.2f, 0.2f, 0.3f };
    }
}