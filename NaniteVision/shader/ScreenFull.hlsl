struct VertexData
{
    float4 position : POSITION;
    float4 texcoord : TEXCOORD0;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float4 texcoord : TEXCOORD0;
};

SamplerState gsamPointWrap : register(s0);
SamplerState gsamPointClamp : register(s1);
SamplerState gsamLinearWrap : register(s2);
SamplerState gsamLinearClamp : register(s3);
SamplerState gsamAnisotropicWrap : register(s4);

Texture2D T_Texture : register(t0, space0);

VSOut MainVS(VertexData inVertexData)
{
    VSOut vo;
    vo.position = inVertexData.position;
    vo.texcoord = inVertexData.texcoord;
    return vo;
}

float4 MainPS(VSOut inPSInput) : SV_TARGET
{
    return T_Texture.Sample(gsamLinearClamp, inPSInput.texcoord.xy);
}