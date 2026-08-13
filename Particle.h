#pragma once
#pragma once
#include <DirectXMath.h>

struct FlameParticle
{
    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 vel;
    float life;
    float maxLife;
    float size;

    DirectX::XMFLOAT3 color;
};
struct SmokeParticle
{

    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 vel;
    float life;
    float maxLife;
    float size;
};