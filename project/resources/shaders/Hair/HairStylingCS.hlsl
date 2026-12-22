#include "Hair.hlsli"
#include "../SDFFunction.hlsli"

ConstantBuffer<HairMaterialParameter> gHairMaterialParm : register(b0);
ConstantBuffer<HairConfig> gHairConfig : register(b2);

StructuredBuffer<GuideInfo> g_GuideInfos : register(t0);
RWStructuredBuffer<ControllerPoint> g_GuideBuffer : register(u0);

[numthreads(64, 1, 1)]
void main(uint3 dispatchThreadID : SV_DispatchThreadID)
{
    uint guideIdx = dispatchThreadID.x;
    if (guideIdx >= gHairConfig.numGuides)
        return;

    GuideInfo info = g_GuideInfos[guideIdx];
    if (info.vertexCount < 2)
        return;

    for (uint i = 0; i < info.vertexCount; ++i)
    {
        uint idx = info.vertexStartIndex + i;
        ControllerPoint p = g_GuideBuffer[idx];

        // 物理演算を一切行わず、基準形状(homePosition) × 追従行列(Headボーンワールド行列)をそのまま配置
        float3 worldPos = mul(gHairMaterialParm.gCharacterMatrix, float4(p.homePosition, 1.0f)).xyz;

        g_GuideBuffer[idx].position = worldPos;
        g_GuideBuffer[idx].velocity = float3(0.0f, 0.0f, 0.0f);
    }
}