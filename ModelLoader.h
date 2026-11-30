#pragma once
#include <vector>
#include <string>
#include "Renderer.h"

// OBJの中のオブジェクト(o 名前)1つ分の頂点の範囲
struct ObjPartBounds
{
    std::string name;
    DirectX::XMFLOAT3 min;
    DirectX::XMFLOAT3 max;
};

// マテリアル(usemtl)ごとの描画範囲。インデックスバッファの中で連続している
struct ObjSubMesh
{
    std::string material;   // .mtlのnewmtl名。.mtlが無い・usemtlが無い面は ""
    uint32_t startIndex;
    uint32_t indexCount;
};

// excludeShapes: 読み込まないオブジェクト名(シーンごと書き出されたOBJから、要らない部分を除く)
// outParts     : 読み込んだオブジェクトごとの範囲。部品ごとに当たり判定を作るときに使う
// uScale       : UVのuに掛ける倍率。テクスチャの左半分だけを切り出した画像を使うときは2にする
// outSubMeshes : マテリアルごとの描画範囲。インデックスはマテリアル順に並べ替えて出力する
bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices,
    const std::vector<std::string>* excludeShapes = nullptr,
    std::vector<ObjPartBounds>* outParts = nullptr,
    float uScale = 1.0f,
    std::vector<ObjSubMesh>* outSubMeshes = nullptr
);