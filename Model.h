#pragma once
#include <d3d11.h>
#include <string>
#include "Renderer.h"

class Model
{
public:
    ~Model();

    bool LoadFromFile(Renderer& renderer, const std::string& objPath);
    bool LoadTexture(Renderer& renderer, const wchar_t* texturePath);

    void Draw(Renderer& renderer, const MatrixBuffer& mb);

private:
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;

    ID3D11ShaderResourceView* texture = nullptr;
    ID3D11SamplerState* sampler = nullptr;
};