#include "MtsdfText.hlsli"

// 構造体
struct PixelShaderOutPut
{
    float32_t4 color : SV_TARGET0;
};

// 宣言
Texture2D<float32_t4> gMtsdfAtlas : register(t0);
SamplerState gSampler : register(s0);

cbuffer TextGlobalParams : register(b0)
{
    float32_t gPxRange; // 生成時の pxRange (例: 6.0f)
    float32_t gShadowEnabled; // 1.0f = 影あり, 0.0f = 影なし
    float32_t2 gShadowOffset; // 影のUVずれ (例: float32_t2(-0.0015f, -0.0015f))
    float32_t4 gShadowColor; // 影の色 RGBA
}

// 3チャンネルの中央値を求める関数 (MSDFの鋭い角の復元用)
float32_t Median(float32_t r, float32_t g, float32_t b)
{
    return max(min(r, g), min(max(r, g), b));
}

// 現在の拡大率に応じたスクリーン空間の距離レンジを算出する関数
float32_t ScreenPxRange(float32_t2 uv)
{
    float32_t2 texSize;
    gMtsdfAtlas.GetDimensions(texSize.x, texSize.y);
    float32_t2 unitRange = float32_t2(gPxRange, gPxRange) / texSize;
    float32_t2 screenTexSize = float32_t2(1.0f, 1.0f) / fwidth(uv);
    return max(0.5f * dot(unitRange, screenTexSize), 1.0f);
}

// ストレートアルファ同士を正しく重ねる関数 (dst の上に src を合成)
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

    // --- 1. 文字本体（RGBのMSDF → 拡大しても角が潰れない） ---
    float32_t msdfDist = Median(mtsdf.r, mtsdf.g, mtsdf.b);
    // パーツ重なり交差部の反転（穴あき）を Aチャンネル（True SDF）で補正
    msdfDist = max(msdfDist, mtsdf.a - 0.05f);
    float32_t bodyAlpha = saturate(pxRange * (msdfDist - 0.5f) + 0.5f);
    
    // --- 2. 縁取り（AチャンネルのTrue SDF → 均一で滑らかなアウトライン） ---
    float32_t outlineThreshold = 0.5f - input.outlineWidth;
    float32_t outlineAlpha = 0.0f;
    if (input.outlineWidth > 0.001f)
    {
        outlineAlpha = saturate(pxRange * (mtsdf.a - outlineThreshold) + 0.5f);
    }

    // --- 3. ドロップシャドウ ---
    float32_t shadowAlpha = 0.0f;
    if (gShadowEnabled > 0.5f)
    {
        float32_t shadowDist = gMtsdfAtlas.Sample(gSampler, input.texcoord + gShadowOffset).a;
        shadowAlpha = saturate(pxRange * (shadowDist - outlineThreshold) + 0.5f);
    }

    // --- 影 -> 縁取り（文字の外側のみ） -> 文字本体 の順に合成 ---
    float32_t4 result = float32_t4(gShadowColor.rgb, gShadowColor.a * shadowAlpha);
    
    // 文字本体の内側にはアウトラインを描画しない
    float32_t outerOutlineAlpha = outlineAlpha * (1.0f - bodyAlpha);
    float32_t4 outlineLayer = float32_t4(input.outlineColor.rgb, input.outlineColor.a * outerOutlineAlpha);
    result = AlphaBlendOver(result, outlineLayer);

    float32_t4 bodyLayer = float32_t4(input.color.rgb, input.color.a * bodyAlpha);
    result = AlphaBlendOver(result, bodyLayer);

    // 完全に透明なピクセルは破棄
    if (result.a <= 0.001f)
    {
        discard;
    }

    output.color = result;
    return output;
}