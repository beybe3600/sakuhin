cbuffer MatrixBuffer : register(b0)
{
    float4x4 world;
    float4x4 view;
    float4x4 proj;
};

// 空と海に共通の背景設定。VSではb1、PSではb0に同じバッファを挿す
cbuffer BackgroundBuffer : register(b1)
{
    float2 uvScale;         // 1 / タイル1枚あたりのワールド長
    float2 uvDrift;         // ゆっくりした流し(波用)。今は0

    float  detailScale;     // 繰り返しを崩す2枚目のサンプルの倍率
    float  detailBlend;     // 2枚目の混ぜ具合
    float  fresnelPower;    // フレネルの立ち上がりの鋭さ
    float  fresnelStrength; // フレネルの効き具合

    float3 cameraPos;
    float  padding0;

    float3 horizonColor;    // 視線が水平に近づくほど寄っていく色
    float  padding1;

    float3 baseColor;       // テクスチャが透明な所で使う素の色
    float  padding2;
};

struct VS_IN
{
    float3 pos : POSITION;
    float2 uv  : TEXCOORD0;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

PS_IN main(VS_IN input)
{
    PS_IN output;

    float4 wpos = mul(float4(input.pos, 1.0f), world);
    output.pos = mul(mul(wpos, view), proj);

    // 板はカメラに追従するが、UVはワールド座標から作るのでテクスチャは世界に固定される。
    // 飛べばその分だけ景色が後ろへ流れ、旋回すれば流れる向きも変わる。
    // 頂点が持っているUV(input.uv)はここでは使わない。
    output.uv = wpos.xz * uvScale + uvDrift;

    // フレネルの計算に視線ベクトルが要るのでワールド座標をPSへ渡す
    output.worldPos = wpos.xyz;

    return output;
}