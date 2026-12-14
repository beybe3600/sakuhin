#include "Renderer.h"
#include <vector>
#include "FileUtil.h"
#include <algorithm>
#include <cmath>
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
    if (skyVertexBuffer)     skyVertexBuffer->Release();
    if (skyIndexBuffer)      skyIndexBuffer->Release();
    if (skyTexture)          skyTexture->Release();
    if (skySampler)          skySampler->Release();

    if (seaVertexBuffer)       seaVertexBuffer->Release();
    if (seaIndexBuffer)        seaIndexBuffer->Release();
    if (seaTexture)            seaTexture->Release();
    if (seaSampler)            seaSampler->Release();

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

    // 厚みのある雲(描画先テクスチャはReleaseSceneTargetで解放する)
    if (volumeCloudPixelShader)    volumeCloudPixelShader->Release();
    if (cloudCompositePixelShader) cloudCompositePixelShader->Release();
    if (cloudCompositeCB)          cloudCompositeCB->Release();
    if (volumeCloudCB)             volumeCloudCB->Release();
    if (cloudCarveCB)              cloudCarveCB->Release();
    if (cloudShapeSRV)             cloudShapeSRV->Release();
    if (cloudDetailSRV)            cloudDetailSRV->Release();
    if (cloudNoiseSampler)         cloudNoiseSampler->Release();
    if (blendStateCloud)           blendStateCloud->Release();

    // キューブ・共通
    if (vertexBuffer)        vertexBuffer->Release();
    if (indexBuffer)         indexBuffer->Release();
    if (matrixBuffer)        matrixBuffer->Release();
    if (bulletInputLayout)   bulletInputLayout->Release();
    if (bulletVertexShader)  bulletVertexShader->Release();
    if (bulletPixelShader)   bulletPixelShader->Release();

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

    if (rockVertexShader) rockVertexShader->Release();
    if (rockPixelShader)  rockPixelShader->Release();
    if (sceneFogCB)       sceneFogCB->Release();

    if (litModelVertexShader) litModelVertexShader->Release();
    if (litModelPixelShader)  litModelPixelShader->Release();
    if (litModelInputLayout)  litModelInputLayout->Release();
    if (modelLightCB)         modelLightCB->Release();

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


    if (fullscreenVertexShader) fullscreenVertexShader->Release();
    if (depthStateUI)           depthStateUI->Release();
    if (depthStateNoWrite) depthStateNoWrite->Release();

    // 疾走ブラー(オフスクリーンシーン)
    if (speedBlurCB)          speedBlurCB->Release();
    if (speedBlurPixelShader) speedBlurPixelShader->Release();
    if (sceneSampler)          sceneSampler->Release();
    if (bloomDownPixelShader)  bloomDownPixelShader->Release();
    if (bloomUpPixelShader)    bloomUpPixelShader->Release();
    if (bloomCB)               bloomCB->Release();
    if (blendStateOne)         blendStateOne->Release();
    ReleaseSceneTarget();

    // RTV/DSV
    if (depthSRV)            depthSRV->Release();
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
    // シーン用テクスチャとブルームは画面の大きさで作るので一緒に作り直す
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
    LoadBulletShader();  // 弾のシェーダー
    LoadModelShader();   // テクスチャ付きシェーダー（自機・敵機・炎・空・海 共通）
    LoadBackgroundShader(); // 空・海用（ワールドUV + フレネル）
    LoadSeaShader();        // 海をテクスチャなしで描く用（波の生成 + 反射）
    LoadSkyShader();        // 空をテクスチャなしで描く用（グラデーション + 太陽）
    LoadSpeedBlurShader();  // 全画面三角形のVSもこの中で作る
    LoadBloomShader();
    LoadVolumeCloudShader(); // 厚みのある雲。3Dノイズの生成もこの中で行う

    CreateCube();
    CreateSkyPlanes();
    CreateBulletMesh();
    CreateSmokeMesh();
    LoadSmokeShader();
    LoadSplashShader();
    LoadEffectShader();
    LoadExhaustShader();
    LoadRockShader();       // 海上の岩(距離の霧つき)。入力レイアウトはLoadModelShaderで作ったものを使う
    LoadLitModelShader();   // 自機を太陽光で照らす用(法線つき)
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

    BulletVertex verts[] =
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
    context->VSSetShader(bulletVertexShader, nullptr, 0);
    context->PSSetShader(bulletPixelShader, nullptr, 0);
    context->IASetInputLayout(bulletInputLayout);

    UINT stride = sizeof(BulletVertex);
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
    skyIndexCount = _countof(skyIdx);

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(skyVerts);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ skyVerts };
    device->CreateBuffer(&vbd, &vinit, &skyVertexBuffer);

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(skyIdx);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ skyIdx };
    device->CreateBuffer(&ibd, &iinit, &skyIndexBuffer);

    // 海の板
    ModelVertex seaVerts[] =
    {
        { {-size, 0.0f, -size}, {0.0f, 0.0f} },
        { { size, 0.0f, -size}, {uvTile, 0.0f} },
        { { size, 0.0f,  size}, {uvTile, uvTile} },
        { {-size, 0.0f,  size}, {0.0f, uvTile} },
    };
    uint32_t seaIdx[] = { 0,1,2, 0,2,3 };
    seaIndexCount = _countof(seaIdx);

    D3D11_BUFFER_DESC vbd2{};
    vbd2.Usage = D3D11_USAGE_DEFAULT;
    vbd2.ByteWidth = sizeof(seaVerts);
    vbd2.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit2{ seaVerts };
    device->CreateBuffer(&vbd2, &vinit2, &seaVertexBuffer);

    D3D11_BUFFER_DESC ibd2{};
    ibd2.Usage = D3D11_USAGE_DEFAULT;
    ibd2.ByteWidth = sizeof(seaIdx);
    ibd2.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit2{ seaIdx };
    device->CreateBuffer(&ibd2, &iinit2, &seaIndexBuffer);
}

bool Renderer::LoadSkyTextures(const wchar_t* skyPath, const wchar_t* seaPath)
{
    bool ok1 = LoadTexture(skyPath, &skyTexture, &skySampler);
    bool ok2 = LoadTexture(seaPath, &seaTexture, &seaSampler);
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
void Renderer::ApplySkyProcSettings()
{
    SkyBuffer cb{};
    cb.sunX = skyProc.sunDirection.x;
    cb.sunY = skyProc.sunDirection.y;
    cb.sunZ = skyProc.sunDirection.z;
    cb.sunSize = skyProc.sunSize;
    cb.zenithR = skyProc.zenithColor.x;
    cb.zenithG = skyProc.zenithColor.y;
    cb.zenithB = skyProc.zenithColor.z;
    cb.sunIntensity = skyProc.sunIntensity;
    cb.gradientPower = skyProc.gradientPower;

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
    cb.octaveFalloff = seaWave.octaveFalloff;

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

void Renderer::DrawSky(const XMFLOAT3& cameraPos)
{
    // 裏面も描画
    context->RSSetState(rasterStateNoCull);
    // 深度は常に通す（空は常に背景）
    context->OMSetDepthStencilState(depthStateSky, 1);

    // 頂点はどちらの経路でもModelVertexなので入力レイアウトは共通
    context->IASetInputLayout(modelInputLayout);

    if (skyProc.enabled)
    {
        // テクスチャを使わず、グラデーション・太陽をPSの中で作る。
        // カメラ位置と地平線の色はb0、空の設定はb1から渡す。
        context->VSSetShader(worldUVVertexShader, nullptr, 0);
        context->PSSetShader(skyPixelShader, nullptr, 0);
        ApplyBackgroundSettings(skySettings, cameraPos);
        ApplySkyProcSettings();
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

    context->PSSetShaderResources(0, 1, &skyTexture);
    context->PSSetSamplers(0, 1, &skySampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &skyVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(skyIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(skyIndexCount, 0, 0);

    // 元に戻す
    context->RSSetState(rasterState);
    context->OMSetDepthStencilState(depthState, 1);
}

void Renderer::DrawSea(const XMFLOAT3& cameraPos, float time)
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

        // 海面に漂う霧。岩と同じもの(SetSceneFogで毎フレーム更新)
        context->PSSetConstantBuffers(2, 1, &sceneFogCB);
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

    context->PSSetShaderResources(0, 1, &seaTexture);
    context->PSSetSamplers(0, 1, &seaSampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &seaVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(seaIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(seaIndexCount, 0, 0);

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

    UINT flags = 0;
#ifdef _DEBUG
    // デバッグレイヤー(SDK Layers)は VS 環境にしか無い。Release で付けると
    // 配布先でデバイス作成が失敗して起動できなくなるので Debug 時だけにする。
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    // シェーダーは SM5.0 なので 11_0 必須。対応GPUが無ければ下の WARP(CPU描画)へ回る。
    D3D_FEATURE_LEVEL levels[] =
    {
        D3D_FEATURE_LEVEL_11_0,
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
    // 雲のパスで深度をテクスチャとして読むので、型なしで作ってDSVとSRVの両方を切り出す
    depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.SampleDesc.Quality = 0;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

    // Resize()から呼ばれたとき、古い深度テクスチャをつかんだままにしない
    if (depthSRV) { depthSRV->Release(); depthSRV = nullptr; }

    ID3D11Texture2D* depthBuffer = nullptr;
    HRESULT hr = device->CreateTexture2D(&depthDesc, nullptr, &depthBuffer);
    if (FAILED(hr)) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
    dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    hr = device->CreateDepthStencilView(depthBuffer, &dsvDesc, &dsv);

    // 深度の24bitだけを0～1の値として読む。作れなくても雲が描かれないだけなので失敗扱いにしない
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    if (FAILED(device->CreateShaderResourceView(depthBuffer, &srvDesc, &depthSRV)))
        OutputDebugStringA("深度SRV 作成失敗\n");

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
    // 1.0を超える明るさを残す(HDR)。バックバッファへはResolveSceneでトーンマッピングして移す
    td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&td, nullptr, &sceneTexture)))            return false;
    if (FAILED(device->CreateRenderTargetView(sceneTexture, nullptr, &sceneRTV)))   return false;
    if (FAILED(device->CreateShaderResourceView(sceneTexture, nullptr, &sceneSRV))) return false;

    // 厚みのある雲の描画先。重いので画面の半分の解像度で描き、CloudCompositePSで引き伸ばして重ねる。
    // 透過率を細かく残したいので16bit浮動小数にする。作れなくても雲が描かれないだけにする
    cloudWidth = (std::max)(1, (m_width + 1) / 2);
    cloudHeight = (std::max)(1, (m_height + 1) / 2);
    D3D11_TEXTURE2D_DESC ctd = td;
    ctd.Width = cloudWidth;
    ctd.Height = cloudHeight;
    ctd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (SUCCEEDED(device->CreateTexture2D(&ctd, nullptr, &cloudTexture)))
    {
        device->CreateRenderTargetView(cloudTexture, nullptr, &cloudRTV);
        device->CreateShaderResourceView(cloudTexture, nullptr, &cloudSRV);
    }

    // 雲の中にいる間だけ使う1/4解像度の描画先。作れなければ常に1/2で描く
    cloudQuarterWidth = (std::max)(1, (m_width + 3) / 4);
    cloudQuarterHeight = (std::max)(1, (m_height + 3) / 4);
    ctd.Width = cloudQuarterWidth;
    ctd.Height = cloudQuarterHeight;
    if (SUCCEEDED(device->CreateTexture2D(&ctd, nullptr, &cloudTextureQuarter)))
    {
        device->CreateRenderTargetView(cloudTextureQuarter, nullptr, &cloudRTVQuarter);
        device->CreateShaderResourceView(cloudTextureQuarter, nullptr, &cloudSRVQuarter);
    }

    // 雲の縮小ピクセルごとに担当した奥行き。合成(CloudCompositePS)で機体の輪郭を見分けるのに使う
    D3D11_TEXTURE2D_DESC dtd = ctd;
    dtd.Format = DXGI_FORMAT_R32_FLOAT;
    dtd.Width = cloudWidth;
    dtd.Height = cloudHeight;
    if (SUCCEEDED(device->CreateTexture2D(&dtd, nullptr, &cloudDepthTexture)))
    {
        device->CreateRenderTargetView(cloudDepthTexture, nullptr, &cloudDepthRTV);
        device->CreateShaderResourceView(cloudDepthTexture, nullptr, &cloudDepthSRV);
    }
    dtd.Width = cloudQuarterWidth;
    dtd.Height = cloudQuarterHeight;
    if (SUCCEEDED(device->CreateTexture2D(&dtd, nullptr, &cloudDepthTextureQuarter)))
    {
        device->CreateRenderTargetView(cloudDepthTextureQuarter, nullptr, &cloudDepthRTVQuarter);
        device->CreateShaderResourceView(cloudDepthTextureQuarter, nullptr, &cloudDepthSRVQuarter);
    }

    // ブルームの縮小バッファ。1段でも作れなければブルームなしで動く
    D3D11_TEXTURE2D_DESC btd = td;
    int bw = m_width, bh = m_height;
    bloomAvailable = true;
    for (int i = 0; i < bloomMipCount; i++)
    {
        bw = (std::max)(1, (bw + 1) / 2);
        bh = (std::max)(1, (bh + 1) / 2);
        bloomWidth[i] = bw;
        bloomHeight[i] = bh;
        btd.Width = bw;
        btd.Height = bh;
        if (FAILED(device->CreateTexture2D(&btd, nullptr, &bloomTexture[i])) ||
            FAILED(device->CreateRenderTargetView(bloomTexture[i], nullptr, &bloomRTV[i])) ||
            FAILED(device->CreateShaderResourceView(bloomTexture[i], nullptr, &bloomSRV[i])))
        {
            bloomAvailable = false;
            break;
        }
    }
    return true;
}

void Renderer::ReleaseSceneTarget()
{
    if (sceneSRV)     { sceneSRV->Release();     sceneSRV = nullptr; }
    if (sceneRTV)     { sceneRTV->Release();     sceneRTV = nullptr; }
    if (sceneTexture) { sceneTexture->Release(); sceneTexture = nullptr; }
    if (cloudSRV)     { cloudSRV->Release();     cloudSRV = nullptr; }
    if (cloudRTV)     { cloudRTV->Release();     cloudRTV = nullptr; }
    if (cloudTexture) { cloudTexture->Release(); cloudTexture = nullptr; }
    if (cloudSRVQuarter)     { cloudSRVQuarter->Release();     cloudSRVQuarter = nullptr; }
    if (cloudRTVQuarter)     { cloudRTVQuarter->Release();     cloudRTVQuarter = nullptr; }
    if (cloudTextureQuarter) { cloudTextureQuarter->Release(); cloudTextureQuarter = nullptr; }
    if (cloudDepthSRV)            { cloudDepthSRV->Release();            cloudDepthSRV = nullptr; }
    if (cloudDepthRTV)            { cloudDepthRTV->Release();            cloudDepthRTV = nullptr; }
    if (cloudDepthTexture)        { cloudDepthTexture->Release();        cloudDepthTexture = nullptr; }
    if (cloudDepthSRVQuarter)     { cloudDepthSRVQuarter->Release();     cloudDepthSRVQuarter = nullptr; }
    if (cloudDepthRTVQuarter)     { cloudDepthRTVQuarter->Release();     cloudDepthRTVQuarter = nullptr; }
    if (cloudDepthTextureQuarter) { cloudDepthTextureQuarter->Release(); cloudDepthTextureQuarter = nullptr; }
    for (int i = 0; i < bloomMipCount; i++)
    {
        if (bloomSRV[i])     { bloomSRV[i]->Release();     bloomSRV[i] = nullptr; }
        if (bloomRTV[i])     { bloomRTV[i]->Release();     bloomRTV[i] = nullptr; }
        if (bloomTexture[i]) { bloomTexture[i]->Release(); bloomTexture[i] = nullptr; }
    }
    bloomAvailable = false;
}

void Renderer::CreateCube()
{
    BulletVertex cubeVertices[] =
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

void Renderer::LoadSpeedBlurShader()
{
    // 全画面三角形のVSはこのパスでしか使わないので、ここでまとめて作る
    std::vector<char> vsData = LoadFile("FullscreenVS.cso");
    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &fullscreenVertexShader);
    if (FAILED(hr)) OutputDebugStringA("Fullscreen VS 作成失敗\n");

    std::vector<char> psData = LoadFile("SpeedBlurPS.cso");
    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &speedBlurPixelShader);
    if (FAILED(hr)) OutputDebugStringA("SpeedBlur PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SpeedBlurBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &speedBlurCB);

    // 画面端でサンプルがはみ出しても縁の色を引き伸ばすだけにする
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &sceneSampler);
}

void Renderer::LoadBloomShader()
{
    std::vector<char> data = LoadFile("BloomDownPS.cso");
    if (FAILED(device->CreatePixelShader(data.data(), data.size(), nullptr, &bloomDownPixelShader)))
        OutputDebugStringA("BloomDown PS 作成失敗\n");
    data = LoadFile("BloomUpPS.cso");
    if (FAILED(device->CreatePixelShader(data.data(), data.size(), nullptr, &bloomUpPixelShader)))
        OutputDebugStringA("BloomUp PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(BloomBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &bloomCB);
}

void Renderer::RenderBloom()
{
    // 全画面三角形を縮小バッファへ描く。深度は使わない
    context->OMSetDepthStencilState(depthStateUI, 1);
    context->VSSetShader(fullscreenVertexShader, nullptr, 0);
    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->PSSetSamplers(0, 1, &sceneSampler);
    context->PSSetConstantBuffers(0, 1, &bloomCB);

    ID3D11ShaderResourceView* nullSRV = nullptr;
    auto pass = [&](int dst, ID3D11ShaderResourceView* src, int srcW, int srcH, float param)
    {
        // 前のパスの入力が今回の出力のことがあるので、先に外してから繋ぎ直す
        context->PSSetShaderResources(0, 1, &nullSRV);
        context->OMSetRenderTargets(1, &bloomRTV[dst], nullptr);
        D3D11_VIEWPORT vp{ 0.0f, 0.0f, (float)bloomWidth[dst], (float)bloomHeight[dst], 0.0f, 1.0f };
        context->RSSetViewports(1, &vp);

        BloomBuffer cb{ 1.0f / (float)srcW, 1.0f / (float)srcH, param, 0.0f };
        D3D11_MAPPED_SUBRESOURCE mapped{};
        context->Map(bloomCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        memcpy(mapped.pData, &cb, sizeof(cb));
        context->Unmap(bloomCB, 0);

        context->PSSetShaderResources(0, 1, &src);
        context->Draw(3, 0);
    };

    // 縮小: シーン → 1/2 → … → 1/64。最初の段だけ、極端に明るい1点がちらつかないよう重みを付ける
    context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    context->PSSetShader(bloomDownPixelShader, nullptr, 0);
    pass(0, sceneSRV, m_width, m_height, 1.0f);
    for (int i = 1; i < bloomMipCount; i++)
        pass(i, bloomSRV[i - 1], bloomWidth[i - 1], bloomHeight[i - 1], 0.0f);

    // 拡大: 小さい段をぼかしながら1つ大きい段へ足す。最後にbloomSRV[0]へ全段の和が残る
    context->OMSetBlendState(blendStateOne, nullptr, 0xFFFFFFFF);
    context->PSSetShader(bloomUpPixelShader, nullptr, 0);
    for (int i = bloomMipCount - 1; i > 0; i--)
        pass(i - 1, bloomSRV[i], bloomWidth[i], bloomHeight[i], bloom.radius);

    context->PSSetShaderResources(0, 1, &nullSRV);
    SetViewport();
}

void Renderer::ResolveScene(float centerX, float centerY, float intensity, const SpeedBlurSettings& settings,
                            const ShockRing& ring)
{
    sceneResolved = true;

    // シーンは浮動小数なのでバックバッファへコピーできない。必ず全画面パスでトーンマッピングして移す
    const bool useBloom = bloom.strength > 0.0f && bloomAvailable
                       && bloomDownPixelShader && bloomUpPixelShader && blendStateOne;
    if (useBloom) RenderBloom();

    // ここから先はバックバッファへ描く。深度バッファはそのまま使い回す
    context->OMSetRenderTargets(1, &rtv, dsv);
    if (!speedBlurPixelShader)
    {
        // 3Dは映らなくなるが落ちはしない。RenderBloomで変えた状態だけ戻す
        context->OMSetDepthStencilState(depthState, 1);
        context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
        return;
    }

    SpeedBlurBuffer cb{};
    cb.centerX = centerX;
    cb.centerY = centerY;
    cb.aspect = GetAspect();
    cb.intensity = intensity * settings.maxIntensity;
    cb.innerRadius = settings.innerRadius;
    cb.outerRadius = settings.outerRadius;
    cb.strength = settings.strength;
    cb.streakiness = settings.streakiness;
    cb.bloomStrength = useBloom ? bloom.strength : 0.0f;
    cb.bloomScale = 1.0f / (float)bloomMipCount;   // 全段の和なので段数で割って明るさを戻す
    cb.exposure = bloom.exposure;
    cb.shoulderStart = bloom.shoulderStart;
    cb.ringRadius = ring.radius;
    cb.ringWidth = ring.width;
    cb.ringDistort = ring.distort;
    cb.ringBright = ring.bright;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(speedBlurCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(speedBlurCB, 0);
    context->PSSetConstantBuffers(0, 1, &speedBlurCB);
    ID3D11ShaderResourceView* srvs[2] = { sceneSRV, useBloom ? bloomSRV[0] : nullptr };
    context->PSSetShaderResources(0, 2, srvs);
    context->PSSetSamplers(0, 1, &sceneSampler);

    // 全画面を上書きするので深度は無視、ブレンドもしない
    context->OMSetDepthStencilState(depthStateUI, 1);
    context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);

    context->VSSetShader(fullscreenVertexShader, nullptr, 0);
    context->PSSetShader(speedBlurPixelShader, nullptr, 0);

    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(3, 0);

    // 次のBegin()でsceneRTVをクリアするとき、SRVとして繋がったままだと警告が出るので外す
    ID3D11ShaderResourceView* nullSRVs[2] = {};
    context->PSSetShaderResources(0, 2, nullSRVs);

    context->OMSetDepthStencilState(depthState, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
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

    // 雲の合成用。雲テクスチャは rgb = 雲が足す光、a = 透過率 なので
    // 結果 = 雲の光 * 1 + シーン * 透過率 になるようにする
    D3D11_BLEND_DESC bdCloud{};
    auto& rtCloud = bdCloud.RenderTarget[0];
    rtCloud.BlendEnable = TRUE;
    rtCloud.SrcBlend = D3D11_BLEND_ONE;
    rtCloud.DestBlend = D3D11_BLEND_SRC_ALPHA;
    rtCloud.BlendOp = D3D11_BLEND_OP_ADD;
    rtCloud.SrcBlendAlpha = D3D11_BLEND_ZERO;
    rtCloud.DestBlendAlpha = D3D11_BLEND_ONE;
    rtCloud.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rtCloud.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    if (FAILED(device->CreateBlendState(&bdCloud, &blendStateCloud)))
        return false;

    // ブルームの段同士の足し込み用。アルファを見ずにそのまま足す
    D3D11_BLEND_DESC bdOne{};
    auto& rtOne = bdOne.RenderTarget[0];
    rtOne.BlendEnable = TRUE;
    rtOne.SrcBlend = D3D11_BLEND_ONE;
    rtOne.DestBlend = D3D11_BLEND_ONE;
    rtOne.BlendOp = D3D11_BLEND_OP_ADD;
    rtOne.SrcBlendAlpha = D3D11_BLEND_ONE;
    rtOne.DestBlendAlpha = D3D11_BLEND_ZERO;
    rtOne.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rtOne.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&bdOne, &blendStateOne)))
        return false;

    // 初期は通常ブレンド
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);

    return true;
}

void Renderer::LoadBulletShader()
{
    std::vector<char> vsData = LoadFile("VertexShader.cso");
    std::vector<char> psData = LoadFile("PixelShader.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &bulletVertexShader);
    if (FAILED(hr)) OutputDebugStringA("VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &bulletPixelShader);
    if (FAILED(hr)) OutputDebugStringA("PS 作成失敗\n");

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    hr = device->CreateInputLayout(layout, 3, vsData.data(), vsData.size(), &bulletInputLayout);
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

void Renderer::LoadRockShader()
{
    std::vector<char> vsData = LoadFile("RockVS.cso");
    std::vector<char> psData = LoadFile("RockPS.cso");

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &rockVertexShader);
    if (FAILED(hr)) OutputDebugStringA("Rock VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &rockPixelShader);
    if (FAILED(hr)) OutputDebugStringA("Rock PS 作成失敗\n");

    // 霧の定数バッファは海と岩で共用する(PSのb2)
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(SceneFogBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &sceneFogCB);
}

void Renderer::SetSceneFog(const XMFLOAT3& cameraPos, const XMFLOAT3& fogColor, float seaLevel)
{
    if (!sceneFogCB) return;

    SceneFogBuffer cb{};
    cb.fogR = fogColor.x;
    cb.fogG = fogColor.y;
    cb.fogB = fogColor.z;
    cb.density = sceneFog.density;
    cb.camX = cameraPos.x;
    cb.camY = cameraPos.y;
    cb.camZ = cameraPos.z;
    cb.falloff = 1.0f / (std::max)(sceneFog.thickness, 0.001f);
    cb.seaLevel = seaLevel;
    cb.fadeStart = sceneFog.fadeStart;
    cb.fadeEnd = (std::max)(sceneFog.fadeEnd, sceneFog.fadeStart + 1.0f);
    // 切ったときは霧だけ無くし、岩を端で消す処理は残す(消さないと端でポッと出る)
    cb.enabled = sceneFog.enabled ? 1.0f : 0.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(sceneFogCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(sceneFogCB, 0);
}

void Renderer::DrawRockMesh(
    ID3D11Buffer* vertexBuffer,
    ID3D11Buffer* indexBuffer,
    UINT indexCount,
    ID3D11ShaderResourceView* texture,
    ID3D11SamplerState* sampler)
{
    // シェーダーが読み込めなかったときは、霧なしの通常の描き方で代わりに描く
    if (!rockVertexShader || !rockPixelShader)
    {
        DrawTexturedMesh(vertexBuffer, indexBuffer, indexCount, texture, sampler);
        return;
    }

    context->VSSetShader(rockVertexShader, nullptr, 0);
    context->PSSetShader(rockPixelShader, nullptr, 0);
    context->IASetInputLayout(modelInputLayout);
    context->PSSetConstantBuffers(2, 1, &sceneFogCB);

    context->PSSetShaderResources(0, 1, &texture);
    context->PSSetSamplers(0, 1, &sampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(indexCount, 0, 0);
}

void Renderer::LoadLitModelShader()
{
    std::vector<char> vsData = LoadFile("LitModelVS.cso");
    std::vector<char> psData = LoadFile("LitModelPS.cso");
    if (vsData.empty() || psData.empty())
    {
        OutputDebugStringA("LitModel シェーダーの読み込み失敗\n");
        return;
    }

    HRESULT hr = device->CreateVertexShader(vsData.data(), vsData.size(), nullptr, &litModelVertexShader);
    if (FAILED(hr)) OutputDebugStringA("LitModel VS 作成失敗\n");

    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &litModelPixelShader);
    if (FAILED(hr)) OutputDebugStringA("LitModel PS 作成失敗\n");

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    hr = device->CreateInputLayout(layout, 3, vsData.data(), vsData.size(), &litModelInputLayout);
    if (FAILED(hr)) OutputDebugStringA("LitModel InputLayout 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(ModelLightBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &modelLightCB);
}

void Renderer::SetModelLight(const XMFLOAT3& cameraPos)
{
    if (!modelLightCB) return;

    // 空に見えている太陽と同じ向きから照らす。色は雲の日差しの色にそろえる
    XMFLOAT3 sun;
    XMStoreFloat3(&sun, XMVector3Normalize(XMLoadFloat3(&skyProc.sunDirection)));

    ModelLightBuffer cb{};
    cb.sunX = sun.x; cb.sunY = sun.y; cb.sunZ = sun.z;
    cb.sunIntensity = modelLight.sunIntensity;
    cb.sunR = volumeCloud.sunColor.x;
    cb.sunG = volumeCloud.sunColor.y;
    cb.sunB = volumeCloud.sunColor.z;
    cb.specularPower = (std::max)(modelLight.specularPower, 1.0f);
    cb.skyR = modelLight.skyAmbient.x;
    cb.skyG = modelLight.skyAmbient.y;
    cb.skyB = modelLight.skyAmbient.z;
    cb.specularStrength = modelLight.specularStrength;
    cb.groundR = modelLight.groundAmbient.x;
    cb.groundG = modelLight.groundAmbient.y;
    cb.groundB = modelLight.groundAmbient.z;
    cb.camX = cameraPos.x; cb.camY = cameraPos.y; cb.camZ = cameraPos.z;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(modelLightCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(modelLightCB, 0);
}

void Renderer::DrawLitMesh(
    ID3D11Buffer* vertexBuffer,
    ID3D11Buffer* indexBuffer,
    UINT indexCount,
    ID3D11ShaderResourceView* texture,
    ID3D11SamplerState* sampler,
    UINT startIndex)
{
    // シェーダーが読み込めなかったときは、陰影なしの通常の描き方で代わりに描く
    if (!litModelVertexShader || !litModelPixelShader || !litModelInputLayout || !modelLightCB)
    {
        DrawTexturedMesh(vertexBuffer, indexBuffer, indexCount, texture, sampler, startIndex);
        return;
    }

    context->VSSetShader(litModelVertexShader, nullptr, 0);
    context->PSSetShader(litModelPixelShader, nullptr, 0);
    context->IASetInputLayout(litModelInputLayout);
    context->PSSetConstantBuffers(3, 1, &modelLightCB);

    context->PSSetShaderResources(0, 1, &texture);
    context->PSSetSamplers(0, 1, &sampler);

    UINT stride = sizeof(ModelVertex);
    UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->DrawIndexed(indexCount, startIndex, 0);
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

void Renderer::DrawVaporParticles(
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
    if (!sceneResolved) ResolveScene(0.5f, 0.5f, 0.0f, SpeedBlurSettings{});

    swapChain->Present(vsync ? 1 : 0, 0);
}

// ---- 厚みのある雲 ----

namespace
{
    // 格子点ごとの乱数。座標を周期periodで折り返すので、ノイズがテクスチャの端でつながる
    uint32_t CloudHash(int x, int y, int z, int period, uint32_t seed)
    {
        x = ((x % period) + period) % period;
        y = ((y % period) + period) % period;
        z = ((z % period) + period) % period;
        uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ seed * 2654435761u;
        h ^= h >> 13;
        h *= 0x5bd1e995u;
        h ^= h >> 15;
        return h;
    }

    float CloudHash01(int x, int y, int z, int period, uint32_t seed)
    {
        return (CloudHash(x, y, z, period, seed) & 0xFFFFFF) / 16777216.0f;
    }

    // 値ノイズ。滑らかな濃淡で、雲全体のうねりを作る
    float TiledValueNoise(float x, float y, float z, int period, uint32_t seed)
    {
        int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
        float fx = x - ix, fy = y - iy, fz = z - iz;
        float ux = fx * fx * (3.0f - 2.0f * fx);
        float uy = fy * fy * (3.0f - 2.0f * fy);
        float uz = fz * fz * (3.0f - 2.0f * fz);

        auto corner = [&](int dx, int dy, int dz) { return CloudHash01(ix + dx, iy + dy, iz + dz, period, seed); };
        auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };

        float x00 = lerp(corner(0, 0, 0), corner(1, 0, 0), ux);
        float x10 = lerp(corner(0, 1, 0), corner(1, 1, 0), ux);
        float x01 = lerp(corner(0, 0, 1), corner(1, 0, 1), ux);
        float x11 = lerp(corner(0, 1, 1), corner(1, 1, 1), ux);
        return lerp(lerp(x00, x10, uy), lerp(x01, x11, uy), uz);
    }

    // Worleyノイズ。散らばった点に近いほど1になり、もこもこした塊の形になる
    float TiledWorley(float x, float y, float z, int period, uint32_t seed)
    {
        int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
        float minDist2 = 10.0f;
        for (int dz = -1; dz <= 1; dz++)
        for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
        {
            int cx = ix + dx, cy = iy + dy, cz = iz + dz;
            float px = cx + CloudHash01(cx, cy, cz, period, seed);
            float py = cy + CloudHash01(cx, cy, cz, period, seed + 1);
            float pz = cz + CloudHash01(cx, cy, cz, period, seed + 2);
            float ddx = px - x, ddy = py - y, ddz = pz - z;
            minDist2 = (std::min)(minDist2, ddx * ddx + ddy * ddy + ddz * ddz);
        }
        return 1.0f - (std::min)(sqrtf(minDist2), 1.0f);
    }

    // 値の範囲を0～1いっぱいに引き伸ばしてからR8へ詰める。
    // ノイズの組み合わせ方で偏った分布になっても、シェーダー側の「雲の量」が同じ感覚で効くようにする
    std::vector<uint8_t> NormalizeToBytes(const std::vector<float>& v)
    {
        auto minMax = std::minmax_element(v.begin(), v.end());
        float minV = *minMax.first, range = (std::max)(*minMax.second - *minMax.first, 0.0001f);
        std::vector<uint8_t> out(v.size());
        for (size_t i = 0; i < v.size(); i++)
            out[i] = (uint8_t)((v[i] - minV) / range * 255.0f + 0.5f);
        return out;
    }

    ID3D11ShaderResourceView* CreateNoiseTexture3D(ID3D11Device* device, const std::vector<uint8_t>& data, int size)
    {
        D3D11_TEXTURE3D_DESC td{};
        td.Width = td.Height = td.Depth = size;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = data.data();
        init.SysMemPitch = size;
        init.SysMemSlicePitch = size * size;

        ID3D11Texture3D* tex = nullptr;
        if (FAILED(device->CreateTexture3D(&td, &init, &tex))) return nullptr;

        ID3D11ShaderResourceView* srv = nullptr;
        device->CreateShaderResourceView(tex, nullptr, &srv);
        tex->Release();   // SRVが参照を持つので、テクスチャ本体はここで手放してよい
        return srv;
    }
}

void Renderer::CreateCloudNoiseTextures()
{
    // 雲の形(64^3)。値ノイズのうねりを、Worleyのもこもこした塊に沿わせる(Perlin-Worley)
    const int shapeSize = 64;
    std::vector<float> shape(shapeSize * shapeSize * shapeSize);
    for (int z = 0; z < shapeSize; z++)
    for (int y = 0; y < shapeSize; y++)
    for (int x = 0; x < shapeSize; x++)
    {
        float u = (x + 0.5f) / shapeSize, v = (y + 0.5f) / shapeSize, w = (z + 0.5f) / shapeSize;

        float value = (TiledValueNoise(u * 4, v * 4, w * 4, 4, 11) * 0.5f
                     + TiledValueNoise(u * 8, v * 8, w * 8, 8, 12) * 0.25f
                     + TiledValueNoise(u * 16, v * 16, w * 16, 16, 13) * 0.125f) / 0.875f;

        float worley = TiledWorley(u * 4, v * 4, w * 4, 4, 21) * 0.625f
                     + TiledWorley(u * 8, v * 8, w * 8, 8, 22) * 0.25f
                     + TiledWorley(u * 16, v * 16, w * 16, 16, 23) * 0.125f;

        // うねりの値を「Worleyの値～1」の範囲へ押し込む。塊の中ほど濃く、塊の間は薄くなる
        shape[(z * shapeSize + y) * shapeSize + x] = worley + value * (1.0f - worley);
    }
    // CPU側にも写しを残す。雲の中にいるかの判定(UpdateCloudResolution)で同じ形を読むため
    cloudShapeCpu = NormalizeToBytes(shape);
    cloudShapeSize = shapeSize;
    cloudShapeSRV = CreateNoiseTexture3D(device, cloudShapeCpu, shapeSize);

    // 縁を削る細かい模様(32^3)。Worleyだけで作る
    const int detailSize = 32;
    std::vector<float> detail(detailSize * detailSize * detailSize);
    for (int z = 0; z < detailSize; z++)
    for (int y = 0; y < detailSize; y++)
    for (int x = 0; x < detailSize; x++)
    {
        float u = (x + 0.5f) / detailSize, v = (y + 0.5f) / detailSize, w = (z + 0.5f) / detailSize;
        detail[(z * detailSize + y) * detailSize + x] =
              TiledWorley(u * 4, v * 4, w * 4, 4, 31) * 0.625f
            + TiledWorley(u * 8, v * 8, w * 8, 8, 32) * 0.25f
            + TiledWorley(u * 16, v * 16, w * 16, 16, 33) * 0.125f;
    }
    cloudDetailSRV = CreateNoiseTexture3D(device, NormalizeToBytes(detail), detailSize);

    if (!cloudShapeSRV || !cloudDetailSRV) OutputDebugStringA("雲ノイズテクスチャ 作成失敗\n");
}

void Renderer::LoadVolumeCloudShader()
{
    std::vector<char> psData = LoadFile("VolumeCloudPS.cso");
    HRESULT hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &volumeCloudPixelShader);
    if (FAILED(hr)) OutputDebugStringA("VolumeCloud PS 作成失敗\n");

    psData = LoadFile("CloudCompositePS.cso");
    hr = device->CreatePixelShader(psData.data(), psData.size(), nullptr, &cloudCompositePixelShader);
    if (FAILED(hr)) OutputDebugStringA("CloudComposite PS 作成失敗\n");

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(VolumeCloudBuffer);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&bd, nullptr, &volumeCloudCB);

    bd.ByteWidth = sizeof(CloudCarveBuffer);
    device->CreateBuffer(&bd, nullptr, &cloudCarveCB);

    bd.ByteWidth = sizeof(CloudCompositeBuffer);
    device->CreateBuffer(&bd, nullptr, &cloudCompositeCB);

    // ワールド座標をそのまま縮めて読むので、どれだけ遠くへ飛んでも繰り返して読めるようWRAPにする
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &cloudNoiseSampler);

    CreateCloudNoiseTextures();
}

float Renderer::SampleCloudShapeCpu(float u, float v, float w) const
{
    // GPUのSampleLevel(WRAP + LINEAR)と同じ読み方。テクセルの中心が(i + 0.5) / n にある
    const int n = cloudShapeSize;
    const float fx = u * n - 0.5f, fy = v * n - 0.5f, fz = w * n - 0.5f;
    const int ix = (int)floorf(fx), iy = (int)floorf(fy), iz = (int)floorf(fz);
    const float tx = fx - ix, ty = fy - iy, tz = fz - iz;

    auto at = [&](int x, int y, int z)
    {
        x = ((x % n) + n) % n;
        y = ((y % n) + n) % n;
        z = ((z % n) + n) % n;
        return cloudShapeCpu[(z * n + y) * n + x] / 255.0f;
    };
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };

    const float x00 = lerp(at(ix, iy, iz),         at(ix + 1, iy, iz),         tx);
    const float x10 = lerp(at(ix, iy + 1, iz),     at(ix + 1, iy + 1, iz),     tx);
    const float x01 = lerp(at(ix, iy, iz + 1),     at(ix + 1, iy, iz + 1),     tx);
    const float x11 = lerp(at(ix, iy + 1, iz + 1), at(ix + 1, iy + 1, iz + 1), tx);
    return lerp(lerp(x00, x10, ty), lerp(x01, x11, ty), tz);
}

float Renderer::CloudDensityCpu(const XMFLOAT3& p, float time) const
{
    if (cloudShapeCpu.empty()) return 0.0f;

    const VolumeCloudSettings& s = volumeCloud;
    const float top = (std::max)(s.top, s.bottom + 1.0f);
    const float h = (p.y - s.bottom) / (top - s.bottom);
    if (h <= 0.0f || h >= 1.0f) return 0.0f;

    auto saturate = [](float x) { return (std::min)((std::max)(x, 0.0f), 1.0f); };
    auto smoothstep = [&](float e0, float e1, float x)
    {
        const float t = saturate((x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    };

    // ここから下はVolumeCloudPS.hlslのSampleDensityと同じ式。片方を変えたらもう片方も合わせること
    const float weather = SampleCloudShapeCpu(p.x * s.weatherScale, p.z * s.weatherScale, 0.37f);
    const float localCoverage = saturate(s.coverage + (weather - 0.5f) * s.weatherAmount);

    const float base = SampleCloudShapeCpu((p.x + s.wind.x * time) * s.shapeScale,
                                           p.y * s.shapeScale,
                                           (p.z + s.wind.y * time) * s.shapeScale);
    const float profile = smoothstep(0.0f, 0.12f, h) * smoothstep(1.0f, 0.55f, h);

    const float lo = 1.0f - localCoverage;
    return saturate((base * profile - lo) / (std::max)(1.0f - lo, 0.0001f));
}

void Renderer::UpdateCloudResolution(const XMFLOAT3& cameraPos, const XMFLOAT3& forward, float time)
{
    if (!volumeCloud.dynamicResolution || !cloudRTVQuarter)
    {
        cloudUseQuarter = false;
        cloudInsideScore = 0.0f;
        return;
    }

    // カメラの位置と、少し先の2点で雲の濃さを見る。
    // 入る直前から下げておくと、雲に包まれて景色が霞んでいく間に切り替わるので目立たない
    const float ahead[3] = { 0.0f, 15.0f, 40.0f };
    float maxDensity = 0.0f;
    for (float a : ahead)
    {
        const XMFLOAT3 p = { cameraPos.x + forward.x * a,
                             cameraPos.y + forward.y * a,
                             cameraPos.z + forward.z * a };
        maxDensity = (std::max)(maxDensity, CloudDensityCpu(p, time));
    }

    // 雲の縁を出入りするたびに切り替わってちらつかないよう、
    // 平滑化したうえで「入る」と「出る」の閾値をずらしておく
    const float target = (std::min)(maxDensity * 4.0f, 1.0f);
    cloudInsideScore += (target - cloudInsideScore) * 0.2f;
    if (!cloudUseQuarter && cloudInsideScore > 0.3f)      cloudUseQuarter = true;
    else if (cloudUseQuarter && cloudInsideScore < 0.1f)  cloudUseQuarter = false;
}

void Renderer::DrawVolumetricClouds(const XMMATRIX& view, const XMMATRIX& proj,
                                    const XMFLOAT3& cameraPos, float time,
                                    const CloudCarveParams& carve)
{
    if (!volumeCloud.enabled) return;
    if (!volumeCloudPixelShader || !cloudCompositePixelShader || !cloudRTV || !depthSRV ||
        !cloudShapeSRV || !cloudDetailSRV || !cloudCarveCB ||
        !cloudDepthRTV || !cloudCompositeCB) return;

    const VolumeCloudSettings& s = volumeCloud;

    // 深度バッファの値を距離へ戻すため、射影行列から必要な2要素だけ取り出す
    XMFLOAT4X4 p;
    XMStoreFloat4x4(&p, proj);

    XMMATRIX invView = XMMatrixInverse(nullptr, view);
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, XMVector3Normalize(invView.r[2]));

    XMFLOAT3 sun;
    XMStoreFloat3(&sun, XMVector3Normalize(XMLoadFloat3(&skyProc.sunDirection)));

    // 雲の中ではほぼ全ピクセルが最後までレイマーチするので一番重い。
    // その間だけ1/4解像度で描く。雲の中は霧のような景色なので粗さが目立たない
    UpdateCloudResolution(cameraPos, forward, time);
    const bool lowRes = cloudUseQuarter && cloudDepthRTVQuarter;
    ID3D11RenderTargetView*   targetRTV = lowRes ? cloudRTVQuarter : cloudRTV;
    ID3D11ShaderResourceView* targetSRV = lowRes ? cloudSRVQuarter : cloudSRV;
    ID3D11RenderTargetView*   targetDepthRTV = lowRes ? cloudDepthRTVQuarter : cloudDepthRTV;
    ID3D11ShaderResourceView* targetDepthSRV = lowRes ? cloudDepthSRVQuarter : cloudDepthSRV;
    const int lowResWidth  = lowRes ? cloudQuarterWidth : cloudWidth;
    const int lowResHeight = lowRes ? cloudQuarterHeight : cloudHeight;

    VolumeCloudBuffer cb{};
    cb.invViewProj = XMMatrixTranspose(XMMatrixInverse(nullptr, view * proj));
    cb.cameraX = cameraPos.x; cb.cameraY = cameraPos.y; cb.cameraZ = cameraPos.z;
    cb.time = time;
    cb.forwardX = forward.x; cb.forwardY = forward.y; cb.forwardZ = forward.z;
    cb.projA = p._33;
    cb.sunX = sun.x; cb.sunY = sun.y; cb.sunZ = sun.z;
    cb.projB = p._43;
    cb.cloudBottom = s.bottom;
    cb.cloudTop = (std::max)(s.top, s.bottom + 1.0f);
    cb.coverage = s.coverage;
    cb.extinction = s.extinction;
    cb.shapeScale = s.shapeScale;
    cb.detailScale = s.detailScale;
    cb.weatherScale = s.weatherScale;
    cb.erosion = s.erosion;
    cb.windX = s.wind.x; cb.windZ = s.wind.y;
    cb.maxDistance = s.maxDistance;
    cb.fogDistance = (std::max)(s.fogDistance, 1.0f);
    cb.nearFadeStart = s.nearFadeStart;
    cb.nearFadeEnd = (std::max)(s.nearFadeEnd, s.nearFadeStart + 0.01f);
    cb.forwardScatter = s.forwardScatter;
    cb.ambientStrength = s.ambientStrength;
    cb.sunR = s.sunColor.x; cb.sunG = s.sunColor.y; cb.sunB = s.sunColor.z;
    cb.primarySteps = (float)s.primarySteps;
    // 遠くの雲は空・海と同じ地平線の色へ溶かす。環境光の上側は空の天頂色
    cb.horizonR = skySettings.horizonColor.x; cb.horizonG = skySettings.horizonColor.y; cb.horizonB = skySettings.horizonColor.z;
    cb.lightSteps = (float)s.lightSteps;
    cb.zenithR = skyProc.zenithColor.x; cb.zenithG = skyProc.zenithColor.y; cb.zenithB = skyProc.zenithColor.z;
    cb.weatherAmount = s.weatherAmount;
    cb.depthWidth = (float)m_width;
    cb.depthHeight = (float)m_height;
    cb.lightStepLength = s.lightStepLength;
    cb.emptySkipStride = (float)(std::max)(s.emptySkipStride, 1);
    cb.resolutionScale = lowRes ? 4.0f : 2.0f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(volumeCloudCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &cb, sizeof(cb));
    context->Unmap(volumeCloudCB, 0);

    // 自機が掘る穴
    CloudCarveBuffer carveCb{};
    const int trailCount = carve.trail ? (std::min)(carve.trailCount, cloudTrailCapacity) : 0;
    for (int i = 0; i < trailCount; i++) carveCb.trail[i] = carve.trail[i];
    carveCb.sightStartX = carve.sightStart.x; carveCb.sightStartY = carve.sightStart.y; carveCb.sightStartZ = carve.sightStart.z;
    carveCb.sightStrength = carve.sightStrength;
    carveCb.sightEndX = carve.sightEnd.x; carveCb.sightEndY = carve.sightEnd.y; carveCb.sightEndZ = carve.sightEnd.z;
    carveCb.trailCount = (float)trailCount;
    carveCb.trailRadius = s.trailRadius;
    carveCb.sightRadius = s.sightRadius;
    carveCb.recoverTime = (std::max)(s.recoverTime, 0.01f);
    carveCb.carveEdgeNoise = s.carveEdgeNoise;

    context->Map(cloudCarveCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &carveCb, sizeof(carveCb));
    context->Unmap(cloudCarveCB, 0);

    // 全画面三角形の共通設定
    context->VSSetShader(fullscreenVertexShader, nullptr, 0);
    context->IASetInputLayout(nullptr);
    ID3D11Buffer* nullVB = nullptr;
    UINT stride = 0, offset = 0;
    context->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->OMSetDepthStencilState(depthStateUI, 1);

    // ---- 1. 縮小した解像度(通常1/2、雲の中では1/4)で雲を描く ----
    // 深度をSRVで読むので、DSVは外しておく。
    // 同じテクスチャをDSVとSRVに同時に挿すと、D3DがSRVの方を黙って外してしまう
    // 1枚目に雲の色と透過率、2枚目にそのピクセルが担当した奥行きを書く
    ID3D11RenderTargetView* cloudTargets[2] = { targetRTV, targetDepthRTV };
    context->OMSetRenderTargets(2, cloudTargets, nullptr);
    D3D11_VIEWPORT vp{};
    vp.Width = (float)lowResWidth;
    vp.Height = (float)lowResHeight;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);
    context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);

    context->PSSetShader(volumeCloudPixelShader, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &volumeCloudCB);
    context->PSSetConstantBuffers(1, 1, &cloudCarveCB);
    ID3D11ShaderResourceView* srvs[3] = { depthSRV, cloudShapeSRV, cloudDetailSRV };
    context->PSSetShaderResources(0, 3, srvs);
    context->PSSetSamplers(0, 1, &cloudNoiseSampler);
    context->Draw(3, 0);

    ID3D11ShaderResourceView* nullSRVs[3] = { nullptr, nullptr, nullptr };
    context->PSSetShaderResources(0, 3, nullSRVs);

    // ---- 2. シーンへ重ねる ----
    context->OMSetRenderTargets(1, &sceneRTV, nullptr);
    SetViewport();
    context->OMSetBlendState(blendStateCloud, nullptr, 0xFFFFFFFF);

    // 奥行きの近い縮小ピクセルを優先して混ぜるので、フル解像度の深度も読む
    CloudCompositeBuffer ccb{};
    ccb.projA = p._33;
    ccb.projB = p._43;
    ccb.lowResWidth = (float)lowResWidth;
    ccb.lowResHeight = (float)lowResHeight;
    context->Map(cloudCompositeCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    memcpy(mapped.pData, &ccb, sizeof(ccb));
    context->Unmap(cloudCompositeCB, 0);

    context->PSSetShader(cloudCompositePixelShader, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &cloudCompositeCB);
    ID3D11ShaderResourceView* compositeSRVs[3] = { targetSRV, targetDepthSRV, depthSRV };
    context->PSSetShaderResources(0, 3, compositeSRVs);
    context->Draw(3, 0);

    context->PSSetShaderResources(0, 3, nullSRVs);

    // 以降の半透明は深度テストを使うので、DSVを付け直して既定の状態へ戻す
    context->OMSetRenderTargets(1, &sceneRTV, dsv);
    context->OMSetDepthStencilState(depthState, 1);
    context->OMSetBlendState(blendState, nullptr, 0xFFFFFFFF);
}