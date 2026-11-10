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

// excludeShapes: 読み込まないオブジェクト名(シーンごと書き出されたOBJから、要らない部分を除く)
// outParts     : 読み込んだオブジェクトごとの範囲。部品ごとに当たり判定を作るときに使う
// uScale       : UVのuに掛ける倍率。テクスチャの左半分だけを切り出した画像を使うときは2にする
bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices,
    const std::vector<std::string>* excludeShapes = nullptr,
    std::vector<ObjPartBounds>* outParts = nullptr,
    float uScale = 1.0f
);