#pragma once
#include <d3d11.h>
#include <string>
#include <vector>
#include "Renderer.h"
#include "ModelLoader.h"

class Model
{
public:
    Model() = default;
    ~Model();

    // 生のCOMポインタを持ち、デストラクタでReleaseするので、コピーすると二重に解放する。
    // ExhaustConeと同じくコピーを禁止する
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    // excludeShapes: OBJの中で読み込まないオブジェクト名(シーンごと書き出されたモデルから海の板などを除く)
    // uScale       : UVのuに掛ける倍率(テクスチャの一部を切り出した画像を使うとき)
    bool LoadFromFile(Renderer& renderer, const std::string& objPath,
                      const std::vector<std::string>& excludeShapes = {}, float uScale = 1.0f);
    bool LoadTexture(Renderer& renderer, const wchar_t* texturePath);

    void Draw(Renderer& renderer, const MatrixBuffer& mb);
    // 距離の霧つきで描く(海上の岩用)。霧の設定は先にRenderer::SetRockFogで渡しておく
    void DrawWithFog(Renderer& renderer, const MatrixBuffer& mb);

    // 読み込み結果の確認用。
    // LoadFromFile()はCreateBufferの失敗を見ていないので、trueを返しても
    // 中身が空のことがある。描かれないときはここを見る。
    bool IsReady() const { return vertexBuffer && indexBuffer && indexCount > 0; }
    UINT GetIndexCount() const { return indexCount; }
    bool HasTexture() const { return texture != nullptr; }

    // 頂点の範囲(モデル座標)。配置するときに底の高さや当たり判定の大きさを決めるのに使う
    const DirectX::XMFLOAT3& GetBoundsMin() const { return boundsMin; }
    const DirectX::XMFLOAT3& GetBoundsMax() const { return boundsMax; }

    // OBJの中のオブジェクトごとの範囲。岩の群れのように、部品ごとに当たり判定を作るときに使う
    const std::vector<ObjPartBounds>& GetParts() const { return parts; }

private:
    std::vector<ObjPartBounds> parts;
    DirectX::XMFLOAT3 boundsMin = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 boundsMax = { 0.0f, 0.0f, 0.0f };

    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;

    ID3D11ShaderResourceView* texture = nullptr;
    ID3D11SamplerState* sampler = nullptr;
};