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
        DirectX::XMFLOAT3 normal;   // 末尾に足す。{pos, uv}で作っている所は(0,0,0)になり、今の描き方には影響しない
    };

    struct BulletVertex  // 弾(色付きの箱)用。CreateCubeも同じ形を使っている
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT3 color;
        DirectX::XMFLOAT2 uv;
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
        float octaveFalloff = 0.70f;    // 波を1本重ねるごとに強さを掛ける倍率。0.82だと細かい波の峰まで線になって浮き彫りに見えた
        float warpAmount = 2.0f;        // 直線の波をノイズで歪める量
        bool  simEnabled = true;        // 波動方程式の波紋を海面に足すか
        float simStrength = 1.0f;       // 波紋を足す強さ
        DirectX::XMFLOAT3 sunDirection = { 0.35f, 0.45f, 0.82f }; // 太陽へ向かうベクトル
        DirectX::XMFLOAT3 deepColor = { 0.03f, 0.16f, 0.30f };    // 波の谷の色
        DirectX::XMFLOAT3 shallowColor = { 0.12f, 0.45f, 0.62f }; // 波の峰の色
    };
    SeaWaveSettings seaWave;

    // 空をテクスチャなしで描くときの設定。
    // グラデーション・太陽を計算で作るので、画像は使わない。
    // 雲はVolumeCloudSettings(厚みのある雲)の方で描く。
    struct SkyProcSettings
    {
        bool  enabled = true;        // falseでテクスチャ描画に戻る(見比べ用)
        float sunSize = 0.012f;      // 太陽の大きさ
        float sunIntensity = 1.1f;   // 太陽の明るさ
        float gradientPower = 0.55f; // 小さいほど地平線の淡い色が広がる
        DirectX::XMFLOAT3 sunDirection = { 0.35f, 0.45f, 0.82f }; // 海と同じ向きにそろえる
        DirectX::XMFLOAT3 zenithColor = { 0.16f, 0.38f, 0.72f };  // 真上の色
    };
    SkyProcSettings skyProc;

    // SkyProcSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct SkyBuffer
    {
        float sunX, sunY, sunZ, sunSize;
        float zenithR, zenithG, zenithB, sunIntensity;
        float gradientPower, skyPadding0, skyPadding1, skyPadding2;
    };

    // 厚みのある雲(VolumeCloudPS)の設定。ImGuiから触れるようpublicに置く。
    // 雲は高度bottom～topの層としてワールドに固定し、自機には追従させない。
    // 飛行範囲(海面-100～上限90)と重ねておくと、雲の中に突っ込んで戦える。
    struct VolumeCloudSettings
    {
        bool  enabled = true;
        float bottom = 0.0f;            // 層の下端(ワールドY)
        float top = 130.0f;             // 層の上端。上限高度(90)より上まで取り、雲の上面を天井にする
        float coverage = 0.40f;         // 雲の量 0(快晴)～1(曇天)
        float extinction = 0.015f;      // 濃さ。1ワールド長あたりの減衰率
        float shapeScale = 0.004f;      // 1/雲の塊の大きさ。0.004なら250ワールド長で模様が一巡する
        float detailScale = 0.025f;     // 1/縁を削るノイズの大きさ
        float erosion = 0.4f;           // 縁を削る強さ
        float weatherScale = 0.0008f;   // 1/「雲の多い地域・少ない地域」の大きさ
        float weatherAmount = 0.8f;     // 地域ごとの雲の量のばらつき
        DirectX::XMFLOAT2 wind = { 3.0f, 1.0f }; // 雲が流れる速度(X,Z)。ワールド長/秒
        float maxDistance = 1500.0f;    // これより先の雲は描かない
        float fogDistance = 700.0f;     // 遠くの雲を地平線の色へ溶かす距離
        float nearFadeStart = 1.0f;     // カメラのすぐ近くの雲を薄くする範囲。
        float nearFadeEnd = 15.0f;      // 雲の中で視界が真っ白になりすぎないようにする
        float forwardScatter = 0.55f;   // 太陽の方向を見たときに雲の縁が光る強さ(0～0.9)
        float ambientStrength = 0.7f;   // 空からの環境光の強さ
        float lightStepLength = 2.0f;   // 影を求めるとき太陽方向へ進む1歩目の長さ
        int   primarySteps = 64;        // 視線方向のサンプル数。多いほど滑らかだが重い
        int   lightSteps = 5;           // 太陽方向のサンプル数
        int   emptySkipStride = 4;      // 雲のない所を進む歩幅(通常の何倍か)。1で大股を使わない(比較用)
        bool  dynamicResolution = true; // 雲の中にいる間は1/4解像度で描く。雲の中は全ピクセルが重いため
        DirectX::XMFLOAT3 sunColor = { 1.00f, 0.96f, 0.88f }; // 日差しの色

        // 自機が雲を掘る穴
        float trailRadius = 14.0f;      // 航跡のトンネルの半径。機体の大きさとカメラのずれを覆う太さ
        float sightRadius = 6.0f;       // カメラから自機までを掘る半径。旋回中にカメラが航跡から外れても機体が隠れない
        float recoverTime = 8.0f;       // 掘った雲が元に戻るまでの秒数
        float trailSpacing = 5.0f;      // 航跡を記録する間隔(ワールド長)。点は最大63個なので、これ×63より長い航跡は古い方から消える
        float carveEdgeNoise = 0.35f;   // 穴の縁をちぎれたように揺らす量
    };
    VolumeCloudSettings volumeCloud;

    // VolumeCloudSettingsをGPUへ送る形。VolumeCloudPS.hlslと並びを合わせること
    struct VolumeCloudBuffer
    {
        XMMATRIX invViewProj;
        float cameraX, cameraY, cameraZ, time;
        float forwardX, forwardY, forwardZ, projA;
        float sunX, sunY, sunZ, projB;
        float cloudBottom, cloudTop, coverage, extinction;
        float shapeScale, detailScale, weatherScale, erosion;
        float windX, windZ, maxDistance, fogDistance;
        float nearFadeStart, nearFadeEnd, forwardScatter, ambientStrength;
        float sunR, sunG, sunB, primarySteps;
        float horizonR, horizonG, horizonB, lightSteps;
        float zenithR, zenithG, zenithB, weatherAmount;
        float depthWidth, depthHeight, lightStepLength, emptySkipStride;
        float resolutionScale, padding0, padding1, padding2;
    };

    // 雲を掘る形。ゲーム側(GameScene)が毎フレーム組み立てて渡す。
    // Rendererはシーンをまたいで使い回すので、航跡そのものはここに持たせない
    static constexpr int cloudTrailCapacity = 64;
    struct CloudCarveParams
    {
        const DirectX::XMFLOAT4* trail = nullptr; // xyz = 位置、w = 記録した時刻。古い順
        int   trailCount = 0;
        DirectX::XMFLOAT3 sightStart = { 0.0f, 0.0f, 0.0f }; // 視線確保のカプセル(カメラ → 自機)
        DirectX::XMFLOAT3 sightEnd = { 0.0f, 0.0f, 0.0f };
        float sightStrength = 0.0f;               // 0で視線確保なし
    };

    // CloudCarveParamsとVolumeCloudSettingsの穴の設定をGPUへ送る形。VolumeCloudPS.hlslと並びを合わせること
    // CloudCompositePS.hlslと並びを合わせること
    struct CloudCompositeBuffer
    {
        float projA, projB, lowResWidth, lowResHeight;
    };

    struct CloudCarveBuffer
    {
        DirectX::XMFLOAT4 trail[cloudTrailCapacity];
        float sightStartX, sightStartY, sightStartZ, sightStrength;
        float sightEndX, sightEndY, sightEndZ, trailCount;
        float trailRadius, sightRadius, recoverTime, carveEdgeNoise;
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
        float simStrength, simTileScale, simEnabled; // 波動方程式の波紋テクスチャ用
        float octaveFalloff;                         // 細かい波の弱め方(SeaPS.hlslのseaHeight)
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

    // ダッシュ時のズームブラー(旧集中線)の調整値。ImGuiから触れるようGameSceneが保持する。
    // 半径は画面の高さを1とした単位で、自機のスクリーン位置からの距離で測る。
    struct SpeedBlurSettings
    {
        float innerRadius = 0.12f;   // ここまでは完全に鮮明(自機が滲まない範囲)
        float outerRadius = 0.55f;   // ここで全開。これより外は全開のまま
        float strength = 0.25f;      // 流れる長さ。中心からの距離に対する割合
        float streakiness = 0.60f;   // 0=霞のようにぼける, 1=明るい筋として残る
        float maxIntensity = 1.0f;   // ブースト最大時の強さ
    };
    // ソニックブームの歪みリング。中心はResolveSceneの(centerX, centerY)。
    // 長さは画面の高さを1とする。既定は全部0で、リングは出ない
    struct ShockRing
    {
        float radius = 0.0f;    // リングの半径
        float width = 0.0f;     // 帯の半幅
        float distort = 0.0f;   // 背景を外へ押しずらす量(UV)
        float bright = 0.0f;    // 帯の芯に足す白い縁の明るさ
    };
    // SpeedBlurSettingsをGPUへ送る形。HLSL側と並びを合わせること
    struct SpeedBlurBuffer
    {
        float centerX, centerY, aspect, intensity;
        float innerRadius, outerRadius, strength, streakiness;
        float bloomStrength, bloomScale, exposure, shoulderStart;
        float ringRadius, ringWidth, ringDistort, ringBright;
    };

    // ブルームとトーンマッピングの調整値。タイトルなど全シーンに掛かるのでRendererが持つ
    struct BloomSettings
    {
        float strength = 0.05f;      // lerp(scene, bloom, strength)。0でブルームなし
        float radius = 1.0f;         // 拡大時のテントの広がり(テクセル単位)
        float exposure = 1.0f;       // トーンマッピング前に掛ける露出
        float shoulderStart = 0.9f;  // これ以下は今まで通り。超えた明るさを1.0へ滑らかに寄せる
    };
    BloomSettings bloom;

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

    // ---- 海面に漂う霧(海と岩で共通、SceneFog.hlsli) ----
    // 海面で一番濃く、上へ行くほど薄くなる霧。海と岩の両方に同じ霧を掛けるので、
    // 遠くの岩は後ろの海と一緒に霧に沈む(岩だけに掛けると白っぽい岩が浮いて見える)
    struct SceneFogSettings
    {
        bool  enabled = true;
        float density = 0.0008f;    // 海面での濃さ。大きいほど近くから霞む
        float thickness = 80.0f;    // 霧の層の厚み(ワールド)。この高さで濃さが約1/3になる
        float fadeStart = 1700.0f;  // 岩をこの距離から半透明にし始め、
        float fadeEnd = 2000.0f;    // この距離で消す。岩の描く距離に合わせる
    };
    SceneFogSettings sceneFog;

    // 1フレームに1回、海を描く前に呼ぶ。霧の色は空と海の地平線の色を渡す
    void SetSceneFog(const DirectX::XMFLOAT3& cameraPos, const DirectX::XMFLOAT3& fogColor, float seaLevel);

    // ---- 海上の岩(霧つき) ----
    void LoadRockShader();
    void DrawRockMesh(
        ID3D11Buffer* vertexBuffer,
        ID3D11Buffer* indexBuffer,
        UINT indexCount,
        ID3D11ShaderResourceView* texture,
        ID3D11SamplerState* sampler
    );

    // ---- 太陽光で照らすモデル(自機) ----
    // 調整値。ImGuiから触れるようpublicに置く
    struct ModelLightSettings
    {
        float sunIntensity = 1.2f;       // 日なたの明るさ
        DirectX::XMFLOAT3 skyAmbient    = { 0.38f, 0.46f, 0.58f }; // 上向きの面に入る空の光
        DirectX::XMFLOAT3 groundAmbient = { 0.16f, 0.20f, 0.24f }; // 下向きの面に入る海からの照り返し
        float specularPower = 32.0f;     // ツヤの絞り
        float specularStrength = 0.35f;  // ツヤの強さ
    };
    ModelLightSettings modelLight;

    // GPUへ送る形。LitModelPS.hlslと並びを合わせること
    struct ModelLightBuffer
    {
        float sunX, sunY, sunZ, sunIntensity;
        float sunR, sunG, sunB, specularPower;
        float skyR, skyG, skyB, specularStrength;
        float groundR, groundG, groundB, padding0;
        float camX, camY, camZ, padding1;
    };

    void LoadLitModelShader();
    // 毎フレーム、照らすモデルを描く前に呼ぶ。太陽の向きは空(skyProc)と同じものを使う
    void SetModelLight(const DirectX::XMFLOAT3& cameraPos);
    // DrawTexturedMeshと同じ描き方に、太陽光の陰影を足したもの。頂点の法線が必要
    void DrawLitMesh(
        ID3D11Buffer* vertexBuffer,
        ID3D11Buffer* indexBuffer,
        UINT indexCount,
        ID3D11ShaderResourceView* texture,
        ID3D11SamplerState* sampler,
        UINT startIndex = 0
    );

    // 裏面カリングの切替。厚みのないメッシュを両面から見せたいときにfalseにする
    void SetBackfaceCulling(bool enable);

    void CreateSmokeMesh();
    void LoadSmokeShader();
    void DrawVaporParticles(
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
    bool LoadSkyTextures(const wchar_t* skyPath, const wchar_t* seaPath);
    void LoadBackgroundShader();
    void LoadSeaShader();

    // 波動方程式(WaveSim)の高さグリッドをGPUへ渡すためのテクスチャ。
    // 毎フレームCPUから書き換えるので動的テクスチャにしてある。
    void CreateWaveTexture(int gridSize);
    void UploadWaveHeights(const float* heights, int gridSize, float tileSize);
    void LoadSkyShader();
    // cameraPosはフレネル(視線角度による色の寄せ)の計算に使う
    void DrawSky(const DirectX::XMFLOAT3& cameraPos);
    // timeは波を動かすための経過秒
    void DrawSea(const DirectX::XMFLOAT3& cameraPos, float time);

    void CreateBulletMesh();
    void DrawBullet();

    // 共通テクスチャ読み込み
    bool LoadTexture(const wchar_t* path,
        ID3D11ShaderResourceView** outSRV,
        ID3D11SamplerState** outSampler);

    // 全画面三角形のVSとズームブラーのPSをまとめて読む
    void LoadSpeedBlurShader();
    // Begin()以降オフスクリーンへ描いていたシーンをバックバッファへ移す。
    // 3Dの描画が終わった直後、HUDの前に1回だけ呼ぶ。
    // (centerX, centerY)は流れの中心となる自機のスクリーンUV。
    // intensityが0ならブラーなし。ブルームとトーンマッピングは常に掛ける。
    // ringを渡すと同じ中心からソニックブームのリングを歪ませる
    void ResolveScene(float centerX, float centerY, float intensity, const SpeedBlurSettings& settings,
                      const ShockRing& ring = ShockRing{});

    // 厚みのある雲。ノイズテクスチャの生成もここで行う
    void LoadVolumeCloudShader();
    // 不透明物(機体・弾)をすべて描いた後、半透明(煙・炎)の前に1回呼ぶ。
    // 深度を読んで機体より奥の雲だけを描くので、不透明物より先に呼ぶと雲が機体を覆ってしまう
    void DrawVolumetricClouds(const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj,
                              const DirectX::XMFLOAT3& cameraPos, float time,
                              const CloudCarveParams& carve);
    // 今フレームの雲を1/4解像度で描いたか(デバッグ表示用)
    bool IsCloudLowResolution() const { return cloudUseQuarter; }
private:
    void LoadModelShader();
    void ApplyBackgroundSettings(const BackgroundSettings& settings, const DirectX::XMFLOAT3& cameraPos);
    void ApplySeaWaveSettings(float time);
    void ApplySkyProcSettings();
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTarget();
    bool CreateDepthStencil();
    bool CreateSceneTarget();
    void ReleaseSceneTarget();
    void CreateCloudNoiseTextures();
    // 雲の中にいるかをCPUで判定して、雲を描く解像度を決める
    void UpdateCloudResolution(const DirectX::XMFLOAT3& cameraPos, const DirectX::XMFLOAT3& forward, float time);
    // VolumeCloudPSのSampleDensity(縁を削らない版)と同じ計算をCPUで行う
    float CloudDensityCpu(const DirectX::XMFLOAT3& p, float time) const;
    float SampleCloudShapeCpu(float u, float v, float w) const;  // 形のノイズをWRAP・トライリニアで読む
    bool sceneResolved = false;  // End()でResolveScene未呼び出しを検知してコピーするため
    void CreateCube();        // 色付きキューブ（テスト用）
    bool CreateStates();
    void SetViewport();
    void LoadBulletShader();  // 弾のシェーダー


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
    ID3D11ShaderResourceView* depthSRV = nullptr; // 深度をシェーダーから読む用(雲が機体の奥で切れるように)

    // ステート
    ID3D11RasterizerState* rasterState = nullptr;
    ID3D11DepthStencilState* depthState = nullptr;
    ID3D11BlendState* blendState = nullptr;

    // キューブ用
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;

    // 弾のシェーダー(VertexShader.hlsl / PixelShader.hlsl)
    ID3D11VertexShader* bulletVertexShader = nullptr;
    ID3D11PixelShader* bulletPixelShader = nullptr;
    ID3D11InputLayout* bulletInputLayout = nullptr;

    ID3D11DepthStencilState* depthStateSky = nullptr;

    ID3D11VertexShader* fullscreenVertexShader = nullptr; // SV_VertexIDから全画面三角形を作るVS
    ID3D11DepthStencilState* depthStateUI = nullptr; // 深度を無視するUI/オーバーレイ用
    // 行列定数バッファ
    ID3D11Buffer* matrixBuffer = nullptr;


    // モデル（テクスチャ付き）
    ID3D11VertexShader* modelVertexShader = nullptr;
    ID3D11PixelShader* modelPixelShader = nullptr;
    ID3D11InputLayout* modelInputLayout = nullptr;
    

    // 空の板
    ID3D11Buffer* skyVertexBuffer = nullptr;
    ID3D11Buffer* skyIndexBuffer = nullptr;
    UINT skyIndexCount = 0;
    ID3D11ShaderResourceView* skyTexture = nullptr;
    ID3D11SamplerState* skySampler = nullptr;

    // 海の板
    ID3D11Buffer* seaVertexBuffer = nullptr;
    ID3D11Buffer* seaIndexBuffer = nullptr;
    UINT seaIndexCount = 0;
    ID3D11ShaderResourceView* seaTexture = nullptr;
    ID3D11SamplerState* seaSampler = nullptr;

    ID3D11RasterizerState* rasterStateNoCull = nullptr;

    //自機の発射する弾
    ID3D11Buffer* bulletVertexBuffer = nullptr;
    ID3D11Buffer* bulletIndexBuffer = nullptr;
    UINT bulletIndexCount = 0;
    // 翼端の水蒸気の板(水しぶきと共用)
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

    // 海面に漂う霧(PSのb2)。SceneFog.hlsliのSceneFogBufferと同じ並び
    struct SceneFogBuffer
    {
        float fogR, fogG, fogB, density;
        float camX, camY, camZ, falloff;
        float seaLevel, fadeStart, fadeEnd, enabled;
    };
    ID3D11Buffer* sceneFogCB = nullptr;

    // 海上の岩(霧つき)。入力レイアウトはモデルと共用
    ID3D11VertexShader* rockVertexShader = nullptr;
    ID3D11PixelShader*  rockPixelShader = nullptr;

    // 太陽光で照らすモデル(自機)
    ID3D11VertexShader* litModelVertexShader = nullptr;
    ID3D11PixelShader*  litModelPixelShader = nullptr;
    ID3D11InputLayout*  litModelInputLayout = nullptr;  // 位置・UV・法線
    ID3D11Buffer*       modelLightCB = nullptr;         // PSのb3(b2は霧が使っている)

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

    ID3D11BlendState* blendStateAdditive = nullptr;

    ID3D11DepthStencilState* depthStateNoWrite = nullptr; // 半透明パーティクル用

    // シーン全体の描画先。エンジンブラーで読み返すのでSRVも持つ
    ID3D11Texture2D* sceneTexture = nullptr;
    ID3D11RenderTargetView* sceneRTV = nullptr;
    ID3D11ShaderResourceView* sceneSRV = nullptr;
    ID3D11SamplerState* sceneSampler = nullptr;
    ID3D11PixelShader* speedBlurPixelShader = nullptr;
    ID3D11Buffer* speedBlurCB = nullptr;

    // ブルーム。シーンの1/2から1/64までの6段
    static constexpr int bloomMipCount = 6;
    ID3D11Texture2D* bloomTexture[bloomMipCount] = {};
    ID3D11RenderTargetView* bloomRTV[bloomMipCount] = {};
    ID3D11ShaderResourceView* bloomSRV[bloomMipCount] = {};
    int bloomWidth[bloomMipCount] = {};
    int bloomHeight[bloomMipCount] = {};
    bool bloomAvailable = false;      // 全段作れたときだけtrue
    ID3D11PixelShader* bloomDownPixelShader = nullptr;
    ID3D11PixelShader* bloomUpPixelShader = nullptr;
    ID3D11Buffer* bloomCB = nullptr;
    ID3D11BlendState* blendStateOne = nullptr;  // ONE+ONE。拡大した段を1つ大きい段へ足し込む
    struct BloomBuffer { float texelX, texelY, param, padding; };
    void LoadBloomShader();
    void RenderBloom();   // sceneSRVからbloomSRV[0]を作る

    // 厚みのある雲。半分の解像度のテクスチャへ描いてからシーンへ重ねる
    ID3D11PixelShader* volumeCloudPixelShader = nullptr;
    ID3D11PixelShader* cloudCompositePixelShader = nullptr;
    ID3D11Buffer* volumeCloudCB = nullptr;
    ID3D11Buffer* cloudCarveCB = nullptr;           // 自機が掘る穴(b1)
    ID3D11Texture2D* cloudTexture = nullptr;        // rgb = 雲が足す光、a = 透過率
    ID3D11RenderTargetView* cloudRTV = nullptr;
    ID3D11ShaderResourceView* cloudSRV = nullptr;
    int cloudWidth = 0;
    int cloudHeight = 0;
    // 雲の縮小ピクセルごとに担当した奥行き(R32_FLOAT)。合成で機体の輪郭を見分けるのに使う
    ID3D11Texture2D* cloudDepthTexture = nullptr;
    ID3D11RenderTargetView* cloudDepthRTV = nullptr;
    ID3D11ShaderResourceView* cloudDepthSRV = nullptr;
    ID3D11Texture2D* cloudDepthTextureQuarter = nullptr;
    ID3D11RenderTargetView* cloudDepthRTVQuarter = nullptr;
    ID3D11ShaderResourceView* cloudDepthSRVQuarter = nullptr;
    ID3D11Buffer* cloudCompositeCB = nullptr;
    // 雲の中にいる間に使う1/4解像度の描画先
    ID3D11Texture2D* cloudTextureQuarter = nullptr;
    ID3D11RenderTargetView* cloudRTVQuarter = nullptr;
    ID3D11ShaderResourceView* cloudSRVQuarter = nullptr;
    int cloudQuarterWidth = 0;
    int cloudQuarterHeight = 0;
    bool  cloudUseQuarter = false;   // 今1/4解像度で描いているか
    float cloudInsideScore = 0.0f;   // 雲の中にいる度合い(0～1)を平滑化した値。ちらつき防止
    std::vector<uint8_t> cloudShapeCpu; // 形のノイズのCPU側の写し。雲の中にいるかの判定に使う
    int cloudShapeSize = 0;
    ID3D11ShaderResourceView* cloudShapeSRV = nullptr;  // 3Dノイズ。雲の大まかな形
    ID3D11ShaderResourceView* cloudDetailSRV = nullptr; // 3Dノイズ。縁を削る細かい模様
    ID3D11SamplerState* cloudNoiseSampler = nullptr;    // WRAP。ワールド座標でそのまま繰り返し読む
    ID3D11BlendState* blendStateCloud = nullptr;        // シーン * 透過率 + 雲の光
};
