#include "GameScene.h"
#include <stdio.h>
#include "imgui.h"
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include "Profiler.h"
#include "Collision.h"
const XMFLOAT3 GameScene::engineOffsets[3] = {
    { 0.0f,   -0.15f, -2.625f },
    { 0.825f, -0.35f, -2.625f },
    {-0.825f, -0.35f, -2.625f },
};

const XMFLOAT3 GameScene::gunOffsets[2] = {
    { 0.75f, -0.05f, -0.8f },
    {-0.75f, -0.05f, -0.8f },
};
// AVMT300.objはBlenderの原点から離れた場所に、機首を-X方向に向けて置かれている。
// ゲーム側は「+Zが前方」で位置は中心基準なので、描画時にまとめて補正する。
// 値は頂点の実測(バウンディングボックスの中心と全長)。
static const XMFLOAT3 missileModelCenter = { -2.101f, 7.146f, 10.873f };
static constexpr float missileModelLength = 35.6f;

// 翼下のパイロン。主翼の付け根(±1.4)より内側、機体より下に吊る
const XMFLOAT3 GameScene::missileOffsets[2] = {
    { 1.1f, -0.25f, -0.1f },
    {-1.1f, -0.25f, -0.1f },
};

const XMFLOAT3 GameScene::wingVaporOffsets[2] = {
    { 1.4f, -0.05f, -0.3f },
    {-1.4f, -0.05f, -0.3f },
};
void GameScene::Init()
{
    firstPlaneUpdate = true;
    prevPlanePos = { 0.0f, 0.0f, 0.0f };
    if (!exhaust.Create(renderer))
        OutputDebugStringA("噴射炎メッシュの作成に失敗しました\n");
    smokeParticles.clear();
    splashParticles.clear();
    effects.Clear();
    enemies.clear();

    // タイトルから始める。Enterが押されるまで自機は動かない
    phase = Phase::Title;
    prevEnterState = false;
    adjustMode = false;
    titleElapsed = 0.0f;
    titleOrbitAngle = 0.0f;
    titleTextAlpha = 1.0f;
    titleFramingInitialized = false;
    startIntro = {};

    resultKind = ResultKind::Clear;
    resultTimer = 0.0f;
    resultTextAlpha = 0.0f;
    resultOrbitAngle = 0.0f;

    firstEngineUpdate = true;

    ceilingTimer = 0.0f;
    ceilingDanger = 0.0f;
    damageFlash = 0.0f;
    ResetDodge();

    if (playerModel.LoadFromFile(renderer, "Assets/StarSparrow/StarSparrow01.obj"))
    {
        playerModel.LoadTexture(renderer, L"Assets/StarSparrow/Textures/StarSparrow_Blue.png");
    }
    else
    {
        OutputDebugStringA("戦闘機モデルの読み込みに失敗しました\n");
    }

    if (enemyModel.LoadFromFile(renderer, "Assets/StarSparrow/StarSparrow01.obj"))
    {
        enemyModel.LoadTexture(renderer, L"Assets/StarSparrow/Textures/StarSparrow_Red.png");
    }
    else
    {
        OutputDebugStringA("敵機モデルの読み込みに失敗しました\n");
    }

    // .mtlが同梱されていないが、テクスチャは直接指定するので警告が出るだけで問題ない
    if (missileModel.LoadFromFile(renderer, "Assets/Weapon/AVMT300.obj"))
    {
        missileModel.LoadTexture(renderer, L"Assets/Weapon/Texture/texture.jpg");
    }
    else
    {
        OutputDebugStringA("ミサイルモデルの読み込みに失敗しました\n");
    }

    // 海上の岩。モデルが読めなかったときは岩を置かない(見えない岩にぶつかることがないように)
    rocks.seaLevel = seaLevel;
    if (rockModel.LoadFromFile(renderer, rockModelPath, { rockSeaShapeName }, rockTextureUScale))
    {
        rockModel.LoadTexture(renderer, rockTexturePath);

        // 当たり判定は岩1つずつの箱にする。群れ全体を1つの箱にすると、岩の間の海面でもぶつかってしまう
        std::vector<RockField::Box> boxes;
        for (const ObjPartBounds& part : rockModel.GetParts())
            boxes.push_back({ part.min, part.max });
        rocks.SetModel(rockModel.GetBoundsMin(), rockModel.GetBoundsMax(), boxes);
    }
    else
    {
        OutputDebugStringA("岩モデルの読み込みに失敗しました\n");
    }

    // 波動方程式の波紋。256x256で600ワールドのタイル(1マス約2.3ワールド)
    waveSim.Init(256);
    renderer.CreateWaveTexture(waveSim.GridSize());

    Enemy e1;
    e1.position = { -10.0f, 10.0f, 40.0f };
    e1.patrolCenter = { -10.0f, 10.0f, 60.0f };
    e1.patrolRadiusXZ = 90.0f;
    e1.patrolRadiusY = 25.0f;
    e1.speed = 40.0f;
    enemies.push_back(e1);

    Enemy e2;
    e2.position = { 20.0f, 15.0f, 30.0f };
    e2.patrolCenter = { 20.0f, 15.0f, 90.0f };
    e2.patrolRadiusXZ = 90.0f;
    e2.patrolRadiusY = 25.0f;
    e2.speed = 40.0f;
    // ミサイル型: 遠くから1発撃っては離脱する。射程と索敵が短いと撃つ前に近づきすぎる
    e2.weapon = EnemyWeapon::Missile;
    e2.shotsPerPass = 1;
    e2.fireRange = 120.0f;
    e2.sightRadius = 130.0f;
    e2.loseSightRadius = 170.0f;
    enemies.push_back(e2);

    // ★空・海・炎テクスチャはWinMain側でRenderer初期化直後に1回だけ読み込むので、ここでは何もしない
}

// デバッグUIはここ1つのウィンドウに集約する。
// 個別にBegin/Endすると画面中にウィンドウが散らばって扱えなくなるため、
// 各Draw*DebugUI()はウィンドウを持たず中身だけを出し、ここがタブに割り振る。
void GameScene::DrawDebugWindow()
{
    ImGui::SetNextWindowSize(ImVec2(440.0f, 600.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin(u8"デバッグ");

    // BeginTabItemがタブごとにIDを積むので、タブ間で同じラベルを使っても衝突しない
    if (ImGui::BeginTabBar("DebugTabs"))
    {
        if (ImGui::BeginTabItem(u8"性能"))     { DrawPerfDebugUI();       ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"自機"))     { DrawPlaneDebugUI();      ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"武器"))     { DrawWeaponDebugUI();     ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"敵"))       { DrawDebugUI();           ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"カメラ"))   { DrawCameraDebugUI();     ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"噴射炎"))   { DrawExhaustDebugUI();    ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"疾走感"))   { DrawSpeedBlurDebugUI();  ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"ブルーム")) { DrawBloomDebugUI();      ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"レーダー")) { DrawRadarDebugUI();      ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"背景"))     { DrawBackgroundDebugUI(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"波紋"))     { DrawWaveSimDebugUI();    ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"岩"))       { DrawRockDebugUI();       ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"水しぶき")) { DrawSplashDebugUI();     ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(u8"エフェクト")) { DrawEffectDebugUI();   ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }

    ImGui::End();
}

// FPS・フレーム時間・区間ごとの内訳はProfilerが持っている。
// ここは他のタブと形をそろえるための入口。
void GameScene::DrawPerfDebugUI()
{
    Profiler::Get().DrawImGui();
}

void GameScene::DrawPlaneDebugUI()
{
    ImGui::SeparatorText(u8"現在の状態");
    ImGui::Text(u8"実速度   : %.1f", plane.GetCurrentSpeed());
    ImGui::Text(u8"巡航 / ブースト : %.1f / %.1f",
        plane.baseSpeed, plane.baseSpeed * plane.boostMultiplier);
    ImGui::Text(u8"高度     : %.1f", plane.GetPosition().y);
    ImGui::Text(u8"ブースト : %s", plane.IsBoosting() ? u8"ON" : u8"OFF");

    ImGui::SeparatorText(u8"移動");
    ImGui::DragFloat(u8"巡航速度", &plane.baseSpeed, 0.5f, 0.5f, 100.0f);
    ImGui::SetItemTooltip(u8"W押しっぱなしのときの速度");
    ImGui::DragFloat(u8"ブースト倍率", &plane.boostMultiplier, 0.05f, 1.0f, 10.0f);
    ImGui::SetItemTooltip(u8"Shift時の倍率。巡航速度×この値がブースト速度になる");
    ImGui::DragFloat(u8"姿勢追従の速さ", &plane.turnSmoothSpeed, 0.1f, 0.1f, 20.0f);

    // 追尾中の敵より速くないと振り切れなくなるので、ここで気づけるようにしておく
    float boostSpeed = plane.baseSpeed * plane.boostMultiplier;
    for (size_t i = 0; i < enemies.size(); i++)
    {
        if (enemies[i].combatSpeed >= boostSpeed)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f),
                u8"警告: Enemy %d の追尾速度(%.1f)がブースト(%.1f)以上です。振り切れません",
                (int)i, enemies[i].combatSpeed, boostSpeed);
        }
    }

    ImGui::SeparatorText(u8"旋回");
    ImGui::DragFloat(u8"旋回レート上限", &plane.maxTurnRate, 0.05f, 0.1f, 10.0f);
    ImGui::SetItemTooltip(u8"マウスをどれだけ速く振っても、機首はこの角速度(rad/s)までしか回らない");
    ImGui::DragFloat(u8"入力の溜め上限", &plane.maxLookAhead, 0.02f, 0.0f, 3.0f);
    ImGui::SetItemTooltip(u8"機首が追いつく前に溜め込めるマウス入力の量(rad)");
    ImGui::DragFloat(u8"マウス感度", &plane.mouseSensitivity, 0.0005f, 0.0005f, 0.05f, "%.4f");
    ImGui::SetItemTooltip(u8"マウス1カウントあたりの回転(rad)。OSのマウス加速はかからない");

    ImGui::SeparatorText(u8"バンク(A/Dの傾き)");
    float tiltMaxDeg = XMConvertToDegrees(plane.tiltMax);
    if (ImGui::DragFloat(u8"最大傾き(度)", &tiltMaxDeg, 0.5f, 0.0f, 89.0f))
        plane.tiltMax = XMConvertToRadians(tiltMaxDeg);
    ImGui::DragFloat(u8"傾きの滑らかさ", &plane.tiltSmooth, 0.1f, 0.1f, 30.0f);
    ImGui::DragFloat(u8"バンク旋回の効き", &plane.bankTurnRate, 0.05f, 0.0f, 10.0f);
    ImGui::SetItemTooltip(u8"傾けたときに機首が回り込む強さ。旋回角速度 = この値 × sin(傾き)");

    ImGui::SeparatorText(u8"時間(確認用)");
    ImGui::SliderFloat(u8"世界の速さ", &debugWorldTimeScale, 0.05f, 1.0f);
    ImGui::SetItemTooltip(u8"プレイ中の世界(自機・敵・弾)の速さ。1.0が通常");

    ImGui::SeparatorText(u8"ミサイル回避");
    ImGui::Text(u8"状態: %d  着弾まで: %.2f  速さ: %.2f", (int)dodge.phase, dodge.tti, dodge.scale);
    ImGui::DragFloat(u8"警報(着弾の何秒前)", &dodgeParams.alertTime, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"スロー(着弾の何秒前)", &dodgeParams.slowTime, 0.02f, 0.1f, 5.0f);
    ImGui::DragFloat(u8"スロー中の速さ", &dodgeParams.slowScale, 0.01f, 0.05f, 1.0f);

    ImGui::SeparatorText(u8"バレルロール(Space)");
    ImGui::DragFloat(u8"1回転にかかる時間", &plane.rollDuration, 0.01f, 0.1f, 3.0f);
    ImGui::DragFloat(u8"ロールのクールダウン", &plane.rollCooldown, 0.05f, 0.0f, 10.0f);

    ImGui::SeparatorText(u8"撃墜");
    ImGui::DragFloat(u8"落下の重力", &plane.fallGravity, 0.5f, 0.0f, 100.0f);
    ImGui::DragFloat(u8"落下中の水平の減速", &plane.fallDrag, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat(u8"きりもみの速さ", &plane.fallSpinSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"機首が下を向く速さ", &plane.fallNoseDownSpeed, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat(u8"落下の打ち切り(秒)", &fallMaxTime, 0.1f, 1.0f, 30.0f);
    ImGui::SetItemTooltip(u8"この秒数を過ぎても着水しなければGAME OVERへ進める");
    if (phase == Phase::Playing && ImGui::Button(u8"撃墜テスト"))
        plane.TakeDamage(plane.GetHP());   // 通常の死亡経路(IsDead→Falling→着水→Result)を通す

    ImGui::SeparatorText(u8"高度制限");
    ImGui::DragFloat(u8"最低高度", &plane.minAltitude, 0.5f, -300.0f, 0.0f);
    ImGui::DragFloat(u8"最高高度", &plane.maxAltitude, 0.5f, 0.0f, 300.0f);
    ImGui::SetItemTooltip(u8"ここから上は危険空域。入れるがHPが減っていく");
    ImGui::DragFloat(u8"絶対上限", &plane.hardMaxAltitude, 0.5f, 0.0f, 400.0f);
    ImGui::SetItemTooltip(u8"これより上へは行けない。最高高度より上に置くこと");
    ImGui::DragFloat(u8"危険度が最大になる深さ", &ceilingRampHeight, 0.5f, 1.0f, 200.0f);
    ImGui::DragFloat(u8"ダメージ間隔(浅い)", &ceilingIntervalSlow, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"ダメージ間隔(深い)", &ceilingIntervalFast, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"ダメージ時の揺れ", &shakeOnCeilingDamage, 0.05f, 0.0f, 2.0f);
    ImGui::Text(u8"HP: %d / %d   危険度: %.2f", plane.GetHP(), plane.maxHp, ceilingDanger);

    ImGui::SeparatorText(u8"タイトルの自動操縦");
    ImGui::DragFloat(u8"自動操縦の速度", &plane.autoPilotSpeed, 0.5f, 0.0f, 100.0f);
    ImGui::DragFloat(u8"自動操縦の旋回", &plane.autoPilotYawRate, 0.01f, -3.0f, 3.0f);
    ImGui::SetItemTooltip(u8"旋回半径 = 速度 / この値");

    if (ImGui::Button(u8"既定値に戻す"))
    {
        plane.baseSpeed = 12.0f;
        plane.boostMultiplier = 3.5f;
        plane.turnSmoothSpeed = 3.5f;
        plane.maxTurnRate = 1.6f;
        plane.maxLookAhead = 0.6f;
        plane.tiltMax = XM_PI / 6.0f;
        plane.tiltSmooth = 6.0f;
        plane.bankTurnRate = 1.6f;
        plane.rollDuration = 0.6f;
        debugWorldTimeScale = 1.0f;
        plane.rollCooldown = 1.5f;
        plane.minAltitude = -120.0f;
        plane.maxAltitude = 90.0f;
        plane.hardMaxAltitude = 150.0f;
        ceilingRampHeight = 40.0f;
        ceilingIntervalSlow = 1.5f;
        ceilingIntervalFast = 0.4f;
        shakeOnCeilingDamage = 0.3f;
        plane.autoPilotSpeed = 8.0f;
        plane.autoPilotYawRate = 0.35f;
        plane.fallGravity = 25.0f;
        plane.fallDrag = 0.4f;
        plane.fallSpinSpeed = 4.0f;
        plane.fallNoseDownSpeed = 1.5f;
    }
}

void GameScene::DrawDebugUI()
{
    for (size_t i = 0; i < enemies.size(); i++)
    {
        auto& e = enemies[i];
        ImGui::PushID((int)i);

        if (ImGui::CollapsingHeader((std::string(u8"Enemy ") + std::to_string(i)).c_str(),
            ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SeparatorText(u8"現在の状態");
            const char* stateName =
                (e.state == EnemyState::Attack) ? u8"攻撃" :
                (e.state == EnemyState::Search) ? u8"捜索" : u8"巡回";
            const char* phaseName =
                (e.GetAttackPhase() == AttackPhase::Engage) ? u8"接敵(撃つ)" : u8"離脱";

            ImGui::Text(u8"ステート : %s", stateName);
            if (e.state == EnemyState::Attack)
                ImGui::Text(u8"フェーズ : %s  (このパスで %d / %d 発)",
                    phaseName, e.GetShotsFiredThisPass(), e.shotsPerPass);
            ImGui::Text(u8"現在位置 : (%.1f, %.1f, %.1f)",
                e.position.x, e.position.y, e.position.z);
            ImGui::Checkbox(u8"撃破済み", &e.isDestroyed);

            ImGui::SeparatorText(u8"巡回");
            ImGui::DragFloat3(u8"巡回中心 (patrolCenter)", &e.patrolCenter.x, 0.5f);
            ImGui::DragFloat(u8"水平巡回半径 (XZ)", &e.patrolRadiusXZ, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"垂直巡回半径 (Y)", &e.patrolRadiusY, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"巡回速度 (speed)", &e.speed, 0.5f, 0.0f, 100.0f);

            ImGui::SeparatorText(u8"索敵");
            ImGui::DragFloat(u8"索敵距離", &e.sightRadius, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"見失う距離", &e.loseSightRadius, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"追い続ける時間", &e.memoryDuration, 0.1f, 0.0f, 20.0f);
            ImGui::SetItemTooltip(u8"見失ってから最後の目撃位置へ食らいつく秒数");

            ImGui::SeparatorText(u8"追尾");
            ImGui::DragFloat(u8"追尾速度", &e.combatSpeed, 0.5f, 0.0f, 100.0f);
            ImGui::SetItemTooltip(u8"自機のブースト(%.1f)より遅くすること。速いと振り切れなくなる",
                plane.baseSpeed * plane.boostMultiplier);
            ImGui::DragFloat(u8"追尾旋回レート", &e.combatTurnRate, 0.05f, 0.0f, 5.0f);
            ImGui::SetItemTooltip(u8"自機の旋回(%.2f)より遅くすること。速いと内側に入れなくなる",
                plane.maxTurnRate);

            ImGui::SeparatorText(u8"攻撃パス");
            ImGui::DragInt(u8"1パスの弾数", &e.shotsPerPass, 0.1f, 1, 20);
            ImGui::SetItemTooltip(u8"これだけ撃ったら必ず離脱する");
            ImGui::DragFloat(u8"連射間隔", &e.fireInterval, 0.01f, 0.05f, 3.0f);
            int weaponIdx = (int)e.weapon;
            if (ImGui::Combo(u8"武器", &weaponIdx, u8"機銃\0ミサイル\0"))
                e.weapon = (EnemyWeapon)weaponIdx;
            if (e.weapon == EnemyWeapon::Missile)
            {
                ImGui::DragFloat(u8"ミサイル間隔", &e.missileInterval, 0.1f, 0.5f, 30.0f);
                ImGui::DragFloat(u8"ミサイル速度", &e.missileSpeed, 0.5f, 10.0f, 200.0f);
                ImGui::DragInt(u8"ミサイル威力", &e.missileDamage, 0.1f, 1, 10);
                ImGui::DragFloat(u8"ミサイル横G上限", &e.missileMaxLateralAccel, 1.0f, 10.0f, 500.0f);
                ImGui::DragFloat(u8"ミサイル信管半径", &e.missileProximityFuse, 0.1f, 0.0f, 20.0f);
            }
            ImGui::DragFloat(u8"接敵の時間切れ", &e.engageTimeout, 0.1f, 0.5f, 30.0f);
            ImGui::SetItemTooltip(u8"撃てないまま張り付くのを防ぐ保険");
            ImGui::DragFloat(u8"離脱に入る距離", &e.breakawayRange, 0.5f, 0.0f, 100.0f);
            ImGui::DragFloat(u8"離脱の最短時間", &e.breakawayDuration, 0.1f, 0.0f, 10.0f);
            ImGui::DragFloat(u8"離脱時の速度倍率", &e.breakawaySpeedMul, 0.05f, 1.0f, 3.0f);
            ImGui::DragFloat(u8"再突入する距離", &e.repositionDist, 0.5f, 0.0f, 200.0f);
            ImGui::DragFloat(u8"再突入の時間切れ", &e.repositionTimeout, 0.1f, 0.0f, 30.0f);

            ImGui::SeparatorText(u8"射撃");
            ImGui::DragFloat(u8"射程", &e.fireRange, 0.5f, 0.0f, 300.0f);
            float fireAngleDeg = XMConvertToDegrees(e.fireHalfAngle);
            if (ImGui::DragFloat(u8"発射する角度(度)", &fireAngleDeg, 0.5f, 0.5f, 90.0f))
                e.fireHalfAngle = XMConvertToRadians(fireAngleDeg);
            ImGui::SetItemTooltip(u8"機首がこの角度内に狙点を捉えたときだけ撃つ");
            ImGui::DragFloat(u8"偏差射撃の強さ", &e.leadFactor, 0.05f, 0.0f, 2.0f);
            ImGui::SetItemTooltip(u8"0で自機の現在位置を直射。1で弾の到達時間ぶん先読みする");
            ImGui::DragFloat(u8"弾速", &e.bulletSpeed, 0.5f, 1.0f, 200.0f);

            ImGui::SeparatorText(u8"高度制限");
            ImGui::DragFloat(u8"最低高度", &e.minAltitude, 0.5f, -300.0f, 0.0f);
            ImGui::DragFloat(u8"最高高度", &e.maxAltitude, 0.5f, 0.0f, 300.0f);
        }

        ImGui::PopID();
    }
}

void GameScene::DrawSpeedBlurDebugUI()
{
    ImGui::Text(u8"現在の強さ : %.2f", plane.GetSpeedLineIntensity());
    ImGui::TextUnformatted(u8"（Shiftでブースト中のみ出ます）");

    ImGui::SeparatorText(u8"流れる範囲");
    ImGui::DragFloat(u8"保護半径", &speedBlurSettings.innerRadius, 0.005f, 0.0f, 1.0f);
    ImGui::SetItemTooltip(u8"ここまでは完全に鮮明。自機が滲まない範囲");
    ImGui::DragFloat(u8"全開になる半径", &speedBlurSettings.outerRadius, 0.005f, 0.0f, 2.0f);
    ImGui::SetItemTooltip(u8"ここで最大。これより外は最大のまま");

    ImGui::SeparatorText(u8"見た目");
    ImGui::DragFloat(u8"流れの長さ", &speedBlurSettings.strength, 0.01f, 0.0f, 1.0f);
    ImGui::SetItemTooltip(u8"上げすぎると画面端が引き伸ばされた塗りになる");
    ImGui::DragFloat(u8"筋の強さ", &speedBlurSettings.streakiness, 0.01f, 0.0f, 1.0f);
    ImGui::SetItemTooltip(u8"0で霞のようにぼけ、1で明るい筋として残る");
    ImGui::DragFloat(u8"強さ", &speedBlurSettings.maxIntensity, 0.05f, 0.0f, 2.0f);

    if (ImGui::Button(u8"既定値に戻す"))
    {
        speedBlurSettings = Renderer::SpeedBlurSettings{};
    }
}

void GameScene::DrawWeaponDebugUI()
{
    ImGui::Text(u8"選択中 : %s",
        (currentWeapon == WeaponType::Gun) ? u8"機銃" : u8"ミサイル");
    ImGui::Text(u8"飛翔中の弾 : %d", (int)weapon.GetBullets().size());

    ImGui::SeparatorText(u8"機銃");
    ImGui::DragFloat(u8"連射間隔(秒)", &weapon.fireInterval, 0.01f, 0.01f, 1.0f);
    ImGui::DragFloat(u8"弾速", &weapon.bulletSpeed, 1.0f, 1.0f, 300.0f);
    ImGui::DragFloat(u8"弾の寿命(秒)", &weapon.bulletLifeTime, 0.1f, 0.1f, 20.0f);
    ImGui::DragInt(u8"威力", &weapon.bulletDamage, 0.1f, 0, 20);

    ImGui::SeparatorText(u8"ホーミング(照準補正)");
    // 半径を削ると「近いのに曲がらない」不連続な体感になるので、
    // 効きを弱めたいときは半径ではなく旋回率を下げる
    ImGui::DragFloat(u8"追尾半径", &weapon.homingRadius, 0.5f, 0.0f, 60.0f);

    // 内部はラジアンだが、感覚で詰めたいので度で見せる
    float turnDeg = XMConvertToDegrees(weapon.homingTurnRate);
    if (ImGui::DragFloat(u8"旋回率(度/秒)", &turnDeg, 1.0f, 0.0f, 360.0f))
    {
        weapon.homingTurnRate = XMConvertToRadians(turnDeg);
    }

    ImGui::SeparatorText(u8"ミサイル");
    ImGui::Text(u8"飛翔中 : %d", (int)missiles.GetMissiles().size());
    ImGui::Text(u8"ロック : %s (%.0f%%)  対象インデックス %d",
        (missiles.GetLockState() == LockState::Locked)    ? u8"完了" :
        (missiles.GetLockState() == LockState::Acquiring) ? u8"進行中" : u8"なし",
        missiles.GetLockProgress() * 100.0f, missiles.GetLockTargetIndex());

    ImGui::DragFloat(u8"ロック距離", &missiles.lockRange, 0.5f, 0.0f, 300.0f);
    ImGui::SetItemTooltip(u8"敵の射程(45)より少し外に置くと駆け引きになる");
    ImGui::DragFloat(u8"ロック維持距離", &missiles.loseLockRange, 0.5f, 0.0f, 400.0f);
    ImGui::SetItemTooltip(u8"取得より広くしないと、対象がチカチカ入れ替わる");

    float lockDeg = XMConvertToDegrees(missiles.lockHalfAngle);
    if (ImGui::DragFloat(u8"ロック角度(度)", &lockDeg, 0.5f, 1.0f, 90.0f))
    {
        missiles.lockHalfAngle = XMConvertToRadians(lockDeg);
    }
    ImGui::DragFloat(u8"ロック時間(秒)", &missiles.lockTime, 0.05f, 0.1f, 5.0f);
    ImGui::DragFloat(u8"発射間隔(秒)", &missiles.fireInterval, 0.05f, 0.1f, 5.0f);
    ImGui::DragFloat(u8"ミサイル速度", &missiles.missileSpeed, 1.0f, 10.0f, 300.0f);
    ImGui::DragInt(u8"ミサイル威力", &missiles.missileDamage, 0.1f, 1, 50);

    ImGui::DragFloat(u8"航法定数(N)", &missiles.navConstant, 0.1f, 1.0f, 10.0f);
    ImGui::SetItemTooltip(u8"視線の回転にどれだけ強く反応するか。実機でも3?5程度");
    ImGui::DragFloat(u8"横G上限", &missiles.maxLateralAccel, 5.0f, 10.0f, 1000.0f);
    ImGui::SetItemTooltip(u8"ミサイルの旋回性能。下げるほど曲がりきれず大きく回り込む");
    ImGui::DragFloat(u8"近接信管の半径", &missiles.proximityFuse, 0.1f, 0.0f, 20.0f);

    ImGui::Text(u8"残弾 : %d / 2", missiles.GetRemaining());
    ImGui::DragFloat(u8"再装填(秒)", &missiles.reloadTime, 0.1f, 0.5f, 30.0f);
    ImGui::SetItemTooltip(u8"空のパイロン1本あたりの時間。1発ずつ順に戻る");

    ImGui::SeparatorText(u8"ミサイル描画の診断");
    ImGui::Text(u8"モデル : %s", missileModel.IsReady() ? u8"読み込み済み" : u8"未読み込み");
    ImGui::Text(u8"インデックス数 : %u", missileModel.GetIndexCount());
    ImGui::Text(u8"テクスチャ : %s", missileModel.HasTexture() ? u8"あり" : u8"なし");
    ImGui::Text(u8"スケール : %.5f", missileLength / missileModelLength);
    if (missiles.GetMissiles().empty())
    {
        ImGui::TextUnformatted(u8"飛翔中のミサイル : なし");
    }
    else
    {
        const Missile& m = missiles.GetMissiles()[0];
        XMFLOAT3 pp = plane.GetPosition();
        float dx = m.position.x - pp.x, dy = m.position.y - pp.y, dz = m.position.z - pp.z;
        ImGui::Text(u8"1発目の位置 : (%.1f, %.1f, %.1f)", m.position.x, m.position.y, m.position.z);
        ImGui::Text(u8"自機からの距離 : %.1f", sqrtf(dx * dx + dy * dy + dz * dz));
        ImGui::Text(u8"速度の大きさ : %.1f",
            sqrtf(m.velocity.x * m.velocity.x + m.velocity.y * m.velocity.y + m.velocity.z * m.velocity.z));
    }

    ImGui::SeparatorText(u8"ミサイルの見た目");
    ImGui::DragFloat(u8"全長", &missileLength, 0.05f, 0.1f, 20.0f);
    ImGui::SetItemTooltip(u8"ワールド単位。自機は全長およそ5?7");
    ImGui::DragFloat(u8"機首の向き補正(度)", &missileModelYaw, 1.0f, 0.0f, 360.0f);
    ImGui::SetItemTooltip(u8"前後が逆に見えたら270にする");

    // 弾速はここで変えても、既に飛んでいる弾には効かない(次に撃つ弾から反映)
    if (ImGui::Button(u8"既定値に戻す"))
    {
        weapon.fireInterval = 0.12f;
        weapon.bulletSpeed = 60.0f;
        weapon.bulletLifeTime = 3.0f;
        weapon.bulletDamage = 1;
        weapon.homingRadius = 12.0f;
        weapon.homingTurnRate = XM_PI * 0.3f;
    }
}

void GameScene::DrawExhaustDebugUI()
{
    // ここが 0.00 のままなら、描画以前にメッシュ生成が失敗している
    ImGui::Text(u8"現在の長さ : %.2f", exhaust.GetCurrentLength());

    ImGui::SeparatorText(u8"大きさ");
    ImGui::DragFloat(u8"半径", &exhaust.radius, 0.01f, 0.0f, 3.0f);
    ImGui::DragFloat(u8"通常時の長さ", &exhaust.idleLength, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"ブースト時の長さ", &exhaust.boostLength, 0.1f, 0.0f, 40.0f);
    ImGui::DragFloat(u8"伸縮の滑らかさ", &exhaust.lengthSmooth, 0.1f, 0.1f, 30.0f);

    ImGui::SeparatorText(u8"見た目");
    ImGui::DragFloat(u8"明るさ", &exhaust.intensity, 0.1f, 0.0f, 40.0f);
    ImGui::SetItemTooltip(u8"1を超えた分がブルームでにじむ。ノズルの目安は10〜30");
    ImGui::DragFloat(u8"ちらつきの強さ", &exhaust.flickerAmount, 0.01f, 0.0f, 1.0f);
    ImGui::DragFloat(u8"ちらつきの速さ", &exhaust.flickerSpeed, 0.5f, 0.0f, 120.0f);
    ImGui::ColorEdit3(u8"ノズル側の色", &exhaust.colorNear.x);
    ImGui::ColorEdit3(u8"先端側の色", &exhaust.colorFar.x);

    if (ImGui::Button(u8"既定値に戻す"))
    {
        exhaust.radius = 0.45f;
        exhaust.idleLength = 1.5f;
        exhaust.boostLength = 5.5f;
        exhaust.lengthSmooth = 8.0f;
        exhaust.intensity = 10.0f;
        exhaust.flickerAmount = 0.08f;
        exhaust.flickerSpeed = 31.0f;
        exhaust.colorNear = { 0.6f, 0.8f, 1.0f };
        exhaust.colorFar = { 1.0f, 0.45f, 0.1f };
    }
}

void GameScene::DrawBloomDebugUI()
{
    auto& b = renderer.bloom;
    ImGui::DragFloat(u8"混合率", &b.strength, 0.005f, 0.0f, 0.3f);
    ImGui::SetItemTooltip(u8"0でブルームなし。目安は0.02〜0.1");
    ImGui::DragFloat(u8"にじみの広がり", &b.radius, 0.05f, 0.0f, 4.0f);
    ImGui::DragFloat(u8"露出", &b.exposure, 0.01f, 0.1f, 4.0f);
    ImGui::DragFloat(u8"白飛びの始まり", &b.shoulderStart, 0.01f, 0.0f, 0.99f);
    ImGui::SetItemTooltip(u8"これより暗い色は今まで通り。超えた明るさを1.0へ滑らかに寄せる");
    if (ImGui::Button(u8"既定値に戻す##bloom")) b = Renderer::BloomSettings{};
}

void GameScene::DrawCameraDebugUI()
{
    ImGui::SeparatorText(u8"距離");
    ImGui::DragFloat(u8"平常時の距離", &camera.distance, 0.5f, 6.0f, 40.0f);
    ImGui::DragFloat(u8"高さ", &camera.heightOffset, 0.1f, 0.0f, 20.0f);
    ImGui::SetItemTooltip(u8"自機は atan(高さ/距離) だけ画面中央より下に映る");
    ImGui::DragFloat(u8"レティクルの距離", &camera.aimDistance, 1.0f, 20.0f, 1000.0f);
    ImGui::SetItemTooltip(u8"注視点を置く距離。画面中央がこの距離の照準点になる");

    ImGui::SeparatorText(u8"レティクル(十字)");
    {
        ReticleParams& r = reticleParams;
        ImGui::DragFloat(u8"中心の隙間(px)", &r.gap, 0.25f, 0.0f, 40.0f);
        ImGui::DragFloat(u8"線の長さ(px)", &r.length, 0.25f, 1.0f, 80.0f);
        ImGui::DragFloat(u8"線の太さ(px)", &r.thickness, 0.1f, 0.5f, 8.0f);
        ImGui::DragFloat(u8"縁取り(px)", &r.outline, 0.1f, 0.0f, 4.0f);
        ImGui::SetItemTooltip(u8"白い雲の上でも見えるように付ける暗い縁。0で無し");
        ImGui::DragFloat(u8"中心の点(px)", &r.centerDot, 0.1f, 0.0f, 6.0f);
        ImGui::ColorEdit4(u8"色", r.color);
        if (ImGui::Button(u8"既定値に戻す##reticle")) r = ReticleParams{};
    }
    ImGui::DragFloat(u8"ブースト時の追加距離", &camera.boostExtraDistance, 0.5f, 0.0f, 40.0f);
    ImGui::DragFloat(u8"距離変化の滑らかさ", &camera.boostSmoothSpeed, 0.1f, 0.1f, 20.0f);

    ImGui::SeparatorText(u8"追従");
    ImGui::DragFloat(u8"前後の追従", &camera.positionSmoothSpeed, 0.05f, 0.1f, 10.0f);
    ImGui::SetItemTooltip(u8"小さいほど遅れる。速度に応じた距離の引きはここで決まる");

    ImGui::SeparatorText(u8"画角(FOV)");
    ImGui::DragFloat(u8"巡航時の画角(度)", &camera.fovNormal, 0.5f, 20.0f, 100.0f);
    ImGui::DragFloat(u8"ブースト時の画角(度)", &camera.fovBoost, 0.5f, 20.0f, 100.0f);
    ImGui::DragFloat(u8"画角変化の滑らかさ", &camera.fovSmoothSpeed, 0.1f, 0.1f, 20.0f);

    ImGui::SeparatorText(u8"後方確認(右クリック)");
    ImGui::DragFloat(u8"前方への距離", &camera.lookBackDistance, 0.5f, 4.0f, 40.0f);
    ImGui::DragFloat(u8"後方確認の高さ", &camera.lookBackHeight, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"後方の注視距離", &camera.lookBehindDistance, 0.5f, 0.0f, 100.0f);
    ImGui::SetItemTooltip(u8"大きいほど自機が画面の下寄りになり、中央に追っ手が来る");
    ImGui::DragFloat(u8"後方確認のupの追従", &camera.rotationSmoothSpeed, 0.05f, 0.1f, 10.0f);

    ImGui::SeparatorText(u8"被弾時の揺れ");
    ImGui::DragFloat(u8"被弾", &shakeOnPlayerHit, 0.05f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"撃墜", &shakeOnPlayerKilled, 0.05f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"着水", &shakeOnPlayerHitSea, 0.05f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"揺れの上限", &camera.shakeMax, 0.05f, 0.0f, 4.0f);
    ImGui::DragFloat(u8"収まる速さ", &camera.shakeDecay, 0.1f, 0.1f, 20.0f);
    ImGui::DragFloat(u8"平行移動(m)", &camera.shakeTranslate, 0.01f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"回転(rad)", &camera.shakeRotate, 0.001f, 0.0f, 0.1f, "%.3f");
    if (ImGui::Button(u8"被弾の揺れを試す")) camera.AddShake(shakeOnPlayerHit);
    ImGui::SameLine();
    ImGui::Text(u8"現在の強さ: %.2f", camera.shake);

    // 角度は度で見せる。内部はradなので入出力で変換する
    auto dragDeg = [](const char* label, float* rad, float maxDeg, const char* tip)
    {
        float deg = XMConvertToDegrees(*rad);
        if (ImGui::DragFloat(label, &deg, 0.5f, 0.0f, maxDeg))
            *rad = XMConvertToRadians(deg);
        ImGui::SetItemTooltip("%s", tip);
    };

    ImGui::SeparatorText(u8"左右(デッドゾーン)");
    dragDeg(u8"デッドゾーン(度)", &camera.yawDeadzone, 45.0f,
            u8"この角度までは機体が画面内を左右に動き、カメラはゆっくりしか追わない");
    ImGui::DragFloat(u8"超えた分を追う速さ", &camera.yawFollowSpeed, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"中央へ戻る速さ", &camera.yawRecenterSpeed, 0.02f, 0.0f, 10.0f);
    ImGui::SetItemTooltip(u8"デッドゾーン内でも、この速さで機体をレティクルの位置へ戻す。0で完全に静止");
    dragDeg(u8"左右の遅れの上限(度)", &camera.yawMaxLag, 80.0f,
            u8"画角から決まる上限と小さいほうが効く");

    ImGui::SeparatorText(u8"上下(ディレイ)");
    ImGui::DragFloat(u8"上下を追う速さ", &camera.pitchFollowSpeed, 0.05f, 0.1f, 20.0f);
    ImGui::SetItemTooltip(u8"小さいほど背中・おなかが長く見える");
    dragDeg(u8"上下の遅れの上限(度)", &camera.pitchMaxLag, 60.0f,
            u8"画角から決まる上限と小さいほうが効く");
    ImGui::DragFloat(u8"画面端の余白(度)", &camera.screenMarginDeg, 0.25f, 0.0f, 20.0f);
    ImGui::SetItemTooltip(u8"遅れても機体がこれ以上画面の端へ寄らない");

    ImGui::SeparatorText(u8"距離クランプ");
    ImGui::DragFloat(u8"最小倍率", &camera.minDistanceRatio, 0.01f, 0.1f, 1.0f);
    ImGui::DragFloat(u8"最大倍率", &camera.maxDistanceRatio, 0.01f, 1.0f, 4.0f);

    ImGui::SeparatorText(u8"現在の状態");
    ImGui::Text(u8"実距離         : %.1f", camera.debugCamDistance);
    ImGui::Text(u8"現在の画角     : %.1f度", camera.fovY);
    ImGui::Text(u8"左右の遅れ     : %+.1f度 (デッドゾーン %.1f / 上限 %.1f)",
                XMConvertToDegrees(camera.debugYawLag),
                XMConvertToDegrees(camera.yawDeadzone),
                XMConvertToDegrees(camera.debugYawLimit));
    ImGui::Text(u8"上下の遅れ     : %+.1f度 (上げ側 %.1f / 下げ側 %.1f)",
                XMConvertToDegrees(camera.debugPitchLag),
                XMConvertToDegrees(camera.debugPitchUpLimit),
                XMConvertToDegrees(camera.debugPitchDownLimit));
    if (fabsf(camera.debugYawLag) > camera.yawDeadzone)
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), u8"→ 左右: 追従中");
    else
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), u8"→ 左右: デッドゾーン内");

    if (ImGui::Button(u8"既定値に戻す"))
    {
        // 既定値はCamera.hの初期値に一本化する。ここに数値を書くと2か所の管理になる
        const Camera d{};
        camera.distance = d.distance;
        camera.heightOffset = d.heightOffset;
        camera.aimDistance = d.aimDistance;
        camera.boostExtraDistance = d.boostExtraDistance;
        camera.boostSmoothSpeed = d.boostSmoothSpeed;
        camera.positionSmoothSpeed = d.positionSmoothSpeed;
        camera.rotationSmoothSpeed = d.rotationSmoothSpeed;
        camera.yawDeadzone = d.yawDeadzone;
        camera.yawFollowSpeed = d.yawFollowSpeed;
        camera.yawRecenterSpeed = d.yawRecenterSpeed;
        camera.yawMaxLag = d.yawMaxLag;
        camera.pitchFollowSpeed = d.pitchFollowSpeed;
        camera.pitchMaxLag = d.pitchMaxLag;
        camera.screenMarginDeg = d.screenMarginDeg;
        camera.minDistanceRatio = d.minDistanceRatio;
        camera.maxDistanceRatio = d.maxDistanceRatio;
        camera.fovNormal = d.fovNormal;
        camera.fovBoost = d.fovBoost;
        camera.fovSmoothSpeed = d.fovSmoothSpeed;
        camera.lookBackDistance = d.lookBackDistance;
        camera.lookBackHeight = d.lookBackHeight;
        camera.lookBehindDistance = d.lookBehindDistance;
        camera.shakeMax = d.shakeMax;
        camera.shakeDecay = d.shakeDecay;
        camera.shakeTranslate = d.shakeTranslate;
        camera.shakeRotate = d.shakeRotate;
        shakeOnPlayerHit = 0.5f;
        shakeOnPlayerKilled = 1.2f;
        shakeOnPlayerHitSea = 1.0f;
    }
}

void GameScene::DrawBackgroundDebugUI()
{
    // タイルの大きさと流れ方は実際に飛んで決める値なのでスライダーにしてある。
    // worldUVを切ると従来の「板1枚に引き伸ばし」に戻るので、効果を見比べられる。
    auto section = [](const char* label, Renderer::BackgroundSettings& s)
    {
        ImGui::PushID(label);
        ImGui::SeparatorText(label);

        ImGui::Checkbox(u8"ワールドUV", &s.worldUV);
        ImGui::SetItemTooltip(u8"切ると従来の貼り方(板1枚に引き伸ばし)に戻る");

        ImGui::DragFloat(u8"タイルの大きさ", &s.tileSize, 1.0f, 5.0f, 3000.0f);
        ImGui::SetItemTooltip(u8"小さいほど模様が細かくなり、飛んだときに速く流れて見える");

        ImGui::DragFloat(u8"崩し倍率", &s.detailScale, 0.01f, 0.05f, 3.0f);
        ImGui::DragFloat(u8"崩し混ぜ具合", &s.detailBlend, 0.01f, 0.0f, 1.0f);
        ImGui::SetItemTooltip(u8"同じ絵を別倍率で重ねてタイルの繰り返しを目立たなくする。0で無効");

        ImGui::DragFloat(u8"フレネルの鋭さ", &s.fresnelPower, 0.1f, 0.5f, 40.0f);
        ImGui::SetItemTooltip(u8"大きいほど地平線のきわだけが染まる");
        ImGui::DragFloat(u8"フレネルの強さ", &s.fresnelStrength, 0.01f, 0.0f, 2.0f);

        ImGui::ColorEdit3(u8"素の色", &s.baseColor.x);
        ImGui::SetItemTooltip(u8"テクスチャが透明な所で使う色。sea.pngの上端の透明部分がこの色になる");
        ImGui::ColorEdit3(u8"地平線の色", &s.horizonColor.x);

        ImGui::PopID();
    };

    section(u8"空", renderer.skySettings);
    section(u8"海", renderer.seaSettings);

    ImGui::SeparatorText(u8"空(テクスチャなし)");
    ImGui::Checkbox(u8"空をシェーダーで描く", &renderer.skyProc.enabled);
    ImGui::SetItemTooltip(u8"切るとテクスチャ描画に戻る");
    if (renderer.skyProc.enabled)
    {
        ImGui::DragFloat(u8"グラデーションのカーブ", &renderer.skyProc.gradientPower, 0.01f, 0.05f, 4.0f);
        ImGui::SetItemTooltip(u8"小さいほど地平線の淡い色が上まで広がる");
        ImGui::DragFloat(u8"太陽の大きさ", &renderer.skyProc.sunSize, 0.001f, 0.0f, 0.2f, "%.4f");
        ImGui::DragFloat(u8"太陽の明るさ", &renderer.skyProc.sunIntensity, 0.01f, 0.0f, 4.0f);
        ImGui::DragFloat3(u8"太陽の向き(空)", &renderer.skyProc.sunDirection.x, 0.01f, -1.0f, 1.0f);
        ImGui::ColorEdit3(u8"天頂の色", &renderer.skyProc.zenithColor.x);
        if (ImGui::Button(u8"空を初期値に戻す")) renderer.skyProc = Renderer::SkyProcSettings{};
    }

    ImGui::SeparatorText(u8"雲(ボリューム)");
    ImGui::PushID("volumeCloud");   // 他の欄と同じラベルがあってもぶつからないようIDを分ける
    {
        auto& vc = renderer.volumeCloud;
        ImGui::Checkbox(u8"厚みのある雲を描く", &vc.enabled);
        if (vc.enabled)
        {
            ImGui::DragFloatRange2(u8"雲の高さ(下端/上端)", &vc.bottom, &vc.top, 1.0f, -100.0f, 400.0f);
            ImGui::SetItemTooltip(u8"自機の飛行範囲は海面-100～上限90。重ねると雲に突っ込める");
            ImGui::DragFloat(u8"雲の量", &vc.coverage, 0.005f, 0.0f, 1.0f);
            ImGui::DragFloat(u8"濃さ", &vc.extinction, 0.001f, 0.0f, 0.5f, "%.3f");
            ImGui::DragFloat(u8"塊の細かさ", &vc.shapeScale, 0.0001f, 0.0005f, 0.05f, "%.4f");
            ImGui::SetItemTooltip(u8"1/雲の塊の大きさ。0.004なら250ワールド長で模様が一巡する");
            ImGui::DragFloat(u8"縁の細かさ", &vc.detailScale, 0.0005f, 0.001f, 0.2f, "%.4f");
            ImGui::DragFloat(u8"縁の削れ", &vc.erosion, 0.01f, 0.0f, 1.0f);
            ImGui::DragFloat(u8"地域差の大きさ", &vc.weatherScale, 0.0001f, 0.0f, 0.01f, "%.4f");
            ImGui::SetItemTooltip(u8"1/雲の多い地域・少ない地域の大きさ");
            ImGui::DragFloat(u8"地域差の強さ", &vc.weatherAmount, 0.01f, 0.0f, 2.0f);
            ImGui::DragFloat2(u8"風(X,Z)", &vc.wind.x, 0.1f, -30.0f, 30.0f);
            ImGui::DragFloat(u8"描画距離", &vc.maxDistance, 10.0f, 100.0f, 5000.0f);
            ImGui::DragFloat(u8"遠景の霞む距離", &vc.fogDistance, 10.0f, 50.0f, 5000.0f);
            ImGui::DragFloatRange2(u8"近くを薄くする範囲", &vc.nearFadeStart, &vc.nearFadeEnd, 0.5f, 0.0f, 200.0f);
            ImGui::SetItemTooltip(u8"雲の中で視界が真っ白になりすぎるときは広げる");
            ImGui::DragFloat(u8"太陽側の縁の光り", &vc.forwardScatter, 0.01f, 0.0f, 0.9f);
            ImGui::DragFloat(u8"環境光", &vc.ambientStrength, 0.01f, 0.0f, 2.0f);
            ImGui::ColorEdit3(u8"日差しの色", &vc.sunColor.x);
            ImGui::SliderInt(u8"視線のサンプル数", &vc.primarySteps, 8, 128);
            ImGui::SetItemTooltip(u8"多いほど滑らかだが重い。負荷は性能タブのGPU時間(フレーム全体)で比べる");
            ImGui::SliderInt(u8"影のサンプル数", &vc.lightSteps, 1, 10);
            ImGui::SliderInt(u8"雲のない所の歩幅", &vc.emptySkipStride, 1, 8);
            ImGui::SetItemTooltip(u8"雲のない所を通常の何倍の歩幅で進むか。1で無効(負荷の比較用)");
            ImGui::Checkbox(u8"雲の中では解像度を下げる", &vc.dynamicResolution);
            ImGui::SetItemTooltip(u8"雲の中にいる間だけ1/4解像度で描く。切ると常に1/2(負荷の比較用)");
            ImGui::SameLine();
            ImGui::TextDisabled(renderer.IsCloudLowResolution() ? u8"(今: 1/4)" : u8"(今: 1/2)");

            ImGui::SeparatorText(u8"自機が掘る穴");
            ImGui::DragFloat(u8"航跡の穴の半径", &vc.trailRadius, 0.5f, 0.0f, 60.0f);
            ImGui::DragFloat(u8"視線の穴の半径", &vc.sightRadius, 0.5f, 0.0f, 40.0f);
            ImGui::SetItemTooltip(u8"カメラから自機までを掘る。旋回中にカメラが航跡から外れても機体が隠れない");
            ImGui::DragFloat(u8"雲が戻るまでの時間(秒)", &vc.recoverTime, 0.1f, 0.5f, 60.0f, "%.1f");
            ImGui::DragFloat(u8"記録の間隔", &vc.trailSpacing, 0.1f, 1.0f, 20.0f);
            ImGui::SetItemTooltip(u8"点は最大63個。間隔×63より長い航跡は、時間が来る前に古い方から消える");
            ImGui::DragFloat(u8"穴の縁の乱れ", &vc.carveEdgeNoise, 0.01f, 0.0f, 1.0f);

            if (ImGui::Button(u8"雲を初期値に戻す")) vc = Renderer::VolumeCloudSettings{};
        }
    }
    ImGui::PopID();

    ImGui::SeparatorText(u8"海の波(テクスチャなし)");
    ImGui::Checkbox(u8"波をシェーダーで描く", &renderer.seaWave.enabled);
    ImGui::SetItemTooltip(u8"切るとテクスチャ描画に戻る");
    if (renderer.seaWave.enabled)
    {
        ImGui::DragFloat(u8"波の細かさ", &renderer.seaWave.waveScale, 0.001f, 0.005f, 0.5f, "%.4f");
        ImGui::SetItemTooltip(u8"1/波長。0.05なら基本の波長が20ワールド長");
        ImGui::DragFloat(u8"波の高さ", &renderer.seaWave.waveHeight, 0.02f, 0.0f, 10.0f);
        ImGui::DragFloat(u8"波の速さ", &renderer.seaWave.waveSpeed, 0.02f, 0.0f, 6.0f);
        ImGui::SliderAngle(u8"風向き", &renderer.seaWave.windAngle, -180.0f, 180.0f);
        ImGui::SetItemTooltip(u8"波はこの向きへ進む");
        ImGui::SliderAngle(u8"うねりの交差角", &renderer.seaWave.crossAngle, 0.0f, 80.0f);
        ImGui::SetItemTooltip(u8"風向きの左右に振る2本の波列の開き。0で一方向の縞、大きいほど菱形");
        ImGui::DragFloat(u8"峰の尖り", &renderer.seaWave.sharpness, 0.02f, 0.3f, 6.0f);
        ImGui::DragFloat(u8"直線崩し", &renderer.seaWave.warpAmount, 0.05f, 0.0f, 8.0f);
        ImGui::SetItemTooltip(u8"0だと定規で引いた縞になる。大きいほど不規則");
        ImGui::DragFloat(u8"白波の量", &renderer.seaWave.foamIntensity, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat(u8"遠景の平坦化", &renderer.seaWave.detailFade, 0.0001f, 0.0f, 0.02f, "%.4f");
        ImGui::SetItemTooltip(u8"大きいほど手前で波が消える。小さすぎると遠景がざらつく");
        ImGui::DragFloat(u8"ギラつきの絞り", &renderer.seaWave.specularPower, 1.0f, 1.0f, 400.0f);
        ImGui::DragFloat(u8"ギラつきの強さ", &renderer.seaWave.specularIntensity, 0.01f, 0.0f, 4.0f);
        ImGui::DragFloat3(u8"太陽の向き", &renderer.seaWave.sunDirection.x, 0.01f, -1.0f, 1.0f);
        ImGui::ColorEdit3(u8"波の谷の色", &renderer.seaWave.deepColor.x);
        ImGui::ColorEdit3(u8"波の峰の色", &renderer.seaWave.shallowColor.x);
        if (ImGui::Button(u8"波を初期値に戻す")) renderer.seaWave = Renderer::SeaWaveSettings{};
    }

    ImGui::SeparatorText(u8"そろえる");
    if (ImGui::Button(u8"地平線の色を空に合わせる"))
    {
        renderer.seaSettings.horizonColor = renderer.skySettings.horizonColor;
    }
    ImGui::SetItemTooltip(u8"空と海で同じ色にすると継ぎ目が消えて地平線が1本になる");

    if (ImGui::Button(u8"初期値に戻す"))
    {
        renderer.skySettings = Renderer::BackgroundSettings{ true, 800.0f, 0.27f, 0.35f, 8.0f, 0.50f, { 0.55f, 0.68f, 0.80f }, { 0.35f, 0.58f, 0.85f } };
        renderer.seaSettings = Renderer::BackgroundSettings{ true,  60.0f, 0.31f, 0.40f, 13.0f, 0.85f, { 0.55f, 0.68f, 0.80f }, { 0.10f, 0.28f, 0.45f } };
    }
}

void GameScene::UpdateWaveSim(float dt)
{
    waveAccum += dt;

    // フレームが詰まったときに何十回も回さないよう上限を設ける
    int steps = 0;
    while (waveAccum >= waveStepDt && steps < 4)
    {
        waveAccum -= waveStepDt;
        ++steps;

        // 低空を飛ぶと航跡が残る。海面に近いほど強い
        XMFLOAT3 pp = plane.GetPosition();
        float altAboveSea = pp.y - seaLevel;
        if (altAboveSea < wakeHeight && !plane.IsDead())
        {
            float k = 1.0f - altAboveSea / wakeHeight;
            waveSim.AddImpulse(pp.x, pp.z, wakeRadius, wakeStrength * k);
        }

        // 動作確認用の雨粒。カメラの周囲に落とす
        if (waveRainTest)
        {
            waveRainAccum += waveRainPerSec * waveStepDt;
            while (waveRainAccum >= 1.0f)
            {
                waveRainAccum -= 1.0f;
                float rx = camera.position.x + (float)(rand() % 600 - 300);
                float rz = camera.position.z + (float)(rand() % 600 - 300);
                waveSim.AddImpulse(rx, rz, waveRippleRadius, waveRippleStrength);
            }
        }

        waveSim.Step();
    }

    // 進めたぶんだけGPUへ送る
    if (steps > 0)
    {
        renderer.UploadWaveHeights(waveSim.Current().data(), waveSim.GridSize(), waveSim.tileSize);
    }
}

void GameScene::DrawRockDebugUI()
{
    if (!rockModel.IsReady())
    {
        ImGui::TextDisabled(u8"岩モデルが読み込まれていません(%s)", rockModelPath);
        return;
    }

    ImGui::Checkbox(u8"岩を置く", &rocks.enabled);
    ImGui::SetItemTooltip(u8"切ると描画も当たり判定も無くなる");
    ImGui::Text(u8"描いている岩: %d 個", (int)visibleRocks.size());

    ImGui::SeparatorText(u8"配置");
    ImGui::DragFloat(u8"マスの大きさ", &rocks.cellSize, 1.0f, 40.0f, 600.0f);
    ImGui::SetItemTooltip(u8"1マスに岩は最大1つ。小さいほど密に並ぶ");
    ImGui::SliderFloat(u8"置く確率", &rocks.density, 0.0f, 1.0f);
    int seed = (int)rocks.seed;
    if (ImGui::InputInt(u8"乱数の種", &seed)) rocks.seed = (unsigned int)seed;
    ImGui::DragFloat(u8"開始地点の空き", &rocks.clearRadius, 1.0f, 0.0f, 1000.0f);

    ImGui::SeparatorText(u8"大きさ");
    ImGui::DragFloat(u8"高さ(最小)", &rocks.heightMin, 0.5f, 1.0f, 300.0f);
    ImGui::DragFloat(u8"高さ(最大)", &rocks.heightMax, 0.5f, 1.0f, 300.0f);
    ImGui::DragFloat(u8"沈める深さ", &rocks.sinkDepth, 0.05f, 0.0f, 20.0f);
    ImGui::SetItemTooltip(u8"海は深度を書かないので、深く沈めると海面下の部分が透けて見える");

    ImGui::SeparatorText(u8"その他");
    ImGui::DragFloat(u8"描く距離", &rocks.drawDistance, 5.0f, 100.0f, sceneFarPlane);
    ImGui::SetItemTooltip(u8"岩(群れ)の端がこの距離に入ったら描く。群れの半径ぶん先まで描かれるので、farより群れ1つ分小さくしておく");
    ImGui::SliderFloat(u8"当たり判定の細さ", &rocks.hitShrink, 0.3f, 1.0f);
    ImGui::SetItemTooltip(u8"モデルの範囲の箱に対する横幅の割合。小さいほどすり抜けやすい");
    ImGui::DragFloat(u8"ぶつかった時の揺れ", &shakeOnPlayerHitRock, 0.05f, 0.0f, 2.0f);

    ImGui::SeparatorText(u8"海面の霧(海と岩の両方に掛かる)");
    Renderer::SceneFogSettings& fog = renderer.sceneFog;
    ImGui::Checkbox(u8"霧を掛ける", &fog.enabled);
    ImGui::DragFloat(u8"濃さ", &fog.density, 0.00002f, 0.0f, 0.01f, "%.5f");
    ImGui::SetItemTooltip(u8"海面での濃さ。大きいほど近くから霞む");
    ImGui::DragFloat(u8"霧の層の厚み", &fog.thickness, 1.0f, 5.0f, 1000.0f);
    ImGui::SetItemTooltip(u8"海面からこの高さで濃さが約1/3になる。小さいほど海面にだけ張り付いた霧になり、岩の頂上が抜けて見える");
    ImGui::DragFloat(u8"岩を消し始める距離", &fog.fadeStart, 5.0f, 0.0f, rocks.drawDistance);
    ImGui::SetItemTooltip(u8"ここから描く距離まで、岩を半透明にして消していく。描く距離の端で岩がポッと出るのを隠す");
}

void GameScene::DrawWaveSimDebugUI()
{
    ImGui::Checkbox(u8"海面に足す", &renderer.seaWave.simEnabled);
    ImGui::DragFloat(u8"強さ", &renderer.seaWave.simStrength, 0.02f, 0.0f, 5.0f);

    ImGui::SeparatorText(u8"方程式");
    ImGui::DragFloat(u8"伝わる速さ c", &waveSim.c, 0.005f, 0.01f, 0.5f, "%.3f");
    ImGui::SetItemTooltip(u8"0.5を超えると発散する(CFL条件)。上限で止めてある");
    ImGui::DragFloat(u8"減衰", &waveSim.damping, 0.0005f, 0.90f, 1.0f, "%.4f");
    ImGui::SetItemTooltip(u8"1.0にすると波が永久に消えず、誤差が溜まっていずれ発散する");
    ImGui::DragFloat(u8"タイルの大きさ", &waveSim.tileSize, 5.0f, 100.0f, 4000.0f);
    ImGui::SetItemTooltip(u8"グリッド1枚のワールド長。小さいほど波紋が細かく、反対側から出てくるのも早い");
    if (ImGui::Button(u8"波を全部消す")) waveSim.Clear();

    ImGui::SeparatorText(u8"発生源");
    ImGui::Checkbox(u8"テスト用の雨粒", &waveRainTest);
    ImGui::SetItemTooltip(u8"カメラ周辺のランダムな位置に波紋を落とす。動作確認用");
    ImGui::DragFloat(u8"雨粒 /秒", &waveRainPerSec, 0.1f, 0.0f, 30.0f);
    ImGui::DragFloat(u8"波紋の半径", &waveRippleRadius, 0.5f, 1.0f, 60.0f);
    ImGui::SetItemTooltip(u8"テスト用の雨粒の波紋。自機の墜落ではこれより大きく打つ");
    ImGui::DragFloat(u8"波紋の深さ", &waveRippleStrength, 0.02f, -5.0f, 5.0f);
    ImGui::DragFloat(u8"航跡が出る高度", &wakeHeight, 0.5f, 0.0f, 100.0f);
    ImGui::DragFloat(u8"航跡の強さ", &wakeStrength, 0.005f, -1.0f, 1.0f, "%.3f");
    ImGui::DragFloat(u8"航跡の半径", &wakeRadius, 0.5f, 1.0f, 40.0f);
}

void GameScene::DrawSplashDebugUI()
{
    ImGui::Text(u8"粒の数: %d / %d", (int)splashParticles.size(), (int)splashParticleLimit);

    ImGui::DragFloat(u8"重力", &splashGravity, 0.5f, 0.0f, 100.0f);

    ImGui::SeparatorText(u8"水柱");
    ImGui::DragInt(u8"数##column", &splashColumnCount, 0.1f, 0, 20);
    ImGui::DragFloat(u8"初速##column", &splashColumnSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"大きさ##column", &splashColumnSize, 0.02f, 0.0f, 10.0f);

    ImGui::SeparatorText(u8"飛沫");
    ImGui::DragInt(u8"数##droplet", &splashDropletCount, 0.2f, 0, 100);
    ImGui::DragFloat(u8"上向きの初速", &splashDropletSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"横向きの初速", &splashDropletSpread, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"大きさ##droplet", &splashDropletSize, 0.005f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"引き伸ばし", &splashDropletStretch, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::SetItemTooltip(u8"速さ1あたりに縦へ伸ばす割合。0で丸い粒のまま");

    ImGui::SeparatorText(u8"霧");
    ImGui::DragInt(u8"数##mist", &splashMistCount, 0.1f, 0, 20);
    ImGui::DragFloat(u8"大きさ##mist", &splashMistSize, 0.05f, 0.0f, 20.0f);

    ImGui::SeparatorText(u8"発生源ごとの倍率");
    ImGui::DragFloat(u8"墜落", &splashCrashScale, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"ミサイル", &splashMissileScale, 0.05f, 0.1f, 10.0f);

    // 自機の前方の海面に出す。着弾させなくても見た目を確かめられるようにする
    XMFLOAT3 pp = plane.GetPosition();
    XMFLOAT3 fwd;
    XMStoreFloat3(&fwd, XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), plane.GetRotation()));
    const XMFLOAT3 testPos = { pp.x + fwd.x * 40.0f, seaLevel, pp.z + fwd.z * 40.0f };

    ImGui::SeparatorText(u8"テスト");
    if (ImGui::Button(u8"弾"))       SpawnSplash(testPos, 1.0f);
    ImGui::SameLine();
    if (ImGui::Button(u8"墜落"))     SpawnSplash(testPos, splashCrashScale);
    ImGui::SameLine();
    if (ImGui::Button(u8"ミサイル")) SpawnSplash(testPos, splashMissileScale);
    ImGui::SetItemTooltip(u8"自機の前方40の海面にしぶきを出す");
}

void GameScene::DrawRadarDebugUI()
{
    ImGui::SeparatorText(u8"見た目");
    ImGui::DragFloat(u8"半径(px)", &radar.radius, 1.0f, 30.0f, 300.0f);
    ImGui::DragFloat(u8"画面端からの余白", &radar.margin, 1.0f, 0.0f, 200.0f);
    ImGui::DragFloat(u8"点の大きさ", &radar.blipSize, 0.1f, 1.0f, 12.0f);
    ImGui::DragFloat(u8"矢印の大きさ", &radar.arrowSize, 0.1f, 1.0f, 20.0f);

    ImGui::SeparatorText(u8"探知");
    ImGui::DragFloat(u8"探知距離", &radar.range, 1.0f, 10.0f, 2000.0f);
    ImGui::SetItemTooltip(u8"これを超えた敵は円周の矢印で方向だけを示す");
    ImGui::DragFloat(u8"高度差のしきい値", &radar.altThreshold, 0.5f, 0.0f, 100.0f);
    ImGui::SetItemTooltip(u8"この差を超えたら色と目印を上下に振り分ける");

    ImGui::SeparatorText(u8"現在の状況");
    ImGui::Text(u8"表示中の敵 : %d", (int)radarBlips.size());

    if (ImGui::Button(u8"既定値に戻す"))
        radar = Radar{};
}

// ミサイルモデルは原点も向きも大きさもゲームの流儀に合っていないので、
// その補正だけをまとめる。搭載中(自機に固定)と飛翔中で共通に使う。
XMMATRIX GameScene::MissileModelFix() const
{
    const float s = missileLength / missileModelLength;
    return XMMatrixTranslation(-missileModelCenter.x, -missileModelCenter.y, -missileModelCenter.z) *
           XMMatrixScaling(s, s, s) *
           XMMatrixRotationY(XMConvertToRadians(missileModelYaw));
}

// ロック中の敵を枠で囲う。進行度に応じて外から締まってくる。
// レーダー(Radar.cpp)と同じく、入力を取らない透明ウィンドウのDrawListに載せる。
void GameScene::DrawLockOnHud(const XMMATRIX& view, const XMMATRIX& proj)
{
    LockState lock = missiles.GetLockState();
    if (lock == LockState::None) return;

    int index = missiles.GetLockTargetIndex();
    if (index < 0 || index >= (int)enemies.size()) return;
    if (enemies[index].isDestroyed) return;

    XMVECTOR targetPos = XMLoadFloat3(&enemies[index].position);

    // カメラの後ろにいると投影が裏返って画面の変な位置に出るので描かない
    XMVECTOR viewPos = XMVector3TransformCoord(targetPos, view);
    if (XMVectorGetZ(viewPos) <= 0.1f) return;

    ImGuiIO& io = ImGui::GetIO();
    XMVECTOR screen = XMVector3Project(targetPos,
        0.0f, 0.0f, io.DisplaySize.x, io.DisplaySize.y, 0.0f, 1.0f,
        proj, view, XMMatrixIdentity());

    const float sx = XMVectorGetX(screen);
    const float sy = XMVectorGetY(screen);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##LockOn", nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoFocusOnAppearing);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    // 進行度0で大きく、1で締まりきる。閉じた瞬間が発射できる合図になる
    const float t = (std::min)(1.0f, missiles.GetLockProgress());
    const float half = 70.0f - 40.0f * t;
    const bool blink = fmodf(sceneTime, 0.6f) < 0.35f;

    if (lock == LockState::Locked)
    {
        // 完了は赤で明滅させる。機銃の照準と混ざらないよう色を変えている
        ImU32 col = IM_COL32(255, 70, 60, blink ? 255 : 120);
        dl->AddRect(ImVec2(sx - half, sy - half), ImVec2(sx + half, sy + half), col, 0.0f, 0, 2.5f);
        dl->AddText(ImVec2(sx - half, sy - half - 18.0f), col, u8"LOCK ON");
    }
    else
    {
        // 進行中は四隅だけを描いて、締まっていく動きを見せる
        const ImU32 col = IM_COL32(255, 230, 120, 200);
        const float len = half * 0.4f;
        const ImVec2 corner[4] = {
            ImVec2(sx - half, sy - half), ImVec2(sx + half, sy - half),
            ImVec2(sx - half, sy + half), ImVec2(sx + half, sy + half)
        };
        const float dx[4] = {  1.0f, -1.0f,  1.0f, -1.0f };
        const float dy[4] = {  1.0f,  1.0f, -1.0f, -1.0f };
        for (int i = 0; i < 4; i++)
        {
            dl->AddLine(corner[i], ImVec2(corner[i].x + len * dx[i], corner[i].y), col, 2.0f);
            dl->AddLine(corner[i], ImVec2(corner[i].x, corner[i].y + len * dy[i]), col, 2.0f);
        }
    }

    // 内側で回る四角。ロックしている最中だと動きで分かるようにする。
    // 45度で角が中心から√2倍まで伸びるので、外枠の1/√2未満に収めてはみ出さないようにする
    {
        const float innerHalf = half * 0.6f;
        const float period = 1.5f;  // 1周の秒数
        // 先に周期で丸めておく。sceneTimeが伸び続けるとsin/cosの精度が落ちるため
        const float angle = fmodf(sceneTime, period) / period * XM_2PI;
        float s, c;
        XMScalarSinCos(&s, &c, angle);

        // 外枠と同じ色。区別しやすいよう少し薄く、線も細くする
        const ImU32 innerCol = (lock == LockState::Locked)
            ? IM_COL32(255, 70, 60, blink ? 200 : 90)
            : IM_COL32(255, 230, 120, 150);

        const float lx[4] = { -innerHalf,  innerHalf, innerHalf, -innerHalf };
        const float ly[4] = { -innerHalf, -innerHalf, innerHalf,  innerHalf };
        ImVec2 p[4];
        for (int i = 0; i < 4; i++)
        {
            p[i] = ImVec2(sx + lx[i] * c - ly[i] * s, sy + lx[i] * s + ly[i] * c);
        }
        dl->AddQuad(p[0], p[1], p[2], p[3], innerCol, 1.5f);
    }

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void GameScene::DrawReticle(const XMMATRIX& view, const XMMATRIX& proj)
{
    // 照準点をワールドで作り、画面へ投影する
    const XMFLOAT3 pp = plane.GetPosition();
    const XMVECTOR aimPoint = XMLoadFloat3(&pp) + plane.GetAimDirection() * camera.aimDistance;
    const XMVECTOR clip = XMVector4Transform(XMVectorSetW(aimPoint, 1.0f), view * proj);

    // カメラの後ろにある(後方確認中など)ときは描かない。そのまま割ると上下左右が反転して映る
    const float w = XMVectorGetW(clip);
    if (w <= 0.001f) return;

    ImGuiIO& io = ImGui::GetIO();
    const float sx = (XMVectorGetX(clip) / w * 0.5f + 0.5f) * io.DisplaySize.x;
    const float sy = (-XMVectorGetY(clip) / w * 0.5f + 0.5f) * io.DisplaySize.y;

    const ReticleParams& r = reticleParams;
    // ImGuiのウィンドウより下、3D描画より上に載せる。デバッグウィンドウを触るときに邪魔にならない
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(r.color[0], r.color[1], r.color[2], r.color[3]));
    const ImU32 edge = IM_COL32(0, 0, 0, (int)(r.color[3] * 160.0f));

    // 上下左右の4本。中心は空けておく
    const float a = r.gap;
    const float b = r.gap + r.length;
    const ImVec2 from[4] = { {sx - b, sy}, {sx + a, sy}, {sx, sy - b}, {sx, sy + a} };
    const ImVec2 to[4]   = { {sx - a, sy}, {sx + b, sy}, {sx, sy - a}, {sx, sy + b} };

    // 縁取りを先に太く描き、その上に本体を重ねる
    if (r.outline > 0.0f)
    {
        for (int i = 0; i < 4; i++)
            dl->AddLine(from[i], to[i], edge, r.thickness + r.outline * 2.0f);
        if (r.centerDot > 0.0f)
            dl->AddCircleFilled(ImVec2(sx, sy), r.centerDot + r.outline, edge);
    }
    for (int i = 0; i < 4; i++)
        dl->AddLine(from[i], to[i], col, r.thickness);
    if (r.centerDot > 0.0f)
        dl->AddCircleFilled(ImVec2(sx, sy), r.centerDot, col);
}

// 現在の武器を画面左下に出す。レーダーと同じく透明ウィンドウのDrawListに載せる
void GameScene::DrawWeaponHud()
{
    ImGuiIO& io = ImGui::GetIO();

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##WeaponHud", nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoFocusOnAppearing);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    const float hudMargin = 24.0f;
    const float lineHeight = 24.0f;

    struct Entry { WeaponType type; const char* label; };
    const Entry entries[] = {
        { WeaponType::Gun,     u8"[1] 機銃" },
        { WeaponType::Missile, u8"[2] ミサイル" },
    };

    float y = io.DisplaySize.y - hudMargin - lineHeight * 2.0f;
    for (const auto& e : entries)
    {
        // 選択中はレーダーと同じ緑。非選択は沈める
        ImU32 col = (e.type == currentWeapon)
            ? IM_COL32(90, 255, 170, 255)
            : IM_COL32(150, 150, 150, 120);
        dl->AddText(ImVec2(hudMargin, y), col, e.label);

        // 残弾。パイロンは2本なので3通りしかない
        if (e.type == WeaponType::Missile)
        {
            const int remaining = missiles.GetRemaining();
            const char* countText = (remaining >= 2) ? "x2" : (remaining == 1) ? "x1" : "x0";
            ImU32 countCol = (remaining > 0) ? col : IM_COL32(255, 120, 90, 200);
            dl->AddText(ImVec2(hudMargin + 150.0f, y), countCol, countText);
        }

        y += lineHeight;
    }

    // ロックの状態は枠でも出しているが、撃てるかどうかは文字でも添える。
    // 「ロックしきらずに撃つと直進する」仕様なので、見えないと理不尽になる
    if (currentWeapon == WeaponType::Missile)
    {
        LockState lock = missiles.GetLockState();
        const char* text =
            (lock == LockState::Locked)    ? u8"LOCK ON" :
            (lock == LockState::Acquiring) ? u8"ロック中..." : u8"目標なし";
        ImU32 lockCol =
            (lock == LockState::Locked)    ? IM_COL32(255, 70, 60, 255) :
            (lock == LockState::Acquiring) ? IM_COL32(255, 230, 120, 220) :
                                             IM_COL32(150, 150, 150, 120);
        dl->AddText(ImVec2(hudMargin, y + 6.0f), lockCol, text);
    }

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// 危険空域の警告とHPゲージ。BackgroundDrawListに描くので透明ウィンドウはいらず、
// ImGuiのウィンドウ(レーダー・デバッグ)より奥、3Dより手前に出る
void GameScene::DrawCeilingWarning()
{
    ImGuiIO& io = ImGui::GetIO();
    const float time = (float)ImGui::GetTime();   // 点滅用。スローの影響を受けない実時間
    damageFlash = (std::max)(0.0f, damageFlash - io.DeltaTime * 3.0f);

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 sz = io.DisplaySize;

    // ---- 画面端の赤み: 危険度×点滅 + ダメージの瞬間のフラッシュ ----
    const float pulse = 0.75f + 0.25f * sinf(time * 8.0f);
    const float a = (std::min)(ceilingDanger * pulse * 0.6f + damageFlash * 0.5f, 1.0f);
    if (a > 0.01f)
    {
        const ImU32 red = IM_COL32(220, 20, 20, (int)(a * 255.0f));
        const ImU32 clr = IM_COL32(220, 20, 20, 0);
        const float w = sz.x * 0.18f;
        const float h = sz.y * 0.22f;
        // 色の並びは 左上・右上・右下・左下。外側を赤、内側を透明にする
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f),       ImVec2(sz.x, h),    red, red, clr, clr); // 上
        dl->AddRectFilledMultiColor(ImVec2(0.0f, sz.y - h),   ImVec2(sz.x, sz.y), clr, clr, red, red); // 下
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f),       ImVec2(w, sz.y),    red, clr, clr, red); // 左
        dl->AddRectFilledMultiColor(ImVec2(sz.x - w, 0.0f),   ImVec2(sz.x, sz.y), clr, red, red, clr); // 右
    }

    // ---- 警告文字。危険空域にいる間だけ点滅させる ----
    if (ceilingDanger > 0.05f && fmodf(time, 0.6f) < 0.4f)
    {
        const char* text = u8"高度警告  降下せよ";
        const float fontSize = 30.0f;
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
        dl->AddText(ImGui::GetFont(), fontSize, ImVec2((sz.x - ts.x) * 0.5f, sz.y * 0.25f),
                    IM_COL32(255, 60, 50, 255), text);
    }

    // ---- HPゲージ。武器表示(左下)の上に並べる ----
    const float hudMargin = 24.0f;
    const float x = hudMargin;
    const float y = sz.y - hudMargin - 24.0f * 2.0f - 22.0f;
    dl->AddText(ImVec2(x, y - 4.0f), IM_COL32(200, 200, 200, 200), "HP");
    for (int i = 0; i < plane.maxHp; i++)
    {
        const bool alive = i < plane.GetHP();
        // 減った瞬間は残りのマスも赤く光らせ、どこが減ったか目で追えるようにする
        ImU32 col = alive ? IM_COL32(90, 255, 170, 230) : IM_COL32(120, 40, 40, 160);
        if (alive && damageFlash > 0.0f)
            col = IM_COL32(255, (int)(255 - 200 * damageFlash), (int)(170 - 130 * damageFlash), 230);
        const float bx = x + 32.0f + i * 22.0f;
        dl->AddRectFilled(ImVec2(bx, y), ImVec2(bx + 18.0f, y + 10.0f), col);
    }
}

void GameScene::DrawDodgeHud(const XMMATRIX& view)
{
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 sz = io.DisplaySize;
    const float time = (float)ImGui::GetTime();   // 点滅は実時間
    ImFont* font = ImGui::GetFont();

    if (dodge.phase == DodgePhase::Idle) return;
    const bool slow = (dodge.phase == DodgePhase::Slow);

    // 画面端の赤み
    const float pulse = 0.6f + 0.4f * sinf(time * (slow ? 14.0f : 8.0f));
    const float a = (slow ? 0.55f : 0.3f) * pulse;
    const ImU32 red = IM_COL32(220, 20, 20, (int)(a * 255.0f));
    const ImU32 clr = IM_COL32(220, 20, 20, 0);
    const float w = sz.x * 0.16f, h = sz.y * 0.2f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0),         ImVec2(sz.x, h),    red, red, clr, clr);
    dl->AddRectFilledMultiColor(ImVec2(0, sz.y - h),  ImVec2(sz.x, sz.y), clr, clr, red, red);
    dl->AddRectFilledMultiColor(ImVec2(0, 0),         ImVec2(w, sz.y),    red, clr, clr, red);
    dl->AddRectFilledMultiColor(ImVec2(sz.x - w, 0),  ImVec2(sz.x, sz.y), clr, red, red, clr);

    // ミサイルの方向。画面中心の周りの円周上に三角を出す(真後ろでも同じ処理で出る)
    {
        const XMFLOAT3 tp = { dodge.threatPos[0], dodge.threatPos[1], dodge.threatPos[2] };
        const XMVECTOR v = XMVector3TransformCoord(XMLoadFloat3(&tp), view);
        const float ang = atan2f(XMVectorGetX(v), XMVectorGetY(v));   // 上が0、右が正
        const ImVec2 dir(sinf(ang), -cosf(ang));
        const ImVec2 perp(-dir.y, dir.x);
        const ImVec2 c(sz.x * 0.5f, sz.y * 0.5f);
        const float R = (std::min)(sz.x, sz.y) * 0.32f;
        const ImVec2 tip(c.x + dir.x * R, c.y + dir.y * R);
        dl->AddTriangleFilled(
            ImVec2(tip.x + dir.x * 18.0f, tip.y + dir.y * 18.0f),
            ImVec2(tip.x - dir.x * 10.0f + perp.x * 12.0f, tip.y - dir.y * 10.0f + perp.y * 12.0f),
            ImVec2(tip.x - dir.x * 10.0f - perp.x * 12.0f, tip.y - dir.y * 10.0f - perp.y * 12.0f),
            IM_COL32(255, 70, 50, 240));
    }

    if (!slow)
    {
        if (fmodf(time, 0.5f) < 0.35f)
        {
            const char* text = u8"ミサイル警報";
            const float fs = 30.0f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, text);
            dl->AddText(font, fs, ImVec2((sz.x - ts.x) * 0.5f, sz.y * 0.2f), IM_COL32(255, 60, 50, 255), text);
        }
        return;
    }

    // ---- スロー中: 押すタイミングでSPACEだけを出す ----
    const bool rolling = plane.IsRolling();
    const bool inZone  = dodge.tti <= plane.rollDuration;   // 今押せば、着弾の瞬間にロールが続いている
    const float cd     = plane.GetRollCooldownRemaining();
    const float cx = sz.x * 0.5f, top = sz.y * 0.6f;

    if (inZone && !rolling)
    {
        // クールダウンが残っていて押せないときは灰色にする
        const ImU32 keyCol = (cd > 0.0f) ? IM_COL32(150, 150, 150, 220)
                                         : IM_COL32(255, 230, 80, 255);
        dl->AddRectFilled(ImVec2(cx - 70.0f, top), ImVec2(cx + 70.0f, top + 52.0f), IM_COL32(20, 20, 20, 190), 6.0f);
        dl->AddRect(ImVec2(cx - 70.0f, top), ImVec2(cx + 70.0f, top + 52.0f), keyCol, 6.0f, 0, 3.0f);
        const ImVec2 ks = font->CalcTextSizeA(30.0f, FLT_MAX, 0.0f, "SPACE");
        dl->AddText(font, 30.0f, ImVec2(cx - ks.x * 0.5f, top + 11.0f), keyCol, "SPACE");
    }
}

void GameScene::DrawOverlayText(const char* mainText, const char* subText,
                                float alpha, float r, float g, float b)
{
    if (alpha <= 0.001f) return;

    // 3D描画の上に重ねるだけの、入力を取らない透明ウィンドウ
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##TitleOverlay", nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoFocusOnAppearing);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImFont* font = io.Fonts->Fonts[0];

    // --- 主文字（STAR SPARROW / CLEAR / GAME OVER）---
    const float mainSize = 72.0f;
    ImVec2 mainExtent = font->CalcTextSizeA(mainSize, FLT_MAX, 0.0f, mainText);
    ImVec2 mainPos((io.DisplaySize.x - mainExtent.x) * 0.5f, io.DisplaySize.y * 0.28f);

    ImU32 mainShadow = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f * alpha));
    ImU32 mainColor = ImGui::GetColorU32(ImVec4(r, g, b, alpha));
    drawList->AddText(font, mainSize, ImVec2(mainPos.x + 3.0f, mainPos.y + 3.0f), mainShadow, mainText);
    drawList->AddText(font, mainSize, mainPos, mainColor, mainText);

    // --- 副文字（PRESS ENTER）---
    // 入力待ちのときだけ明滅させる。カメラ移動中は止めてそのまま消す
    bool waitingInput = (phase == Phase::Title || phase == Phase::Result);
    float blink = waitingInput
        ? (0.55f + 0.45f * sinf(titleElapsed * 3.2f))
        : 1.0f;

    const float subSize = 30.0f;
    ImVec2 subExtent = font->CalcTextSizeA(subSize, FLT_MAX, 0.0f, subText);
    ImVec2 subPos((io.DisplaySize.x - subExtent.x) * 0.5f, io.DisplaySize.y * 0.62f);

    ImU32 subShadow = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f * alpha * blink));
    ImU32 subColor = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, alpha * blink));
    drawList->AddText(font, subSize, ImVec2(subPos.x + 2.0f, subPos.y + 2.0f), subShadow, subText);
    drawList->AddText(font, subSize, subPos, subColor, subText);

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void GameScene::UpdateSmokeParticles(float dt)
{
    for (auto& p : smokeParticles)
    {
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;
    }

    smokeParticles.erase(
        std::remove_if(smokeParticles.begin(), smokeParticles.end(),
            [](const SmokeParticle& p) { return p.life <= 0; }),
        smokeParticles.end()
    );
}

void GameScene::SpawnWingVapor(const XMFLOAT3& fromPos, const XMFLOAT3& toPos,
                               const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir)
{
    // 細く・薄く・少なめに。後方へ真っ直ぐ流れる線状の蒸気にする
    for (int i = 0; i < vaporSpawnCount; i++)
    {
        SmokeParticle p;

        // 線状に見せたいので、区間への分散が特に効く
        float u = (vaporSpawnCount > 1) ? (float)i / (float)(vaporSpawnCount - 1) : 1.0f;
        p.pos = {
            fromPos.x + (toPos.x - fromPos.x) * u,
            fromPos.y + (toPos.y - fromPos.y) * u,
            fromPos.z + (toPos.z - fromPos.z) * u
        };

        const float exhaustSpeed = 2.0f; // エンジン煙より速く後方へ流す(線状に見せるため)
        p.vel = {
            planeVelocity.x * 0.5f + backwardDir.x * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.y * 0.5f + backwardDir.y * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.z * 0.5f + backwardDir.z * exhaustSpeed
        };

        p.life = p.maxLife = 0.4f; // 短命(長く尾を引きすぎないように)
        p.size = 0.06f;            // 非常に小さい
        smokeParticles.push_back(p);
    }
}

void GameScene::SpawnSplash(const XMFLOAT3& pos, float scale)
{
    auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); };

    // 弾は海面を少し越えてから検出されるので、発生位置を海面に揃える
    const XMFLOAT3 base = { pos.x, seaLevel, pos.z };

    // 大きい発生源ほど高く上がるが、比例させると墜落の水柱が高すぎるので平方根で抑える
    const float speedScale = sqrtf(scale);

    auto push = [&](SplashParticle::Kind kind, const XMFLOAT3& vel,
                    float size, float life, float drag)
    {
        SplashParticle p;
        p.kind = kind;
        p.pos = base;
        p.vel = vel;
        p.size = size;
        p.life = p.maxLife = life;
        p.drag = drag;
        splashParticles.push_back(p);
    };

    // 水柱。ほぼ真上へ、わずかに横へぶれる
    for (int i = 0; i < splashColumnCount; i++)
    {
        push(SplashParticle::Kind::Column,
             { rnd(-0.5f, 0.5f), splashColumnSpeed * speedScale * rnd(0.7f, 1.1f), rnd(-0.5f, 0.5f) },
             splashColumnSize * scale * rnd(0.8f, 1.2f), rnd(0.5f, 0.8f), 1.5f);
    }

    // 飛沫。全方位へ散り、放物線を描いて落ちる
    for (int i = 0; i < splashDropletCount; i++)
    {
        const float a = rnd(0.0f, XM_2PI);
        const float h = splashDropletSpread * speedScale * rnd(0.3f, 1.0f);
        push(SplashParticle::Kind::Droplet,
             { cosf(a) * h, splashDropletSpeed * speedScale * rnd(0.5f, 1.2f), sinf(a) * h },
             splashDropletSize * scale * rnd(0.7f, 1.3f), rnd(0.8f, 1.4f), 0.3f);
    }

    // 霧。根元でゆっくり広がって消える
    for (int i = 0; i < splashMistCount; i++)
    {
        const float a = rnd(0.0f, XM_2PI);
        push(SplashParticle::Kind::Mist,
             { cosf(a) * 1.5f * speedScale, 1.0f * speedScale, sinf(a) * 1.5f * speedScale },
             splashMistSize * scale * rnd(0.8f, 1.2f), rnd(1.0f, 1.6f), 3.0f);
    }

    // 上限を超えたぶんは古い粒(先頭)から捨てる
    if (splashParticles.size() > splashParticleLimit)
    {
        const size_t over = splashParticles.size() - splashParticleLimit;
        splashParticles.erase(splashParticles.begin(), splashParticles.begin() + over);
    }
}

void GameScene::UpdateSplashParticles(float dt)
{
    for (auto& p : splashParticles)
    {
        // 霧は空気に浮くので重力をほとんど受けない
        const float g = (p.kind == SplashParticle::Kind::Mist) ? splashGravity * 0.05f : splashGravity;
        p.vel.y -= g * dt;

        // 指数減衰の近似。dtが大きくても符号が反転しない形にしてある
        const float k = 1.0f / (1.0f + p.drag * dt);
        p.vel.x *= k;
        p.vel.y *= k;
        p.vel.z *= k;

        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;
    }

    // 寿命切れか、落ちてきて海に戻った粒を消す
    splashParticles.erase(
        std::remove_if(splashParticles.begin(), splashParticles.end(),
            [](const SplashParticle& p) {
                return p.life <= 0.0f || (p.pos.y < seaLevel && p.vel.y < 0.0f);
            }),
        splashParticles.end());
}

bool GameScene::CheckClearCondition() const
{
    for (const auto& e : enemies)
    {
        if (!e.isDestroyed) return false;
    }
    return true;
}

void GameScene::Update(float dt)
{
    // キルカメラ中だけ世界を遅くする。カメラ・シェイクは実時間のdtのまま
    worldTimeScale = (phase == Phase::KillCam) ? KillCamTimeScale(killCamParams, killCam.timer)
                   : (phase == Phase::Playing) ? debugWorldTimeScale * dodge.scale
                   : 1.0f;
    const float wdt = dt * worldTimeScale;

    sceneTime += wdt;
    UpdateWaveSim(wdt);
    // 着水はPlayingでもResultでも起きるので、フェーズの外で回す
    UpdateSplashParticles(wdt);
    // 撃墜の直後にResultへ入っても爆発が止まらないよう、エフェクトもフェーズの外で回す。
    // 生成より先に進めておくと、このフレームに生まれた粒は生まれた位置のまま描かれる
    effects.Update(wdt);

    // フェーズに関わらず毎フレーム見る。プレイ中だけ見ていると、
    // 押しっぱなしのままゲームに入ったときに「押した瞬間」と誤認する
    UpdateWeaponInput();

    UpdateCursorClip();
    // 横の画角から左右の遅れの上限を決めるので、ウィンドウの縦横比を渡しておく
    camera.aspect = renderer.GetAspect();

    // プレイ外では画角を平常に戻す。ブースト中に撃墜されても広角のまま残らないように
    // キルカメラ中は逆に狭めて望遠寄りにし、爆発を大きく見せる
    if (phase == Phase::KillCam)      camera.UpdateFovTo(killCamParams.fov, dt);
    else if (phase != Phase::Playing) camera.UpdateFov(0.0f, dt);

    switch (phase)
    {
    case Phase::Title:      UpdateTitle(dt);      break;
    case Phase::Transition: UpdateTransition(dt); break;
    case Phase::Playing:    UpdatePlaying(dt);    break;
    case Phase::Falling:    UpdateFalling(dt);    break;
    case Phase::KillCam:    UpdateKillCam(dt);    break;
    case Phase::Result:     UpdateResult(dt);     break;
    }

    // 被弾はフェーズ更新の中(HandleHitEvents)で積まれるので、その後に進めて同じフレームで揺らす。
    // フェーズの外に置くのは、落下からResultへ移っても揺れが途切れず自然に収まるようにするため
    camera.UpdateShake(dt);

    // 自機が移動した後で記録する
    UpdateCloudTrail();
}

void GameScene::UpdateCloudTrail()
{
    const auto& vc = renderer.volumeCloud;

    // 雲が戻りきった点は捨てる
    while (!cloudTrail.empty() && sceneTime - cloudTrail.front().w > vc.recoverTime)
        cloudTrail.erase(cloudTrail.begin());

    // 着水した後は掘らない
    if (!IsPlaneVisible()) return;

    // 時間ではなく距離で刻む。ブースト中でもトンネルの間隔が変わらない
    const XMFLOAT3 p = plane.GetPosition();
    if (!cloudTrail.empty())
    {
        const XMFLOAT4& last = cloudTrail.back();
        const float dx = p.x - last.x, dy = p.y - last.y, dz = p.z - last.z;
        const float spacing = (std::max)(vc.trailSpacing, 1.0f);
        if (dx * dx + dy * dy + dz * dz < spacing * spacing) return;
    }

    // 最後の1枠は、描画時に今の自機の位置を足してトンネルの先端を機体までつなぐために空けておく
    if ((int)cloudTrail.size() >= Renderer::cloudTrailCapacity - 1)
        cloudTrail.erase(cloudTrail.begin());
    cloudTrail.push_back({ p.x, p.y, p.z, sceneTime });
}

float GameScene::GetCloudSightStrength() const
{
    if (!IsPlaneVisible()) return 0.0f;

    switch (phase)
    {
    case Phase::Playing:
    case Phase::Falling:
    case Phase::KillCam:
        return 1.0f;
    case Phase::Transition:
    {
        // カメラが機体の後ろへ寄っていくのに合わせて効かせる。
        // 離れたカメラから掘ると、雲に長い溝が見えてしまうので、それまでは0
        if (startIntro.step != StartIntroState::Step::Settle) return 0.0f;
        const float t = (std::min)(startIntro.timer / startIntroParams.settleTime, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    default:
        return 0.0f;
    }
}

void GameScene::ClearProjectiles()
{
    weapon.Clear();
    missiles.Clear();
    for (auto& e : enemies)
    {
        e.bullets.clear();
        e.missiles.clear();
    }
    ResetDodge();   // 飛翔体が無くなるので、警報とスローも解除する
}

bool GameScene::IsPlaneVisible() const
{
    return !plane.IsDead() || phase == Phase::Falling;
}

void GameScene::EnterFalling()
{
    phase = Phase::Falling;
    fallTimer = 0.0f;

    // 落下中は弾を更新しないので、残すと空中で静止したまま描かれ続ける
    ClearProjectiles();
}

// 最後の1機を落とした直後。Fallingと同じく独立したフェーズで、終わるとResultへ進む。
// 敵のisDestroyedは動かず描かれもしないので、落ちた機体は残骸としてここで持つ
void GameScene::EnterKillCam()
{
    phase = Phase::KillCam;
    killCam.timer = 0.0f;
    killCam.spin = 0.0f;

    // KillCam中は弾を更新しないので、残すと空中で静止したまま描かれ続ける
    ClearProjectiles();

    // 今のカメラの角度・距離から回り込みを始める。入った瞬間に視点が飛ばない
    const float dx = camera.position.x - killCam.pos.x;
    const float dz = camera.position.z - killCam.pos.z;
    killCam.angle0 = atan2f(dx, dz);
    killCam.startRadius = sqrtf(dx * dx + dz * dz);
    killCam.startHeight = camera.position.y - killCam.pos.y;
}

// dtは実時間。世界側(残骸・煙)はworldTimeScaleを掛けて遅くし、カメラは実時間で回す
void GameScene::UpdateKillCam(float dt)
{
    const KillCamParams& p = killCamParams;
    killCam.timer += dt;
    const float wdt = dt * worldTimeScale;

    // 残骸は慣性で流れながら沈む。海面で止める
    killCam.prevPos = killCam.pos;
    killCam.vel.y -= p.gravity * wdt;
    killCam.pos.x += killCam.vel.x * wdt;
    killCam.pos.y = (std::max)(seaLevel, killCam.pos.y + killCam.vel.y * wdt);
    killCam.pos.z += killCam.vel.z * wdt;
    killCam.spin += 2.5f * wdt;
    effects.EmitBurningTrail(killCam.prevPos, killCam.pos, killCam.vel);

    UpdateSmokeParticles(wdt);
    exhaust.Update(wdt, 0.0f);

    // カメラ：残骸の周りを回り込みながら寄る。終盤ほどゆっくりになるease-out
    const float u = (std::min)(1.0f, killCam.timer / p.duration);
    const float ease = 1.0f - (1.0f - u) * (1.0f - u);
    const float angle = killCam.angle0 + XMConvertToRadians(p.sweepDeg) * ease;
    const float radius = killCam.startRadius + (p.radius - killCam.startRadius) * ease;
    const float height = killCam.startHeight + (p.height - killCam.startHeight) * ease;

    XMFLOAT3 eye = { killCam.pos.x + sinf(angle) * radius,
                     killCam.pos.y + height,
                     killCam.pos.z + cosf(angle) * radius };
    eye.y = (std::max)(eye.y, seaLevel + 3.0f);   // 海に潜らない
    camera.SetPose(eye, killCam.pos);

    if (killCam.timer >= p.duration)
    {
        EnterResult(ResultKind::Clear);
        // ここまでのカメラのupは世界のupなので、Resultの周回への補間もそこから始める
        resultStartUp = { 0.0f, 1.0f, 0.0f };
        // 注視点も同じく、キルカメラが見ていた残骸から始める
        resultStartLookAt = killCam.pos;
    }
}

void GameScene::EnterResult(ResultKind kind)
{
    resultKind = kind;
    phase = Phase::Result;
    resultTimer = 0.0f;
    resultTextAlpha = 0.0f;

    // ★決着の瞬間に飛んでいた弾を消す。
    //   Result中は弾を更新しないので、残すと空中で静止したまま描かれ続ける。
    //   Falling経由なら既に消えているが、2回呼んでも害はない
    ClearProjectiles();

    // ★今カメラがいる角度・距離・高さを起点にする。
    //   ここから周回を始めるので、Resultに入った瞬間に視点が飛ばない。
    XMFLOAT3 eye = camera.position;
    XMFLOAT3 center = plane.GetPosition();

    float dx = eye.x - center.x;
    float dz = eye.z - center.z;

    resultOrbitAngle = atan2f(dx, dz);
    resultStartRadius = sqrtf(dx * dx + dz * dz);
    resultStartHeight = eye.y - center.y;

    // 追従カメラのupと注視点を覚えておき、周回カメラの(0,1,0)と機体へ補間する。
    // 追従カメラは遅れた自分の向きからupを作り、機体ではなくレティクルを見ているので、
    // 機体の姿勢や位置から作り直すと入った瞬間に画面が跳ねる。
    // (キルカメラ経由のときは、呼び出し元がこの後で上書きする)
    resultStartUp = camera.GetFollowUp();
    resultStartLookAt = camera.GetFollowLookAt();

    // Enterを押しっぱなしでも即タイトルへ戻らないようにする
    prevEnterState = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;

    if (kind == ResultKind::Clear)
    {
        // 飛び立ちの準備。進路の水平方向と、そこから見て横の方向を求める
        const ClearFlyOffParams& p = clearFlyOffParams;
        // 見た目の姿勢は目標の向きより遅れているので、直進に入ると少し曲がってから進む。
        // 曲がり切った後の向きから取らないと、横に置くカメラとの距離がずれる
        const XMFLOAT3 fwd = plane.GetFlyOffHeading();
        float hx = fwd.x, hz = fwd.z;
        const float hl = sqrtf(hx * hx + hz * hz);
        if (hl > 1e-4f) { hx /= hl; hz /= hl; } else { hx = 0.0f; hz = 1.0f; }

        // 右向き。今カメラがいる側へ置いて、キルカメラからの移動を小さくする
        float rx = hz, rz = -hx;
        if ((eye.x - center.x) * rx + (eye.z - center.z) * rz < 0.0f) { rx = -rx; rz = -rz; }

        clearFlyOff.speed = (std::max)(plane.GetCurrentSpeed(), plane.baseSpeed);
        clearFlyOff.eyeStart = eye;
        clearFlyOff.eye = { center.x + rx * p.sideDistance,
                            (std::max)(center.y + p.eyeHeight, seaLevel + 3.0f),
                            center.z + rz * p.sideDistance };
        // 注視点はキルカメラが見ていた残骸から始め、機体へ寄せていく
        clearFlyOff.lookAt = killCam.pos;
    }
}

// クリア後。自機はまっすぐ加速して飛び去り、カメラは横の固定位置からそれを映す。
// 注視点は機体に遅れて追うので、速くなるほど機体が画面の端へ抜けていく
void GameScene::UpdateClearFlyOff(float dt)
{
    const ClearFlyOffParams& p = clearFlyOffParams;

    clearFlyOff.speed = (std::min)(p.maxSpeed, clearFlyOff.speed + p.accel * dt);
    plane.UpdateFlyOff(dt, clearFlyOff.speed);
    exhaust.Update(dt, 1.0f);   // 噴射炎を全開にする

    const XMFLOAT3 pp = plane.GetPosition();
    const float follow = 1.0f - expf(-p.lookSmooth * dt);
    clearFlyOff.lookAt.x += (pp.x - clearFlyOff.lookAt.x) * follow;
    clearFlyOff.lookAt.y += (pp.y - clearFlyOff.lookAt.y) * follow;
    clearFlyOff.lookAt.z += (pp.z - clearFlyOff.lookAt.z) * follow;

    // キルカメラの位置から横位置へなめらかに寄せる
    float t = (std::min)(1.0f, resultTimer / p.blendDuration);
    const float ease = t * t * (3.0f - 2.0f * t);
    XMFLOAT3 eye;
    eye.x = clearFlyOff.eyeStart.x + (clearFlyOff.eye.x - clearFlyOff.eyeStart.x) * ease;
    eye.y = clearFlyOff.eyeStart.y + (clearFlyOff.eye.y - clearFlyOff.eyeStart.y) * ease;
    eye.z = clearFlyOff.eyeStart.z + (clearFlyOff.eye.z - clearFlyOff.eyeStart.z) * ease;
    camera.SetPose(eye, clearFlyOff.lookAt);
}

void GameScene::GetResultCameraPose(float radius, float height,
                                    XMFLOAT3& outEye, XMFLOAT3& outLookAt) const
{
    // 注視点は自機。追従カメラはレティクルを見ているので、決着直後はUpdateResultが
    // resultStartLookAtからここへ補間して寄せる
    XMFLOAT3 center = plane.GetPosition();
    outEye.x = center.x + sinf(resultOrbitAngle) * radius;
    outEye.y = center.y + height;
    outEye.z = center.z + cosf(resultOrbitAngle) * radius;
    outLookAt = center;
}

void GameScene::UpdateResult(float dt)
{
    titleElapsed += dt;   // PRESS ENTERの明滅に使う
    resultTimer += dt;
    resultOrbitAngle += resultOrbitSpeed * dt;

    // 敵は巡回だけ続けさせる（UpdateAIではないので撃ってこない）
    for (auto& e : enemies)
        e.Update(dt);

    // ★残った煙は更新を回して自然に消えるようにする。
    //   止めると空中で固まったまま残り続ける。
    UpdateSmokeParticles(dt);

    if (resultKind == ResultKind::Clear)
    {
        // クリアは飛び立ち。機体もカメラもここで動かす(周回はしない)
        UpdateClearFlyOff(dt);
    }
    else
    {
    // 決着後はスロットルを戻し、炎を通常サイズへ縮める
    exhaust.Update(dt, 0.0f);

    // 決着時の半径・高さから、定常の周回軌道へ螺旋を描いて寄せる
    float t = resultTimer / resultBlendDuration;
    if (t > 1.0f) t = 1.0f;
    float ease = t * t * (3.0f - 2.0f * t);

    float targetHeight = resultRadius * resultHeightRatio;
    float radius = resultStartRadius + (resultRadius - resultStartRadius) * ease;
    float height = resultStartHeight + (targetHeight - resultStartHeight) * ease;

    XMFLOAT3 eye, lookAt;
    GetResultCameraPose(radius, height, eye, lookAt);
    lookAt.x = resultStartLookAt.x + (lookAt.x - resultStartLookAt.x) * ease;
    lookAt.y = resultStartLookAt.y + (lookAt.y - resultStartLookAt.y) * ease;
    lookAt.z = resultStartLookAt.z + (lookAt.z - resultStartLookAt.z) * ease;

    XMFLOAT3 up;
    up.x = resultStartUp.x + (0.0f - resultStartUp.x) * ease;
    up.y = resultStartUp.y + (1.0f - resultStartUp.y) * ease;
    up.z = resultStartUp.z + (0.0f - resultStartUp.z) * ease;

    camera.SetPose(eye, lookAt, up);
    }

    // 文字はカメラが寄り始めてから浮かび上がらせる
    resultTextAlpha = (std::min)(1.0f, resultTimer / resultTextFadeIn);

    bool enterHeld = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    if (enterHeld && !prevEnterState)
    {
        RequestSceneChange(SceneID::Title); // 新しいGameSceneが作られ、タイトルから始まる
    }
    prevEnterState = enterHeld;
}

// 自機と生存中の敵をまとめて画面に収めるための、注視点と距離を求める。
// 敵は巡回で動き続けるので、値が跳ねないよう毎フレーム補間する。
void GameScene::UpdateTitleFraming(float dt)
{
    XMFLOAT3 planePos = plane.GetPosition();
    XMVECTOR planePosV = XMLoadFloat3(&planePos);

    // --- 自機と敵の重心 ---
    XMVECTOR sum = planePosV;
    int count = 1;
    for (const auto& e : enemies)
    {
        if (e.isDestroyed) continue;
        XMFLOAT3 p = e.position;
        sum += XMLoadFloat3(&p);
        ++count;
    }
    XMVECTOR centerV = XMVectorScale(sum, 1.0f / (float)count);

    XMFLOAT3 center;
    XMStoreFloat3(&center, centerV);

    // --- 重心から最も遠い機体までの距離＝収めるべき広がり ---
    float spread = XMVectorGetX(XMVector3Length(planePosV - centerV));
    for (const auto& e : enemies)
    {
        if (e.isDestroyed) continue;
        XMFLOAT3 p = e.position;
        float d = XMVectorGetX(XMVector3Length(XMLoadFloat3(&p) - centerV));
        if (d > spread) spread = d;
    }

    // 画角45度に全機が収まるよう余裕を持たせた距離
    float desiredRadius = spread * 2.4f + 6.0f;
    desiredRadius = (std::max)(titleMinRadius, (std::min)(titleMaxRadius, desiredRadius));

    if (!titleFramingInitialized)
    {
        titleCenter = center;
        titleRadius = desiredRadius;
        titleFramingInitialized = true;
        return;
    }

    float t = 1.0f - expf(-titleFramingSmooth * dt);
    titleCenter.x += (center.x - titleCenter.x) * t;
    titleCenter.y += (center.y - titleCenter.y) * t;
    titleCenter.z += (center.z - titleCenter.z) * t;
    titleRadius += (desiredRadius - titleRadius) * t;
}

void GameScene::GetTitleCameraPose(XMFLOAT3& outEye, XMFLOAT3& outLookAt) const
{
    // 重心の斜め上に置いて見下ろす。titleHeightRatioを上げるほど真上からの絵になる
    float angle = titleBaseAngle + titleOrbitAngle;
    outEye.x = titleCenter.x + sinf(angle) * titleRadius;
    outEye.y = titleCenter.y + titleRadius * titleHeightRatio;
    outEye.z = titleCenter.z + cosf(angle) * titleRadius;
    outLookAt = titleCenter;
}

void GameScene::UpdateTitle(float dt)
{
    titleElapsed += dt;
    titleOrbitAngle += titleOrbitSpeed * dt;

    // 敵はUpdateAIではなくUpdateを呼ぶ。巡回だけさせ、索敵も射撃もさせない
    for (auto& e : enemies)
        e.Update(dt);

    // 自機も旋回しながら飛ばす。Updateではなく専用の自動操縦を使うことで、
    // タイトル中にキー入力が効いてしまうのを防いでいる。
    plane.UpdateAutoPilot(dt);

    exhaust.Update(dt, 0.0f);

    // フレーミングは移動後の位置で計算する
    UpdateTitleFraming(dt);

    XMFLOAT3 eye, lookAt;
    GetTitleCameraPose(eye, lookAt);
    camera.SetPose(eye, lookAt);

    bool enterHeld = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    if (enterHeld && !prevEnterState)
    {
        // 開始演出へ。カメラは待ち位置へカットで切り替える
        EnterStartIntro(eye);
    }
    prevEnterState = enterHeld;
}

// 開始演出の準備。自機の進路の先にカメラの待ち位置を決める。
// 自機はワープさせず、今の位置からそのまま走らせる
void GameScene::EnterStartIntro(const XMFLOAT3& titleEye)
{
    const StartIntroParams& p = startIntroParams;
    StartIntroState& s = startIntro;
    s = {};

    // 進路の水平方向。EnterResult(Clear)と同じ求め方。
    // タイトルの旋回中は見た目の姿勢が約6度遅れているので、GetRotationから取ると
    // 直進に入ってから曲がり切るぶん通過位置が横へずれる。曲がり切った後の向きを使う
    const XMFLOAT3 fwd = plane.GetFlyOffHeading();
    float hx = fwd.x, hz = fwd.z;
    const float hl = sqrtf(hx * hx + hz * hz);
    if (hl > 1e-4f) { hx /= hl; hz /= hl; } else { hx = 0.0f; hz = 1.0f; }

    // 横はタイトルカメラがいた側を選ぶ。カットしても左右の向きが入れ替わらない
    const XMFLOAT3 pp = plane.GetPosition();
    float rx = hz, rz = -hx;
    if ((titleEye.x - pp.x) * rx + (titleEye.z - pp.z) * rz < 0.0f) { rx = -rx; rz = -rz; }

    s.dir = { hx, 0.0f, hz };
    s.eye = { pp.x + hx * p.aheadDistance + rx * p.sideDistance,
              (std::max)(pp.y + p.eyeHeight, seaLevel + 3.0f),
              pp.z + hz * p.aheadDistance + rz * p.sideDistance };
    s.step = StartIntroState::Step::Rush;
    s.speed = p.rushSpeed;
    // 戻し始める地点(カメラを通り過ぎてsettleAfter先)でちょうどidleSpeedになる減速度を決める。
    // すれ違う瞬間はまだ速いので、通過の勢いが残る
    const float remain = (std::max)(1.0f, p.aheadDistance + p.settleAfter);
    s.decel = (std::max)(0.0f,
        (p.rushSpeed * p.rushSpeed - plane.idleSpeed * plane.idleSpeed) / (2.0f * remain));

    // 待ち位置へカットで切り替える。回り込む動きは入れない
    camera.SetPose(s.eye, pp);

    phase = Phase::Transition;
}

// 開始演出。Rush → Settle の順に進み、最後にPlayingへ渡す
void GameScene::UpdateTransition(float dt)
{
    const StartIntroParams& p = startIntroParams;
    StartIntroState& s = startIntro;

    titleElapsed += dt;
    s.timer += dt;
    s.totalTimer += dt;

    // 敵は巡回だけ。撃ってこない
    for (auto& e : enemies)
        e.Update(dt);

    // 演出中にもう一度Enterを押したら、収まりの段階まで飛ばす。
    // タイトルでの押しっぱなしはprevEnterStateが真のままなので反応しない
    const bool enterHeld = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    const bool skip = enterHeld && !prevEnterState;
    prevEnterState = enterHeld;

    // ---- 自機：クリアの飛び立ちと同じ直進。旋回をやめ、姿勢を水平へ戻す ----
    s.speed = (std::max)(plane.idleSpeed, s.speed - s.decel * dt);
    plane.UpdateFlyOff(dt, s.speed);

    // 噴射炎は走り込みの勢いに合わせる。減速するにつれて縮む
    float throttle = 0.0f;
    if (s.step == StartIntroState::Step::Rush && p.rushSpeed > plane.idleSpeed)
        throttle = (s.speed - plane.idleSpeed) / (p.rushSpeed - plane.idleSpeed);
    exhaust.Update(dt, throttle);

    const XMFLOAT3 pp = plane.GetPosition();
    auto lerp3 = [](const XMFLOAT3& a, const XMFLOAT3& b, float t)
    {
        return XMFLOAT3{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
    };
    auto smooth = [](float t) { return t * t * (3.0f - 2.0f * t); };

    XMFLOAT3 eye, lookAt;

    switch (s.step)
    {
    case StartIntroState::Step::Rush:
    {
        // すれ違いカメラ(フライバイ)。位置は待ち位置に固定し、注視点は常に機体へ向ける。
        // 遅らせて追うと、すれ違う瞬間の速い首振りに追いつけず見切れるため
        eye = s.eye;
        lookAt = pp;
        camera.SetPose(eye, lookAt);
        // カットした直後にタイトル文字を消す
        titleTextAlpha = 1.0f - (std::min)(1.0f, s.timer / p.textFadeTime);
        break;
    }
    case StartIntroState::Step::Settle:
    {
        // 機体が通り過ぎた後なので、カメラはもう機体の後ろ側にいる。そこから追従カメラへ寄せる。
        // 移動先は止まった機体用の定位置ではなく、裏で動かしている実際の追従カメラ。
        // 定位置へ寄せると、Playing開始後に速度ぶんの距離の遅れで後ろへずれ直してしまう
        const float u = (std::min)(1.0f, s.timer / p.settleTime);
        const float ease = smooth(u);

        // 追従カメラを1フレーム進める。追従の状態はCameraの中でSetPoseと分けてあるので、退避は要らない
        camera.FollowTarget(pp, plane.GetAimDirection(), dt, false);

        eye = lerp3(s.settleEye, camera.GetFollowEye(), ease);
        // 注視点は機体そのものから追従カメラの注視点(レティクル)へ。どちらも機体と一緒に動くので、自機が画面から外れない
        lookAt = lerp3(pp, camera.GetFollowLookAt(), ease);
        const XMFLOAT3 up = lerp3(XMFLOAT3{ 0.0f, 1.0f, 0.0f }, camera.GetFollowUp(), ease);

        camera.SetPose(eye, lookAt, up);
        titleTextAlpha = 0.0f;

        if (u >= 1.0f)
        {
            // Enterを押しっぱなしでもゲーム側が誤反応しないよう、状態を引き継ぐ
            prevEnterState = enterHeld;
            // 前のプレイで危険空域にいたまま終わっても、赤が残った状態で始まらないように
            ceilingTimer = 0.0f;
            ceilingDanger = 0.0f;
            damageFlash = 0.0f;
            ResetDodge();
            // 画面のカメラは追従カメラと同じ姿勢になっているので、リセットせずにそのまま引き継ぐ。
            // ResetFollowを呼ぶと、速度ぶんの距離の遅れを捨てた定位置へ飛んでしまう
            phase = Phase::Playing;
        }
        return;
    }
    }

    // ---- 収まりの段階へ ----
    // 自機がカメラを通り過ぎてsettleAfterだけ離れたとき、スキップされたとき、時間切れのとき。
    // alongは正ならカメラの手前、負なら通り過ぎた後
    const float along = (s.eye.x - pp.x) * s.dir.x + (s.eye.z - pp.z) * s.dir.z;
    const bool passed = (s.step == StartIntroState::Step::Rush) && along <= -p.settleAfter;
    if (passed || skip || s.totalTimer >= p.maxTime)
    {
        s.step = StartIntroState::Step::Settle;
        s.timer = 0.0f;
        s.settleEye = eye;      // 今フレームの位置から寄せ始めるので視点が飛ばない

        // 追従カメラを、自機が今の速さで直進してきた後の落ち着いた状態にしておく。
        // 釣り合いの状態は式で求まるので、過去の飛行を回して作る必要はない。
        // 減速中なので実際の距離はここから少しずつ縮むが、それは追従がそのまま吸収する
        camera.SnapToSteadyState(pp, plane.GetAimDirection(), s.speed);
        // 下準備で上書きした画面の姿勢を、今フレームの姿勢へ戻す
        camera.SetPose(eye, lookAt);
        titleTextAlpha = 0.0f;
    }
}

// GetAsyncKeyStateは押している間ずっと真を返すため、そのまま使うと
// 1フレームごとに武器が切り替わってしまう。押した瞬間だけを取り出す。
// 呼ばれたときにしか記録を更新しないので、毎フレーム必ず通すこと。
bool GameScene::KeyPressed(int vk)
{
    bool now = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool pressed = now && !prevKey[vk];
    prevKey[vk] = now;
    return pressed;
}

// 数字キーで武器を選ぶ。同じ武器を選び直しても何も起きない。
// 左クリックのエッジもここで取る。毎フレーム必ず通る場所に置かないと、
// 押しっぱなしのままゲームに入ったときに「押した瞬間」と誤認する。
void GameScene::UpdateWeaponInput()
{
    if (KeyPressed('1'))
    {
        currentWeapon = WeaponType::Gun;

        // 確定済みロックは維持し、溜まりかけのものだけ捨てる。
        // 機銃で削ってからミサイルへ戻す、という流れを壊さないため
        missiles.AbortAcquiring();
    }
    if (KeyPressed('2')) currentWeapon = WeaponType::Missile;

    triggerPressed = KeyPressed(VK_LBUTTON);

    // 調整モードの切り替え。タイトル・リザルトではEnterが別の意味を持つのでプレイ中だけ
    if (KeyPressed(VK_RETURN) && phase == Phase::Playing)
    {
        // 入力は相対移動量で、調整モード中の分はOnMouseDeltaで捨てているので、戻っても機首は飛ばない
        adjustMode = !adjustMode;
    }
}

namespace
{
    // 速度の向き。止まっている物は前(+Z)を向いていることにする
    XMFLOAT3 DirectionOf(const XMFLOAT3& velocity)
    {
        XMVECTOR v = XMLoadFloat3(&velocity);
        if (XMVectorGetX(XMVector3LengthSq(v)) < 1e-8f) return { 0.0f, 0.0f, 1.0f };
        XMFLOAT3 dir;
        XMStoreFloat3(&dir, XMVector3Normalize(v));
        return dir;
    }

    // 線分p0→p1が海面を下へ横切ったか。横切ったら海面上の割合をoutTに入れる。
    // p0の時点で既に海面下なら、始点で着水したものとして扱う
    bool CrossesSea(const XMFLOAT3& p0, const XMFLOAT3& p1, float seaY, float& outT)
    {
        if (p1.y > seaY) return false;
        outT = (p0.y > seaY) ? (p0.y - seaY) / (p0.y - p1.y) : 0.0f;
        return true;
    }
}

// 1本の線分(弾やミサイルの1フレームの移動)について、最初に通った敵を探す。
// vectorの順番ではなく線分上で手前の敵に当てるので、2機が重なって見えても奥の敵には当たらない
int GameScene::FindFirstEnemyHit(const XMFLOAT3& p0, const XMFLOAT3& p1, float radius, float& outT) const
{
    int hitIndex = -1;
    float nearestT = 2.0f;
    for (int i = 0; i < (int)enemies.size(); i++)
    {
        float t = 0.0f;
        if (enemies[i].IntersectSegment(p0, p1, radius, t) && t < nearestT)
        {
            nearestT = t;
            hitIndex = i;
        }
    }
    if (hitIndex >= 0) outT = nearestT;
    return hitIndex;
}

void GameScene::ResolveCollisions()
{
    const float bulletRadius = 0.1f;
    const auto& bullets = weapon.GetBullets();

    // ---- 自機弾：海面 → 敵 の順に調べる ----
    // 当たった弾はその場で消すので、消したときは添字を進めない
    for (size_t bi = 0; bi < bullets.size(); )
    {
        const Bullet& b = bullets[bi];
        float t = 0.0f;

        if (CrossesSea(b.prevPosition, b.position, seaLevel, t))
        {
            HitEvent ev{ HitEvent::Kind::BulletHitSea };
            ev.pos = LerpPoint(b.prevPosition, b.position, t);
            ev.dir = DirectionOf(b.velocity);
            hitEvents.push_back(ev);
            weapon.RemoveBulletAt(bi);
            continue;
        }

        int ei = FindFirstEnemyHit(b.prevPosition, b.position, bulletRadius, t);
        if (ei >= 0)
        {
            HitEvent ev{ HitEvent::Kind::BulletHitEnemy };
            ev.pos = LerpPoint(b.prevPosition, b.position, t);
            ev.dir = DirectionOf(b.velocity);
            ev.vel = enemies[ei].velocity;
            ev.enemyIndex = ei;
            hitEvents.push_back(ev);

            enemies[ei].TakeDamage(b.damage);
            weapon.RemoveBulletAt(bi);
            continue;
        }

        ++bi;
    }

    // ---- ミサイル：海面 → 敵 ----
    // 外れたミサイルは寿命まで直進して海の下へ潜ってしまう。
    // 海は深度を書かないので潜ったまま透けて見えるため、海面で消す。
    // 敵との判定は近接信管ぶん箱を膨らませる
    for (size_t mi = 0; mi < missiles.GetMissiles().size(); )
    {
        const Missile& m = missiles.GetMissiles()[mi];
        float t = 0.0f;

        if (CrossesSea(m.prevPosition, m.position, seaLevel, t))
        {
            HitEvent ev{ HitEvent::Kind::MissileHitSea };
            ev.pos = LerpPoint(m.prevPosition, m.position, t);
            ev.dir = DirectionOf(m.velocity);
            hitEvents.push_back(ev);
            missiles.RemoveMissileAt(mi);
            continue;
        }

        int ei = FindFirstEnemyHit(m.prevPosition, m.position, missiles.proximityFuse, t);
        if (ei >= 0)
        {
            HitEvent ev{ HitEvent::Kind::MissileHitEnemy };
            ev.pos = LerpPoint(m.prevPosition, m.position, t);
            ev.dir = DirectionOf(m.velocity);
            ev.vel = enemies[ei].velocity;
            ev.enemyIndex = ei;
            hitEvents.push_back(ev);

            enemies[ei].TakeDamage(m.damage);
            missiles.RemoveMissileAt(mi);
            continue;
        }

        ++mi;
    }

    // ---- 敵弾 vs 自機(球) ----
    const XMFLOAT3 planePos = plane.GetPosition();
    for (int ei = 0; ei < (int)enemies.size(); ei++)
    {
        auto& enemyBullets = enemies[ei].bullets;
        for (size_t i = 0; i < enemyBullets.size(); )
        {
            const Bullet& b = enemyBullets[i];
            float t = 0.0f;
            if (SegmentVsSphere(b.prevPosition, b.position, planePos, plane.hitRadius, t))
            {
                HitEvent ev{ HitEvent::Kind::PlayerHit };
                ev.pos = LerpPoint(b.prevPosition, b.position, t);
                ev.dir = DirectionOf(b.velocity);
                ev.vel = plane.GetVelocity();
                ev.enemyIndex = ei;   // 撃ってきた敵
                hitEvents.push_back(ev);

                plane.TakeDamage(b.damage);
                enemyBullets.erase(enemyBullets.begin() + i);
                continue;
            }
            ++i;
        }
    }

    // ---- 敵ミサイル：海面 → 自機(近接信管) ----
    for (int ei = 0; ei < (int)enemies.size(); ei++)
    {
        auto& enemyMissiles = enemies[ei].missiles;
        for (size_t i = 0; i < enemyMissiles.size(); )
        {
            Missile& m = enemyMissiles[i];
            float t = 0.0f;

            if (CrossesSea(m.prevPosition, m.position, seaLevel, t))
            {
                HitEvent ev{ HitEvent::Kind::EnemyMissileHitSea };
                ev.pos = LerpPoint(m.prevPosition, m.position, t);
                ev.dir = DirectionOf(m.velocity);
                hitEvents.push_back(ev);
                enemyMissiles.erase(enemyMissiles.begin() + i);
                continue;
            }

            if (m.evaded) { ++i; continue; }   // 通過済み。起爆しない

            if (SegmentVsSphere(m.prevPosition, m.position, planePos,
                                plane.hitRadius + enemies[ei].missileProximityFuse, t))
            {
                if (plane.IsRolling())
                {
                    // ロール中に起爆距離へ入った: 回避。追尾を切り、短い寿命で消す
                    m.evaded = true;
                    m.lifeTime = (std::max)(m.lifeTime, enemies[ei].missileLifeTime - 2.0f);
                    HitEvent ev{ HitEvent::Kind::EnemyMissileEvaded };
                    ev.pos = LerpPoint(m.prevPosition, m.position, t);
                    ev.dir = DirectionOf(m.velocity);
                    ev.enemyIndex = ei;
                    hitEvents.push_back(ev);
                    ++i;
                    continue;
                }

                HitEvent ev{ HitEvent::Kind::EnemyMissileHitPlayer };
                ev.pos = LerpPoint(m.prevPosition, m.position, t);
                ev.dir = DirectionOf(m.velocity);
                ev.vel = plane.GetVelocity();
                ev.enemyIndex = ei;   // 撃ってきた敵
                hitEvents.push_back(ev);

                plane.TakeDamage(m.damage);
                enemyMissiles.erase(enemyMissiles.begin() + i);
                continue;
            }

            ++i;
        }
    }
}

// 撃墜された瞬間を拾う。TakeDamageの戻り値ではなく状態の変化で見るので、
// 弾・ミサイル・デバッグUIのチェックボックスのどれで撃墜されても1回だけ記録される
void GameScene::DetectEnemyKills()
{
    for (int i = 0; i < (int)enemies.size(); i++)
    {
        Enemy& e = enemies[i];
        if (!e.isDestroyed)
        {
            // デバッグUIで復活させたときに、次の撃墜でまた爆発させるため
            e.explosionSpawned = false;
            continue;
        }
        if (e.explosionSpawned) continue;

        HitEvent ev{ HitEvent::Kind::EnemyKilled };
        ev.pos = e.position;
        ev.dir = DirectionOf(e.velocity);
        ev.vel = e.velocity;
        ev.enemyIndex = i;
        hitEvents.push_back(ev);

        e.explosionSpawned = true;
    }
}

// 自機のHPが0になった瞬間を拾う。Playing中にしか呼ばず、HPが0になったフレームで
// FallingかResultへ移るので、敵と違ってフラグを持たなくても1回だけ記録される
void GameScene::DetectPlayerKill()
{
    if (!plane.IsDead()) return;

    HitEvent ev{ HitEvent::Kind::PlayerKilled };
    ev.pos = plane.GetPosition();
    ev.vel = plane.GetVelocity();
    ev.dir = DirectionOf(ev.vel);

    // 生きたまま海に突っ込んだフレームでは機体が海面下にいるので、爆発が潜らないよう持ち上げる
    if (ev.pos.y < seaLevel + seaExplosionLift)
    {
        ev.pos.y = seaLevel + seaExplosionLift;
        ev.vel.y = (std::max)(ev.vel.y, 0.0f);
    }
    hitEvents.push_back(ev);
}

// 自機のこのフレームの移動(prevPlanePos→現在位置)が海面に届いたか。
// 機体の中心ではなく下面が触れた時点にするため、海面を機体の半径ぶん持ち上げて判定する。
// 生きたまま突っ込んだ場合もここでHPを0にし、撃墜と同じ死亡経路に乗せる
bool GameScene::CheckPlaneHitSea()
{
    if (firstPlaneUpdate) return false;

    const XMFLOAT3 cur = plane.GetPosition();
    float t = 0.0f;
    if (!CrossesSea(prevPlanePos, cur, seaLevel + plane.hitRadius, t)) return false;

    HitEvent ev{ HitEvent::Kind::PlayerHitSea };
    ev.pos = LerpPoint(prevPlanePos, cur, t);
    ev.pos.y = seaLevel;
    ev.vel = plane.GetVelocity();
    ev.dir = DirectionOf(ev.vel);
    hitEvents.push_back(ev);

    if (!plane.IsDead()) plane.TakeDamage(plane.GetHP());
    return true;
}

// 自機のこのフレームの移動(prevPlanePos→現在位置)が岩に当たったか。
// 海面と同じく、生きたままぶつかった場合もここでHPを0にし、撃墜と同じ死亡経路に乗せる
bool GameScene::CheckPlaneHitRock()
{
    if (firstPlaneUpdate) return false;

    const XMFLOAT3 cur = plane.GetPosition();
    float t = 0.0f;
    if (!rocks.IntersectSegment(prevPlanePos, cur, plane.hitRadius, t)) return false;

    HitEvent ev{ HitEvent::Kind::PlayerHitRock };
    ev.pos = LerpPoint(prevPlanePos, cur, t);
    ev.vel = plane.GetVelocity();
    ev.dir = DirectionOf(ev.vel);
    hitEvents.push_back(ev);

    if (!plane.IsDead()) plane.TakeDamage(plane.GetHP());
    return true;
}

// 上限高度より上の危険空域にいる間、深さに応じた間隔でHPを1ずつ削る。
// HPが0になった場合は通常の死亡経路(DetectPlayerKill→Falling)にそのまま流す
void GameScene::UpdateCeilingDamage(float dt)
{
    const float over = plane.GetPosition().y - plane.maxAltitude;
    const float ramp = (std::max)(ceilingRampHeight, 0.001f);
    const float depth = (std::min)((std::max)(over / ramp, 0.0f), 1.0f);

    // 赤の濃さは急に切り替えず追従させる。境界を越えた瞬間から少し赤くして気づかせる
    const float target = (over > 0.0f) ? 0.35f + 0.65f * depth : 0.0f;
    ceilingDanger += (target - ceilingDanger) * (1.0f - expf(-6.0f * dt));

    if (over <= 0.0f)
    {
        ceilingTimer = 0.0f;   // 出たら間隔はやり直し。出入りを繰り返しても即ダメージにはしない
        return;
    }

    const float interval = ceilingIntervalSlow + (ceilingIntervalFast - ceilingIntervalSlow) * depth;
    ceilingTimer += dt;
    if (ceilingTimer >= interval && !plane.IsDead())
    {
        ceilingTimer -= interval;
        plane.TakeDamage(1);

        HitEvent ev{ HitEvent::Kind::PlayerCeilingDamage };
        ev.pos = plane.GetPosition();
        ev.vel = plane.GetVelocity();
        ev.dir = DirectionOf(ev.vel);
        hitEvents.push_back(ev);
    }
}

// 今フレームの出来事に見た目を付ける
void GameScene::HandleHitEvents()
{
    for (const HitEvent& ev : hitEvents)
    {
        switch (ev.kind)
        {
        case HitEvent::Kind::BulletHitSea:  SpawnSplash(ev.pos, 1.0f);               break;
        case HitEvent::Kind::MissileHitSea: SpawnSplash(ev.pos, splashMissileScale); break;
        case HitEvent::Kind::BulletHitEnemy:
            effects.SpawnImpact(ev.pos, ev.dir, ev.vel, 1.0f, false);
            break;
        case HitEvent::Kind::MissileHitEnemy:
            effects.SpawnImpact(ev.pos, ev.dir, ev.vel, effects.missileImpactScale, true);
            break;
        case HitEvent::Kind::EnemyKilled:
            effects.SpawnExplosion(ev.pos, ev.vel, 1.0f);
            // 最後の1機になったときのキルカメラ用に、落ちた機体を覚えておく。
            // 全滅かどうかは後で見るので、撃墜のたびに上書きしてよい
            killCam.pos = killCam.prevPos = ev.pos;
            killCam.vel = ev.vel;
            if (ev.enemyIndex >= 0 && ev.enemyIndex < (int)enemies.size())
                XMStoreFloat4(&killCam.rot, enemies[ev.enemyIndex].rotation);
            break;
        case HitEvent::Kind::PlayerKilled:
            effects.SpawnExplosion(ev.pos, ev.vel, effects.playerExplosionScale);
            camera.AddShake(shakeOnPlayerKilled);
            break;
        case HitEvent::Kind::PlayerHitSea:
        {
            SpawnSplash(ev.pos, splashCrashScale);
            camera.AddShake(shakeOnPlayerHitSea);
            waveSim.AddImpulse(ev.pos.x, ev.pos.z, waveRippleRadius * 1.5f, waveRippleStrength * 2.0f);

            // 爆発は海面より少し上で起こし、落下の勢い(下向きの速度)は引き継がない。
            // そのままだと火の玉が海の中へ飛び込み、深度を書かない海越しに透けて見える
            XMFLOAT3 pos = ev.pos;
            pos.y = seaLevel + seaExplosionLift;
            XMFLOAT3 vel = ev.vel;
            vel.y = (std::max)(vel.y, 0.0f);
            effects.SpawnExplosion(pos, vel, effects.crashExplosionScale);
            break;
        }
        case HitEvent::Kind::PlayerHitRock:
        {
            // 岩に当たった点で爆発させる。機体は岩で止まるので、勢いは引き継がない
            camera.AddShake(shakeOnPlayerHitRock);
            effects.SpawnExplosion(ev.pos, { 0.0f, 0.0f, 0.0f }, effects.crashExplosionScale);
            break;
        }
        case HitEvent::Kind::EnemyMissileEvaded:
            dodge.successTimer = dodgeParams.successTextTime;
            break;
        case HitEvent::Kind::EnemyMissileHitSea: SpawnSplash(ev.pos, splashMissileScale); break;
        case HitEvent::Kind::EnemyMissileHitPlayer:
            effects.SpawnImpact(ev.pos, ev.dir, ev.vel, effects.missileImpactScale, true);
            camera.AddShake(shakeOnPlayerHit);
            break;
        case HitEvent::Kind::PlayerHit:
            // 1フレームに複数発当たっても、上限(shakeMax)があるので揺れすぎない
            camera.AddShake(shakeOnPlayerHit);
            break;
        case HitEvent::Kind::PlayerCeilingDamage:
            camera.AddShake(shakeOnCeilingDamage);
            damageFlash = 1.0f;
            break;
        default:
            break;
        }
    }
}

// 敵ミサイルのうち、最も早く起爆距離に入るものの着弾までの時間(世界時間)。無ければ巨大値
float GameScene::FindMissileThreat(XMFLOAT3& outPos) const
{
    const XMFLOAT3 planePos = plane.GetPosition();
    const XMFLOAT3 planeVel = plane.GetVelocity();
    float best = 1.0e9f;

    for (const Enemy& e : enemies)
    {
        for (const Missile& m : e.missiles)
        {
            if (!m.targetsPlayer || m.evaded) continue;

            const XMVECTOR rel = XMLoadFloat3(&m.position) - XMLoadFloat3(&planePos);
            const float dist = XMVectorGetX(XMVector3Length(rel));
            if (dist < 0.001f) { outPos = m.position; return 0.0f; }

            // 近づく速さ。離れていく(または横切る)ミサイルは脅威にしない
            const XMVECTOR relVel = XMLoadFloat3(&m.velocity) - XMLoadFloat3(&planeVel);
            const float closing = -XMVectorGetX(XMVector3Dot(relVel, rel / dist));
            if (closing <= 1.0f) continue;

            const float tti = (std::max)(0.0f, dist - (plane.hitRadius + e.missileProximityFuse)) / closing;
            if (tti < best)
            {
                best = tti;
                outPos = m.position;
            }
        }
    }
    return best;
}

// dtは実時間。警報・スローの状態を決め、世界の速さ(dodge.scale)を滑らかに動かす
void GameScene::UpdateDodge(float dt)
{
    const DodgeParams& p = dodgeParams;
    XMFLOAT3 threatPos = { 0.0f, 0.0f, 0.0f };
    const float tti = FindMissileThreat(threatPos);

    const DodgePhase prev = dodge.phase;
    DodgePhase next;
    // Slowを抜けるときだけ余裕を持たせ、境界で入り直しを繰り返さない
    if (tti <= p.slowTime || (prev == DodgePhase::Slow && tti <= p.slowTime * 1.5f)) next = DodgePhase::Slow;
    else if (tti <= p.alertTime)                                                      next = DodgePhase::Alert;
    else                                                                              next = DodgePhase::Idle;

    // スローに入る時点でクールダウンが残っていたら、回避の機会を奪わないよう回復させる
    if (next == DodgePhase::Slow && prev != DodgePhase::Slow && !plane.IsRolling())
        plane.ResetRollCooldown();

    dodge.phase = next;
    dodge.tti = tti;
    dodge.threatPos[0] = threatPos.x;
    dodge.threatPos[1] = threatPos.y;
    dodge.threatPos[2] = threatPos.z;

    const float target = (next == DodgePhase::Slow) ? p.slowScale : 1.0f;
    const float duration = (target < dodge.scale) ? p.slowIn : p.slowOut;
    const float rate = (1.0f - p.slowScale) / (std::max)(duration, 0.01f);
    dodge.scale = MoveToward(dodge.scale, target, rate * dt);

    dodge.successTimer = (std::max)(0.0f, dodge.successTimer - dt);
}

void GameScene::ResetDodge()
{
    dodge = DodgeState{};
}

// ミサイルの尾部(ノズル)がこのフレームに動いた線分に沿って煙を出す
void GameScene::EmitMissileTrails()
{
    const float tailOffset = missileLength * 0.5f;   // 位置はモデルの中心なので、全長の半分だけ後ろへずらす
    auto emit = [&](const Missile& m)
    {
        XMFLOAT3 dir;
        XMStoreFloat3(&dir, XMVector3Normalize(XMLoadFloat3(&m.velocity)));
        const XMFLOAT3 from = { m.prevPosition.x - dir.x * tailOffset,
                                m.prevPosition.y - dir.y * tailOffset,
                                m.prevPosition.z - dir.z * tailOffset };
        const XMFLOAT3 to = { m.position.x - dir.x * tailOffset,
                              m.position.y - dir.y * tailOffset,
                              m.position.z - dir.z * tailOffset };
        effects.EmitMissileTrail(from, to, m.velocity);
    };
    for (const Missile& m : missiles.GetMissiles()) emit(m);
    for (const Enemy& e : enemies)
        for (const Missile& m : e.missiles) emit(m);
}

void GameScene::DrawEffectDebugUI()
{
    ImGui::Text(u8"粒の数: %d / %d", effects.GetParticleCount(), effects.maxParticles);

    auto& im = effects.impact;
    ImGui::SeparatorText(u8"ヒット");
    ImGui::DragInt(u8"火花の数##impact", &im.sparkCount, 0.2f, 0, 100);
    ImGui::DragFloat(u8"火花の速さ##impact", &im.sparkSpeed, 0.2f, 0.0f, 100.0f);
    ImGui::DragFloat(u8"火花の寿命##impact", &im.sparkLife, 0.01f, 0.01f, 3.0f);
    ImGui::DragFloat(u8"火花の太さ##impact", &im.sparkSize, 0.005f, 0.0f, 1.0f);
    ImGui::DragFloat(u8"火花の引き伸ばし##impact", &im.sparkStretch, 0.001f, 0.0f, 0.5f, "%.3f");
    ImGui::DragFloat(u8"閃光の大きさ##impact", &im.flashSize, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"閃光の寿命##impact", &im.flashLife, 0.005f, 0.01f, 1.0f);
    ImGui::DragFloat(u8"煙の大きさ##impact", &im.smokeSize, 0.02f, 0.0f, 10.0f);
    ImGui::DragFloat(u8"煙の寿命##impact", &im.smokeLife, 0.02f, 0.0f, 5.0f);
    ImGui::DragFloat(u8"敵の速度の引き継ぎ##impact", &im.inherit, 0.01f, 0.0f, 1.0f);
    ImGui::DragFloat(u8"ミサイル命中の倍率", &effects.missileImpactScale, 0.05f, 0.1f, 10.0f);

    auto& ex = effects.explosion;
    ImGui::SeparatorText(u8"撃墜の爆発");
    ImGui::DragFloat(u8"閃光の大きさ##ex", &ex.flashSize, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"閃光の寿命##ex", &ex.flashLife, 0.005f, 0.01f, 1.0f);
    ImGui::DragInt(u8"火の玉の数", &ex.fireCount, 0.2f, 0, 100);
    ImGui::DragFloat(u8"火の玉の大きさ", &ex.fireSize, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"火の玉の膨らみ", &ex.fireGrow, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"火の玉の寿命", &ex.fireLife, 0.01f, 0.05f, 5.0f);
    ImGui::DragFloat(u8"火の玉の速さ", &ex.fireSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragInt(u8"黒煙の数", &ex.smokeCount, 0.2f, 0, 100);
    ImGui::DragFloat(u8"黒煙の大きさ", &ex.smokeSize, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"黒煙の膨らみ", &ex.smokeGrow, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"黒煙の寿命", &ex.smokeLife, 0.02f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"黒煙の速さ", &ex.smokeSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"黒煙の遅れ", &ex.smokeDelay, 0.01f, 0.0f, 2.0f);
    ImGui::DragInt(u8"火花の数##ex", &ex.sparkCount, 0.2f, 0, 200);
    ImGui::DragFloat(u8"火花の速さ##ex", &ex.sparkSpeed, 0.2f, 0.0f, 100.0f);
    ImGui::DragFloat(u8"火花の寿命##ex", &ex.sparkLife, 0.01f, 0.05f, 5.0f);
    ImGui::DragFloat(u8"敵の速度の引き継ぎ##ex", &ex.inherit, 0.01f, 0.0f, 1.0f);

    auto& tr = effects.trail;
    ImGui::SeparatorText(u8"ミサイルの煙");
    ImGui::DragFloat(u8"間隔", &tr.spacing, 0.01f, 0.05f, 5.0f);
    ImGui::SetItemTooltip(u8"煙を置く間隔(ワールド長)。小さいほど濃く、粒が増える");
    ImGui::DragFloat(u8"大きさ##trail", &tr.size, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat(u8"膨らみ##trail", &tr.grow, 0.05f, 0.1f, 20.0f);
    ImGui::DragFloat(u8"寿命##trail", &tr.life, 0.02f, 0.05f, 10.0f);
    ImGui::DragFloat(u8"濃さ##trail", &tr.alpha, 0.01f, 0.0f, 1.0f);
    ImGui::DragFloat(u8"広がり##trail", &tr.spread, 0.02f, 0.0f, 10.0f);
    ImGui::DragFloat(u8"噴射光の大きさ", &tr.glowSize, 0.01f, 0.0f, 5.0f);
    ImGui::ColorEdit3(u8"色##trail", &tr.color.x);

    auto& bn = effects.burn;
    ImGui::SeparatorText(u8"自機の撃墜・墜落");
    ImGui::DragFloat(u8"撃墜の爆発の倍率", &effects.playerExplosionScale, 0.05f, 0.1f, 10.0f);
    ImGui::SetItemTooltip(u8"空中でHPが0になった瞬間の爆発。このあと落下が続くので小さめ");
    ImGui::DragFloat(u8"墜落の爆発の倍率", &effects.crashExplosionScale, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"間隔##burn", &bn.spacing, 0.01f, 0.05f, 5.0f);
    ImGui::DragFloat(u8"黒煙の大きさ##burn", &bn.smokeSize, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat(u8"黒煙の膨らみ##burn", &bn.smokeGrow, 0.05f, 0.1f, 20.0f);
    ImGui::DragFloat(u8"黒煙の寿命##burn", &bn.smokeLife, 0.02f, 0.05f, 10.0f);
    ImGui::DragFloat(u8"黒煙の濃さ##burn", &bn.smokeAlpha, 0.01f, 0.0f, 1.0f);
    ImGui::DragFloat(u8"炎の大きさ##burn", &bn.fireSize, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat(u8"炎の寿命##burn", &bn.fireLife, 0.01f, 0.01f, 3.0f);

    // 自機の前方40に出す。当てなくても見た目を確かめられるようにする
    XMFLOAT3 pp = plane.GetPosition();
    XMFLOAT3 fwd;
    XMStoreFloat3(&fwd, XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), plane.GetRotation()));
    const XMFLOAT3 testPos = { pp.x + fwd.x * 40.0f, pp.y + fwd.y * 40.0f, pp.z + fwd.z * 40.0f };
    const XMFLOAT3 still = { 0.0f, 0.0f, 0.0f };

    ImGui::SeparatorText(u8"テスト");
    if (ImGui::Button(u8"ヒット"))     effects.SpawnImpact(testPos, fwd, still, 1.0f, false);
    ImGui::SameLine();
    if (ImGui::Button(u8"ミサイル命中")) effects.SpawnImpact(testPos, fwd, still, effects.missileImpactScale, true);
    ImGui::SameLine();
    if (ImGui::Button(u8"爆発"))       effects.SpawnExplosion(testPos, still, 1.0f);
    ImGui::SetItemTooltip(u8"自機の前方40に出す");
}

void GameScene::UpdatePlaying(float dt)
{
    // 世界側(自機・敵・弾・煙)はスロー時に遅くなる。カメラ・FOVは実時間のdtのまま
    const float wdt = dt * worldTimeScale;

    PROFILE_BEGIN(u8"自機・カメラ");
    plane.Update(wdt);
    // 右クリックを押している間だけ後方確認。調整モード中はマウスをUIに使うので無効
    const bool lookBack = !adjustMode && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    // カメラは照準の向きだけを見る。入力がマウスでもコントローラーでも同じように動く
    camera.FollowTarget(plane.GetPosition(), plane.GetAimDirection(), dt, plane.IsBoosting(), lookBack);
    // 巡航速度を0、ブースト速度を1として画角を決める。ImGuiで倍率1にしても0除算しないようガード
    const float boostSpeed = plane.baseSpeed * plane.boostMultiplier;
    const float speedRange = (std::max)(boostSpeed - plane.baseSpeed, 0.001f);
    camera.UpdateFov((plane.GetCurrentSpeed() - plane.baseSpeed) / speedRange, dt);
    PROFILE_END();

    // ミサイルは未実装なので、選択中は撃たない。
    // weapon.Update()自体は毎フレーム呼ぶので、切り替えても飛んでいる弾は進み続ける
    bool triggerHeld = !adjustMode && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool firing = triggerHeld && (currentWeapon == WeaponType::Gun);
    XMVECTOR forwardV = plane.GetAimDirection();

    XMFLOAT3 planePos = plane.GetPosition();
    XMVECTOR planePosV = XMLoadFloat3(&planePos);

    std::vector<XMFLOAT3> gunWorldPositions;
    for (int i = 0; i < 2; i++)
    {
        XMVECTOR localOffset = XMVectorSet(
            gunOffsets[i].x, gunOffsets[i].y, gunOffsets[i].z, 0.0f);
        XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
        XMVECTOR gunPosV = planePosV + worldOffset;

        XMFLOAT3 gunPos;
        XMStoreFloat3(&gunPos, gunPosV);
        gunWorldPositions.push_back(gunPos);
    }

    // 翼下のパイロンのワールド座標。
    // 発射位置と搭載表示で同じ値を使わないと、撃った瞬間に瞬間移動して見える
    std::vector<XMFLOAT3> missileWorldPositions;
    for (int i = 0; i < 2; i++)
    {
        XMVECTOR localOffset = XMVectorSet(
            missileOffsets[i].x, missileOffsets[i].y, missileOffsets[i].z, 0.0f);
        XMVECTOR pylonV = planePosV + XMVector3Rotate(localOffset, plane.GetRotation());

        XMFLOAT3 pylonPos;
        XMStoreFloat3(&pylonPos, pylonV);
        missileWorldPositions.push_back(pylonPos);
    }

    PROFILE_BEGIN(u8"武器");
    weapon.Update(wdt, firing, gunWorldPositions, forwardV, enemies);

    // 飛翔中のミサイルは、選択中かどうかに関わらず進める。
    // ここを分岐の中に入れると、武器を切り替えた瞬間に空中で静止する
    missiles.UpdateMissiles(wdt, enemies);

    // ロックが進むのはミサイルを選んでいる間だけ
    if (currentWeapon == WeaponType::Missile)
    {
        missiles.UpdateLockOn(wdt, planePos, forwardV, enemies);
        missiles.TryFire(triggerPressed, missileWorldPositions, forwardV);
    }
    PROFILE_END();

    XMFLOAT3 planeVel = { 0.0f, 0.0f, 0.0f };
    if (!firstPlaneUpdate && wdt > 0.0001f)
    {
        planeVel.x = (planePos.x - prevPlanePos.x) / wdt;
        planeVel.y = (planePos.y - prevPlanePos.y) / wdt;
        planeVel.z = (planePos.z - prevPlanePos.z) / wdt;
    }

    if (plane.IsBoosting())
    {
        // ★排気は「機首の逆」ではなく「実際に進んでいる方向の逆」へ出す。
        //   A/Dの横移動中に、排気が機体の真横へ吹き出してしまう問題への対策。
        XMVECTOR velV = XMLoadFloat3(&planeVel);
        float speed = XMVectorGetX(XMVector3Length(velV));

        XMVECTOR backwardVec;
        if (speed > 0.1f)
        {
            backwardVec = XMVectorNegate(XMVector3Normalize(velV));
        }
        else
        {
            // 静止に近いと速度から向きを決められないので、機首の逆を使う
            XMMATRIX rotMat = XMMatrixRotationQuaternion(plane.GetRotation());
            backwardVec = XMVectorNegate(
                XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat));
        }

        XMFLOAT3 backwardDir;
        XMStoreFloat3(&backwardDir, backwardVec);

        // 両翼の位置
        XMFLOAT3 currentWingPos[2];
        for (int i = 0; i < 2; i++)
        {
            XMVECTOR localOffset = XMVectorSet(
                wingVaporOffsets[i].x, wingVaporOffsets[i].y, wingVaporOffsets[i].z, 0.0f);
            XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
            XMStoreFloat3(&currentWingPos[i], planePosV + worldOffset);
        }

        // 初回は前フレーム位置が無いので、今の位置で埋めて補間を無効化する
        // エンジンの煙は廃止した(噴射炎はHDRの発光とブルームで見せる)。翼端の水蒸気だけ出す
        if (firstEngineUpdate)
        {
            for (int i = 0; i < 2; i++) prevWingPos[i] = currentWingPos[i];
            firstEngineUpdate = false;
        }

        for (int i = 0; i < 2; i++)
        {
            SpawnWingVapor(prevWingPos[i], currentWingPos[i], planeVel, backwardDir);
        }

        for (int i = 0; i < 2; i++) prevWingPos[i] = currentWingPos[i];
    }
    else
    {
        // ★ブーストを切って移動したあと再開したときに、
        //   離れた2点を結んで長い線が出てしまわないようリセットする
        firstEngineUpdate = true;
    }

    PROFILE_BEGIN(u8"敵AI");
    for (auto& e : enemies)
    {
        e.UpdateAI(wdt, planePos, plane.GetVelocity());
    }
    PROFILE_END();

    // 判定は「何が起きたか」をhitEventsへ記録するだけにし、見た目はHandleHitEventsで出す
    // 煙は判定の前に出す。命中や着水で消えるミサイルも、最後に飛んだ区間まで煙が残る
    EmitMissileTrails();

    PROFILE_BEGIN(u8"当たり判定");
    hitEvents.clear();
    ResolveCollisions();
    const bool crashedIntoSea = CheckPlaneHitSea();
    // 海面と同じフレームに岩にも当たった場合は、海面を優先して二重に爆発させない
    const bool crashedIntoRock = !crashedIntoSea && CheckPlaneHitRock();
    // hitEvents.clear()より後、DetectPlayerKillより前。HPが0になったフレームで死亡を拾うため
    UpdateCeilingDamage(wdt);
    DetectEnemyKills();
    DetectPlayerKill();
    PROFILE_END();

    HandleHitEvents();

    // 回避の状態は実時間dtで進める(スローで世界が遅くなっても、演出の長さは変わらない)
    UpdateDodge(dt);

    prevPlanePos = planePos;
    firstPlaneUpdate = false;

    PROFILE_BEGIN(u8"煙パーティクル更新");
    UpdateSmokeParticles(wdt);
    PROFILE_END();

    // 炎はパーティクルではなく1つの円錐メッシュ。長さだけを更新する
    exhaust.Update(wdt, plane.IsBoosting() ? 1.0f : 0.0f);


    // シーンを切り替えず、同じ世界のままResultフェーズへ入る。
    // これで決着時の自機の位置をカメラがそのまま周回できる。
    if (plane.IsDead())
    {
        // 自分で海や岩に突っ込んだときは落ちる過程が無いので、そのまま決着にする
        if (crashedIntoSea || crashedIntoRock) EnterResult(ResultKind::GameOver);
        else                                   EnterFalling();
        return;
    }
    if (CheckClearCondition())
    {
        EnterKillCam();
        return;
    }
}

// 撃墜後、機体が燃えながら海へ落ちていく。操作は効かず、海面に届いたらResultへ
void GameScene::UpdateFalling(float dt)
{
    fallTimer += dt;

    plane.UpdateFalling(dt);
    // 照準の向きは撃墜時の値で止まっている(UpdateFallingは操縦を更新しない)ので、
    // カメラは撃墜時の向きのまま後ろから追う
    camera.FollowTarget(plane.GetPosition(), plane.GetAimDirection(), dt, false);

    // 敵は巡回だけ続けさせる(UpdateAIではないので撃ってこない)。Resultと同じ
    for (auto& e : enemies)
        e.Update(dt);

    UpdateSmokeParticles(dt);
    exhaust.Update(dt, 0.0f);

    const XMFLOAT3 planePos = plane.GetPosition();

    hitEvents.clear();
    const bool hitSea = CheckPlaneHitSea();
    // 落下中に岩へ突っ込んでも決着にする
    const bool hitRock = !hitSea && CheckPlaneHitRock();
    HandleHitEvents();

    // 着水したフレームは線分が海面下まで伸びているので、煙を出さない(潜った煙が透けて見える)。
    // 岩に当たったフレームも、線分が岩の中まで伸びているので出さない
    if (!hitSea && !hitRock)
        effects.EmitBurningTrail(prevPlanePos, planePos, plane.GetVelocity());

    prevPlanePos = planePos;

    if (hitSea || hitRock || fallTimer >= fallMaxTime)
        EnterResult(ResultKind::GameOver);
}

void GameScene::Render()
{
    // ImGuiフレーム開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderer.Begin();

    // GPU時間の計測はここから。Presentの直前で閉じる
    Profiler::Get().BeginGPU();

    // 射影は9箇所で同じものを作り直していたので、ここで1度だけ作って使い回す。
    // アスペクトはレンダーターゲットの実サイズから取るので、
    // ウィンドウのリサイズやフルスクリーンにそのまま追従する。
    const float aspect = renderer.GetAspect();
    const XMMATRIX proj = XMMatrixPerspectiveFovLH(camera.GetFovRadians(), aspect, 0.1f, sceneFarPlane);

    XMMATRIX rotMat = XMMatrixRotationQuaternion(plane.GetRotation());
    XMVECTOR shipForward = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);

    // 空と海は板を広げ、遠方まで届くprojで描く。
    // 通常のfar(sceneFarPlane)のままだと板の端が視界の中で切れ、そこから背景色(暗い紺)が
    // 地平線の上に帯になって覗いてしまう。
    // 深度は書き込まない設定(depthStateSky)なので、背景だけ別のprojを使っても
    // このあとの機体やエフェクトの描画には影響しない。
    // UVはワールド座標から作っているので、板を広げてもテクスチャの細かさは変わらない。
    const float backgroundExtent = 20.0f;
    const XMMATRIX backgroundScale = XMMatrixScaling(backgroundExtent, 1.0f, backgroundExtent);
    const XMMATRIX backgroundProj =
        XMMatrixPerspectiveFovLH(camera.GetFovRadians(), aspect, 0.1f, 80000.0f);

    PROFILE_BEGIN(u8"空・海・雲");
    MatrixBuffer skyTop;
    skyTop.world = XMMatrixTranspose(
        backgroundScale * XMMatrixTranslation(camera.position.x, 100.0f, camera.position.z));
    skyTop.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyTop.proj = XMMatrixTranspose(backgroundProj);
    renderer.SetMatrix(skyTop);
    renderer.DrawSkyTop(camera.position);

    MatrixBuffer skyBottom;
    skyBottom.world = XMMatrixTranspose(
        backgroundScale * XMMatrixTranslation(camera.position.x, -100.0f, camera.position.z));
    skyBottom.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyBottom.proj = XMMatrixTranspose(backgroundProj);
    renderer.SetMatrix(skyBottom);
    // 海面に漂う霧。海と岩で同じ値を使うので、海を描く前に1回だけ渡す。
    // 霧の色は空と海の地平線の色にそろえる。岩を消す距離の終わりは、岩を描く距離に合わせる
    renderer.sceneFog.fadeEnd = rocks.drawDistance;
    renderer.SetSceneFog(camera.position, renderer.skySettings.horizonColor, seaLevel);
    renderer.DrawSkyBottom(camera.position, sceneTime);
    // 雲は不透明物の後にボリュームで描く(下の「雲(ボリューム)」)

    PROFILE_END();

    PROFILE_BEGIN(u8"モデル(自機・敵)");
    XMFLOAT3 planePos = plane.GetPosition();
    XMMATRIX rot = XMMatrixRotationQuaternion(plane.GetRotation());
    MatrixBuffer mb;
    mb.world = XMMatrixTranspose(
        XMMatrixScaling(modelScale, modelScale, modelScale) * rot *
        XMMatrixTranslation(planePos.x, planePos.y, planePos.z));
    mb.view = XMMatrixTranspose(camera.GetViewMatrix());
    mb.proj = XMMatrixTranspose(proj);
    // 撃墜後も落下中は機体を描く。海に突っ込んだら消す
    if (IsPlaneVisible())
        playerModel.Draw(renderer, mb);

    for (auto& e : enemies)
    {
        if (e.isDestroyed) continue;
        XMMATRIX enemyRot = XMMatrixRotationQuaternion(e.rotation);

        MatrixBuffer emb;
        emb.world = XMMatrixTranspose(
            XMMatrixScaling(modelScale, modelScale, modelScale) * enemyRot *
            XMMatrixTranslation(e.position.x, e.position.y, e.position.z));
        emb.view = XMMatrixTranspose(camera.GetViewMatrix());
        emb.proj = XMMatrixTranspose(proj);
        enemyModel.Draw(renderer, emb);
    }

    // 海上の岩。カメラの周りだけ集め、カメラの後ろにある岩は描かない
    if (rockModel.IsReady())
    {
        // このOBJは面の向き(頂点の並び順)が逆向きで、てっぺんの蓋だけ正しい向きと混ざっている。
        // 裏面を省くと外側の面が消えて空洞に見えるので、岩だけ両面を描く。
        // 中身の詰まった形なので、内側の面は手前の面に深度で隠れる
        renderer.SetBackfaceCulling(false);
        const XMMATRIX view = camera.GetViewMatrix();
        rocks.Gather(camera.position, rocks.drawDistance, visibleRocks);
        for (const RockInstance& r : visibleRocks)
        {
            // ビュー空間の奥行き(z)がマイナスならカメラの後ろ。岩(群れ)の大きさのぶん余裕を見る
            const float viewZ = XMVectorGetZ(XMVector3TransformCoord(XMLoadFloat3(&r.pos), view));
            const float reach = (std::max)(rocks.HorizontalRadius(r), rocks.heightMax);
            if (viewZ < -reach) continue;

            MatrixBuffer rmb;
            rmb.world = XMMatrixTranspose(rocks.WorldMatrix(r));
            rmb.view = XMMatrixTranspose(view);
            rmb.proj = XMMatrixTranspose(proj);
            rockModel.DrawWithFog(renderer, rmb);
        }
        renderer.SetBackfaceCulling(true);
    }

    // キルカメラ中は、最後に落ちた機体を残骸として描く
    if (phase == Phase::KillCam)
    {
        const XMMATRIX wreckRot = XMMatrixRotationRollPitchYaw(0.0f, 0.0f, killCam.spin) *
                                  XMMatrixRotationQuaternion(XMLoadFloat4(&killCam.rot));
        MatrixBuffer wmb;
        wmb.world = XMMatrixTranspose(
            XMMatrixScaling(modelScale, modelScale, modelScale) * wreckRot *
            XMMatrixTranslation(killCam.pos.x, killCam.pos.y, killCam.pos.z));
        wmb.view = XMMatrixTranspose(camera.GetViewMatrix());
        wmb.proj = XMMatrixTranspose(proj);
        enemyModel.Draw(renderer, wmb);
    }
    PROFILE_END();

    // 噴射炎のノズル位置。炎は半透明なので描くのは不透明物の後(下の「半透明」)で、
    // ここではブラーの中心だけ先に求める
    XMFLOAT2 engineScreenUV = { 0.5f, 0.5f };
    bool engineOnScreen = false;
    XMFLOAT3 nozzles[3];
    const bool drawExhaust = !plane.IsDead();   // 撃墜後は炎を出さない。engineOnScreenがfalseのままなのでブラーも切れる
    if (drawExhaust)
    {
        for (int i = 0; i < 3; i++)
        {
            XMVECTOR localOffset = XMVectorSet(
                engineOffsets[i].x, engineOffsets[i].y, engineOffsets[i].z, 0.0f);
            XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
            XMStoreFloat3(&nozzles[i], XMLoadFloat3(&planePos) + worldOffset);
        }

        // ブラーの中心は3ノズルの平均をスクリーンへ投影したもの。
        // カメラの後ろ(w<=0)に回ったときは投影が反転するのでブラーを切る
        XMVECTOR center = XMVectorZero();
        for (int i = 0; i < 3; i++) center += XMLoadFloat3(&nozzles[i]);
        center = XMVectorScale(center, 1.0f / 3.0f);
        XMVECTOR clip = XMVector4Transform(XMVectorSetW(center, 1.0f),
                                           camera.GetViewMatrix() * proj);
        float w = XMVectorGetW(clip);
        if (w > 0.001f)
        {
            engineScreenUV.x = (XMVectorGetX(clip) / w + 1.0f) * 0.5f;
            engineScreenUV.y = (1.0f - XMVectorGetY(clip) / w) * 0.5f;
            engineOnScreen = true;
        }
    }

    PROFILE_BEGIN(u8"弾");
    for (const auto& bullet : weapon.GetBullets())
    {
        MatrixBuffer bm;
        bm.world = XMMatrixTranslation(bullet.position.x, bullet.position.y, bullet.position.z);
        bm.world = XMMatrixTranspose(bm.world);
        bm.view = XMMatrixTranspose(camera.GetViewMatrix());
        bm.proj = XMMatrixTranspose(proj);
        renderer.SetMatrix(bm);
        renderer.DrawBullet();
    }

    // ミサイル
    auto drawMissile = [&](const Missile& m)
    {
        XMFLOAT3 dir;
        XMStoreFloat3(&dir, XMVector3Normalize(XMLoadFloat3(&m.velocity)));

        float yaw = atan2f(dir.x, dir.z);
        float pitch = -atan2f(dir.y, sqrtf(dir.x * dir.x + dir.z * dir.z));

        MatrixBuffer bm;
        bm.world = XMMatrixTranspose(
            MissileModelFix() *
            XMMatrixRotationRollPitchYaw(pitch, yaw, 0.0f) *
            XMMatrixTranslation(m.position.x, m.position.y, m.position.z));
        bm.view = XMMatrixTranspose(camera.GetViewMatrix());
        bm.proj = XMMatrixTranspose(proj);

        missileModel.Draw(renderer, bm);
    };
    for (const auto& m : missiles.GetMissiles()) drawMissile(m);
    for (const auto& e : enemies)
        for (const auto& m : e.missiles) drawMissile(m);

    // 翼下に吊ってあるミサイル。
    // 位置は状態として持たず、自機の姿勢からここで組み立てる。
    // 実機同様に武器の選択に関わらず常に見せる。
    if (IsPlaneVisible())   // 機体を描かないときは吊り下げも描かない
    {
        XMFLOAT3 pylonBase = plane.GetPosition();
        XMVECTOR pylonBaseV = XMLoadFloat3(&pylonBase);

        for (int i = 0; i < 2; i++)
        {
            if (!missiles.IsHardpointLoaded(i)) continue;

            XMVECTOR localOffset = XMVectorSet(
                missileOffsets[i].x, missileOffsets[i].y, missileOffsets[i].z, 0.0f);
            XMVECTOR pylonV = pylonBaseV + XMVector3Rotate(localOffset, plane.GetRotation());

            XMFLOAT3 pylonPos;
            XMStoreFloat3(&pylonPos, pylonV);

            MatrixBuffer bm;
            bm.world = XMMatrixTranspose(
                MissileModelFix() *
                XMMatrixRotationQuaternion(plane.GetRotation()) *   // 自機と同じ姿勢
                XMMatrixTranslation(pylonPos.x, pylonPos.y, pylonPos.z));
            bm.view = XMMatrixTranspose(camera.GetViewMatrix());
            bm.proj = XMMatrixTranspose(proj);

            missileModel.Draw(renderer, bm);
        }
    }

    // 敵弾の描画
    for (auto& e : enemies)
    {
        for (const auto& bullet : e.bullets)
        {
            MatrixBuffer bm;
            bm.world = XMMatrixTranspose(XMMatrixTranslation(bullet.position.x, bullet.position.y, bullet.position.z));
            bm.view = XMMatrixTranspose(camera.GetViewMatrix());
            bm.proj = XMMatrixTranspose(proj);
            renderer.SetMatrix(bm);
            renderer.DrawBullet();
        }
    }
    PROFILE_END();

    // 厚みのある雲。深度を読んで機体より奥の雲だけを描くので、不透明物(機体・弾・ミサイル)を
    // すべて描いた後に置く。煙や炎は雲の手前に重ねたいので、半透明より前
    PROFILE_BEGIN(u8"雲(ボリューム)");
    {
        // 航跡は記録した点に今の自機の位置を足し、トンネルの先端を機体までつなぐ
        XMFLOAT4 carvePoints[Renderer::cloudTrailCapacity];
        int carveCount = 0;
        for (const auto& t : cloudTrail)
        {
            if (carveCount >= Renderer::cloudTrailCapacity - 1) break;
            carvePoints[carveCount++] = t;
        }
        if (IsPlaneVisible())
            carvePoints[carveCount++] = { planePos.x, planePos.y, planePos.z, sceneTime };

        Renderer::CloudCarveParams carve;
        carve.trail = carvePoints;
        carve.trailCount = carveCount;
        carve.sightStart = camera.position;
        carve.sightEnd = planePos;
        carve.sightStrength = GetCloudSightStrength();

        renderer.DrawVolumetricClouds(camera.GetViewMatrix(), proj, camera.position, sceneTime, carve);
    }
    PROFILE_END();

    // ===== 半透明 =====
    // 深度を書かないので、不透明物をすべて描いた後に置く。
    // 先に描くと、奥の弾やミサイルが後から深度テストを通って煙や炎の手前に描かれてしまう
    PROFILE_BEGIN(u8"噴射炎");
    if (drawExhaust)
    {
        exhaust.Draw(renderer, nozzles, 3, plane.GetRotation(),
                     camera.GetViewMatrix(),
                     proj);
    }
    PROFILE_END();

    PROFILE_BEGIN(u8"煙パーティクル描画");
    renderer.DrawSmokeParticles(
        smokeParticles,
        camera.GetViewMatrix(),
        proj
    );
    PROFILE_END();

    PROFILE_BEGIN(u8"水しぶき描画");
    renderer.DrawSplashParticles(splashParticles, seaLevel, splashDropletStretch,
                                 camera.GetViewMatrix(), proj);
    PROFILE_END();

    PROFILE_BEGIN(u8"エフェクト描画");
    effects.Draw(renderer, camera.GetViewMatrix(), proj);
    PROFILE_END();

    // 3Dはここまで。外周を放射状に流しながらバックバッファへ移し、以降のHUDは流さない。
    // ブースト中に決着するとintensityが最後の値で固まるので、プレイ中だけ掛ける
    PROFILE_BEGIN(u8"疾走ブラー");
    renderer.ResolveScene(engineScreenUV.x, engineScreenUV.y,
                          (phase == Phase::Playing && engineOnScreen)
                              ? plane.GetSpeedLineIntensity() : 0.0f,
                          speedBlurSettings);
    PROFILE_END();

    // ImGui UIを積む(実際の描画はここ)
    PROFILE_BEGIN(u8"ImGui構築");
    DrawDebugWindow();
    PROFILE_END();

    // レーダー。タイトルとリザルトでは自機を操作しないので出さない。
    // Enemyをそのまま渡さずRadarBlipへ削ぐことで、HUDがAIの内部状態に依存しない
    PROFILE_BEGIN(u8"レーダー");
    if (phase == Phase::Playing)
    {
        radarBlips.clear();
        for (const auto& e : enemies)
        {
            if (e.isDestroyed) continue;
            radarBlips.push_back({ e.position, e.state != EnemyState::Patrol });
        }
        radar.Draw(plane.GetPosition(), plane.GetRotation(), radarBlips);
        DrawReticle(camera.GetViewMatrix(), proj);
        DrawWeaponHud();
        DrawCeilingWarning();
        DrawDodgeHud(camera.GetViewMatrix());

        // ロック枠はミサイルを選んでいる間だけ。常時出すと画面が散らかる
        if (currentWeapon == WeaponType::Missile)
        {
            DrawLockOnHud(camera.GetViewMatrix(), proj);
        }
    }
    PROFILE_END();

    // 文字は3D世界の上に重ねる
    if (phase == Phase::Title || phase == Phase::Transition)
    {
        DrawOverlayText("STAR SPARROW", "PRESS  ENTER", titleTextAlpha, 1.0f, 1.0f, 1.0f);
    }
    else if (phase == Phase::Result)
    {
        if (resultKind == ResultKind::Clear)
            DrawOverlayText("CLEAR", "PRESS  ENTER", resultTextAlpha, 1.0f, 1.0f, 1.0f);
        else
            DrawOverlayText("GAME OVER", "PRESS  ENTER", resultTextAlpha, 1.0f, 0.35f, 0.30f);
    }

    PROFILE_BEGIN(u8"ImGui描画");
    // 調整モード以外ではカーソルを隠す。ImGuiのWin32バックエンドがWM_SETCURSORで
    // この種別を見てSetCursor(nullptr)するので、ShowCursor()のカウント管理は不要
    if (!adjustMode)
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    PROFILE_END();

    // GPUの計測はPresentの前で閉じる。ここまでが1フレームぶんの描画命令
    Profiler::Get().EndGPU();

    // VSync待ちはCPUが遊んでいる時間なので、独立した区間として測る。
    // これを引かないと「CPUが重い」と誤読してしまう。
    PROFILE_BEGIN(Profiler::kPresentSection);
    renderer.End();
    PROFILE_END();
}

void GameScene::OnMouseDelta(int dx, int dy)
{
    // タイトル・カメラ移動中・調整モード中は機首を動かさない。
    // 相対移動量なので、その間の分を捨てても戻った瞬間に視点が飛ぶことはない
    if (phase != Phase::Playing || adjustMode) return;

    plane.OnMouseDelta(dx, dy);
}

void GameScene::UpdateCursorClip()
{
    // 前面にいるときだけ閉じ込める。Alt+Tabなどで裏へ回ったら外す
    const bool want = (phase == Phase::Playing) && !adjustMode;
    HWND hwnd = GetActiveWindow();
    if (want && hwnd)
    {
        // ウィンドウの移動・リサイズに追従するよう、毎フレーム今のクライアント領域で掛け直す
        RECT rc;
        GetClientRect(hwnd, &rc);
        MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&rc), 2);
        ClipCursor(&rc);
        cursorClipped = true;
    }
    else if (cursorClipped)
    {
        ClipCursor(nullptr);
        cursorClipped = false;
    }
}

void GameScene::OnMouseWheel(int delta)
{
    // カメラの距離はcamera.distanceで固定しているので、ホイールでは変えない
    (void)delta;
}