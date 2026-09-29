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


    // SkyPlanes
    if (skyTopVertexBuffer)  skyTopVertexBuffer->Release();
    if (skyTopIndexBuffer)   skyTopIndexBuffer->Release();
    if (skyTopTexture)       skyTopTexture->Release();
    if (skyTopSampler)       skyTopSampler->Release();

    if (skyBottomVertexBuffer) skyBottomVertexBuffer->Release();
    if (skyBottomIndexBuffer)  skyBottomIndexBuffer->Release();
    if (skyBottomTexture)      skyBottomTexture->Release();
    if (skyBottomSampler)      skyBottomSampler->Release();

    // 背景(ワールドUV+フレネル)
    if (worldUVVertexShader)   worldUVVertexShader->Release();
    if (backgroundPixelShader) backgroundPixelShader->Release();
    if (backgroundCB)          backgroundCB->Release();
    if (seaPixelShader)        seaPixelShader->Release();
    if (seaCB)                 seaCB->Release();
    if (waveSampler)           waveSampler->Release();
    if (waveSRV)               waveSRV->Release();
    if (waveTexture)           waveTexture->Release();
    if (skyPixelShader)        skyPixelShader->Release();
    if (skyCB)                 skyCB->Release();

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

    if (splashVertexShader) splashVertexShader->Release();
    if (splashPixelShader)  splashPixelShader->Release();
    if (splashCB)           splashCB->Release();

    if (effectVertexShader)   effectVertexShader->Release();
    if (effectPixelShader)    effectPixelShader->Release();
    if (effectInputLayout)    effectInputLayout->Release();
    if (effectInstanceBuffer) effectInstanceBuffer->Release();
    if (effectCB)             effectCB->Release();

    if (exhaustPixelShader) exhaustPixelShader->Release();
    if (exhaustCB)          exhaustCB->Release();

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


    if (speedLineCB)            speedLineCB->Release();
    if (speedLinePixelShader)   speedLinePixelShader->Release();
    if (speedLineVertexShader)  speedLineVertexShader->Release();
    if (depthStateUI)           depthStateUI->Release();
    if (depthStateNoWrite) depthStateNoWrite->Release();

    // エンジンブラー(オフスクリーンシーン)
    if (engineBlurCB)          engineBlurCB->Release();
    if (engineBlurPixelShader) engineBlurPixelShader->Release();
    if (sceneSampler)          sceneSampler->Release();
    ReleaseSceneTarget();

    // RTV/DSV
    if (dsv)                 dsv->Release();
    if (rtv)                 rtv->Release();

    // フルスクリーンのままスワップチェーンを解放するとD3Dが警告を出して落ちることがあるので、
    // 必ずウィンドウモードへ戻してから解放する
    if (swapChain)           swapChain->SetFullscreenState(FALSE, nullptr);

    // コンテキスト → スワップチェーン → デバイスの順で解放
    if (context)             context->Release();
    if (swapChain)           swapChain->Release();
    if (device)              device->Release();
}

void Renderer::Resize(int width, int height)
{
    // 最小化すると 0×0 で飛んでくる。ResizeBuffersに0は渡せないので何もしない
    if (!swapChain || width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;

    // バックバッファを参照しているビューを全て手放してからでないとResizeBuffersが失敗する
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (dsv) { dsv->Release(); dsv = nullptr; }
    if (rtv) { rtv->Release(); rtv = nullptr; }
    // シーン用テクスチャはバックバッファと同じ大きさでないとCopyResourceできないので一緒に作り直す
    ReleaseSceneTarget();

    // 第1引数0 = バッファ枚数を維持、DXGI_FORMAT_UNKNOWN = 現在のフォーマットを維持。
    // 最後のフラグはCreateDeviceAndSwapChainのsd.Flagsと必ず一致させること
    HRESULT hr = swapChain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height),
                                          DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr))
    {
        OutputDebugStringA("ResizeBuffers に失敗しました\n");
        // ビューを手放したままだと以降の描画が全て落ちるので、元のサイズで作り直して復帰する
        CreateRenderTarget();
        CreateDepthStencil();
        CreateSceneTarget();
        SetViewport();
        return;
    }

    m_width = width;
    m_height = height;

    // 深度バッファはスワップチェーンとは別のテクスチャなので、こちらは自前で作り直す
    CreateRenderTarget();
    CreateDepthStencil();  // 中で OMSetRenderTargets まで行う
    CreateSceneTarget();
    SetViewport();
}

bool Renderer::Init(HWND hwnd, int width, int height)
{
    m_width = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hwnd)) return false;
    if (!CreateRenderTarget())           return false;
    if (!CreateDepthStencil())           return false;
    if (!CreateSceneTarget())            return false;
    if (!CreateStates())                 return false;

    // 行列用の定数バッファ作成
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(MatrixBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    device->CreateBuffer(&bd, nullptr, &matrixBuffer);
    LoadShader();        // 色付きシェーダー
    LoadModelShader();   // テクスチャ付きシェーダー（自機・敵機・炎・空・海 共通）
    LoadBackgroundShader(); // 空・海用（ワールドUV + フレネル）
    LoadSeaShader();        // 海をテクスチャなしで描く用（波の生成 + 反射）
    LoadSkyShader();        // 空をテクスチャなしで描く用（グラデーション + 太陽 + 雲）
    LoadSpeedLineShader();
    LoadEngineBlurShader(); // 全画面三角形のVSはSpeedLineのものを共用するので、この後に呼ぶ
    LoadCloudShader();

    CreateCube();
    CreateSkyPlanes();
    CreateBulletMesh();
    CreateSmokeMesh();
    LoadSmokeShader();
    LoadSplashShader();
    LoadEffectShader();
    LoadExhaustShader();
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

void Renderer::LoadBackgroundShader()
{
    std::vector<char> vsData = LoadFile("VertexShader_WorldUV.cso");
    std::vector<char> psData = LoadFile("BackgroundPS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &worldUVVertexShader);
    if (FAILED(hr)) OutputDebugStringA("WorldUV VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &backgroundPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Background PS 作成失敗\n");

    // 頂点フォーマットはModelVertexのままなので、入力レイアウトはmodelInputLayoutを流用できる

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(BackgroundBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &backgroundCB);
}

void Renderer::LoadSeaShader()
{
    std::vector<char> psData = LoadFile("SeaPS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &seaPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Sea PS 作成失敗\n");

    // 頂点シェーダーはVertexShader_WorldUVを共用する。
    // 海のPSが必要とするのはワールド座標だけで、それはあのVSが既に渡している。
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SeaBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &seaCB);
}

void Renderer::LoadSkyShader()
{
    std::vector<char> psData = LoadFile("SkyPS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &skyPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Sky PS 作成失敗\n");

    // 海と同じく頂点シェーダーはVertexShader_WorldUVを共用する
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SkyBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &skyCB);
}

// 空の設定をPSのb1へ送る。海のSeaBufferと同じスロットを使うが、
// 空と海は別々のPSなので競合しない。
void Renderer::ApplySkyProcSettings(float time)
{
    SkyBuffer cb{};
    cb.time = time;
    cb.cloudScale = skyProc.cloudScale;
    cb.cloudCoverage = skyProc.cloudCoverage;
    cb.cloudSpeed = skyProc.cloudSpeed;
    cb.sunX = skyProc.sunDirection.x;
    cb.sunY = skyProc.sunDirection.y;
    cb.sunZ = skyProc.sunDirection.z;
    cb.sunSize = skyProc.sunSize;
    cb.zenithR = skyProc.zenithColor.x;
    cb.zenithG = skyProc.zenithColor.y;
    cb.zenithB = skyProc.zenithColor.z;
    cb.sunIntensity = skyProc.sunIntensity;
    cb.cloudR = skyProc.cloudColor.x;
    cb.cloudG = skyProc.cloudColor.y;
    cb.cloudB = skyProc.cloudColor.z;
    cb.cloudSoftness = skyProc.cloudSoftness;
    cb.gradientPower = skyProc.gradientPower;
    cb.cloudDetailFade = skyProc.cloudDetailFade;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(skyCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(skyCB, 0);

    context->PSSetConstantBuffers(1, 1, &skyCB);
}

void Renderer::CreateWaveTexture(int gridSize)
{
    if (waveSRV)     { waveSRV->Release();     waveSRV = nullptr; }
    if (waveTexture) { waveTexture->Release(); waveTexture = nullptr; }

    // 1チャンネルの浮動小数点。高さは正負どちらも取るので8bitではなくfloatにする
    D3D11_TEXTURE2D_DESC td{};
    td.Width = gridSize;
    td.Height = gridSize;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R32_FLOAT;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC;          // 毎フレームCPUから書き換える
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    HRESULT hr = device->CreateTexture2D(&td, nullptr, &waveTexture);
    if (FAILED(hr)) { OutputDebugStringA("Wave texture 作成失敗\n"); return; }

    hr = device->CreateShaderResourceView(waveTexture, nullptr, &waveSRV);
    if (FAILED(hr)) OutputDebugStringA("Wave SRV 作成失敗\n");

    if (!waveSampler)
    {
        // WRAPにすることで、グリッドの周期境界とそのまま噛み合う
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        device->CreateSamplerState(&sd, &waveSampler);
    }
}

void Renderer::UploadWaveHeights(const float* heights, int gridSize, float tileSize)
{
    if (!waveTexture || !heights) return;
    waveTileSize = tileSize;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(waveTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;


    // RowPitchは幅*4バイトより大きいことがあるので、1行ずつコピーする
    const size_t rowBytes = sizeof(float) * gridSize;
    for (int y = 0; y < gridSize; y++)
    {
        memcpy((char*)mapped.pData + mapped.RowPitch * y, heights + y * gridSize, rowBytes);
    }
    context->Unmap(waveTexture, 0);
}

// 波の設定をPSのb1へ送る。b0のBackgroundBufferとは別枠で、両方を併用する。
void Renderer::ApplySeaWaveSettings(float time)
{
    SeaBuffer cb{};
    cb.time = time;
    cb.waveScale = seaWave.waveScale;
    cb.waveHeight = seaWave.waveHeight;
    cb.waveSpeed = seaWave.waveSpeed;
    cb.sunX = seaWave.sunDirection.x;
    cb.sunY = seaWave.sunDirection.y;
    cb.sunZ = seaWave.sunDirection.z;
    cb.specularPower = seaWave.specularPower;
    cb.deepR = seaWave.deepColor.x;
    cb.deepG = seaWave.deepColor.y;
    cb.deepB = seaWave.deepColor.z;
    cb.specularIntensity = seaWave.specularIntensity;
    cb.shallowR = seaWave.shallowColor.x;
    cb.shallowG = seaWave.shallowColor.y;
    cb.shallowB = seaWave.shallowColor.z;
    cb.foamIntensity = seaWave.foamIntensity;
    cb.detailFade = seaWave.detailFade;
    cb.windAngle = seaWave.windAngle;
    cb.crossAngle = seaWave.crossAngle;
    cb.sharpness = seaWave.sharpness;
    cb.warpAmount = seaWave.warpAmount;
    cb.zenithR = skyProc.zenithColor.x;   // 空と同じ天頂色を映り込みに使う
    cb.zenithG = skyProc.zenithColor.y;
    cb.zenithB = skyProc.zenithColor.z;
    cb.simStrength = seaWave.simStrength;
    cb.simTileScale = (waveTileSize > 0.0001f) ? (1.0f / waveTileSize) : 0.0f;
    cb.simEnabled = (seaWave.simEnabled && waveSRV) ? 1.0f : 0.0f;
    cb.simPadding = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(seaCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(seaCB, 0);

    context->PSSetConstantBuffers(1, 1, &seaCB);
}

// 同じ定数バッファをVSのb1とPSのb0の両方に挿す。
// VSはワールド座標からUVを作るのに、PSはディテール合成とフレネルに使う。
void Renderer::ApplyBackgroundSettings(const BackgroundSettings& settings, const XMFLOAT3& cameraPos)
{
    // tileSizeは「タイル1枚が何ワールド長か」なので、UVに掛ける値はその逆数
    const float scale = (settings.tileSize > 0.0001f) ? (1.0f / settings.tileSize) : 0.0f;

    BackgroundBuffer cb{};
    cb.uvScaleX = scale;
    cb.uvScaleY = scale;
    cb.uvDriftX = 0.0f;   // 波をゆっくり流したくなったらここに時間を入れる
    cb.uvDriftY = 0.0f;
    cb.detailScale = settings.detailScale;
    cb.detailBlend = settings.detailBlend;
    cb.fresnelPower = settings.fresnelPower;
    cb.fresnelStrength = settings.fresnelStrength;
    cb.cameraX = cameraPos.x;
    cb.cameraY = cameraPos.y;
    cb.cameraZ = cameraPos.z;
    cb.padding0 = 0.0f;
    cb.horizonR = settings.horizonColor.x;
    cb.horizonG = settings.horizonColor.y;
    cb.horizonB = settings.horizonColor.z;
    cb.padding1 = 0.0f;
    cb.baseR = settings.baseColor.x;
    cb.baseG = settings.baseColor.y;
    cb.baseB = settings.baseColor.z;
    cb.padding2 = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(backgroundCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(backgroundCB, 0);

    context->VSSetConstantBuffers(1, 1, &backgroundCB);
    context->PSSetConstantBuffers(0, 1, &backgroundCB);
}

void Renderer::DrawSkyTop(const XMFLOAT3& cameraPos, float time)
{
    // 裏面も描画
    context->RSSetState(rasterStateNoCull);
    // 深度は常に通す（空は常に背景）
    context->OMSetDepthStencilState(depthStateSky, 1);

    // 頂点はどちらの経路でもModelVertexなので入力レイアウトは共通
    context->IASetInputLayout(modelInputLayout);

    if (skyProc.enabled)
    {
        // テクスチャを使わず、グラデーション・太陽・雲をPSの中で作る。
        // カメラ位置と地平線の色はb0、空の設定はb1から渡す。
        context->VSSetShader(worldUVVertexShader, nullptr, 0);
        context->PSSetShader(skyPixelShader, nullptr, 0);
        ApplyBackgroundSettings(skySettings, cameraPos);
        ApplySkyProcSettings(time);
    }
    else if (skySettings.worldUV)
    {
        context->VSSetShader(worldUVVertexShader, nullptr, 0);
        context->PSSetShader(backgroundPixelShader, nullptr, 0);
        ApplyBackgroundSettings(skySettings, cameraPos);
    }
    else
    {
        // 従来の貼り方（板1枚に引き伸ばし）。見比べられるように残してある
        context->VSSetShader(modelVertexShader, nullptr, 0);
        context->PSSetShader(modelPixelShader, nullptr, 0);
    }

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

void Renderer::DrawSkyBottom(const XMFLOAT3& cameraPos, float time)
{
    context->RSSetState(rasterStateNoCull);
    context->OMSetDepthStencilState(depthStateSky, 1);

    context->IASetInputLayout(modelInputLayout);

    if (seaWave.enabled)
    {
        // テクスチャを一切使わず、波の形から光り方までPSの中で作る。
        // VSは共用。カメラ位置とフレネルはb0、波の設定はb1から渡す。
        context->VSSetShader(worldUVVertexShader, nullptr, 0);
        context->PSSetShader(seaPixelShader, nullptr, 0);
        ApplyBackgroundSettings(seaSettings, cameraPos);
        ApplySeaWaveSettings(time);

        // 波動方程式の高さグリッド。未作成なら simEnabled=0 が渡るので読まれない
        context->PSSetShaderResources(1, 1, &waveSRV);
        context->PSSetSamplers(1, 1, &waveSampler);
    }
    else if (seaSettings.worldUV)
    {
        context->VSSetShader(worldUVVertexShader, nullptr, 0);
        context->PSSetShader(backgroundPixelShader, nullptr, 0);
        ApplyBackgroundSettings(seaSettings, cameraPos);
    }
    else
    {
        context->VSSetShader(modelVertexShader, nullptr, 0);
        context->PSSetShader(modelPixelShader, nullptr, 0);
    }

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

bool Renderer::CreateSceneTarget()
{
    ReleaseSceneTarget();

    // Begin()からResolveScene()までの3D描画はここへ描く。
    // ブラーのパスでテクスチャとして読み返すので、RTとSRVの両方で使えるようにしておく
    D3D11_TEXTURE2D_DESC td{};
    td.Width = m_width;
    td.Height = m_height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;   // CopyResourceできるようバックバッファと同じ形式
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&td, nullptr, &sceneTexture)))            return false;
    if (FAILED(device->CreateRenderTargetView(sceneTexture, nullptr, &sceneRTV)))   return false;
    if (FAILED(device->CreateShaderResourceView(sceneTexture, nullptr, &sceneSRV))) return false;
    return true;
}

void Renderer::ReleaseSceneTarget()
{
    if (sceneSRV)     { sceneSRV->Release();     sceneSRV = nullptr; }
    if (sceneRTV)     { sceneRTV->Release();     sceneRTV = nullptr; }
    if (sceneTexture) { sceneTexture->Release(); sceneTexture = nullptr; }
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

void Renderer::LoadEngineBlurShader()
{
    std::vector<char> psData = LoadFile("EngineBlurPS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &engineBlurPixelShader);
    if (FAILED(hr)) OutputDebugStringA("EngineBlur PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(EngineBlurBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &engineBlurCB);

    // 画面端でサンプルがはみ出しても縁の色を引き伸ばすだけにする
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &sceneSampler);
}

void Renderer::ResolveScene(float centerX, float centerY, float intensity, const EngineBlurSettings& settings)
{
    sceneResolved = true;

    // ここから先はバックバッファへ描く。深度バッファはそのまま使い回す
    context->OMSetRenderTargets(1, &rtv, dsv);

    if (intensity <= 0.001f || !engineBlurPixelShader)
    {
        // ブラー無しなら全画面パスを走らせず、GPUコピーで済ませる
        ID3D11Texture2D* backBuffer = nullptr;
        if (SUCCEEDED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuffer)))
        {
            context->CopyResource(backBuffer, sceneTexture);
            backBuffer->Release();
        }
        return;
    }

    EngineBlurBuffer cb{};
    cb.centerX = centerX;
    cb.centerY = centerY;
    cb.aspect = GetAspect();
    cb.intensity = intensity * settings.maxIntensity;
    cb.innerRadius = settings.innerRadius;
    cb.outerRadius = settings.outerRadius;
    cb.strength = settings.strength;
    cb.padding = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(engineBlurCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(engineBlurCB, 0);
    context->PSSetConstantBuffers(0, 1, &engineBlurCB);
    context->PSSetShaderResources(0, 1, &sceneSRV);
    context->PSSetSamplers(0, 1, &sceneSampler);

    // 全画面を上書きするので深度は無視、ブレンドもしない
    context->OMSetDepthStencilState(depthStateUI, 1);
    context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);

    context->VSSetShader(speedLineVertexShader, nullptr, 0);  // 全画面三角形のVSを共用
    context->PSSetShader(engineBlurPixelShader, nullptr, 0);

    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(3, 0);

    // 次のBegin()でsceneRTVをクリアするとき、SRVとして繋がったままだと警告が出るので外す
    ID3D11ShaderResourceView* nullSRV = nullptr;
    context->PSSetShaderResources(0, 1, &nullSRV);

    context->OMSetDepthStencilState(depthState, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
}


void Renderer::DrawSpeedLines(float intensity, float time, const SpeedLineSettings& settings)
{
    if (intensity <= 0.001f) return;

    // 最初から柔らかい霞として描くので、オフスクリーンRTもブラーのパスも要らない。
    // バックバッファへ直接1パスで合成する。
    SpeedLineBuffer cb{};
    cb.intensity = intensity;
    cb.time = time;
    cb.aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    cb.edgeStart = settings.edgeStart;
    cb.edgeEnd = settings.edgeEnd;
    cb.flowSpeed = settings.flowSpeed;
    cb.strength = settings.strength;
    cb.padding = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(speedLineCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(speedLineCB, 0);
    context->PSSetConstantBuffers(0, 1, &speedLineCB);

    // 全画面オーバーレイなので深度は無視。明るい空の上でも飛ばないよう通常アルファ合成
    context->OMSetDepthStencilState(depthStateUI, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    context->VSSetShader(speedLineVertexShader, nullptr, 0);
    context->PSSetShader(speedLinePixelShader, nullptr, 0);

    // 頂点バッファを使わずSV_VertexIDから全画面三角形を作る
    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(3, 0);

    context->OMSetDepthStencilState(depthState, 1);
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
    // 背景色は空の地平線の色に合わせる。
    // 空も海も水平な板なので、ちょうど視線の高さ(=無限遠)だけはどちらにも覆われず、
    // 細い帯としてこのクリア色が見えてしまう。地平線と同じ色にしておけば溶けて消える。
    float clearColor[4] = { skySettings.horizonColor.x,
                            skySettings.horizonColor.y,
                            skySettings.horizonColor.z, 1.0f };
    // 3Dはまずオフスクリーンのシーン用テクスチャへ描く。
    // ResolveScene()でエンジン周りをぼかしながらバックバッファへ移し、HUDはその後に重ねる
    context->ClearRenderTargetView(sceneRTV, clearColor);
    context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    context->OMSetRenderTargets(1, &sceneRTV, dsv);
    sceneResolved = false;
}

void Renderer::DrawTexturedMesh(
    ID3D11Buffer* vertexBuffer,
    ID3D11Buffer* indexBuffer,
    UINT indexCount,
    ID3D11ShaderResourceView* texture,
    ID3D11SamplerState* sampler,
    UINT startIndex)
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

    context->DrawIndexed(indexCount, startIndex, 0);
}

void Renderer::SetBackfaceCulling(bool enable)
{
    context->RSSetState(enable ? rasterState : rasterStateNoCull);
}

void Renderer::LoadExhaustShader()
{
    std::vector<char> psData = LoadFile("ExhaustPS.cso");

    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &exhaustPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Exhaust PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(ExhaustBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &exhaustCB);
}

void Renderer::DrawTintedMesh(
    ID3D11Buffer* vertexBuffer,
    ID3D11Buffer* indexBuffer,
    UINT indexCount,
    ID3D11ShaderResourceView* texture,
    ID3D11SamplerState* sampler,
    const XMFLOAT3& colorNear,
    const XMFLOAT3& colorFar,
    float intensity)
{
    // 発光体なので加算合成。深度はテストするが書き込まない。
    // 内側も見えるのでカリングを切る。
    context->OMSetBlendState(blendStateAdditive, nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(depthStateNoWrite, 1);
    context->RSSetState(rasterStateNoCull);

    context->VSSetShader(modelVertexShader, nullptr, 0);
    context->PSSetShader(exhaustPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    ExhaustBuffer cb{};
    cb.colorNearR = colorNear.x;
    cb.colorNearG = colorNear.y;
    cb.colorNearB = colorNear.z;
    cb.intensity = intensity;
    cb.colorFarR = colorFar.x;
    cb.colorFarG = colorFar.y;
    cb.colorFarB = colorFar.z;
    cb.padding = 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(exhaustCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(exhaustCB, 0);
    context->PSSetConstantBuffers(0, 1, &exhaustCB);

    context->PSSetShaderResources(0, 1, &texture);
    context->PSSetSamplers(0, 1, &sampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(indexCount, 0, 0);

    // 状態を通常へ戻す
    context->RSSetState(rasterState);
    context->OMSetDepthStencilState(depthState, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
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

void Renderer::LoadSplashShader()
{
    // 海面より下を捨てるためにワールド座標が要るので、頂点シェーダーも専用にする。
    // 入力はPOSITION+TEXCOORDでモデルと同じなので、modelInputLayoutをそのまま使える
    std::vector<char> vsData = LoadFile("SplashVS.cso");
    std::vector<char> psData = LoadFile("SplashPS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &splashVertexShader);
    if (FAILED(hr)) OutputDebugStringA("Splash VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &splashPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Splash PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SplashBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &splashCB);
}

void Renderer::DrawSplashParticles(
    const std::vector<SplashParticle>& particles,
    float seaLevel, float dropletStretch,
    const XMMATRIX& view,
    const XMMATRIX& proj)
{
    if (particles.empty()) return;

    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(depthStateNoWrite, 1);
    context->VSSetShader(splashVertexShader, nullptr, 0);
    context->PSSetShader(splashPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);

    // 板は煙と同じ1x1の四角を使い回す
    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &smokeVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(smokeIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    XMMATRIX invView = XMMatrixInverse(nullptr, view);
    XMVECTOR camPos = invView.r[3];
    XMVECTOR camUp = invView.r[1];

    D3D11_MAPPED_SUBRESOURCE mapped{};

    for (const auto& p : particles)
    {
        XMVECTOR pos = XMLoadFloat3(&p.pos);
        XMVECTOR forward = XMVector3Normalize(camPos - pos);
        XMVECTOR right = XMVector3Normalize(XMVector3Cross(camUp, forward));
        XMVECTOR up = XMVector3Cross(forward, right);
        float sx = p.size;
        float sy = p.size;

        const float t = p.life / p.maxLife;   // 1→0
        float alpha;
        switch (p.kind)
        {
        case SplashParticle::Kind::Droplet:
        {
            // 板の縦軸を「速度を画面に投影した向き」にして、速いほど長い筋にする。
            // 速度が視線とほぼ平行だと向きが決まらないので、普通のビルボードのままにする
            XMVECTOR vel = XMLoadFloat3(&p.vel);
            XMVECTOR r = XMVector3Cross(vel, forward);
            float rl = XMVectorGetX(XMVector3Length(r));
            if (rl > 0.001f)
            {
                right = r / rl;
                up = XMVector3Cross(forward, right);
                sy *= 1.0f + XMVectorGetX(XMVector3Length(vel)) * dropletStretch;
            }
            alpha = sqrtf(t) * 0.9f;
            break;
        }
        case SplashParticle::Kind::Column:
            sx *= 1.0f + (1.0f - t) * 0.8f;   // 上がりながら太る
            sy = sx;
            alpha = t * 0.85f;                // 出た瞬間が一番濃い
            break;
        default: // Mist
            sx *= 1.0f + (1.0f - t) * 2.0f;
            sy = sx;
            alpha = 4.0f * t * (1.0f - t) * 0.35f;   // ふわっと出てふわっと消える
            break;
        }

        XMMATRIX billboard = XMMATRIX(right, up, forward, XMVectorSet(0, 0, 0, 1));

        MatrixBuffer mb;
        mb.world = XMMatrixTranspose(
            XMMatrixScaling(sx, sy, 1.0f) *
            billboard *
            XMMatrixTranslation(p.pos.x, p.pos.y, p.pos.z)
        );
        mb.view = XMMatrixTranspose(view);
        mb.proj = XMMatrixTranspose(proj);
        SetMatrix(mb);

        SplashBuffer scb{};
        scb.colorR = 0.92f;
        scb.colorG = 0.96f;
        scb.colorB = 1.0f;
        scb.alpha = alpha;
        scb.seaLevel = seaLevel;

        context->Map(splashCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        memcpy(mapped.pData, &scb, sizeof(scb));
        context->Unmap(splashCB, 0);
        context->PSSetConstantBuffers(0, 1, &splashCB);

        context->DrawIndexed(smokeIndexCount, 0, 0);
    }
    context->OMSetDepthStencilState(depthState, 1);
}

namespace
{
    // EffectVS.hlslのcbuffer EffectCBと並びを合わせること
    struct EffectBuffer
    {
        XMMATRIX viewProj;
        float camPosX, camPosY, camPosZ, pad0;
        float camRightX, camRightY, camRightZ, pad1;
        float camUpX, camUpY, camUpZ, pad2;
    };
}

void Renderer::LoadEffectShader()
{
    std::vector<char> vsData = LoadFile("EffectVS.cso");
    std::vector<char> psData = LoadFile("EffectPS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &effectVertexShader);
    if (FAILED(hr)) OutputDebugStringA("Effect VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &effectPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Effect PS 作成失敗\n");

    // 頂点ごとのデータは無く、すべてインスタンスごと(粒ごと)のデータ。
    // 四角形の角はVS側でSV_VertexIDから作る
    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };
    static_assert(sizeof(ParticleInstance) == 64, "EffectVS.hlslの入力と大きさが合っていない");
    hr = device->CreateInputLayout(layout, _countof(layout), vsData.data(), vsData.size(), &effectInputLayout);
    if (FAILED(hr)) OutputDebugStringA("Effect InputLayout 作成失敗\n");

    D3D11_BUFFER_DESC ib{};
    ib.Usage = D3D11_USAGE_DYNAMIC;
    ib.ByteWidth = sizeof(ParticleInstance) * effectInstanceCapacity;
    ib.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    ib.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&ib, nullptr, &effectInstanceBuffer);

    D3D11_BUFFER_DESC cb{};
    cb.Usage = D3D11_USAGE_DYNAMIC;
    cb.ByteWidth = sizeof(EffectBuffer);
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&cb, nullptr, &effectCB);
}

void Renderer::DrawEffectParticles(
    const ParticleInstance* instances,
    UINT alphaCount, UINT additiveCount,
    const XMMATRIX& view,
    const XMMATRIX& proj)
{
    if (!effectVertexShader || !effectInstanceBuffer) return;

    // 上限を超えた分は描かない。加算(光・火花)より煙を優先して残す必要はないので、単純に後ろを切る
    if (alphaCount > effectInstanceCapacity) alphaCount = effectInstanceCapacity;
    if (alphaCount + additiveCount > effectInstanceCapacity) additiveCount = effectInstanceCapacity - alphaCount;
    const UINT total = alphaCount + additiveCount;
    if (total == 0) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(effectInstanceBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, instances, sizeof(ParticleInstance) * total);
    context->Unmap(effectInstanceBuffer, 0);

    const XMMATRIX invView = XMMatrixInverse(nullptr, view);
    EffectBuffer eb{};
    eb.viewProj = XMMatrixTranspose(view * proj);
    eb.camPosX = XMVectorGetX(invView.r[3]);   eb.camPosY = XMVectorGetY(invView.r[3]);   eb.camPosZ = XMVectorGetZ(invView.r[3]);
    eb.camRightX = XMVectorGetX(invView.r[0]); eb.camRightY = XMVectorGetY(invView.r[0]); eb.camRightZ = XMVectorGetZ(invView.r[0]);
    eb.camUpX = XMVectorGetX(invView.r[1]);    eb.camUpY = XMVectorGetY(invView.r[1]);    eb.camUpZ = XMVectorGetZ(invView.r[1]);
    if (FAILED(context->Map(effectCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, &eb, sizeof(eb));
    context->Unmap(effectCB, 0);

    context->VSSetShader(effectVertexShader, nullptr, 0);
    context->PSSetShader(effectPixelShader, nullptr, 0);
    context->VSSetConstantBuffers(0, 1, &effectCB);
    context->IASetInputLayout(effectInputLayout);
    UINT stride = sizeof(ParticleInstance);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &effectInstanceBuffer, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 板の表裏を気にしないで済むようカリングを切る。深度は読むが書かない
    context->RSSetState(rasterStateNoCull);
    context->OMSetDepthStencilState(depthStateNoWrite, 1);

    if (alphaCount > 0)
    {
        context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
        context->DrawInstanced(6, alphaCount, 0, 0);
    }
    if (additiveCount > 0)
    {
        context->OMSetBlendState(blendStateAdditive, nullptr, 0xFFFFFFFF);
        context->DrawInstanced(6, additiveCount, 0, alphaCount);
    }

    // 他の描画が前提にしている既定の状態へ戻す
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(depthState, 1);
    context->RSSetState(rasterState);
    // matrixBufferをb0に置く前提の描画があるので戻しておく
    context->VSSetConstantBuffers(0, 1, &matrixBuffer);
}

void Renderer::End()
{
    // ResolveScene()を呼ばないシーン(タイトル等)でも画面が真っ黒にならないよう、ここでコピーする
    if (!sceneResolved) ResolveScene(0.5f, 0.5f, 0.0f, EngineBlurSettings{});

    swapChain->Present(vsync ? 1 : 0, 0);
}