#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <vector>
#include <string>
#include "Renderer.h"

// 撃墜時にモデルをバラバラに飛ばすための破片メッシュ。
// OBJは1つの塊(gが1つ)しかないので、ロード時に三角形を空間的に近いもの同士で
// N個のクラスタにまとめ、それぞれを「破片」として扱う。
// 破片は1本のVB/IBの中のインデックス範囲で、描画時に行列だけを差し替える。
// テクスチャは自機のModelから借りるだけで、このクラスは所有しない(Releaseもしない)。
class FracturedModel
{
public:
    FracturedModel() = default;
    ~FracturedModel();

    // D3Dバッファを持つのでコピーさせない(二重解放防止)
    FracturedModel(const FracturedModel&) = delete;
    FracturedModel& operator=(const FracturedModel&) = delete;

    // OBJを読み込んで破片に分割し、VB/IBを作る。ロード時に1回だけ呼ぶ。
    bool Build(Renderer& renderer, const std::string& objPath, int fragmentCount);

    // 撃墜の瞬間に1回呼ぶ。各破片を自機の位置・姿勢に置いて放射状に飛ばす。
    void Explode(const DirectX::XMFLOAT3& planePos, DirectX::XMVECTOR planeRot,
                 const DirectX::XMFLOAT3& planeVel, float modelScale);

    // 落下・回転を進める。seaLevelを下回った破片は消え、その位置をoutSplashesへ積む。
    // 波紋を打つのは呼び出し側(WaveSimへの依存をここに持ち込まないため)。
    void Update(float dt, float seaLevel, std::vector<DirectX::XMFLOAT3>& outSplashes);

    void Draw(Renderer& renderer,
              const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj,
              ID3D11ShaderResourceView* texture, ID3D11SamplerState* sampler,
              float modelScale);

    // Explode済みで、まだ描くべき破片が残っているか
    bool IsActive() const { return active; }
    int  GetFragmentCount() const { return (int)fragments.size(); }

    // ---- 調整パラメータ(ImGuiから触る) ----
    float burstSpeed      = 12.0f; // 機体中心から外向きに飛ぶ初速
    float burstJitter     = 4.0f;  // 初速に足すランダム成分
    float inheritVelocity = 0.5f;  // 自機の速度を何割引き継ぐか
    float gravity         = 20.0f; // 落下加速度
    float maxAngularSpeed = 6.0f;  // 回転の角速度の上限(rad/s)
    float lifeTime        = 4.0f;  // 着水しなくてもこの秒数で消す

private:
    struct Fragment
    {
        // ---- ロード時に決まる(不変) ----
        UINT startIndex = 0;
        UINT indexCount = 0;
        DirectX::XMFLOAT3 centroid = { 0.0f, 0.0f, 0.0f }; // モデル座標での重心。頂点はここを原点に置き直してある

        // ---- Explodeで初期化し、Updateで動く ----
        DirectX::XMFLOAT3 pos    = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT3 vel    = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4 rot    = { 0.0f, 0.0f, 0.0f, 1.0f }; // XMVECTORはstd::vectorに入れるとアライメントが面倒なので浮動小数で持つ
        DirectX::XMFLOAT3 angVel = { 0.0f, 0.0f, 0.0f };
        bool alive = false;
    };

    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    std::vector<Fragment> fragments;
    bool  active = false;
    float elapsed = 0.0f;
};
