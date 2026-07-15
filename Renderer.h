#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <vector>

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

    Renderer();
    ~Renderer();

    bool Init(HWND hwnd, int width = 1280, int height = 720);
    void Begin();
    void Draw();          // キューブ描画（テスト用）
    void End();

    // モデル（戦闘機など）用
    void CreateModelBuffers(const std::vector<ModelVertex>& vertices,
        const std::vector<uint32_t>& indices);
    bool LoadModelTexture(const wchar_t* path);
    void DrawModel();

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

    // 共通テクスチャ読み込み
    bool LoadTexture(const wchar_t* path,
        ID3D11ShaderResourceView** outSRV,
        ID3D11SamplerState** outSampler);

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

    // 行列定数バッファ
    ID3D11Buffer* matrixBuffer = nullptr;

    // グリッド
    ID3D11Buffer* gridVertexBuffer = nullptr;
    UINT gridVertexCount = 0;

    // モデル（テクスチャ付き）
    ID3D11VertexShader* modelVertexShader = nullptr;
    ID3D11PixelShader* modelPixelShader = nullptr;
    ID3D11InputLayout* modelInputLayout = nullptr;
    ID3D11Buffer* modelVertexBuffer = nullptr;
    ID3D11Buffer* modelIndexBuffer = nullptr;
    UINT modelIndexCount = 0;
    ID3D11ShaderResourceView* modelTexture = nullptr;
    ID3D11SamplerState* modelSampler = nullptr;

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
};
