#include "Renderer.h"
#include <vector>
#include "FileUtil.h"
#include <WICTextureLoader.h>

Renderer::Renderer()
{

}

Renderer::~Renderer()
{
    // DirectXリソースの解放
    // メモリリーク防止

    // ★モデル系（自機専用データは削除。パイプライン共通部分のみ残す）
    if (modelInputLayout)    modelInputLayout->Release();
    if (modelPixelShader)    modelPixelShader->Release();
    if (modelVertexShader)   modelVertexShader->Release();

    // グリッド
    if (gridVertexBuffer)    gridVertexBuffer->Release();

    // SkyPlanes
    if (skyTopVertexBuffer)  skyTopVertexBuffer->Release();
    if (skyTopIndexBuffer)   skyTopIndexBuffer->Release();
    if (skyTopTexture)       skyTopTexture->Release();
    if (skyTopSampler)       skyTopSampler->Release();

    if (skyBottomVertexBuffer) skyBottomVertexBuffer->Release();
    if (skyBottomIndexBuffer)  skyBottomIndexBuffer->Release();
    if (skyBottomTexture)      skyBottomTexture->Release();
    if (skyBottomSampler)      skyBottomSampler->Release();

    
    if (cloudPixelShader) cloudPixelShader->Release();
    if (cloudCB)           cloudCB->Release();

    // キューブ・共通
    if (vertexBuffer)        vertexBuffer->Release();
    if (indexBuffer)         indexBuffer->Release();
    if (matrixBuffer)        matrixBuffer->Release();
    if (inputLayout)         inputLayout->Release();
    if (vertexShader)        vertexShader->Release();
    if (pixelShader)         pixelShader->Release();

    if (smokeVertexBuffer) smokeVertexBuffer->Release();
    if (smokeIndexBuffer)  smokeIndexBuffer->Release();
    if (smokePixelShader)  smokePixelShader->Release();
    if (smokeCB)            smokeCB->Release();

    // ステート類
    if (blendStateAdditive)  blendStateAdditive->Release();
    if (blendState)          blendState->Release();
    if (depthStateSky)       depthStateSky->Release();
    if (depthState)          depthState->Release();
    if (rasterStateNoCull)   rasterStateNoCull->Release();
    if (rasterState)         rasterState->Release();

    // 弾
    if (bulletVertexBuffer)  bulletVertexBuffer->Release();
    if (bulletIndexBuffer)   bulletIndexBuffer->Release();

    // 炎メッシュ
    if (flameTexture)        flameTexture->Release();
    if (flameSampler)        flameSampler->Release();
    if (flameVertexBuffer)   flameVertexBuffer->Release();
    if (flameIndexBuffer)    flameIndexBuffer->Release();

    if (speedLineCB)            speedLineCB->Release();
    if (speedLinePixelShader)   speedLinePixelShader->Release();
    if (speedLineVertexShader)  speedLineVertexShader->Release();
    if (depthStateUI)           depthStateUI->Release();

    if (speedLineRTTexture)     speedLineRTTexture->Release();
    if (speedLineRTV)           speedLineRTV->Release();
    if (speedLineSRV)           speedLineSRV->Release();
    if (speedLineSampler)       speedLineSampler->Release();

    if (blurCB)                 blurCB->Release();
    if (blurPixelShader)        blurPixelShader->Release();
    if (blurVertexShader)       blurVertexShader->Release();

    if (depthStateNoWrite) depthStateNoWrite->Release();

    // エンジン光
    if (glowVertexBuffer)    glowVertexBuffer->Release();
    if (glowIndexBuffer)     glowIndexBuffer->Release();

    // RTV/DSV
    if (dsv)                 dsv->Release();
    if (rtv)                 rtv->Release();

    // コンテキスト → スワップチェーン → デバイスの順で解放
    if (context)             context->Release();
    if (swapChain)           swapChain->Release();
    if (device)              device->Release();
}

bool Renderer::Init(HWND hwnd, int width, int height)
{
    m_width = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hwnd)) return false;
    if (!CreateRenderTarget())           return false;
    if (!CreateDepthStencil())           return false;
    if (!CreateStates())                 return false;

    // 行列用の定数バッファ作成
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(MatrixBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    device->CreateBuffer(&bd, nullptr, &matrixBuffer);
    if (!CreateSpeedLineRenderTarget()) return false;
    LoadBlurShader();
    LoadShader();        // 色付きシェーダー
    LoadModelShader();   // テクスチャ付きシェーダー（自機・敵機・炎・空・海 共通）
    LoadSpeedLineShader();
    LoadCloudShader();

    CreateCube();
    CreateSkyPlanes();
    CreateGrid();
    CreateBulletMesh();
    CreateFlameMesh();
    CreateEngineGlowMesh();
    CreateEngineGlowMesh();
    CreateSmokeMesh();
    LoadSmokeShader();
    SetViewport();
    return true;
}

void Renderer::SetMatrix(const MatrixBuffer& mb)
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(matrixBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);

    memcpy(mapped.pData, &mb, sizeof(MatrixBuffer));

    context->Unmap(matrixBuffer, 0);

    context->VSSetConstantBuffers(0, 1, &matrixBuffer);
}

void Renderer::CreateBulletMesh()
{
    const float s = 0.1f;
    XMFLOAT3 bulletColor = { 1.0f, 0.9f, 0.2f };

    Vertex verts[] =
    {
        { {-s, -s, -s}, bulletColor, {0.0f, 0.0f} },
        { {-s,  s, -s}, bulletColor, {0.0f, 0.0f} },
        { { s,  s, -s}, bulletColor, {0.0f, 0.0f} },
        { { s, -s, -s}, bulletColor, {0.0f, 0.0f} },
        { {-s, -s,  s}, bulletColor, {0.0f, 0.0f} },
        { {-s,  s,  s}, bulletColor, {0.0f, 0.0f} },
        { { s,  s,  s}, bulletColor, {0.0f, 0.0f} },
        { { s, -s,  s}, bulletColor, {0.0f, 0.0f} },
    };

    uint32_t idx[] =
    {
        0,1,2, 0,2,3,
        4,6,5, 4,7,6,
        4,5,1, 4,1,0,
        3,2,6, 3,6,7,
        1,5,6, 1,6,2,
        4,0,3, 4,3,7
    };

    bulletIndexCount = _countof(idx);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(verts);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts };
    device->CreateBuffer(&vbd, &vinit, &bulletVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(idx);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx };
    device->CreateBuffer(&ibd, &iinit, &bulletIndexBuffer);
}

void Renderer::CreateFlameMesh()
{
    const float w = 0.4f;
    const float h = 0.5f;

    const float uMin = 0.0f;
    const float uMax = 0.55f;

    ModelVertex verts[] =
    {
        { {-w, -h, 0.0f}, {uMax, 0.0f} },
        { { w, -h, 0.0f}, {uMax, 1.0f} },
        { { w,  0.0f, 0.0f}, {uMin, 1.0f} },
        { {-w,  0.0f, 0.0f}, {uMin, 0.0f} },
    };
    uint32_t idx[] = { 0,1,2, 0,2,3 };

    flameIndexCount = _countof(idx);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(verts);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts };
    device->CreateBuffer(&vbd, &vinit, &flameVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(idx);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx };
    device->CreateBuffer(&ibd, &iinit, &flameIndexBuffer);
}

void Renderer::DrawFlame()
{
    // 炎メッシュ単体描画（通常はアルファブレンド）
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    context->PSSetShaderResources(0, 1, &flameTexture);
    context->PSSetSamplers(0, 1, &flameSampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &flameVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(flameIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(flameIndexCount, 0, 0);

    // ブレンドステートを通常に戻す
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
}

bool Renderer::LoadFlameTexture(const wchar_t* path)
{
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, context, path, nullptr, &flameTexture);
    if (FAILED(hr))
    {
        OutputDebugStringA("炎テクスチャ読み込み失敗\n");
        return false;
    }

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = 0.0f;
    sd.MinLOD = 0.0f;

    hr = device->CreateSamplerState(&sd, &flameSampler);
    return SUCCEEDED(hr);
}

void Renderer::CreateEngineGlowMesh()
{
    const int   segments = 8;
    const float radius = 0.35f;

    XMFLOAT3 centerColor = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 edgeColor = { 0.02f, 0.01f, 0.0f };

    std::vector<Vertex>   verts;
    std::vector<uint32_t> idx;

    verts.push_back({ {0.0f, 0.0f, 0.0f}, centerColor, {0.0f, 0.0f} });

    for (int i = 0; i < segments; i++)
    {
        float angle = (XM_2PI / segments) * i;
        float x = cosf(angle) * radius;
        float y = sinf(angle) * radius;
        verts.push_back({ {x, y, 0.0f}, edgeColor, {0.0f, 0.0f} });
    }
    for (int i = 0; i < segments; i++)
    {
        idx.push_back(0);
        idx.push_back(1 + i);
        idx.push_back(1 + (i + 1) % segments);
    }

    glowIndexCount = (UINT)idx.size();

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(Vertex) * verts.size());
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts.data() };
    device->CreateBuffer(&vbd, &vinit, &glowVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = (UINT)(sizeof(uint32_t) * idx.size());
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx.data() };
    device->CreateBuffer(&ibd, &iinit, &glowIndexBuffer);
}

void Renderer::DrawEngineGlow()
{
    // エンジン光は加算合成
    context->OMSetBlendState(blendStateAdditive, nullptr, 0xFFFFFFFF);

    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);
    context->IASetInputLayout(inputLayout);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &glowVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(glowIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(glowIndexCount, 0, 0);

    // ブレンドステートを通常に戻す
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
}

void Renderer::DrawBullet()
{
    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);
    context->IASetInputLayout(inputLayout);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &bulletVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(bulletIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->DrawIndexed(bulletIndexCount, 0, 0);
}

void Renderer::CreateSkyPlanes()
{
    const float size = 1000.0f;
    const float uvTile = 1.0f;

    // 空の板
    ModelVertex skyVerts[] =
    {
        { {-size, 0.0f, -size}, {0.0f, 0.0f} },
        { { size, 0.0f, -size}, {uvTile, 0.0f} },
        { { size, 0.0f,  size}, {uvTile, uvTile} },
        { {-size, 0.0f,  size}, {0.0f, uvTile} },
    };
    uint32_t skyIdx[] = { 0,1,2, 0,2,3 };
    skyTopIndexCount = _countof(skyIdx);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(skyVerts);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ skyVerts };
    device->CreateBuffer(&vbd, &vinit, &skyTopVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(skyIdx);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ skyIdx };
    device->CreateBuffer(&ibd, &iinit, &skyTopIndexBuffer);

    // 海の板
    ModelVertex seaVerts[] =
    {
        { {-size, 0.0f, -size}, {0.0f, 0.0f} },
        { { size, 0.0f, -size}, {uvTile, 0.0f} },
        { { size, 0.0f,  size}, {uvTile, uvTile} },
        { {-size, 0.0f,  size}, {0.0f, uvTile} },
    };
    uint32_t seaIdx[] = { 0,1,2, 0,2,3 };
    skyBottomIndexCount = _countof(seaIdx);

    D3D11_BUFFER_DESC vbd2{};
    vbd2.Usage = D3D11_USAGE_DEFAULT;
    vbd2.ByteWidth = sizeof(seaVerts);
    vbd2.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit2{ seaVerts };
    device->CreateBuffer(&vbd2, &vinit2, &skyBottomVertexBuffer);

    D3D11_BUFFER_DESC ibd2{};
    ibd2.Usage = D3D11_USAGE_DEFAULT;
    ibd2.ByteWidth = sizeof(seaIdx);
    ibd2.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit2{ seaIdx };
    device->CreateBuffer(&ibd2, &iinit2, &skyBottomIndexBuffer);
}

bool Renderer::LoadSkyTextures(const wchar_t* topPath, const wchar_t* bottomPath)
{
    bool ok1 = LoadTexture(topPath, &skyTopTexture, &skyTopSampler);
    bool ok2 = LoadTexture(bottomPath, &skyBottomTexture, &skyBottomSampler);
    return ok1 && ok2;
}

void Renderer::DrawSkyTop()
{
    // 裏面も描画
    context->RSSetState(rasterStateNoCull);
    // 深度は常に通す（空は常に背景）
    context->OMSetDepthStencilState(depthStateSky, 1);

    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    context->PSSetShaderResources(0, 1, &skyTopTexture);
    context->PSSetSamplers(0, 1, &skyTopSampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &skyTopVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(skyTopIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(skyTopIndexCount, 0, 0);

    // 元に戻す
    context->RSSetState(rasterState);
    context->OMSetDepthStencilState(depthState, 1);
}

void Renderer::DrawSkyBottom()
{
    context->RSSetState(rasterStateNoCull);
    context->OMSetDepthStencilState(depthStateSky, 1);

    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    context->PSSetShaderResources(0, 1, &skyBottomTexture);
    context->PSSetSamplers(0, 1, &skyBottomSampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &skyBottomVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(skyBottomIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(skyBottomIndexCount, 0, 0);

    context->RSSetState(rasterState);
    context->OMSetDepthStencilState(depthState, 1);
}

void Renderer::CreateGrid()
{
    std::vector<Vertex> lines;

    const int   halfSize = 20;
    const float spacing = 1.0f;
    XMFLOAT3 gridColor = { 0.5f, 0.5f, 0.5f };
    XMFLOAT3 axisColorX = { 1.0f, 0.0f, 0.0f };
    XMFLOAT3 axisColorZ = { 0.0f, 0.0f, 1.0f };

    for (int i = -halfSize; i <= halfSize; i++)
    {
        float pos = i * spacing;

        XMFLOAT3 colA = (i == 0) ? axisColorZ : gridColor;
        lines.push_back({ { pos, 0.0f, -halfSize * spacing }, colA, {0.0f, 0.0f} });
        lines.push_back({ { pos, 0.0f,  halfSize * spacing }, colA, {0.0f, 0.0f} });

        XMFLOAT3 colB = (i == 0) ? axisColorX : gridColor;
        lines.push_back({ { -halfSize * spacing, 0.0f, pos }, colB, {0.0f, 0.0f} });
        lines.push_back({ {  halfSize * spacing, 0.0f, pos }, colB, {0.0f, 0.0f} });
    }

    gridVertexCount = (UINT)lines.size();

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(Vertex) * lines.size());
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = lines.data();

    device->CreateBuffer(&vbd, &vinit, &gridVertexBuffer);
}

void Renderer::DrawGrid()
{
    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);
    context->IASetInputLayout(inputLayout);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &gridVertexBuffer, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

    context->Draw(gridVertexCount, 0);

    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

bool Renderer::CreateDeviceAndSwapChain(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Width = m_width;
    sd.BufferDesc.Height = m_height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = 0x00000020UL;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = 0;

    UINT flags = D3D11_CREATE_DEVICE_DEBUG;

    D3D_FEATURE_LEVEL levels[] =
    {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };
    D3D_FEATURE_LEVEL obtained{};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        levels,
        _countof(levels),
        D3D11_SDK_VERSION,
        &sd,
        &swapChain,
        &device,
        &obtained,
        &context
    );

    if (FAILED(hr))
    {
        char buf[256];
        sprintf_s(buf, "HW D3D11CreateDeviceAndSwapChain failed: 0x%08X\n", hr);
        OutputDebugStringA(buf);

        hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            flags,
            levels,
            _countof(levels),
            D3D11_SDK_VERSION,
            &sd,
            &swapChain,
            &device,
            &obtained,
            &context
        );

        if (FAILED(hr))
        {
            sprintf_s(buf, "WARP D3D11CreateDeviceAndSwapChain failed: 0x%08X\n", hr);
            OutputDebugStringA(buf);
            return false;
        }
    }

    return true;
}

bool Renderer::CreateRenderTarget()
{
    ID3D11Texture2D* backBuffer = nullptr;
    HRESULT hr = swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuffer);
    if (FAILED(hr)) return false;

    hr = device->CreateRenderTargetView(backBuffer, nullptr, &rtv);
    backBuffer->Release();

    return SUCCEEDED(hr);
}

bool Renderer::CreateDepthStencil()
{
    D3D11_TEXTURE2D_DESC depthDesc{};
    depthDesc.Width = m_width;
    depthDesc.Height = m_height;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.SampleDesc.Quality = 0;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    ID3D11Texture2D* depthBuffer = nullptr;
    HRESULT hr = device->CreateTexture2D(&depthDesc, nullptr, &depthBuffer);
    if (FAILED(hr)) return false;

    hr = device->CreateDepthStencilView(depthBuffer, nullptr, &dsv);
    depthBuffer->Release();

    if (FAILED(hr)) return false;

    context->OMSetRenderTargets(1, &rtv, dsv);
    return true;
}

void Renderer::CreateCube()
{
    Vertex cubeVertices[] =
    {
        // 前面
        { {-1, -1, -1}, {0.2f,0.4f,0.8f}, {0.0f,0.0f} },
        { {-1,  1, -1}, {0.2f,0.6f,0.9f}, {0.0f,0.0f} },
        { { 1,  1, -1}, {0.1f,0.3f,0.7f}, {0.0f,0.0f} },
        { { 1, -1, -1}, {0.1f,0.2f,0.5f}, {0.0f,0.0f} },

        // 背面
        { {-1, -1,  1}, {1,0,1},         {0.0f,0.0f} },
        { {-1,  1,  1}, {0,1,1},         {0.0f,0.0f} },
        { { 1,  1,  1}, {1,1,1},         {0.0f,0.0f} },
        { { 1, -1,  1}, {0.5f,0.5f,0.5f},{0.0f,0.0f} },
    };

    uint32_t cubeIndices[] =
    {
        0,1,2, 0,2,3,
        4,6,5, 4,7,6,
        4,5,1, 4,1,0,
        3,2,6, 3,6,7,
        1,5,6, 1,6,2,
        4,0,3, 4,3,7
    };

    indexCount = _countof(cubeIndices);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(cubeVertices);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = cubeVertices;

    device->CreateBuffer(&vbd, &vinit, &vertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(cubeIndices);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;

    D3D11_SUBRESOURCE_DATA iinit{};
    iinit.pSysMem = cubeIndices;

    device->CreateBuffer(&ibd, &iinit, &indexBuffer);
}

bool Renderer::CreateSpeedLineRenderTarget()
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = m_width;
    desc.Height = m_height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &speedLineRTTexture)))
        return false;
    if (FAILED(device->CreateRenderTargetView(speedLineRTTexture, nullptr, &speedLineRTV)))
        return false;
    if (FAILED(device->CreateShaderResourceView(speedLineRTTexture, nullptr, &speedLineSRV)))
        return false;

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = 0.0f;

    if (FAILED(device->CreateSamplerState(&sd, &speedLineSampler)))
        return false;

    return true;
}

void Renderer::LoadBlurShader()
{
    std::vector<char> vsData = LoadFile("RadialBlurVS.cso");
    std::vector<char> psData = LoadFile("RadialBlurPS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &blurVertexShader);
    if (FAILED(hr)) OutputDebugStringA("RadialBlur VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &blurPixelShader);
    if (FAILED(hr)) OutputDebugStringA("RadialBlur PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(RadialBlurBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &blurCB);
}

void Renderer::LoadCloudShader()
{
    std::vector<char> psData = LoadFile("CloudPS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &cloudPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Cloud PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(CloudBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &cloudCB);
}

void Renderer::LoadSpeedLineShader()
{
    std::vector<char> vsData = LoadFile("SpeedLineVS.cso");
    std::vector<char> psData = LoadFile("SpeedLinePS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &speedLineVertexShader);
    if (FAILED(hr)) OutputDebugStringA("SpeedLine VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &speedLinePixelShader);
    if (FAILED(hr)) OutputDebugStringA("SpeedLine PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SpeedLineBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &speedLineCB);
}

void Renderer::DrawSpeedLines(float intensity, float time)
{
    if (intensity <= 0.001f) return;

    // --- パス1: 集中線をオフスクリーンRTに描画 ---
    float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    context->ClearRenderTargetView(speedLineRTV, clearColor);
    context->OMSetRenderTargets(1, &speedLineRTV, nullptr);

    SpeedLineBuffer cb{};
    cb.intensity = intensity;
    cb.time = time;
    cb.aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    cb.padding = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(speedLineCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(speedLineCB, 0);
    context->PSSetConstantBuffers(0, 1, &speedLineCB);

    context->OMSetDepthStencilState(depthStateUI, 1);
    // このパスはRTへの単純上書きでよいのでブレンド無効相当でも可
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    context->VSSetShader(speedLineVertexShader, nullptr, 0);
    context->PSSetShader(speedLinePixelShader, nullptr, 0);
    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(3, 0);

    // --- パス2: ブラーをかけてバックバッファに合成 ---
    context->OMSetRenderTargets(1, &rtv, dsv); // 通常のバックバッファに戻す

    RadialBlurBuffer bcb{};
    bcb.centerX = 0.5f;
    bcb.centerY = 0.45f; // スクショの消失点に合わせて調整
    bcb.blurStrength = 0.06f;
    bcb.sampleCount = 12;

    context->Map(blurCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &bcb, sizeof(bcb));
    context->Unmap(blurCB, 0);
    context->PSSetConstantBuffers(0, 1, &blurCB);

    context->PSSetShaderResources(0, 1, &speedLineSRV);
    context->PSSetSamplers(0, 1, &speedLineSampler);

    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF); // アルファ合成でジェットに重ねる
    context->VSSetShader(blurVertexShader, nullptr, 0);
    context->PSSetShader(blurPixelShader, nullptr, 0);
    context->Draw(3, 0);

    context->OMSetDepthStencilState(depthState, 1);

    // 次フレームのためSRVバインド解除(RTとSRVの同時バインド警告回避)
    ID3D11ShaderResourceView* nullSRV = nullptr;
    context->PSSetShaderResources(0, 1, &nullSRV);
}

bool Renderer::CreateStates()
{
    // ラスタライザーステート
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_BACK;

    if (FAILED(device->CreateRasterizerState(&rs, &rasterState)))
        return false;

    D3D11_RASTERIZER_DESC rsNoCull{};
    rsNoCull.FillMode = D3D11_FILL_SOLID;
    rsNoCull.CullMode = D3D11_CULL_NONE;
    if (FAILED(device->CreateRasterizerState(&rsNoCull, &rasterStateNoCull)))
        return false;

    context->RSSetState(rasterState);

    // 深度ステンシルステート（通常）
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS;

    if (FAILED(device->CreateDepthStencilState(&ds, &depthState)))
        return false;

    D3D11_DEPTH_STENCIL_DESC dsUI{};
    dsUI.DepthEnable = FALSE;
    dsUI.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsUI.DepthFunc = D3D11_COMPARISON_ALWAYS;
    if (FAILED(device->CreateDepthStencilState(&dsUI, &depthStateUI)))
        return false;
    D3D11_DEPTH_STENCIL_DESC dsNoWrite{};
    dsNoWrite.DepthEnable = TRUE;
    dsNoWrite.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsNoWrite.DepthFunc = D3D11_COMPARISON_LESS;
    if (FAILED(device->CreateDepthStencilState(&dsNoWrite, &depthStateNoWrite)))
        return false;
    context->OMSetDepthStencilState(depthState, 1);

    // 深度ステンシルステート（空・海用：常に通す）
    D3D11_DEPTH_STENCIL_DESC dsSky = ds;
    dsSky.DepthFunc = D3D11_COMPARISON_ALWAYS;
    dsSky.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(device->CreateDepthStencilState(&dsSky, &depthStateSky)))
        return false;

    // ブレンドステート（通常アルファ）
    D3D11_BLEND_DESC bd{};
    bd.AlphaToCoverageEnable = FALSE;
    bd.IndependentBlendEnable = FALSE;

    auto& rt = bd.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha = D3D11_BLEND_ONE;
    rt.DestBlendAlpha = D3D11_BLEND_ZERO;
    rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    if (FAILED(device->CreateBlendState(&bd, &blendState)))
        return false;

    // 加算合成ブレンドステート
    D3D11_BLEND_DESC bdAdd{};
    bdAdd.AlphaToCoverageEnable = FALSE;
    bdAdd.IndependentBlendEnable = FALSE;

    auto& rtAdd = bdAdd.RenderTarget[0];
    rtAdd.BlendEnable = TRUE;
    rtAdd.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    rtAdd.DestBlend = D3D11_BLEND_ONE;
    rtAdd.BlendOp = D3D11_BLEND_OP_ADD;
    rtAdd.SrcBlendAlpha = D3D11_BLEND_ONE;
    rtAdd.DestBlendAlpha = D3D11_BLEND_ZERO;
    rtAdd.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rtAdd.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    if (FAILED(device->CreateBlendState(&bdAdd, &blendStateAdditive)))
        return false;

    // 初期は通常ブレンド
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    return true;
}

void Renderer::LoadShader()
{
    std::vector<char> vsData = LoadFile("VertexShader.cso");
    std::vector<char> psData = LoadFile("PixelShader.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &vertexShader);
    if (FAILED(hr)) OutputDebugStringA("VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &pixelShader);
    if (FAILED(hr)) OutputDebugStringA("PS 作成失敗\n");

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    hr = device->CreateInputLayout(layout, 3, vsData.data(), vsData.size(), &inputLayout);
    if (FAILED(hr)) OutputDebugStringA("InputLayout 作成失敗\n");
}

bool Renderer::LoadTexture(const wchar_t* path,
    ID3D11ShaderResourceView** outSRV,
    ID3D11SamplerState** outSampler)
{
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, context, path, nullptr, outSRV);
    if (FAILED(hr))
    {
        OutputDebugStringA("テクスチャ読み込み失敗\n");
        return false;
    }

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;

    hr = device->CreateSamplerState(&sd, outSampler);
    return SUCCEEDED(hr);
}

void Renderer::LoadModelShader()
{
    std::vector<char> vsData = LoadFile("VertexShader_Textured.cso");
    std::vector<char> psData = LoadFile("PixelShader_Textured.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &modelVertexShader);
    if (FAILED(hr)) OutputDebugStringA("Model VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &modelPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Model PS 作成失敗\n");

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    hr = device->CreateInputLayout(layout, 2, vsData.data(), vsData.size(), &modelInputLayout);
    if (FAILED(hr)) OutputDebugStringA("Model InputLayout 作成失敗\n");
}

//  LoadModelTexture() は削除（Model::LoadTexture()に統合されたため）
//  DrawModel() は削除（DrawTexturedMesh()と完全に同じ処理だったため）

void Renderer::SetViewport()
{
    D3D11_VIEWPORT vp{};
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;
    vp.Width = static_cast<float>(m_width);
    vp.Height = static_cast<float>(m_height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;

    context->RSSetViewports(1, &vp);
}


void Renderer::Begin()
{
    float clearColor[4] = { 0.1f, 0.1f, 0.15f, 1.0f }; // 背景色
    context->ClearRenderTargetView(rtv, clearColor);
    context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

void Renderer::DrawTexturedMesh(
    ID3D11Buffer* vertexBuffer,
    ID3D11Buffer* indexBuffer,
    UINT indexCount,
    ID3D11ShaderResourceView* texture,
    ID3D11SamplerState* sampler)
{
    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    context->PSSetShaderResources(0, 1, &texture);
    context->PSSetSamplers(0, 1, &sampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->DrawIndexed(indexCount, 0, 0);
}

void Renderer::CreateSmokeMesh()
{
    const float s = 0.5f;

    ModelVertex verts[] =
    {
        { {-s, -s, 0.0f}, {0.0f, 1.0f} },
        { { s, -s, 0.0f}, {1.0f, 1.0f} },
        { { s,  s, 0.0f}, {1.0f, 0.0f} },
        { {-s,  s, 0.0f}, {0.0f, 0.0f} },
    };
    uint32_t idx[] = { 0,1,2, 0,2,3 };

    smokeIndexCount = _countof(idx);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(verts);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts };
    device->CreateBuffer(&vbd, &vinit, &smokeVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(idx);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx };
    device->CreateBuffer(&ibd, &iinit, &smokeIndexBuffer);
}

void Renderer::LoadSmokeShader()
{
    std::vector<char> psData = LoadFile("SmokePS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &smokePixelShader);
    if (FAILED(hr)) OutputDebugStringA("Smoke PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SmokeBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &smokeCB);
}

void Renderer::DrawClouds(float centerX, float baseY, float centerZ,
    const XMMATRIX& view, const XMMATRIX& proj)
{
    context->RSSetState(rasterStateNoCull);
    context->OMSetDepthStencilState(depthStateSky, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(cloudPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &skyTopVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(skyTopIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    const int   numLayers = 6;      // 重ねる枚数（多いほど厚みが滑らかになるが重い）
    const float thickness = 12.0f;  // ★雲全体の縦の厚み。ここを大きくすると縦に大きくなる
    const float halfThickness = thickness * 0.5f;

    D3D11_MAPPED_SUBRESOURCE mapped{};

    for (int i = 0; i < numLayers; i++)
    {
        float t = (numLayers > 1) ? (float)i / (numLayers - 1) : 0.5f; // 0.0(下)~1.0(上)
        float layerY = baseY - halfThickness + thickness * t;

        // 中心ほど濃く、上下端ほど薄い密度プロファイル（楕円状に見せる）
        float distFromCenter = fabsf(t - 0.5f) * 2.0f; // 0(中心)~1(端)
        float densityFalloff = 1.0f - distFromCenter * distFromCenter;

        MatrixBuffer mb;
        mb.world = XMMatrixTranspose(XMMatrixTranslation(centerX, layerY, centerZ));
        mb.view = XMMatrixTranspose(view);
        mb.proj = XMMatrixTranspose(proj);
        SetMatrix(mb);

        CloudBuffer cb{};
        cb.coverage = 0.45f;
        cb.scale = 40.0f;
        cb.softness = 0.15f;
        cb.layerAlpha = densityFalloff;
        cb.offsetX = i * 13.37f; // レイヤーごとにノイズをずらし、単なる平行移動に見えないようにする
        cb.offsetY = i * 7.91f;
        cb.padding1 = 0.0f;
        cb.padding2 = 0.0f;

        context->Map(cloudCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        memcpy(mapped.pData, &cb, sizeof(cb));
        context->Unmap(cloudCB, 0);
        context->PSSetConstantBuffers(0, 1, &cloudCB);

        context->DrawIndexed(skyTopIndexCount, 0, 0);
    }

    context->RSSetState(rasterState);
    context->OMSetDepthStencilState(depthState, 1);
}

void Renderer::DrawSmokeParticles(
    const std::vector<SmokeParticle>& particles,
    const XMMATRIX& view,
    const XMMATRIX& proj)
{
    if (particles.empty()) return;

    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(depthStateNoWrite, 1);
    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(smokePixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    XMMATRIX invView = XMMatrixInverse(nullptr, view);
    XMVECTOR camPos = invView.r[3];
    XMVECTOR camUp = invView.r[1];

    D3D11_MAPPED_SUBRESOURCE mapped{};

    for (const auto& p : particles)
    {
        XMVECTOR particlePos = XMVectorSet(p.pos.x, p.pos.y, p.pos.z, 1.0f);
        XMVECTOR forward = XMVector3Normalize(camPos - particlePos);
        XMVECTOR right = XMVector3Normalize(XMVector3Cross(camUp, forward));
        XMVECTOR up = XMVector3Cross(forward, right);

        XMMATRIX billboard = XMMATRIX(right, up, forward, XMVectorSet(0, 0, 0, 1));

        float t = p.life / p.maxLife;

        float size = p.size * (1.0f + t * 1.5f);
        float alpha = (1.0f - t) * 0.5f;

        MatrixBuffer mb;
        mb.world = XMMatrixTranspose(
            XMMatrixScaling(size, size, size) *
            billboard *
            XMMatrixTranslation(p.pos.x, p.pos.y, p.pos.z)
        );
        mb.view = XMMatrixTranspose(view);
        mb.proj = XMMatrixTranspose(proj);
        SetMatrix(mb);

        SmokeBuffer scb{};
        scb.colorR = 1.0f;
        scb.colorG = 1.0f;
        scb.colorB = 1.0f;
        scb.alpha = alpha;

        context->Map(smokeCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        memcpy(mapped.pData, &scb, sizeof(scb));
        context->Unmap(smokeCB, 0);
        context->PSSetConstantBuffers(0, 1, &smokeCB);

        UINT stride = sizeof(ModelVertex);
        UINT offset = 0;
        context->IASetVertexBuffers(0, 1, &smokeVertexBuffer, &stride, &offset);
        context->IASetIndexBuffer(smokeIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->DrawIndexed(smokeIndexCount, 0, 0);
      
    }
    context->OMSetDepthStencilState(depthState, 1);
}

void Renderer::DrawFlameParticles(
    const std::vector<FlameParticle>& particles,
    const XMMATRIX& view,
    const XMMATRIX& proj,
    const XMVECTOR& shipForward)
{
    context->OMSetBlendState(blendStateAdditive, nullptr, 0xFFFFFFFF);
    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);
    context->PSSetShaderResources(0, 1, &flameTexture);
    context->PSSetSamplers(0, 1, &flameSampler);

    XMMATRIX invView = XMMatrixInverse(nullptr, view);
    XMVECTOR camPos = invView.r[3];
    XMVECTOR camUp = invView.r[1];

    // ★shipBackwardではなくshipForwardをそのまま基準にする
    XMVECTOR shipForwardNorm = XMVector3Normalize(shipForward);

    for (const auto& p : particles)
    {
        XMVECTOR particlePos = XMVectorSet(p.pos.x, p.pos.y, p.pos.z, 1.0f);
        XMVECTOR forward = XMVector3Normalize(camPos - particlePos);

        // ★shipForwardNormを使う
        XMVECTOR projected = shipForwardNorm - XMVector3Dot(shipForwardNorm, forward) * forward;
        float projLen = XMVectorGetX(XMVector3Length(projected));

        XMVECTOR up = (projLen > 0.05f) ? XMVector3Normalize(projected) : camUp;

        XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));
        up = XMVector3Cross(forward, right);

        XMMATRIX billboard = XMMATRIX(right, up, forward, XMVectorSet(0, 0, 0, 1));

        float t = p.life / p.maxLife;
        float size = p.size * (1.0f - (t - 0.5f) * (t - 0.5f) * 4.0f);

        MatrixBuffer mb;
        mb.world = XMMatrixTranspose(
            XMMatrixScaling(size, size, size) *
            billboard *
            XMMatrixTranslation(p.pos.x, p.pos.y, p.pos.z)
        );
        mb.view = XMMatrixTranspose(view);
        mb.proj = XMMatrixTranspose(proj);

        SetMatrix(mb);

        UINT stride = sizeof(ModelVertex);
        UINT offset = 0;
        context->IASetVertexBuffers(0, 1, &flameVertexBuffer, &stride, &offset);
        context->IASetIndexBuffer(flameIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->DrawIndexed(flameIndexCount, 0, 0);
    }

    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
}


void Renderer::End()
{
    swapChain->Present(1, 0); // VSync ON
}