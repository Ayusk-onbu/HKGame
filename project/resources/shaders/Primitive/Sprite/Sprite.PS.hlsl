#include "Sprite.hlsli"

SamplerState gSampler : register(s0);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;

    float32_t4 finalColor = input.color;

    if (input.textureIndex != 0xFFFFFFFFu)
    {
        Texture2D<float32_t4> tex = ResourceDescriptorHeap[NonUniformResourceIndex(input.textureIndex)];
        finalColor *= tex.Sample(gSampler, input.texcoord);
    }

    if (finalColor.a <= 0.001f)
    {
        discard;
    }

    output.color = finalColor;
    return output;
}