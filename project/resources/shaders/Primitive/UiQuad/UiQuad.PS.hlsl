#include "UiQuad.hlsli"

SamplerState gSampler : register(s0);

struct PixelShaderOutPut
{
    float32_t4 color : SV_TARGET0;
};

float32_t CalcRoundedBoxSDF(float32_t2 p, float32_t2 halfSize, float32_t radius)
{
    float32_t r = min(radius, min(halfSize.x, halfSize.y));
    float32_t2 q = abs(p) - halfSize + r;
    return min(max(q.x, q.y), 0.0f) + length(max(q, 0.0f)) - r;
}

PixelShaderOutPut main(VertexShaderOutput input)
{
    PixelShaderOutPut output;

    float32_t2 halfSize = input.rectSize * 0.5f;
    float32_t2 p = (input.texcoord - 0.5f) * input.rectSize;

    float32_t dist = CalcRoundedBoxSDF(p, halfSize, input.cornerRadius);
    float32_t aa = max(fwidth(dist), 0.0001f);

    float32_t outerAlpha = 1.0f - smoothstep(-aa * 0.5f, aa * 0.5f, dist);
    if (outerAlpha <= 0.001f)
    {
        discard;
    }

    // 縦グラデーション色 × Bindless テクスチャ色
    float32_t4 fillColor = lerp(input.colorTop, input.colorBottom, input.texcoord.y);
    if (input.textureIndex != 0xFFFFFFFFu)
    {
        Texture2D<float32_t4> tex = ResourceDescriptorHeap[NonUniformResourceIndex(input.textureIndex)];
        fillColor *= tex.Sample(gSampler, input.uv);
    }

    float32_t4 finalColor = fillColor;
    if (input.borderWidth > 0.0001f)
    {
        float32_t innerDist = dist + input.borderWidth;
        float32_t fillMask = 1.0f - smoothstep(-aa * 0.5f, aa * 0.5f, innerDist);
        finalColor = lerp(input.borderColor, fillColor, fillMask);
    }

    finalColor.a *= outerAlpha;
    if (finalColor.a <= 0.001f)
    {
        discard;
    }

    output.color = finalColor;
    return output;
}