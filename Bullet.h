#pragma once
#include <DirectXMath.h>
using namespace DirectX;

struct Bullet
{
    XMFLOAT3 position;
    XMFLOAT3 velocity;  // •ûŒü~‘¬“x
    float lifeTime = 0.0f;
    int damage = 1;
};