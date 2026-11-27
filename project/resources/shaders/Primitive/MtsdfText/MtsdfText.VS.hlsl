#include "MtsdfText.hlsli"

// 構造体
struct GlyphInstanceForGPU
{
    float32_t4x4 WVP; // 2D用(回転+正射影) または 3D用(World*View*Proj)
    float32_t4 localRect; // x: left, y: top, z: width, w: height
    float32_t4 uvRect; // x: u0, y: v0, z: u1, w: v1
    float32_t4 color; // 文字色 RGBA
    float32_t4 outlineColor; // 縁取り色 RGBA
    float32_t outlineWidth; // 縁取りの太さ (0.0f ~ 0.4f)
    float32_t3 padding;
};

// 宣言
StructuredBuffer<GlyphInstanceForGPU> gInstances : register(t0);

cbuffer BatchInfo : register(b0)
{
    uint32_t gBaseInstanceIndex;
}

// 6頂点（2三角形）のローカル角座標 (0.0f ~ 1.0f)
static const float32_t2 kQuadCorners[6] =
{
    float32_t2(0.0f, 0.0f), // 左上
    float32_t2(1.0f, 0.0f), // 右上
    float32_t2(0.0f, 1.0f), // 左下
    float32_t2(1.0f, 0.0f), // 右上
    float32_t2(1.0f, 1.0f), // 右下
    float32_t2(0.0f, 1.0f) // 左下
};

VertexShaderOutput main(uint32_t vertexID : SV_VertexID, uint32_t instanceID : SV_InstanceID)
{
    VertexShaderOutput output;

    // 開始インデックスを加算して現在のインスタンスデータを取得
    uint32_t index = instanceID + gBaseInstanceIndex;
    GlyphInstanceForGPU instData = gInstances[index];
    float32_t2 corner = kQuadCorners[vertexID];

    // 文字列ローカル空間の座標を計算し、WVP行列でクリップ空間へ変換
    float32_t2 localPos = instData.localRect.xy + corner * instData.localRect.zw;
    output.position = mul(float32_t4(localPos, 0.0f, 1.0f), instData.WVP);

    output.texcoord = lerp(instData.uvRect.xy, instData.uvRect.zw, corner);
    output.color = instData.color;
    output.outlineColor = instData.outlineColor;
    output.outlineWidth = instData.outlineWidth;

    return output;
}