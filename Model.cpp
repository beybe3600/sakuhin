#include "Model.h"
#include "ModelLoader.h"
#include "MeshLod.h"
#include <algorithm>

namespace
{
    // 頂点・インデックスバッファを作る。どちらかが失敗したら両方とも作らない
    bool CreateMeshBuffers(Renderer& renderer,
                           const std::vector<Renderer::ModelVertex>& verts,
                           const std::vector<uint32_t>& idx,
                           ID3D11Buffer** outVB, ID3D11Buffer** outIB)
    {
        *outVB = nullptr;
        *outIB = nullptr;
        if (verts.empty() || idx.empty()) return false;

        D3D11_BUFFER_DESC vbd{};
        vbd.Usage = D3D11_USAGE_DEFAULT;
        vbd.ByteWidth = (UINT)(sizeof(Renderer::ModelVertex) * verts.size());
        vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vinit{ verts.data() };
        if (FAILED(renderer.device->CreateBuffer(&vbd, &vinit, outVB))) return false;

        D3D11_BUFFER_DESC ibd{};
        ibd.Usage = D3D11_USAGE_DEFAULT;
        ibd.ByteWidth = (UINT)(sizeof(uint32_t) * idx.size());
        ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA iinit{ idx.data() };
        if (FAILED(renderer.device->CreateBuffer(&ibd, &iinit, outIB)))
        {
            (*outVB)->Release();
            *outVB = nullptr;
            return false;
        }
        return true;
    }
}

bool Model::LoadFromFile(Renderer& renderer, const std::string& objPath,
                         const std::vector<std::string>& excludeShapes, float uScale,
                         const std::vector<int>& lodGridResolutions)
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
    CreateMeshBuffers(renderer, verts, idx, &vertexBuffer, &indexBuffer);

    // 遠くで使う粗いメッシュ(LOD1以降)。細かい順に並べて渡す。
    // 前のLODより減らなかったものは作っても意味がないので登録しない
    UINT prevCount = indexCount;
    for (int grid : lodGridResolutions)
    {
        std::vector<Renderer::ModelVertex> lodVerts;
        std::vector<uint32_t> lodIdx;
        SimplifyMeshByClustering(verts, idx, grid, lodVerts, lodIdx);
        if (lodIdx.empty() || lodIdx.size() >= prevCount) continue;

        LodMesh lod;
        if (!CreateMeshBuffers(renderer, lodVerts, lodIdx, &lod.vb, &lod.ib)) continue;
        lod.indexCount = (UINT)lodIdx.size();
        extraLods.push_back(lod);
        prevCount = lod.indexCount;
    }

    return true;
}

UINT Model::GetLodIndexCount(int lod) const
{
    if (lod <= 0 || lod > (int)extraLods.size()) return indexCount;
    return extraLods[lod - 1].indexCount;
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

void Model::DrawWithFog(Renderer& renderer, const MatrixBuffer& mb, int lod)
{
    // 岩は.mtlが同梱されておらずマテリアルが1つなので、全体を1回で描く
    renderer.SetMatrix(mb);
    if (lod > 0 && lod <= (int)extraLods.size())
    {
        const LodMesh& m = extraLods[lod - 1];
        renderer.DrawRockMesh(m.vb, m.ib, m.indexCount, texture, sampler);
        return;
    }
    renderer.DrawRockMesh(vertexBuffer, indexBuffer, indexCount, texture, sampler);
}

Model::~Model()
{
    for (LodMesh& m : extraLods)
    {
        if (m.vb) m.vb->Release();
        if (m.ib) m.ib->Release();
    }
    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer)  indexBuffer->Release();
    if (texture)      texture->Release();
    for (auto* t : subTextures)
        if (t) t->Release();
    if (sampler)      sampler->Release();
}
