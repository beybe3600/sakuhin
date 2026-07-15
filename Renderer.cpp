#include "Renderer.h"
#include <vector>
#include"FileUtil.h"
#include <WICTextureLoader.h>
Renderer::Renderer()
{

}

Renderer::~Renderer()
{
    //DirectXリソースの解放
    //メモリリーク防止

    if (modelSampler) modelSampler->Release();
    if (modelTexture) modelTexture->Release();
    if (modelIndexBuffer) modelIndexBuffer->Release();
    if (modelVertexBuffer) modelVertexBuffer->Release();
    if (modelInputLayout) modelInputLayout->Release();
    if (modelPixelShader) modelPixelShader->Release();
    if (modelVertexShader) modelVertexShader->Release();
    if (gridVertexBuffer) gridVertexBuffer->Release();

    // SkyPlanes
    if (skyTopVertexBuffer) skyTopVertexBuffer->Release();
    if (skyTopIndexBuffer) skyTopIndexBuffer->Release();
    if (skyTopTexture) skyTopTexture->Release();
    if (skyTopSampler) skyTopSampler->Release();

    if (skyBottomVertexBuffer) skyBottomVertexBuffer->Release();
    if (skyBottomIndexBuffer) skyBottomIndexBuffer->Release();
    if (skyBottomTexture) skyBottomTexture->Release();
    if (skyBottomSampler) skyBottomSampler->Release();

    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer) indexBuffer->Release();
    if (matrixBuffer) matrixBuffer->Release();
    if (inputLayout) inputLayout->Release();
    if (vertexShader) vertexShader->Release();
    if (pixelShader) pixelShader->Release();
    if (blendState) blendState->Release();
    if (depthState) depthState->Release();
    if (rasterState) rasterState->Release();
    if (dsv) dsv->Release();
    if (rtv) rtv->Release();
    if (swapChain) swapChain->Release();
    if (context) context->Release();
    if (device) device->Release();
}


bool Renderer::Init(HWND hwnd, int width, int height)
{
    m_width = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hwnd)) return false;//デバイスとスワップチェーン作成
    if (!CreateRenderTarget()) return false;//バックバッファからRTV作成
    if (!CreateDepthStencil()) return false;//深度ステンシル作成
    if (!CreateStates()) return false;//ラスタライザ、深度、ブレンドステート作成

    // 行列用の定数バッファ作成
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(MatrixBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    device->CreateBuffer(&bd, nullptr, &matrixBuffer);


    LoadShader();//シェーダー読み込み
    //描画モデル作成
    LoadModelShader();
    CreateCube();
    CreateSkyPlanes();
    CreateGrid();

    SetViewport();//ビューポート設定
    return true;

    
}


void Renderer::SetMatrix(const MatrixBuffer& mb)
{
    //CPUからGPUの定数バッファの書き込み
    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(matrixBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);

    memcpy(mapped.pData, &mb, sizeof(MatrixBuffer));

    context->Unmap(matrixBuffer, 0);

    context->VSSetConstantBuffers(0, 1, &matrixBuffer);//VSに定数バッファをセット
}



void Renderer::CreateSkyPlanes()
{
    const float size = 1000.0f;
    const float uvTile = 4.0f;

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
}

void Renderer::DrawSkyBottom()
{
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
}

void Renderer::CreateGrid()
{
    std::vector<Vertex> lines;

    const int halfSize = 20;      // -20〜+20の範囲に線を引く
    const float spacing = 1.0f;   // 線の間隔
    XMFLOAT3 gridColor = { 0.5f, 0.5f, 0.5f };
    XMFLOAT3 axisColorX = { 1.0f, 0.0f, 0.0f }; // X軸=赤
    XMFLOAT3 axisColorZ = { 0.0f, 0.0f, 1.0f }; // Z軸=青

    for (int i = -halfSize; i <= halfSize; i++)
    {
        float pos = i * spacing;

        // Z方向に伸びる線（X座標を固定）
        XMFLOAT3 colA = (i == 0) ? axisColorZ : gridColor;
        lines.push_back({ { pos, 0.0f, -halfSize * spacing }, colA });
        lines.push_back({ { pos, 0.0f,  halfSize * spacing }, colA });

        // X方向に伸びる線（Z座標を固定）
        XMFLOAT3 colB = (i == 0) ? axisColorX : gridColor;
        lines.push_back({ { -halfSize * spacing, 0.0f, pos }, colB });
        lines.push_back({ {  halfSize * spacing, 0.0f, pos }, colB });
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
    //通常のシェーダーを使用
    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);

    context->IASetInputLayout(inputLayout);
    //頂点バッファセット
    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &gridVertexBuffer, &stride, &offset);
    //線リストで描画
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

    context->Draw(gridVertexCount, 0);

    // 通常の三角形描画に戻す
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
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = 0;

    UINT flags = D3D11_CREATE_DEVICE_DEBUG;

    D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };
    D3D_FEATURE_LEVEL obtained = {};

    // まずハードウェア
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

    if (FAILED(hr)) {
        char buf[256];
        sprintf_s(buf, "HW D3D11CreateDeviceAndSwapChain failed: 0x%08X\n", hr);
        OutputDebugStringA(buf);

        // WARP で再試行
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

        if (FAILED(hr)) {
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
       { {-1, -1, -1}, {0.2f,0.4f,0.8f} }, // 青
       { {-1,  1, -1}, {0.2f,0.6f,0.9f} },
       { { 1,  1, -1}, {0.1f,0.3f,0.7f} },
       { { 1, -1, -1}, {0.1f,0.2f,0.5f} },

        // 背面
        { {-1, -1,  1}, {1,0,1} },
        { {-1,  1,  1}, {0,1,1} },
        { { 1,  1,  1}, {1,1,1} },
        { { 1, -1,  1}, {0.5f,0.5f,0.5f} },
    };

    uint32_t cubeIndices[] =
    {
        // 前面
        0,1,2, 0,2,3,
        // 背面
        4,6,5, 4,7,6,
        // 左面
        4,5,1, 4,1,0,
        // 右面
        3,2,6, 3,6,7,
        // 上面
        1,5,6, 1,6,2,
        // 下面
        4,0,3, 4,3,7
    };

    indexCount = _countof(cubeIndices);

    // 頂点バッファ
    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(cubeVertices);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = cubeVertices;

    device->CreateBuffer(&vbd, &vinit, &vertexBuffer);

    // インデックスバッファ
    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(cubeIndices);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;

    D3D11_SUBRESOURCE_DATA iinit{};
    iinit.pSysMem = cubeIndices;

    device->CreateBuffer(&ibd, &iinit, &indexBuffer);
}

void Renderer::CreateModelBuffers(const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices)
{
    modelIndexCount = (UINT)indices.size();

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(ModelVertex) * vertices.size()); // ★ここもModelVertexに
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{};
    vinit.pSysMem = vertices.data();
    device->CreateBuffer(&vbd, &vinit, &modelVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = (UINT)(sizeof(uint32_t) * indices.size());
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{};
    iinit.pSysMem = indices.data();
    device->CreateBuffer(&ibd, &iinit, &modelIndexBuffer);
}

bool Renderer::CreateStates()
{
    // ラスタライザーステート
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_BACK;

    if (FAILED(device->CreateRasterizerState(&rs, &rasterState)))
        return false;

    context->RSSetState(rasterState);

    // 深度ステンシルステート
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS;

    if (FAILED(device->CreateDepthStencilState(&ds, &depthState)))
        return false;

    context->OMSetDepthStencilState(depthState, 1);

    // ブレンドステート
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
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    device->CreateInputLayout(layout, 2, vsData.data(), vsData.size(), &inputLayout);
}

bool Renderer::LoadTexture(const wchar_t* path, ID3D11ShaderResourceView** outSRV, ID3D11SamplerState** outSampler)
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
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    hr = device->CreateInputLayout(layout, 2, vsData.data(), vsData.size(), &modelInputLayout);
    if (FAILED(hr)) OutputDebugStringA("Model InputLayout 作成失敗\n");
}


bool Renderer::LoadModelTexture(const wchar_t* path)
{
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, context, path, nullptr, &modelTexture);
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

    hr = device->CreateSamplerState(&sd, &modelSampler);
    return SUCCEEDED(hr);
}

void Renderer::DrawModel()
{
    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(modelPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    context->PSSetShaderResources(0, 1, &modelTexture);
    context->PSSetSamplers(0, 1, &modelSampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &modelVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(modelIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->DrawIndexed(modelIndexCount, 0, 0);
}

void Renderer::SetViewport()
{
    D3D11_VIEWPORT vp{};
    vp.Width = (FLOAT)m_width;
    vp.Height = (FLOAT)m_height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;

    context->RSSetViewports(1, &vp);
}

void Renderer::Begin()
{
    float clearColor[4] = { 0.1f, 0.1f, 0.3f, 1.0f };
    context->ClearRenderTargetView(rtv, clearColor);
    context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void Renderer::Draw()
{
    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);

    context->IASetInputLayout(inputLayout);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);

    context->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->DrawIndexed(indexCount, 0, 0);
}

void Renderer::End()
{
    swapChain->Present(1, 0);
}
