#pragma once
#include <vector>
#include <cstdint>
#include "Renderer.h"

// 頂点クラスタリングでメッシュの三角形を減らす(遠くの岩を描くLOD用)。
// モデルの高さを gridResolution マスに切った立方体の格子で、同じマスの頂点を平均位置にまとめる。
// 2頂点以上が同じマスに入った三角形はつぶれるので捨てる。
// UVは元の頂点のものを残す(同じマスでもUVが違えば別の頂点にする)ので、テクスチャはずれない。
// 減らせなかったとき・入力が空のときは outIndices が空になる
void SimplifyMeshByClustering(const std::vector<Renderer::ModelVertex>& inVerts,
                              const std::vector<uint32_t>& inIndices,
                              int gridResolution,
                              std::vector<Renderer::ModelVertex>& outVerts,
                              std::vector<uint32_t>& outIndices);
