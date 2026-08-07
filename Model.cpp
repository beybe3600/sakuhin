#include "Model.h"
#include "ModelLoader.h"

bool Model::LoadFromFile(Renderer& renderer, const std::string& objPath)
{
    std::vector<Renderer::ModelVertex> verts;
    std::vector<uint32_t> idx;
    if (!LoadObjModel(objPath, verts, idx)) return false;

    indexCount = (UINT)idx.size();

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(Renderer::ModelVertex) * verts.size());
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts.data() };
    renderer.device->CreateBuffer(&vbd, &vinit, &vertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = (UINT)(sizeof(uint32_t) * idx.size());
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx.data() };
    renderer.device->CreateBuffer(&ibd, &iinit, &indexBuffer);

    return true;
}

bool Model::LoadTexture(Renderer& renderer, const wchar_t* texturePath)
{
    return renderer.LoadTexture(texturePath, &texture, &sampler);
}

void Model::Draw(Renderer& renderer, const MatrixBuffer& mb)
{
    renderer.SetMatrix(mb);
    renderer.DrawTexturedMesh(vertexBuffer, indexBuffer, indexCount, texture, sampler);
}

Model::~Model()
{
    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer)  indexBuffer->Release();
    if (texture)      texture->Release();
    if (sampler)      sampler->Release();
}