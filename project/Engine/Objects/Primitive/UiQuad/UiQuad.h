#pragma once
#include "Structures.h"
#include "WorldTransform.h"
#include "../Base/PrimitiveBaseModel.h"

// パネルの基準点（アンカー）
enum class UiPivot {
    TopLeft, // 左上基準（通常の2Dウィンドウ・ボタン向け）
    Center   // 中央基準（2Dの斜め回転パネル・3D空間パネル向け）
};

// パネルの見た目スタイル
struct UiQuadStyle {
    Vector4 color = { 0.12f, 0.14f, 0.18f, 0.88f };
    Vector4 colorBottom = { -1.0f, -1.0f, -1.0f, -1.0f };
    Vector4 borderColor = { 0.35f, 0.40f, 0.50f, 0.90f };
    float cornerRadius = 6.0f;
    float borderWidth = 1.5f;

    uint32_t textureIndex = UINT32_MAX;           // Bindless SRV インデックス（UINT32_MAX ならテクスチャなし）
    Vector4 uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
};

struct UiQuadInstanceForGPU {
    Matrix4x4 WVP;
    Vector4 localRect;
    Vector4 uvRect;
    Vector4 colorTop;
    Vector4 colorBottom;
    Vector4 borderColor;
    float cornerRadius;
    float borderWidth;
    uint32_t textureIndex;
    float padding;
};

struct UiQuadInstanceData {
    Matrix4x4 WVP;
    Vector4 localRect;
    Vector4 uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
    Vector4 colorTop;
    Vector4 colorBottom;
    Vector4 borderColor;
    float cornerRadius = 0.0f;
    float borderWidth = 0.0f;
    uint32_t textureIndex = UINT32_MAX;
    int layer = 0;
    bool is3D = false;
};

class UiQuadDrawer : public PrimitiveBaseModel<UiQuadInstanceForGPU, UiQuadInstanceData> {
public:
    void Initialize(Fngine* engine, uint32_t numInstance) override;

    /// <summary>
    /// 2Dスクリーン空間にパネルを描画予約する（斜め回転・基準点指定対応）
    /// </summary>
    void DrawQuad2D(
        const Vector2& position,
        const Vector2& size,
        const UiQuadStyle& style = {},
        float rotationRad = 0.0f,
        UiPivot pivot = UiPivot::TopLeft,
        int layer = 0
    );

    /// <summary>
    /// 3Dワールド空間にパネルを描画予約する（WorldTransform 指定版）
    /// </summary>
    void DrawQuad3D(
        const WorldTransform& worldTransform,
        const Vector2& size,
        const UiQuadStyle& style = {},
        UiPivot pivot = UiPivot::Center,
        int layer = 0
    );

    /// <summary>
    /// 3Dワールド空間にパネルを描画予約する（ワールド行列直接指定版）
    /// </summary>
    void DrawQuad3D(
        const Matrix4x4& worldMatrix,
        const Vector2& size,
        const UiQuadStyle& style = {},
        UiPivot pivot = UiPivot::Center,
        int layer = 0
    );

    void SetScreenSize(float width, float height) { screenSize_ = { width, height }; }

    // UiQuadDrawer.h の public に追加：
    void SetFallbackTextureHandle(D3D12_GPU_DESCRIPTOR_HANDLE handle) { fallbackSRV_ = handle; }
protected:
    void SortInstances() override;
    UiQuadInstanceForGPU ConvertToGPUData(const UiQuadInstanceData& data) override;

private:
    Matrix4x4 Make2DWVP(const Vector2& position, float rotationRad) const;

private:
    Vector2 screenSize_ = { 1280.0f, 720.0f };

    D3D12_GPU_DESCRIPTOR_HANDLE fallbackSRV_{};
};