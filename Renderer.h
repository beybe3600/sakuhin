#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <vector>
#include "Particle.h"
using namespace DirectX;

struct MatrixBuffer
{
    XMMATRIX world;
    XMMATRIX view;
    XMMATRIX proj;
};




class Renderer
{
public:
    struct ModelVertex   // テクスチャ付き板・モデル用
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT2 uv;
    };

    struct Vertex        // グリッドや色付きキューブ用
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT3 color;
        DirectX::XMFLOAT2 uv;
    };
    struct SpeedLineBuffer
    {
        float intensity;
        float time;
        float aspect;
        float padding;
    };

    struct RadialBlurBuffer
    {
        float centerX;
        float centerY;
        float blurStrength;
        int   sampleCount;
    };
    struct SmokeBuffer
    {
        float colorR, colorG, colorB;
        float alpha;
    };
    Renderer();
    ~Renderer();

    bool Init(HWND hwnd, int width = 1280, int height = 720);
    void Begin();
    void End();

   
    struct CloudBuffer
    {
        float coverage;   // 雲の量 (0.0=快晴 ~ 1.0=曇天)
        float scale;      // ノイズのスケール（大きいほど雲が細かくなる）
        float softness;   // 雲の輪郭のやわらかさ
        float layerAlpha;   
        float offsetX;      
        float offsetY;
        float padding1;
        float padding2;
    };
    void DrawFlameParticles(
        const std::vector<FlameParticle>& particles,
        const DirectX::XMMATRIX& view,
        const DirectX::XMMATRIX& proj,
        const DirectX::XMVECTOR& shipForward);


    void DrawTexturedMesh(
        ID3D11Buffer* vertexBuffer,
        ID3D11Buffer* indexBuffer,
        UINT indexCount,
        ID3D11ShaderResourceView* texture,
        ID3D11SamplerState* sampler
    );

    void CreateSmokeMesh();
    void LoadSmokeShader();
    void DrawSmokeParticles(
        const std::vector<SmokeParticle>& particles,
        const DirectX::XMMATRIX& view,
        const DirectX::XMMATRIX& proj);

    // 行列定数バッファ
    void SetMatrix(const MatrixBuffer& mb);

    // グリッド
    void CreateGrid();
    void DrawGrid();



    // 空・海の板（SkyPlanes）
    void CreateSkyPlanes();
    bool LoadSkyTextures(const wchar_t* topPath, const wchar_t* bottomPath);
    void DrawSkyTop();
    void DrawSkyBottom();

    void CreateBulletMesh();
    void DrawBullet();

    // 共通テクスチャ読み込み
    bool LoadTexture(const wchar_t* path,
        ID3D11ShaderResourceView** outSRV,
        ID3D11SamplerState** outSampler);

    void CreateFlameMesh();
    void DrawFlame();
    bool LoadFlameTexture(const wchar_t* path); 
    void LoadSpeedLineShader();
    void DrawSpeedLines(float intensity, float time);
    void CreateEngineGlowMesh();
    void DrawEngineGlow();
    bool CreateSpeedLineRenderTarget();
    void LoadBlurShader();
    void LoadCloudShader();
    void DrawClouds(float centerX, float baseY, float centerZ,
        const XMMATRIX& view, const XMMATRIX& proj);
private:
    void LoadModelShader();
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTarget();
    bool CreateDepthStencil();
    void CreateCube();        // 色付きキューブ（テスト用）
    bool CreateStates();
    void SetViewport();
    void LoadShader();        // 基本カラーシェーダ


private:
    int m_width = 1280;
    int m_height = 720;

public:
    // デバイス関連
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;

    // レンダーターゲット・深度
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;

    // ステート
    ID3D11RasterizerState* rasterState = nullptr;
    ID3D11DepthStencilState* depthState = nullptr;
    ID3D11BlendState* blendState = nullptr;

    // キューブ用
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;

    // 基本カラーシェーダ
    ID3D11VertexShader* vertexShader = nullptr;
    ID3D11PixelShader* pixelShader = nullptr;
    ID3D11InputLayout* inputLayout = nullptr;

    ID3D11DepthStencilState* depthStateSky = nullptr;

    ID3D11VertexShader* speedLineVertexShader = nullptr;
    ID3D11PixelShader* speedLinePixelShader = nullptr;
    ID3D11Buffer* speedLineCB = nullptr;
    ID3D11DepthStencilState* depthStateUI = nullptr; // 深度を無視するUI/オーバーレイ用
    // SpeedLine用オフスクリーンRT
    ID3D11Texture2D* speedLineRTTexture = nullptr;
    ID3D11RenderTargetView* speedLineRTV = nullptr;
    ID3D11ShaderResourceView* speedLineSRV = nullptr;
    ID3D11SamplerState* speedLineSampler = nullptr;

    // ブラーパス用シェーダー・定数バッファ
    ID3D11VertexShader* blurVertexShader = nullptr;
    ID3D11PixelShader* blurPixelShader = nullptr;
    ID3D11Buffer* blurCB = nullptr;
    // 行列定数バッファ
    ID3D11Buffer* matrixBuffer = nullptr;

    // グリッド
    ID3D11Buffer* gridVertexBuffer = nullptr;
    UINT gridVertexCount = 0;

    // モデル（テクスチャ付き）
    ID3D11VertexShader* modelVertexShader = nullptr;
    ID3D11PixelShader* modelPixelShader = nullptr;
    ID3D11InputLayout* modelInputLayout = nullptr;
    

    // 空の板
    ID3D11Buffer* skyTopVertexBuffer = nullptr;
    ID3D11Buffer* skyTopIndexBuffer = nullptr;
    UINT skyTopIndexCount = 0;
    ID3D11ShaderResourceView* skyTopTexture = nullptr;
    ID3D11SamplerState* skyTopSampler = nullptr;

    // 海の板
    ID3D11Buffer* skyBottomVertexBuffer = nullptr;
    ID3D11Buffer* skyBottomIndexBuffer = nullptr;
    UINT skyBottomIndexCount = 0;
    ID3D11ShaderResourceView* skyBottomTexture = nullptr;
    ID3D11SamplerState* skyBottomSampler = nullptr;

    ID3D11RasterizerState* rasterStateNoCull = nullptr;

    //自機の発射する弾
    ID3D11Buffer* bulletVertexBuffer = nullptr;
    ID3D11Buffer* bulletIndexBuffer = nullptr;
    UINT bulletIndexCount = 0;
    //ジェットの煙
    ID3D11Buffer* smokeVertexBuffer = nullptr;
    ID3D11Buffer* smokeIndexBuffer = nullptr;
    UINT smokeIndexCount = 0;
    ID3D11PixelShader* smokePixelShader = nullptr;
    ID3D11Buffer* smokeCB = nullptr;

    //火柱
    ID3D11Buffer* flameVertexBuffer = nullptr;
    ID3D11Buffer* flameIndexBuffer = nullptr;
    UINT flameIndexCount = 0;
    ID3D11ShaderResourceView* flameTexture = nullptr;
    ID3D11SamplerState* flameSampler = nullptr;

    ID3D11PixelShader* cloudPixelShader = nullptr;
    ID3D11Buffer* cloudCB = nullptr;

    // エンジン発光
    ID3D11Buffer* glowVertexBuffer = nullptr;
    ID3D11Buffer* glowIndexBuffer = nullptr;
    UINT glowIndexCount = 0;
    ID3D11BlendState* blendStateAdditive = nullptr;

    ID3D11Buffer* flameParticleBuffer = nullptr;

    ID3D11DepthStencilState* depthStateNoWrite = nullptr; // 半透明パーティクル用
};
