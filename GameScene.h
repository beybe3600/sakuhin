#pragma once
#include "Scene.h"
#include "Renderer.h"
#include "Camera.h"
#include "Plane.h"
#include "ModelLoader.h"
#include "Weapon.h"
#include "Particle.h"
#include "Model.h"
#include "Enemy.h"
#include "ExhaustCone.h"
#include "Radar.h"
#include "Missile.h"
#include "Dodge.h"
#include "WaveSim.h"
#include "RockField.h"
#include "HitEvent.h"
#include "EffectSystem.h"
#include "GunEffects.h"
#include "KillCam.h"
#include "StartIntro.h"
#include "TitlePilot.h"
#include "GameAudio.h"
#include "WaterFx.h"

class GameScene : public Scene
{
public:
    // SoundSystemはリトライをまたいで使い回すので、main.cppが持ち、参照だけを受け取る
    GameScene(Renderer& renderer, SoundSystem& sound) : renderer(renderer), audio(sound) {}
    // カーソルの閉じ込めはOS全体に効くので、シーンを抜けるときに必ず外す
    ~GameScene() override { ClipCursor(nullptr); }

    void Init() override;
    void Update(float dt) override;
    void Render() override;
    void OnMouseDelta(int dx, int dy) override;
    void OnMouseWheel(int delta) override;
    // 全デバッグUIを1つのウィンドウにタブでまとめる入口。
    // 下のDraw*DebugUI()はウィンドウを持たず、中身だけを出す。
    void DrawDebugWindow();
    void DrawPerfDebugUI();
    void DrawPlaneDebugUI();
    void DrawWeaponDebugUI();
    void DrawEnemyDebugUI();
    void DrawCameraDebugUI();
    void DrawExhaustDebugUI();
    void DrawSpeedBlurDebugUI();
    void DrawBloomDebugUI();
    void DrawRadarDebugUI();
    void DrawBackgroundDebugUI();
    // 自機・敵・武器の速度の前提(コメントでしか守られていなかったもの)が崩れていたら赤字で出す
    void DrawTuningWarnings();
private:
    // 海の波を動かすための経過秒。フェーズに関係なく積み続ける
    float sceneTime = 0.0f;

    // ===== 波動方程式の波紋 =====
    // 海面のうねりとは別に、航跡や自機の墜落から広がる波紋をシミュレーションで作る。
    // 差分法は固定ステップでないと安定しないので、dtを溜めて1/60秒ごとに進める。
    void UpdateWaveSim(float dt);
    void DrawWaveSimDebugUI();

    WaveSim waveSim;
    float   waveAccum = 0.0f;
    static constexpr float waveStepDt = 1.0f / 60.0f;
    static constexpr float seaLevel = -100.0f;      // 海面の高さ(Renderで板を置いている位置)
    // 海は深度を書かないので、海面下に潜った火や煙が透けて見える。海面で起こす爆発はこれだけ持ち上げる
    static constexpr float seaExplosionLift = 1.5f;

    // 発生源の調整値
    float waveRippleRadius = 12.0f;    // テスト用雨粒の波紋の半径(ワールド)。自機の墜落はこれの倍率で打つ
    float waveRippleStrength = -1.2f;  // 同じく波紋の深さ。負で凹み
    float wakeHeight = 25.0f;        // 海面からこの高さ以内を飛ぶと航跡が出る
    float wakeStrength = -0.06f;     // 航跡の1ステップあたりの強さ
    float wakeRadius = 8.0f;
    bool  waveRainTest = false;       // 動作確認用。ランダムな位置に波紋を落とす。確認が済んだらfalseに
    float waveRainPerSec = 3.0f;
    float waveRainAccum = 0.0f;

    // ===== 海上の岩 =====
    // 低空を飛んだときに横を流れていく目印。見た目はOBJモデルをそのまま置き、配置はRockFieldが決める。
    // ぶつかると海面と同じく墜落になる
    void DrawRockDebugUI();

    // 岩のモデル。マスに岩を置くとき、ここに並べたモデルからweightの比で1つを乱数で選ぶ。
    // 増やすときはこの表に1行足す。
    //
    // Rock (1).objは岩の群れと海の板がシーンごと書き出されたもので、元のテクスチャ(Rock (2).png)は左半分が岩、右半分が海。
    // 海はシェーダーで描いているので、OBJの中の海の板(オブジェクト名"sea")は読み込まない。
    // テクスチャも岩の左半分だけを切り出したRockTexture.pngを使い、uを2倍して合わせる。
    // 元の画像のままだと、u=0.5の境目やミップマップで右半分の海の青が岩ににじむ。
    // RockArch.objはTools/GenerateArchRock.jsで作った穴あき岩。同じテクスチャ・同じuの倍率で貼れるように作ってある
    struct RockModelDesc
    {
        const char* label;          // デバッグUIの表示名
        const char* path;
        const char* excludeShape;   // 読み込まないオブジェクト名。無ければnullptr
        float       weight;         // 選ばれやすさ(ほかのモデルとの比)
        float       sizeScale;      // 高さ(RockField::heightMin～heightMax)に掛ける倍率。1で他の岩と同じ大きさ
    };
    static constexpr RockModelDesc rockModelDescs[] = {
        { u8"岩の群れ", "Assets/Rock/Rock (1).obj", "sea",   2.0f, 1.0f },
        { u8"穴あき岩", "Assets/Rock/RockArch.obj", nullptr, 1.0f, 1.5f },  // 自機が穴を抜けやすいよう大きめ
    };
    static constexpr int rockModelCount = (int)(sizeof(rockModelDescs) / sizeof(rockModelDescs[0]));
    static constexpr const wchar_t* rockTexturePath  = L"Assets/Rock/RockTexture.png";
    static constexpr float          rockTextureUScale = 2.0f;

    RockField rocks;
    Model rockModels[rockModelCount];
    // RockFieldに登録した順のモデル。RockInstance::modelで引く。
    // 読み込めなかったモデルは登録しないので、rockModelsの添字とはずれることがある
    std::vector<Model*> rockFieldModels;
    std::vector<int>    rockFieldDescIndex;   // 同じ順で、rockModelDescsの添字(デバッグUIの表示名用)
    std::vector<RockInstance> visibleRocks;   // 描画用。毎フレームclearして容量を使い回す

    // ---- 岩のLOD ----
    // 岩は1つ7～9万ポリゴンあり、描画距離の中に何十個も並ぶので、遠い岩は粗いメッシュで描く。
    // 粗いメッシュは読み込み時に頂点クラスタリングで作る(MeshLod.h)。
    // LOD1, LOD2 の格子の細かさ = モデルの高さを何マスに切るか。読み込み時に使うので実行中は変えられない
    static constexpr int rockLodGrids[] = { 24, 10 };
    bool  rockLodEnabled = true;
    float rockLodDistance[2] = { 450.0f, 1100.0f };   // これより遠い岩をLOD1 / LOD2で描く
    int   rockTrianglesDrawn = 0;                     // デバッグ表示用。このフレームに描いた岩の三角形の数
    int   rockLodDrawnCount[3] = {};                  // デバッグ表示用。LODごとに描いた岩の数

    // ===== 当たり判定 =====
    // 判定は弾・ミサイルの「前フレームの位置→今の位置」の線分で行い、結果をhitEventsへ記録する。
    // 水しぶき・火花・爆発などの見た目はHandleHitEventsがhitEventsを読んで出す
    void ResolveCollisions();
    void DetectEnemyKills();
    void DetectPlayerKill();
    bool CheckPlaneHitSea();   // 自機が海面に届いたらPlayerHitSeaを記録してtrue
    bool CheckPlaneHitRock();  // 自機が岩にぶつかったらPlayerHitRockを記録してtrue
    void UpdateCeilingDamage(float dt);   // 上限高度より上にいる間、一定間隔でHPを1ずつ削る
    void HandleHitEvents();
    int  FindFirstEnemyHit(const XMFLOAT3& p0, const XMFLOAT3& p1, float radius, float& outT) const;

    // 敵同士の間隔。Separationは移動の前に全員分の離れる向きを計算し、
    // Overlapは移動の後に最低距離を割った組だけを押し戻す
    void UpdateEnemySeparation();
    void ResolveEnemyOverlap();

    std::vector<HitEvent> hitEvents;   // 今フレームの出来事。毎フレームclearして容量を使い回す

    // ===== エフェクト(ヒットの火花・撃墜の爆発・ミサイルの煙) =====
    // フェーズに関係なく更新するので、決着後も爆発や煙が最後まで残る
    EffectSystem effects;
    void EmitMissileTrails();

    // ===== ミサイル回避 =====
    // 敵ミサイルが迫ると警報、着弾の直前でスローになり、ロール中に起爆距離へ入ると回避になる
    void UpdateDodge(float dt);                         // 実時間dt。警報・スローの状態と世界の速さを決める
    float FindMissileThreat(XMFLOAT3& outPos) const;    // 最も近い敵ミサイルの着弾までの時間(世界時間)
    void ResetDodge();
    void DrawDodgeHud(const XMMATRIX& view);
    DodgeParams dodgeParams;
    DodgeState  dodge;

    // ===== 敵機銃の警告 =====
    // 機首を自機へ向けて射程に入った敵(=今にも撃ってくる敵)を方向マーカーと文字で知らせ、
    // 被弾したら弾が来た方向を短い間示す
    struct GunWarnParams
    {
        float rangeMul    = 1.3f;   // 敵の射程(fireRange)の何倍から警告するか。撃たれる少し前から出す
        float angleMul    = 2.0f;   // 敵の射撃角(fireHalfAngle)の何倍まで「狙われている」とみなすか
        float hitMarkTime = 1.0f;   // 被弾方向マーカーを出す実時間
    };
    GunWarnParams gunWarnParams;
    XMFLOAT3 lastHitFrom = { 0.0f, 0.0f, 0.0f };   // 最後に当たった弾が飛んできた側の点
    float hitMarkTimer = 0.0f;                      // 被弾方向マーカーの残り実時間
    void DrawGunWarningHud(const XMMATRIX& view, const XMMATRIX& proj);
    void DrawEffectDebugUI();

    // ===== 着水の水しぶき・翼端の水蒸気 =====
    // 粒の生成・更新・描画はWaterFxが持つ。GameSceneは「いつ・どこに」出すかだけを決める。
    // 海面の変形(WaveSim)は航跡と自機の墜落だけに使い、弾やミサイルの着弾では使わない。
    // フェーズに関係なく残し、消すのはInit(最初の起動とリトライ)だけ
    WaterFx water{ seaLevel };
    void DrawSplashDebugUI();

    // ===== ゲーム進行フェーズ ====
    // タイトルとゲームを1つのシーンで扱うことで、世界を作り直さずに
    // カメラだけを連続して動かせるようにしている。
    enum class Phase
    {
        Title,      // タイトル表示中。背後ではゲーム世界がそのまま動いている
        StartIntro, // Enter後の開始演出。自機が奥から走り込み、カメラが追従位置へ収まる
        Playing,    // 通常のゲームプレイ
        Falling,    // 撃墜後、機体が燃えながら海へ落ちている最中。操作は効かない
        KillCam,    // 最後の1機を撃墜した直後。世界をスローにして残骸の周りを回り込む
        Result     // 決着後。自機の周りをカメラが周回し、結果を表示する
    };

    enum class ResultKind
    {
        Clear,      // 敵を全滅させた
        GameOver    // 自機が撃墜された
    };

    void UpdateTitle(float dt);
    void UpdateStartIntro(float dt);
    void UpdatePlaying(float dt);
    void UpdateFalling(float dt);
    void UpdateKillCam(float dt);
    void UpdateResult(float dt);
    void UpdateTitleFraming(float dt);
    void GetTitleCameraPose(XMFLOAT3& outEye, XMFLOAT3& outLookAt) const;
    void EnterStartIntro(const XMFLOAT3& titleEye);
    void EnterFalling();
    void EnterKillCam();
    void EnterResult(ResultKind kind);
    void ClearProjectiles();       // 弾・ミサイル・敵弾を消す。FallingとResultでは弾を更新しないため
    bool IsPlaneVisible() const;   // 撃墜されても、海に落ちるまでは機体を描く
    void GetResultCameraPose(float radius, float height,
                             XMFLOAT3& outEye, XMFLOAT3& outLookAt) const;

    // タイトルとリザルトの文字。シーンに合わせて色・飾りを描き分ける。
    // 色の指定はimgui.hをヘッダに持ち込まないよう、種類だけを受けて.cpp側で決める
    enum class OverlayStyle
    {
        Title,     // BLACK IMPULSE
        Clear,     // CLEAR
        GameOver   // GAME OVER
    };
    void DrawOverlayText(OverlayStyle style, float alpha);

    // ---- キルカメラ ----
    // 世界側(敵・爆発・煙・波)だけをスローにし、カメラとシェイクは実時間で動かす。
    // worldTimeScaleはUpdateの冒頭で毎フレーム決める。KillCam中はその演出、Playing中はdebugWorldTimeScale、それ以外は1
    KillCamParams killCamParams;
    KillCamState  killCam;
    float worldTimeScale = 1.0f;
    // 動作確認用。Playing中の世界の速さをデバッグUIから変える(回避スローの土台)
    float debugWorldTimeScale = 1.0f;

    // クリア画面の飛び立ち。EnterResult(Clear)で初期化する
    ClearFlyOffParams clearFlyOffParams;
    ClearFlyOffState  clearFlyOff;
    void UpdateClearFlyOff(float dt);

    Phase phase = Phase::Title;
    bool  prevEnterState = false;
    float pressEnterBlinkTime = 0.0f;   // PRESS ENTERの明滅用。タイトル・開始演出・リザルトで進める
    float titleOrbitAngle = 0.0f;   // タイトルカメラの水平角
    float titleTextAlpha = 1.0f;    // 開始演出でカットした直後に文字をフェードアウトさせる
    float titleFadeInTimer = 0.0f;  // タイトル文字のフェードイン経過時間
    static constexpr float titleFadeInDelay = 0.5f;  // 画面が出てから文字が出始めるまでの待ち(秒)
    static constexpr float titleFadeInTime  = 2.5f;  // うっすら→くっきりになるまでの時間(秒)

    // タイトルカメラの注視点。自機と、その近くの敵の重心。
    // 機体が動くたびに急変しないよう毎フレーム補間する。
    XMFLOAT3 titleCenter = { 0.0f, 0.0f, 0.0f };
    bool  titleFramingInitialized = false;
    float titleFlybyTimer = 0.0f;   // 次に機体をカメラのそばへ通すまでの時間

    // ---- タイトルカメラの首振り ----
    // 注視点の位置を直接追うと、機体がカメラの真後ろへ回ったときに向きが180度近く振られて暴れる。
    // そこで「カメラから戦場の中心を見る向き」を基準に、そこからの首の角度で機体を追う
    float titleLookYaw   = 0.0f;   // 基準からの左右の首振り(rad)。右が正
    float titleLookPitch = 0.0f;   // 基準からの上下の首振り(rad)。上が正
    float titleLookFollow      = 0.7f;   // 機体の方向へ何割だけ首を振るか。1で機体を画面中央に捉える
    float titleLookMaxYaw      = 1.0f;   // 左右に振れる上限(rad)。約57度
    float titleLookMaxPitch    = 0.45f;  // 上下に振れる上限(rad)。約26度
    float titleLookBehindAngle = 1.9f;   // 機体が基準からこれ以上後ろ(rad、約110度)へ回ったら追わず、中心へ戻す
    float titleLookTurnRate    = 0.6f;   // 首を振る速さの上限(rad/s)。機体がカメラの横を抜けても振り回されない
    float titleLookSmooth      = 2.0f;   // 首振りの滑らかさ
    void UpdateTitleLook(float dt);

    // 開始演出。EnterStartIntroで初期化する
    StartIntroParams startIntroParams;
    StartIntroState  startIntro;

    // タイトルで自機を操る思考役。Init(リトライ含む)でResetする
    TitlePilot titlePilot;

    // ---- タイトル演出の調整用パラメータ ----
    static constexpr float titleBaseAngle = 3.6415927f; // 初期の水平角(rad)。自機の斜め後方上空になる
    static constexpr float titleOrbitSpeed = 0.10f;     // 周回速度(rad/s)。0.0fにすれば完全に固定
    static constexpr float titleFramingSmooth = 2.5f;   // 注視点の追従の滑らかさ。機体が速いので以前(1.5)より速く追う
    // カメラは機体を追わず、戦場の中心のまわりに固定の距離で置いて首だけを振る。
    // 機体を追って距離を取り直すと、機体がカメラへ寄ってくることが起きないため。
    // 戦場(TitlePilotParams::arenaRadius = 220)はこの軌道より広いので、機体はときどきカメラのそばを通る
    static constexpr float titleCamDistance = 110.0f;   // 戦場の中心からの水平距離
    static constexpr float titleCamHeight   = 20.0f;    // 戦場の中心からの高さ
    static constexpr float titleLookRange   = 150.0f;   // 自機からこれより遠い敵は注視点に入れない
    // ときどき機体をカメラのそばへ通す
    static constexpr float titleFlybyIntervalMin = 10.0f;  // 通す間隔(秒)。この範囲でランダムに決める
    static constexpr float titleFlybyIntervalMax = 18.0f;
    static constexpr float titleFlybyAhead = 12.0f;        // 通過点をカメラの視線方向へ出す量
    static constexpr float titleFlybySide  = 8.0f;         // 通過点をカメラの横へずらす量。カメラへ突っ込む絵にしない
    // ---- リザルト ----
    ResultKind resultKind = ResultKind::Clear;
    float resultTimer = 0.0f;
    float resultTextAlpha = 0.0f;
    float resultOrbitAngle = 0.0f;   // 周回の水平角。決着時のカメラ位置から逆算して始める
    float resultStartRadius = 0.0f;  // 決着時の水平距離。ここから定常軌道へ寄せる
    float resultStartHeight = 0.0f;  // 決着時の高さ
    XMFLOAT3 resultStartUp = { 0.0f, 1.0f, 0.0f }; // 決着時のカメラのup
    // 決着時の注視点。追従カメラは機体ではなくレティクルを見ているので、
    // 周回カメラの注視点(機体)へはここから補間して寄せる。いきなり機体を見ると向きが飛ぶ
    XMFLOAT3 resultStartLookAt = { 0.0f, 0.0f, 0.0f };

    static constexpr float resultRadius = 14.0f;        // 周回の半径
    static constexpr float resultHeightRatio = 0.35f;   // 半径に対する高さの比
    static constexpr float resultOrbitSpeed = 0.5f;     // 周回速度(rad/s)。1周およそ12秒
    static constexpr float resultBlendDuration = 1.2f;  // 決着位置から周回軌道へ寄るまでの時間(秒)
    static constexpr float resultTextFadeIn = 0.6f;     // 文字が浮かび上がるまでの時間(秒)

    // ---- 撃墜後の落下 ----
    float fallTimer = 0.0f;
    float fallMaxTime = 10.0f;   // これを過ぎても着水しなければResultへ進める(重力を0にしたときなどの保険)
    // 落下中のカメラ。追従カメラのままだと、上昇中に落とされたとき機体がカメラへ落ちてきて
    // 近すぎるので、離れた斜め上から見下ろす
    float fallCamRadius = 40.0f;      // 機体からの水平距離
    float fallCamHeight = 25.0f;      // 機体より上にとる高さ(約32度の見下ろし)
    float fallCamBlendTime = 1.0f;    // 撃墜時のカメラからこの位置へ寄るまでの時間(秒)
    float fallCamOrbitSpeed = 0.15f;  // ゆっくり回り込む速さ(rad/s)
    float fallCamAngle = 0.0f;        // 水平角。撃墜時のカメラがいた側から始める
    XMFLOAT3 fallCamStartEye    = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 fallCamStartLookAt = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 fallCamStartUp     = { 0.0f, 1.0f, 0.0f };

    std::vector<Renderer::BulletVertex> modelVerts;
    std::vector<uint32_t> modelIdx;
    ExhaustCone exhaust;          // 自機の噴射炎の形と見た目の設定。状態は planeExhaust
    ExhaustState planeExhaust;    // 自機の噴射炎の今の状態
    ExhaustCone enemyExhaust;     // 敵機の噴射炎の形と見た目の設定。状態は各Enemy::exhaust
    float titlePlaneMinThrottle = 0.35f;  // タイトルで自機の炎を巡航中も見せるための下限
    float enemyMinThrottle      = 0.35f;  // 敵機の炎の下限(追尾の速度のとき)
    Renderer::SpeedBlurSettings speedBlurSettings;  // ダッシュ時のズームブラー(旧集中線)の調整値

    // 最高速の段(Camera::fovTopKick)が開いている間にブラーへ足す強さ。
    // 画角の段と同じ開き具合で掛けるので、画角とブラーが同時に「ボッ」と強まる
    float topSpeedBlur = 0.8f;

    // ---- ソニックブーム ----
    // 最高速に届いた瞬間に、自機から画面空間の歪みリングを広げる。描画はSpeedBlurPSが行う
    struct SonicBoomParams
    {
        float duration    = 0.45f;   // 広がりきって消えるまでの実時間(秒)
        float maxRadius   = 1.3f;    // 最後の半径(画面の高さを1)。画面の外まで抜ける大きさ
        float widthStart  = 0.02f;   // 出始めの帯の半幅。細く鋭く
        float widthEnd    = 0.12f;   // 消える頃の帯の半幅。太くぼやける
        float distort     = 0.03f;   // 出始めの歪みの量(UV)
        float bright      = 0.6f;    // 出始めの白い縁の明るさ
    };
    SonicBoomParams sonicBoomParams;
    float sonicBoomTime = -1.0f;     // 発生してからの実時間。負なら出ていない
    bool wasAtTopSpeed = false;      // 最高速に届いた瞬間を見分ける
    Renderer::ShockRing MakeSonicBoomRing() const;

    // ---- 自機が雲を掘った跡 ----
    // GameSceneが持ち、描画のたびにRendererへ渡す。Rendererはシーンをまたいで使い回すので、
    // あちらに持たせるとリトライ(sceneTimeが0に戻る)後も前のプレイの穴が残ってしまう
    std::vector<XMFLOAT4> cloudTrail;   // xyz = 位置、w = 記録したsceneTime。古い順
    void UpdateCloudTrail();
    float GetCloudSightStrength() const; // カメラから自機までを掘る強さ。タイトル中など、カメラが離れているときは0

    bool CheckClearCondition() const;
    static constexpr int engineCount = 1;      // F-16は単発
    static constexpr int gunCount    = 1;      // 機銃は機首左側の1門
    static const XMFLOAT3 engineOffsets[engineCount];
    static const XMFLOAT3 enemyEngineOffset;   // 敵機(StarSparrow)のノズル
    static const XMFLOAT3 gunOffsets[gunCount];
    static const XMFLOAT3 missileOffsets[2];   // 翼下のパイロン
    static const XMFLOAT3 wingVaporOffsets[2];
    Model enemyModel;
    std::vector<Enemy> enemies;
    Model playerModel;
    Model missileModel;

    static constexpr float modelScale = 0.005f;  // 敵モデル(StarSparrow)の描画倍率
    static constexpr float playerModelScale = 0.2f;    // 自機(F-16)の描画倍率。全長28.25→5.65

    // 機体・岩・エフェクトを描く射影のfar。これより遠い物はGPUが切り捨てる。
    // 岩を遠くから描いて「ポッと出る」のを目立たなくするため、1000から広げた。
    // 深度バッファは24bitでnearが0.1なので、2500の距離でも奥行きの分解能は約4ワールドあり、
    // 数十ワールドある岩同士がちらつくことはない。雲の合成はこの射影から距離を計算し直すので影響しない
    static constexpr float sceneFarPlane = 2500.0f;

    // AVMT300.objはゲームの流儀に合っていないので、描画時に補正する。
    // 実測で全長35.6、機首は-X方向、中心は原点から離れた位置にある。
    float missileLength = 2.5f;     // ワールド単位での全長。自機との比で決める
    float missileModelYaw = 90.0f;  // 機首を+Zへ向け直すための補正角(度)
    // AVMT300.objの実測の全長。描画の補正とデバッグUIのスケール表示で使う
    static constexpr float missileModelLength = 35.6f;
    XMFLOAT3 prevPlanePos = { 0.0f, 0.0f, 0.0f };
    bool firstPlaneUpdate = true;

    Renderer& renderer;
    Camera camera;
    // 出来事ごとの揺れの量。揺れ方(上限・減衰・大きさ)はCamera側で持つ
    float shakeOnPlayerHit = 0.5f;     // 敵弾が当たった
    float shakeOnPlayerKilled = 1.2f;  // 撃墜された
    float shakeOnPlayerHitSea = 1.0f;  // 海面に突っ込んだ
    float shakeOnPlayerHitRock = 1.2f; // 岩にぶつかった
    float shakeOnCeilingDamage = 0.3f; // 危険空域でHPが減った

    // ---- 上限高度より上の危険空域 ----
    // 行き止まりにはせず入れるが、深く入るほど短い間隔でHPを1ずつ失う
    float ceilingTimer  = 0.0f;   // 次のダメージまでの経過時間(世界時間)
    float ceilingDanger = 0.0f;   // 0～1。画面端の赤の濃さ。急に切り替わらないよう追従させる
    float damageFlash   = 0.0f;   // ダメージの瞬間に1にし、すぐ0へ戻す
    float ceilingRampHeight   = 40.0f;  // 境界からこの高さ上で危険度が最大になる
    float ceilingIntervalSlow = 1.5f;   // 境界付近のダメージ間隔(秒)
    float ceilingIntervalFast = 0.4f;   // 最も深い所のダメージ間隔(秒)
    Plane plane;
    Weapon weapon;
    GunEffects gunFx;                               // 機銃の発射炎と曳光弾
    std::vector<GunEffects::Tracer> tracerList;     // 描画のたびに使い回す
    MissileLauncher missiles;

    // ===== 武器切替 =====
    // 機銃とミサイルを数字キーで切り替える
    enum class WeaponType
    {
        Gun,      // 数字キー1
        Missile   // 数字キー2
    };
    WeaponType currentWeapon = WeaponType::Gun;

    // GetAsyncKeyStateは押している間ずっと真なので、押した瞬間だけを取り出す。
    // キーが増えるたびにprevXXXを増やさずに済むよう、状態はまとめて持つ
    bool prevKey[256] = {};
    bool KeyPressed(int vk);

    void UpdateWeaponInput();
    void DrawWeaponHud();
    void DrawCeilingWarning();   // 危険空域の警告(画面端の赤・文字)とHPゲージ
    void DrawLockOnHud(const XMMATRIX& view, const XMMATRIX& proj);

    // 十字のレティクル。照準点(自機の前方 camera.aimDistance)を投影した位置に描く。
    // 追従カメラは照準点を注視しているので普段は画面中央になるが、
    // 投影で求めておけば、揺れ・演出・後方確認の最中も照準点からずれない
    void DrawReticle(const XMMATRIX& view, const XMMATRIX& proj);
    struct ReticleParams
    {
        float gap = 6.0f;          // 中心から線が始まるまでの隙間(px)。弾と目標が線に隠れないように空ける
        float length = 12.0f;      // 線1本の長さ(px)
        float thickness = 2.0f;    // 線の太さ(px)
        float outline = 1.5f;      // 縁取りの太さ(px)。白い雲の上でも見えるように暗い縁を付ける
        float centerDot = 1.5f;    // 中心の点の半径(px)。0で消す
        // RGBA。武器HUDの選択色と同じ緑。ヘッダーにImGuiを持ち込まないようfloat配列で持つ
        float color[4] = { 0.35f, 1.0f, 0.67f, 0.9f };
    };
    ReticleParams reticleParams;

    // ミサイルモデルをゲームの流儀へ直す部分。搭載中と飛翔中で共通
    XMMATRIX MissileModelFix() const;

    // 左クリックの「押した瞬間」。ミサイルは押しっぱなしで連射させない
    bool triggerPressed = false;

    // ===== 音 =====
    // 音はGameAudioがまとめて決める。GameSceneは出来事(hitEvents)と状態(AudioFrameState)を渡すだけ
    GameAudio audio;
    void UpdateAudio();                      // Updateの最後に呼ぶ。今フレームの状態を集めてaudioへ渡す
    bool playerMissileFiredThisFrame = false; // Updateの頭で下ろし、撃ったら立てる
    bool enemyMissileFiredThisFrame  = false;
    bool gunFiringThisFrame          = false; // 機銃を選んで左クリックを押している間true

    // F1で切り替える調整モード(タイトル・プレイ中・リザルトのどこでも)。
    // カーソルを出してImGuiのデバッグウィンドウを触れるようにし、その間は機首操作と射撃を止める
    bool adjustMode = false;

    // プレイ中はカーソルをウィンドウ内に閉じ込める。
    // 非表示のカーソルが外へ出てクリックすると、別のウィンドウへフォーカスが移ってしまうため
    void UpdateCursorClip();
    bool cursorClipped = false;

    // レーダー。radarBlipsは毎フレーム作り直すとヒープ確保が走るので、
    // メンバに置いてclear()で容量を使い回す
    Radar radar;
    std::vector<RadarBlip> radarBlips;
};