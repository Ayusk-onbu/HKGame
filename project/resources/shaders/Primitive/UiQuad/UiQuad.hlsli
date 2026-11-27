struct VertexShaderOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 texcoord : TEXCOORD0;
    float32_t2 uv : TEXCOORD4;
    float32_t4 colorTop : COLOR0;
    float32_t4 colorBottom : COLOR1;
    float32_t4 borderColor : COLOR2;
    float32_t2 rectSize : TEXCOORD1;
    float32_t cornerRadius : TEXCOORD2;
    float32_t borderWidth : TEXCOORD3;
    nointerpolation uint32_t textureIndex : TEXCOORD5;
};