#pragma once
#pragma once
#include <DirectXMath.h>


struct SmokeParticle
{

    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 vel;
    float life;
    float maxLife;
    float size;
};

// 着水の水しぶき。種類ごとに重力・抵抗・見た目(引き伸ばすか)が変わる
struct SplashParticle
{
    enum class Kind { Column, Droplet, Mist };

    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 vel;
    float life;
    float maxLife;
    float size;
    float drag;     // 1秒あたりの減速の強さ。霧は大きく、飛沫は小さい
    Kind  kind;
};