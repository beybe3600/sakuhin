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