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
    // lodGridResolutions: 遠くで使う粗いメッシュ(LOD1, LOD2, …)を作るときの格子の細かさ。
    //                     モデルの高さを何マスに切るか。細かい(大きい値の)順に並べる。空ならLODは作らない
    bool LoadFromFile(Renderer& renderer, const std::string& objPath,
                      const std::vector<std::string>& excludeShapes = {}, float uScale = 1.0f,
                      const std::vector<int>& lodGridResolutions = {});
    bool LoadTexture(Renderer& renderer, const wchar_t* texturePath);
    // 指定したマテリアル(.mtlのnewmtl名)の部分だけに貼るテクスチャ。
    // 指定しなかった部分はLoadTextureの画像で描く
    bool SetMaterialTexture(Renderer& renderer, const std::string& material, const wchar_t* texturePath);

    void Draw(Renderer& renderer, const MatrixBuffer& mb);
    // 太陽光の陰影つきで描く(自機用)。光の設定は先にRenderer::SetModelLightで渡しておく
    void DrawLit(Renderer& renderer, const MatrixBuffer& mb);
    // 距離の霧つきで描く(海上の岩用)。霧の設定は先にRenderer::SetRockFogで渡しておく
    // lodは0が元のメッシュ、1以降がLoadFromFileで作った粗いメッシュ。範囲外なら元のメッシュで描く
    void DrawWithFog(Renderer& renderer, const MatrixBuffer& mb, int lod = 0);

    // LODの数(元のメッシュを含む)と、各LODのインデックス数(三角形の数×3)
    int  GetLodCount() const { return 1 + (int)extraLods.size(); }
    UINT GetLodIndexCount(int lod) const;

    // 読み込み結果の確認用。
    // LoadFromFile()はCreateBufferの失敗を見ていないので、trueを返しても
    // 中身が空のことがある。描かれないときはここを見る。
    bool IsReady() const { return vertexBuffer && indexBuffer && indexCount > 0; }
    UINT GetIndexCount() const { return indexCount; }
    bool HasTexture() const;
    size_t GetSubMeshCount() const { return subMeshes.size(); }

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

    // LOD1以降の粗いメッシュ。LOD0は上のvertexBuffer/indexBuffer。
    // マテリアルを分けずに描く(DrawWithFog専用)
    struct LodMesh
    {
        ID3D11Buffer* vb = nullptr;
        ID3D11Buffer* ib = nullptr;
        UINT indexCount = 0;
    };
    std::vector<LodMesh> extraLods;

    ID3D11ShaderResourceView* texture = nullptr;
    ID3D11SamplerState* sampler = nullptr;

    // マテリアルごとの描画範囲と、そこに貼るテクスチャ(subMeshesと同じ順。nullptrならtextureを使う)
    std::vector<ObjSubMesh> subMeshes;
    std::vector<ID3D11ShaderResourceView*> subTextures;

    // テクスチャを読み、サンプラーはモデルで1つだけ持つ(2つ目以降は解放する)
    ID3D11ShaderResourceView* LoadTextureView(Renderer& renderer, const wchar_t* texturePath);
};