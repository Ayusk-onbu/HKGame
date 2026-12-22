#include "MtsdfText.hlsli"

struct PixelShaderOutPut
{
    float32_t4 color : SV_TARGET0;
};

Texture2D<float32_t4> gMtsdfAtlas : register(t0);
SamplerState gSampler : register(s0);

cbuffer TextGlobalParams : register(b0)
{
    float32_t gPxRange;
    float32_t gShadowEnabled;
    float32_t2 gShadowOffset;
    float32_t4 gShadowColor;
}

float32_t Median(float32_t r, float32_t g, float32_t b)
{
    return max(min(r, g), min(max(r, g), b));
}

float32_t ScreenPxRange(float32_t2 uv)
{
    float32_t2 texSize;
    gMtsdfAtlas.GetDimensions(texSize.x, texSize.y);
    float32_t2 unitRange = float32_t2(gPxRange, gPxRange) / texSize;
    float32_t2 screenTexSize = float32_t2(1.0f, 1.0f) / fwidth(uv);
    return max(0.5f * dot(unitRange, screenTexSize), 1.0f);
}

float32_t4 AlphaBlendOver(float32_t4 dst, float32_t4 src)
{
    float32_t outAlpha = src.a + dst.a * (1.0f - src.a);
    if (outAlpha <= 0.0001f)
    {
        return float32_t4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    float32_t3 outRGB = (src.rgb * src.a + dst.rgb * dst.a * (1.0f - src.a)) / outAlpha;
    return float32_t4(outRGB, outAlpha);
}

PixelShaderOutPut main(VertexShaderOutput input)
{
    PixelShaderOutPut output;

    float32_t4 mtsdf = gMtsdfAtlas.Sample(gSampler, input.texcoord);
    float32_t pxRange = ScreenPxRange(input.texcoord);

    // 文字本体（RGBのMSDF + Aチャンネルで交差部補正）
    float32_t msdfDist = Median(mtsdf.r, mtsdf.g, mtsdf.b);
    msdfDist = max(msdfDist, mtsdf.a - 0.05f);
    float32_t bodyAlpha = saturate(pxRange * (msdfDist - 0.5f) + 0.5f);

    // モード判定:
    // outlineWidth <  0.0f   : 完全フラット（縁なし・影なし → 極小文字向け）
    // 0.0f <= width <= 0.001 : 縁なし（影のみ有効）
    // outlineWidth >  0.001f : 縁あり＋影
    bool allowShadow = (gShadowEnabled > 0.5f) && (input.outlineWidth >= 0.0f);
    bool hasOutline = (input.outlineWidth > 0.001f);
    float32_t safeWidth = max(input.outlineWidth, 0.0f);
    float32_t outlineThreshold = 0.5f - safeWidth;

    // 縁取り
    float32_t outlineAlpha = 0.0f;
    if (hasOutline)
    {
        outlineAlpha = saturate(pxRange * (mtsdf.a - outlineThreshold) + 0.5f);
    }

    // ドロップシャドウ
    float32_t shadowAlpha = 0.0f;
    if (allowShadow)
    {
        float32_t shadowDist = gMtsdfAtlas.Sample(gSampler, input.texcoord + gShadowOffset).a;
        shadowAlpha = saturate(pxRange * (shadowDist - outlineThreshold) + 0.5f);
    }

    // 合成（影 -> 縁取り -> 文字本体）
    // ※ AlphaBlendOver が後ろを自動で減衰させるため、(1 - bodyAlpha) は掛けない
    float32_t4 result = float32_t4(gShadowColor.rgb, gShadowColor.a * shadowAlpha);

    if (hasOutline)
    {
        float32_t4 outlineLayer = float32_t4(input.outlineColor.rgb, input.outlineColor.a * outlineAlpha);
        result = AlphaBlendOver(result, outlineLayer);
    }

    float32_t4 bodyLayer = float32_t4(input.color.rgb, input.color.a * bodyAlpha);
    result = AlphaBlendOver(result, bodyLayer);

    if (result.a <= 0.001f)
    {
        discard;
    }

    output.color = result;
    return output;
}