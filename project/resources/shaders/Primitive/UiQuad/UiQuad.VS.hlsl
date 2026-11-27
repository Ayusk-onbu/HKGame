#include "UiQuad.hlsli"

struct UiQuadInstanceForGPU
{
    float32_t4x4 WVP;
    float32_t4 localRect;
    float32_t4 uvRect;
    float32_t4 colorTop;
    float32_t4 colorBottom;
    float32_t4 borderColor;
    float32_t cornerRadius;
    float32_t borderWidth;
    uint32_t textureIndex;
    float32_t padding;
};

StructuredBuffer<UiQuadInstanceForGPU> gInstances : register(t0);

cbuffer BatchInfo : register(b0)
{
    uint32_t gBaseInstanceIndex;
}

static const float32_t2 kQuadCorners[6] =
{
    float32_t2(0.0f, 0.0f),
    float32_t2(1.0f, 0.0f),
    float32_t2(0.0f, 1.0f),
    float32_t2(1.0f, 0.0f),
    float32_t2(1.0f, 1.0f),
    float32_t2(0.0f, 1.0f)
};

VertexShaderOutput main(uint32_t vertexID : SV_VertexID, uint32_t instanceID : SV_InstanceID)
{
    VertexShaderOutput output;

    uint32_t index = instanceID + gBaseInstanceIndex;
    UiQuadInstanceForGPU instData = gInstances[index];
    float32_t2 corner = kQuadCorners[vertexID];

    float32_t2 localPos = instData.localRect.xy + corner * instData.localRect.zw;
    output.position = mul(float32_t4(localPos, 0.0f, 1.0f), instData.WVP);

    output.texcoord = corner;
    output.uv = lerp(instData.uvRect.xy, instData.uvRect.zw, corner);
    output.colorTop = instData.colorTop;
    output.colorBottom = instData.colorBottom;
    output.borderColor = instData.borderColor;
    output.rectSize = abs(instData.localRect.zw);
    output.cornerRadius = instData.cornerRadius;
    output.borderWidth = instData.borderWidth;
    output.textureIndex = instData.textureIndex;

    return output;
}