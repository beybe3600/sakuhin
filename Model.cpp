#include "Model.h"
#include "ModelLoader.h"
#include <algorithm>

bool Model::LoadFromFile(Renderer& renderer, const std::string& objPath,
                         const std::vector<std::string>& excludeShapes, float uScale)
{
    std::vector<Renderer::ModelVertex> verts;
    std::vector<uint32_t> idx;
    if (!LoadObjModel(objPath, verts, idx, &excludeShapes, &parts, uScale, &subMeshes)) return false;
    subTextures.assign(subMeshes.size(), nullptr);

    // 頂点の範囲を測っておく
    if (!verts.empty())
    {
        boundsMin = boundsMax = verts[0].pos;
        for (const auto& v : verts)
        {
            boundsMin.x = (std::min)(boundsMin.x, v.pos.x);
            boundsMin.y = (std::min)(boundsMin.y, v.pos.y);
            boundsMin.z = (std::min)(boundsMin.z, v.pos.z);
            boundsMax.x = (std::max)(boundsMax.x, v.pos.x);
            boundsMax.y = (std::max)(boundsMax.y, v.pos.y);
            boundsMax.z = (std::max)(boundsMax.z, v.pos.z);
        }
    }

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

ID3D11ShaderResourceView* Model::LoadTextureView(Renderer& renderer, const wchar_t* texturePath)
{
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11SamplerState* smp = nullptr;
    bool ok = renderer.LoadTexture(texturePath, &srv, &smp);

    // サンプラーの設定はどのテクスチャでも同じなので、最初の1つだけ残す
    if (smp)
    {
        if (sampler) smp->Release();
        else         sampler = smp;
    }
    if (!ok && srv)
    {
        srv->Release();
        srv = nullptr;
    }
    return srv;
}

bool Model::LoadTexture(Renderer& renderer, const wchar_t* texturePath)
{
    ID3D11ShaderResourceView* srv = LoadTextureView(renderer, texturePath);
    if (!srv) return false;
    if (texture) texture->Release();
    texture = srv;
    return true;
}

bool Model::SetMaterialTexture(Renderer& renderer, const std::string& material, const wchar_t* texturePath)
{
    for (size_t i = 0; i < subMeshes.size(); ++i)
    {
        if (subMeshes[i].material != material) continue;

        ID3D11ShaderResourceView* srv = LoadTextureView(renderer, texturePath);
        if (!srv) return false;
        if (subTextures[i]) subTextures[i]->Release();
        subTextures[i] = srv;
        return true;
    }

    OutputDebugStringA(("マテリアルが見つかりません: " + material + "\n").c_str());
    return false;
}

bool Model::HasTexture() const
{
    if (texture) return true;
    for (auto* t : subTextures)
        if (t) return true;
    return false;
}

void Model::Draw(Renderer& renderer, const MatrixBuffer& mb)
{
    renderer.SetMatrix(mb);
    // マテリアルごとにテクスチャを差し替えて、インデックスバッファの一部ずつ描く
    for (size_t i = 0; i < subMeshes.size(); ++i)
    {
        ID3D11ShaderResourceView* tex = subTextures[i] ? subTextures[i] : texture;
        renderer.DrawTexturedMesh(vertexBuffer, indexBuffer,
                                  subMeshes[i].indexCount, tex, sampler,
                                  subMeshes[i].startIndex);
    }
}

void Model::DrawLit(Renderer& renderer, const MatrixBuffer& mb)
{
    renderer.SetMatrix(mb);
    for (size_t i = 0; i < subMeshes.size(); ++i)
    {
        ID3D11ShaderResourceView* tex = subTextures[i] ? subTextures[i] : texture;
        renderer.DrawLitMesh(vertexBuffer, indexBuffer,
                             subMeshes[i].indexCount, tex, sampler,
                             subMeshes[i].startIndex);
    }
}

void Model::DrawWithFog(Renderer& renderer, const MatrixBuffer& mb)
{
    // 岩は.mtlが同梱されておらずマテリアルが1つなので、全体を1回で描く
    renderer.SetMatrix(mb);
    renderer.DrawRockMesh(vertexBuffer, indexBuffer, indexCount, texture, sampler);
}

Model::~Model()
{
    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer)  indexBuffer->Release();
    if (texture)      texture->Release();
    for (auto* t : subTextures)
        if (t) t->Release();
    if (sampler)      sampler->Release();
}
