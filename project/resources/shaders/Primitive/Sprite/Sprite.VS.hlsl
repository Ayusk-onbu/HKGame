#include "Sprite.hlsli"

struct SpriteForGPU
{
    float32_t4x4 WVP;
    float32_t4x4 World;
    float32_t4x4 uvTransform;
    float32_t4 color;
    uint32_t textureIndex;
    float32_t3 padding;
};

StructuredBuffer<SpriteForGPU> gInstances : register(t0);

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
};

VertexShaderOutput main(VertexShaderInput input, uint32_t instanceID : SV_InstanceID)
{
    VertexShaderOutput output;

    SpriteForGPU instData = gInstances[instanceID];

    output.position = mul(input.position, instData.WVP);
    output.texcoord = mul(float32_t4(input.texcoord, 0.0f, 1.0f), instData.uvTransform).xy;
    output.color = instData.color;
    output.textureIndex = instData.textureIndex;

    return output;
}