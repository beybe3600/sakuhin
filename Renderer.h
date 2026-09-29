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
        float edgeStart;
        float edgeEnd;
        float flowSpeed;
        float strength;
        float padding;
    };

    // 集中線の見た目の調整値。ImGuiから触れるようGameSceneが保持する
    struct SpeedLineSettings
    {
        float edgeStart = 0.32f;   // これより内側には出ない
        float edgeEnd = 0.75f;     // ここで最大の濃さ
        float flowSpeed = 1.4f;    // 外へ流れる速さ
        float strength = 1.0f;    // 全体の濃さ
    };
    // 空と海の見た目の調整値。ImGuiから触れるようpublicに置く。
    // worldUV=trueだと、板はカメラに追従したままテクスチャだけが世界に固定される。
    // その結果、飛んだ距離ぶんだけ景色が後ろへ流れ、旋回すれば流れる向きも変わる。
    struct BackgroundSettings
    {
        bool  worldUV     = true;   // falseで従来の貼り方(板1枚に引き伸ばし)に戻せる
        float tileSize    = 60.0f;  // タイル1枚のワールド長。小さいほど細かく速く流れる
        float detailScale = 0.31f;  // 繰り返しを崩すために重ねる2枚目の倍率
        float detailBlend = 0.5f;   // 2枚目の混ぜ具合。0で無効
        float fresnelPower    = 5.0f; // 立ち上がりの鋭さ。大きいほど地平線際だけが染まる
        float fresnelStrength = 1.0f; // 効き具合
        DirectX::XMFLOAT3 horizonColor = { 0.62f, 0.76f, 0.88f }; // 水平方向で寄っていく色
        DirectX::XMFLOAT3 baseColor = { 0.10f, 0.28f, 0.45f };    // テクスチャが透明な所で使う素の色
    };

    // 空は遠いのでタイルを大きく、フレネルは緩く。海は細かく、フレネルは強く。
    // 地平線を1本に見せるため、horizonColorは空と海で同じ値にしておくのが基本。
    BackgroundSettings skySettings{ true, 800.0f, 0.27f, 0.35f, 8.0f, 0.50f, { 0.55f, 0.68f, 0.80f }, { 0.35f, 0.58f, 0.85f } };
    BackgroundSettings seaSettings{ true,  60.0f, 0.31f, 0.40f, 13.0f, 0.55f, { 0.55f, 0.68f, 0.80f }, { 0.10f, 0.28f, 0.45f } };

    // 海面をテクスチャなしで描くときの設定。
    // 波の形も動きも光り方もシェーダーの中で作るので、画像は一切使わない。
    struct SeaWaveSettings
    {
        bool  enabled = true;      // falseでテクスチャ描画に戻る(見比べ用)
        float waveScale = 0.05f;   // 1/波長。0.05なら基本の波長が20ワールド長
        float waveHeight = 1.6f;   // 法線の起伏の強さ。大きいほど荒れて見える
        float waveSpeed = 0.9f;    // 波が動く速さ
        float specularPower = 90.0f;    // ギラつきの絞り
        float specularIntensity = 0.9f; // ギラつきの強さ
        float foamIntensity = 0.8f;      // 峰に乗せる白波の量
        float detailFade = 0.0025f;     // 遠景でオクターブを落とす速さ(1/400相当)
        float windAngle = 0.6f;         // 風向き(ラジアン)。波はこの向きへ進む
        float crossAngle = 0.5f;        // 風向きの左右に振る2本の波列の開き角(約30度)
        float sharpness = 1.5f;         // 峰の尖り
        float warpAmount = 2.0f;        // 直線の波をノイズで歪める量
        bool  simEnabled = true;        // 波動方程式の波紋を海面に足すか
        float simStrength = 1.0f;       // 波紋を足す強さ
        DirectX::XMFLOAT3 sunDirection = { 0.35f, 0.45f, 0.82f }; // 太陽へ向かうベクトル
        DirectX::XMFLOAT3 deepColor = { 0.03f, 0.16f, 0.30f };    // 波の谷の色
        DirectX::XMFLOAT3 shallowColor = { 0.12f, 0.45f, 0.62f }; // 波の峰の色
    };
    SeaWaveSettings seaWave;

    // 空をテクスチャなしで描くときの設定。
    // グラデーション・太陽・流れる雲をすべて計算で作るので、画像は使わない。
    struct SkyProcSettings
    {
        bool  enabled = true;        // falseでテクスチャ描画に戻る(見比べ用)
        float cloudScale = 0.0025f;  // 1/雲の大きさ。大きいほど雲が細かい
        float cloudCoverage = 0.42f; // 雲の量 0(快晴)?1(曇天)
        float cloudSpeed = 0.6f;     // 雲が流れる速さ
        float cloudSoftness = 0.14f; // 雲の輪郭のぼかし
        float sunSize = 0.012f;      // 太陽の大きさ
        float sunIntensity = 1.1f;   // 太陽の明るさ
        float gradientPower = 0.55f; // 小さいほど地平線の淡い色が広がる
        float cloudDetailFade = 0.0012f; // 遠景で雲のオクターブを落とす速さ
        DirectX::XMFLOAT3 sunDirection = { 0.35f, 0.45f, 0.82f }; // 海と同じ向きにそろえる
        DirectX::XMFLOAT3 zenithColor = { 0.16f, 0.38f, 0.72f };  // 真上の色
        DirectX::XMFLOAT3 cloudColor = { 0.96f, 0.97f, 1.00f };   // 雲の色
    };
    SkyProcSettings skyProc;

    // SkyProcSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct SkyBuffer
    {
        float time, cloudScale, cloudCoverage, cloudSpeed;
        float sunX, sunY, sunZ, sunSize;
        float zenithR, zenithG, zenithB, sunIntensity;
        float cloudR, cloudG, cloudB, cloudSoftness;
        float gradientPower, cloudDetailFade, skyPadding0, skyPadding1;
    };

    // SeaWaveSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct SeaBuffer
    {
        float time, waveScale, waveHeight, waveSpeed;
        float sunX, sunY, sunZ, specularPower;
        float deepR, deepG, deepB, specularIntensity;
        float shallowR, shallowG, shallowB, foamIntensity;
        float detailFade, windAngle, crossAngle, sharpness;
        float warpAmount, zenithR, zenithG, zenithB;   // 空の天頂色。映り込み用
        float simStrength, simTileScale, simEnabled, simPadding; // 波動方程式の波紋テクスチャ用
    };
    // 上のBackgroundSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct BackgroundBuffer
    {
        float uvScaleX, uvScaleY;
        float uvDriftX, uvDriftY;
        float detailScale, detailBlend;
        float fresnelPower, fresnelStrength;
        float cameraX, cameraY, cameraZ, padding0;
        float horizonR, horizonG, horizonB, padding1;
        float baseR, baseG, baseB, padding2;
    };

    struct SmokeBuffer
    {
        float colorR, colorG, colorB;
        float alpha;
    };
    // SplashPS.hlslと並びを合わせること
    struct SplashBuffer
    {
        float colorR, colorG, colorB;
        float alpha;
        float seaLevel;      // これより下のピクセルは捨てる(海は深度を書かないため)
        float padding[3];
    };
    struct ExhaustBuffer
    {
        float colorNearR, colorNearG, colorNearB;
        float intensity;
        float colorFarR, colorFarG, colorFarB;
        float padding;
    };

    // エフェクト用パーティクル1粒ぶんのGPUデータ。EffectVS.hlslの入力と並びを合わせること。
    // 色と大きさは寿命に合わせてCPUで補間済みの値を入れる
    struct ParticleInstance
    {
        DirectX::XMFLOAT3 pos;
        float size;                    // 半径
        DirectX::XMFLOAT4 color;
        DirectX::XMFLOAT3 stretchDir;  // 正規化済みの速度の向き
        float stretchLength;           // 0なら普通のビルボード
        float shape;                   // 0=光 1=炎 2=煙 3=火花
        float seed;                    // ノイズ模様を粒ごとにずらす
        float age;                     // 寿命の進み具合 0～1
        float rotation;                // ビルボードの回転(rad)
    };
    static constexpr UINT effectInstanceCapacity = 4096;   // 1フレームに描ける粒の上限

    // ダッシュ時にエンジン周りへ掛ける放射ブラーの調整値。ImGuiから触れるようGameSceneが保持する
    struct EngineBlurSettings
    {
        float innerRadius = 0.05f;   // ここまでは最大の強さ(画面の高さ=1の単位)
        float outerRadius = 0.35f;   // ここで効果が0になる
        float strength = 0.5f;       // 流れの長さ。中心からの距離に対する割合
        float maxIntensity = 0.34f;   // ブースト最大時の強さ
    };
    // EngineBlurSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct EngineBlurBuffer
    {
        float centerX, centerY, aspect, intensity;
        float innerRadius, outerRadius, strength, padding;
    };
    Renderer();
    ~Renderer();

    bool Init(HWND hwnd, int width = 1280, int height = 720);

    // クライアント領域のサイズが変わったときに、スワップチェーンと深度バッファを作り直す。
    // これを呼ばないとバックバッファは生成時のサイズのままで、
    // ImGuiは実サイズのビューポートに描くため、はみ出した部分(右下のレーダー等)が消える。
    // 描画中に呼ぶとRTVが差し替わって危険なので、メインループの先頭から呼ぶこと。
    void Resize(int width, int height);

    // 射影行列用。バックバッファの実サイズから求めるのでリサイズに追従する
    float GetAspect() const
    {
        // Resize()が0サイズを弾いているので通常ここは通らないが、保険として置く
        return (m_height > 0) ? static_cast<float>(m_width) / static_cast<float>(m_height)
                              : 16.0f / 9.0f;
    }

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
    // DrawTexturedMeshの「色つき・加算合成」版。
    // 炎専用ではないので、今後のエフェクトもRendererを太らせずに追加できる。
    void LoadExhaustShader();
    void DrawTintedMesh(
        ID3D11Buffer* vertexBuffer,
        ID3D11Buffer* indexBuffer,
        UINT indexCount,
        ID3D11ShaderResourceView* texture,
        ID3D11SamplerState* sampler,
        const DirectX::XMFLOAT3& colorNear,
        const DirectX::XMFLOAT3& colorFar,
        float intensity);

    void DrawTexturedMesh(
        ID3D11Buffer* vertexBuffer,
        ID3D11Buffer* indexBuffer,
        UINT indexCount,
        ID3D11ShaderResourceView* texture,
        ID3D11SamplerState* sampler,
        UINT startIndex = 0   // 1本のIBの一部だけを描くとき(破片など)に使う
    );

    // 裏面カリングの切替。厚みのないメッシュを両面から見せたいときにfalseにする
    void SetBackfaceCulling(bool enable);

    void CreateSmokeMesh();
    void LoadSmokeShader();
    void DrawSmokeParticles(
        const std::vector<SmokeParticle>& particles,
        const DirectX::XMMATRIX& view,
        const DirectX::XMMATRIX& proj);

    void LoadSplashShader();
    // 煙と同じ板(smokeVertexBuffer)を使い回す。飛沫だけ速度方向へ引き伸ばす
    void DrawSplashParticles(
        const std::vector<SplashParticle>& particles,
        float seaLevel, float dropletStretch,
        const DirectX::XMMATRIX& view,
        const DirectX::XMMATRIX& proj);

    // エフェクト用パーティクル。instancesは「アルファ合成の粒alphaCount個 → 加算合成の粒additiveCount個」の順に並べる。
    // 粒ごとに描画命令を出さず、合成方法ごとにDrawInstancedを1回ずつ呼ぶ
    void LoadEffectShader();
    void DrawEffectParticles(
        const ParticleInstance* instances,
        UINT alphaCount, UINT additiveCount,
        const DirectX::XMMATRIX& view,
        const DirectX::XMMATRIX& proj);

    // 行列定数バッファ
    void SetMatrix(const MatrixBuffer& mb);




    // 空・海の板（SkyPlanes）
    void CreateSkyPlanes();
    bool LoadSkyTextures(const wchar_t* topPath, const wchar_t* bottomPath);
    void LoadBackgroundShader();
    void LoadSeaShader();

    // 波動方程式(WaveSim)の高さグリッドをGPUへ渡すためのテクスチャ。
    // 毎フレームCPUから書き換えるので動的テクスチャにしてある。
    void CreateWaveTexture(int gridSize);
    void UploadWaveHeights(const float* heights, int gridSize, float tileSize);
    void LoadSkyShader();
    // cameraPosはフレネル(視線角度による色の寄せ)の計算に使う
    void DrawSkyTop(const DirectX::XMFLOAT3& cameraPos, float time);
    // timeは波を動かすための経過秒
    void DrawSkyBottom(const DirectX::XMFLOAT3& cameraPos, float time);

    void CreateBulletMesh();
    void DrawBullet();

    // 共通テクスチャ読み込み
    bool LoadTexture(const wchar_t* path,
        ID3D11ShaderResourceView** outSRV,
        ID3D11SamplerState** outSampler);

    void LoadSpeedLineShader();
    void DrawSpeedLines(float intensity, float time, const SpeedLineSettings& settings);

    void LoadEngineBlurShader();
    // Begin()以降オフスクリーンへ描いていたシーンをバックバッファへ移す。
    // 3Dの描画が終わった直後、スピードラインやHUDの前に1回だけ呼ぶ。
    // (centerX, centerY)はエンジンのスクリーンUV。intensityが0ならブラーなしでコピーする。
    void ResolveScene(float centerX, float centerY, float intensity, const EngineBlurSettings& settings);
    void LoadCloudShader();
    void DrawClouds(float centerX, float baseY, float centerZ,
        const XMMATRIX& view, const XMMATRIX& proj);
private:
    void LoadModelShader();
    void ApplyBackgroundSettings(const BackgroundSettings& settings, const DirectX::XMFLOAT3& cameraPos);
    void ApplySeaWaveSettings(float time);
    void ApplySkyProcSettings(float time);
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTarget();
    bool CreateDepthStencil();
    bool CreateSceneTarget();
    void ReleaseSceneTarget();
    bool sceneResolved = false;  // End()でResolveScene未呼び出しを検知してコピーするため
    void CreateCube();        // 色付きキューブ（テスト用）
    bool CreateStates();
    void SetViewport();
    void LoadShader();        // 基本カラーシェーダ


private:
    int m_width = 1280;
    int m_height = 720;

public:
    // 垂直同期。ONのままだとFPSがモニタのリフレッシュレートで頭打ちになり、
    // 実際の処理速度が分からない。デバッグUIの「性能」タブから切り替える。
    bool vsync = true;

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
    // 行列定数バッファ
    ID3D11Buffer* matrixBuffer = nullptr;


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

    // 着水の水しぶき(板は煙と共用)
    ID3D11VertexShader* splashVertexShader = nullptr;
    ID3D11PixelShader*  splashPixelShader = nullptr;
    ID3D11Buffer*       splashCB = nullptr;

    // エフェクト用パーティクル(インスタンシング)
    ID3D11VertexShader* effectVertexShader = nullptr;
    ID3D11PixelShader*  effectPixelShader = nullptr;
    ID3D11InputLayout*  effectInputLayout = nullptr;
    ID3D11Buffer*       effectInstanceBuffer = nullptr;  // 動的。毎フレームParticleInstanceを詰め直す
    ID3D11Buffer*       effectCB = nullptr;

    // エンジン噴射（ExhaustCone用のパイプライン）
    ID3D11PixelShader* exhaustPixelShader = nullptr;
    ID3D11Buffer* exhaustCB = nullptr;

    // 空・海をワールドUV+フレネルで描くためのパイプライン
    ID3D11VertexShader* worldUVVertexShader = nullptr;
    ID3D11PixelShader* backgroundPixelShader = nullptr;
    ID3D11Buffer* backgroundCB = nullptr;
    ID3D11PixelShader* seaPixelShader = nullptr;
    ID3D11Buffer* seaCB = nullptr;
    ID3D11Texture2D*          waveTexture = nullptr;   // R32_FLOAT、WaveSimの高さ
    ID3D11ShaderResourceView* waveSRV = nullptr;
    ID3D11SamplerState*       waveSampler = nullptr;
    float                     waveTileSize = 600.0f;  // UploadWaveHeightsで受け取り、cbufferへ渡す
    ID3D11PixelShader* skyPixelShader = nullptr;
    ID3D11Buffer* skyCB = nullptr;

    ID3D11PixelShader* cloudPixelShader = nullptr;
    ID3D11Buffer* cloudCB = nullptr;

    ID3D11BlendState* blendStateAdditive = nullptr;

    ID3D11DepthStencilState* depthStateNoWrite = nullptr; // 半透明パーティクル用

    // シーン全体の描画先。エンジンブラーで読み返すのでSRVも持つ
    ID3D11Texture2D* sceneTexture = nullptr;
    ID3D11RenderTargetView* sceneRTV = nullptr;
    ID3D11ShaderResourceView* sceneSRV = nullptr;
    ID3D11SamplerState* sceneSampler = nullptr;
    ID3D11PixelShader* engineBlurPixelShader = nullptr;
    ID3D11Buffer* engineBlurCB = nullptr;
};
