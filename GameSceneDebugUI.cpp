// GameSceneのデバッグUI(ImGuiの調整ウィンドウ)だけを集めたファイル。
// クラスはGameSceneのまま、メンバ関数の定義だけをGameScene.cppから分けている。
// ゲームの処理を読むときに、調整用の画面のコードを読み飛ばさずに済むようにするため。
#include "GameScene.h"
#include <string>
#include "imgui.h"
#include "Profiler.h"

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
        if (ImGui::BeginTabItem(u8"敵"))       { DrawEnemyDebugUI();      ImGui::EndTabItem(); }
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

// 速度・旋回の前提。いずれもコメントでしか守られていなかったので、崩れたら目に見えるようにする。
// 敵の値は個別に調整したいので自動では合わせず、警告だけを出す
void GameScene::DrawTuningWarnings()
{
    const float boost = plane.baseSpeed * plane.boostMultiplier;
    bool any = false;
    auto warn = [&any](bool broken, const char* text)
    {
        if (!broken) return;
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), u8"【注意】%s", text);
        any = true;
    };

    // 敵は1機ずつ見るが、同じ警告を機体の数だけ並べないよう、どれか1機でも崩れていたら1回だけ出す
    bool enemyTooFast = false, enemyTooSlow = false, enemyTurnTooFast = false;
    bool enemyMissileTooSlow = false, enemyBulletTooSlow = false, playerMissileTooSlow = false;
    for (const auto& e : enemies)
    {
        const float breakawaySpeed = e.combatSpeed * e.breakawaySpeedMul;
        enemyTooFast        |= e.combatSpeed > boost;
        enemyTooSlow        |= e.combatSpeed <= plane.baseSpeed;
        enemyTurnTooFast    |= e.combatTurnRate >= plane.maxTurnRate;
        enemyMissileTooSlow |= (e.weapon == EnemyWeapon::GunAndMissile) && e.missileSpeed <= boost;
        enemyBulletTooSlow  |= e.bulletSpeed <= breakawaySpeed;
        playerMissileTooSlow |= missiles.missileSpeed <= breakawaySpeed;
    }

    warn(enemyTooFast,         u8"敵の追尾速度が自機のブーストを超えている(振り切れない)");
    warn(enemyTooSlow,         u8"敵の追尾速度が自機の巡航以下(追いつけない)");
    warn(enemyTurnTooFast,     u8"敵の旋回が自機の旋回上限以上(張り付かれる)");
    warn(enemyMissileTooSlow,  u8"敵ミサイルが自機のブースト以下(ロールで避ける意味がない)");
    warn(enemyBulletTooSlow,   u8"敵弾が敵自身の離脱速度以下(自分の弾を追い越す)");
    warn(playerMissileTooSlow, u8"自機のミサイルが敵の離脱速度以下(追いつけない)");
    warn(weapon.bulletSpeed <= boost, u8"機銃の弾速が自機のブースト以下(自分の弾を追い越す)");

    if (any) ImGui::Separator();
}

void GameScene::DrawPlaneDebugUI()
{
    DrawTuningWarnings();
    ImGui::SeparatorText(u8"現在の状態");
    ImGui::Text(u8"実速度   : %.1f", plane.GetCurrentSpeed());
    ImGui::Text(u8"巡航 / ブースト : %.1f / %.1f",
        plane.baseSpeed, plane.baseSpeed * plane.boostMultiplier);
    ImGui::Text(u8"高度     : %.1f", plane.GetPosition().y);
    ImGui::Text(u8"ブースト : %s (加速 %.0f%%%s)", plane.IsBoosting() ? u8"ON" : u8"OFF",
                plane.GetBoostSpeed01() * 100.0f, plane.IsAtTopSpeed() ? u8" 最高速" : "");

    ImGui::SeparatorText(u8"移動");
    ImGui::DragFloat(u8"巡航速度", &plane.baseSpeed, 0.5f, 0.5f, 100.0f);
    ImGui::SetItemTooltip(u8"W押しっぱなしのときの速度");
    ImGui::DragFloat(u8"ブースト倍率", &plane.boostMultiplier, 0.05f, 1.0f, 10.0f);
    ImGui::SetItemTooltip(u8"Shift時の倍率。巡航速度×この値がブースト速度になる");
    ImGui::DragFloat(u8"ブーストの加速時間(秒)", &plane.boostAccelTime, 0.05f, 0.0f, 5.0f);
    ImGui::SetItemTooltip(u8"Shiftを押してから最高速に届くまで。届いた瞬間に画角がもう一段広がる");
    ImGui::DragFloat(u8"ブーストの減速時間(秒)", &plane.boostDecelTime, 0.05f, 0.0f, 5.0f);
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

    ImGui::SeparatorText(u8"タイトルの戦闘デモ");
    ImGui::Checkbox(u8"回避だけをする", &titlePilot.params.defensiveOnly);
    ImGui::Text(u8"状態: %s   目標: %d",
        TitlePilot::StateName(titlePilot.GetState()), titlePilot.GetTargetIndex());
    ImGui::Text(u8"カメラのそばを通過中: %s   次まで: %.1f秒",
        titlePilot.IsFlybyActive() ? u8"はい" : u8"いいえ", titleFlybyTimer);
    ImGui::DragFloat(u8"カメラの追従の強さ", &titleLookFollow, 0.01f, 0.0f, 1.0f);
    ImGui::SetItemTooltip(u8"機体の方向へ何割だけ首を振るか。1で機体を画面中央に捉える");
    ImGui::SliderAngle(u8"首振りの上限(左右)", &titleLookMaxYaw, 0.0f, 90.0f);
    ImGui::SliderAngle(u8"首振りの上限(上下)", &titleLookMaxPitch, 0.0f, 60.0f);
    ImGui::SliderAngle(u8"追わない角度(後ろ)", &titleLookBehindAngle, 60.0f, 180.0f);
    ImGui::SliderAngle(u8"首を振る速さ(毎秒)", &titleLookTurnRate, 5.0f, 180.0f);
    TitlePilotParams& tp = titlePilot.params;
    ImGui::DragFloat(u8"攻撃距離", &tp.attackRange, 1.0f, 10.0f, 300.0f);
    ImGui::DragFloat(u8"離脱距離", &tp.breakawayRange, 0.5f, 5.0f, 100.0f);
    ImGui::DragFloat(u8"再突入距離", &tp.repositionDist, 1.0f, 10.0f, 300.0f);
    ImGui::DragFloat(u8"戦場の半径", &tp.arenaRadius, 1.0f, 30.0f, 500.0f);
    ImGui::DragFloat(u8"床の高さ", &tp.floorY, 1.0f, -100.0f, 100.0f);
    ImGui::DragFloat(u8"天井の高さ", &tp.ceilY, 1.0f, -100.0f, 150.0f);
    ImGui::DragFloat(u8"切り返し間隔(最短)", &tp.jinkIntervalMin, 0.05f, 0.2f, 10.0f);
    ImGui::DragFloat(u8"切り返し間隔(最長)", &tp.jinkIntervalMax, 0.05f, 0.2f, 10.0f);
    ImGui::DragFloat(u8"寄っていく距離", &tp.keepCloseDist, 1.0f, 20.0f, 200.0f);
    ImGui::SetItemTooltip(u8"攻撃者がこれより離れたら近づく。敵が見失う距離(120)より内側に置く");

    if (ImGui::Button(u8"既定値に戻す"))
    {
        plane.baseSpeed = 12.0f;
        plane.boostMultiplier = 3.5f;
        plane.boostAccelTime = 1.0f;
        plane.boostDecelTime = 0.8f;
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

void GameScene::DrawEnemyDebugUI()
{
    DrawTuningWarnings();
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
            if (ImGui::Combo(u8"武器", &weaponIdx, u8"機銃\0機銃+ミサイル\0"))
                e.weapon = (EnemyWeapon)weaponIdx;
            if (e.weapon == EnemyWeapon::GunAndMissile)
            {
                ImGui::DragFloat(u8"ミサイル射程", &e.missileFireRange, 0.5f, 0.0f, 300.0f);
                ImGui::DragInt(u8"1パスのミサイル数", &e.missilesPerPass, 0.1f, 0, 10);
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
    ImGui::Text(u8"現在の強さ : %.2f", exhaust.GetBoostAmount(planeExhaust));
    ImGui::TextUnformatted(u8"（噴射炎の伸び具合に連動。出方は「噴射炎」タブの始動で調整）");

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

    ImGui::SeparatorText(u8"ソニックブーム(最高速に届いた瞬間)");
    SonicBoomParams& sb = sonicBoomParams;
    ImGui::DragFloat(u8"広がる時間(秒)", &sb.duration, 0.01f, 0.05f, 3.0f);
    ImGui::DragFloat(u8"最後の半径", &sb.maxRadius, 0.01f, 0.1f, 3.0f);
    ImGui::SetItemTooltip(u8"画面の高さを1とした長さ。1.0を超えると画面の外まで抜ける");
    ImGui::DragFloat(u8"出始めの帯の幅", &sb.widthStart, 0.002f, 0.001f, 0.5f, "%.3f");
    ImGui::DragFloat(u8"消える頃の帯の幅", &sb.widthEnd, 0.002f, 0.001f, 0.5f, "%.3f");
    ImGui::DragFloat(u8"歪みの量", &sb.distort, 0.001f, 0.0f, 0.2f, "%.3f");
    ImGui::SetItemTooltip(u8"背景を外へ押しずらす量。上げすぎると景色がちぎれて見える");
    ImGui::DragFloat(u8"白い縁の明るさ", &sb.bright, 0.02f, 0.0f, 3.0f);
    // プレイ中でエンジンが画面に映っているときだけ見える(ブラーと同じ条件)
    if (ImGui::Button(u8"ソニックブームを試す")) sonicBoomTime = 0.0f;
    ImGui::SameLine();
    if (ImGui::Button(u8"既定値に戻す##sonicboom")) sb = SonicBoomParams{};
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
    ImGui::Text(u8"現在の長さ : %.2f", planeExhaust.currentLength);

    ImGui::SeparatorText(u8"大きさ");
    ImGui::DragFloat(u8"半径", &exhaust.radius, 0.01f, 0.0f, 3.0f);
    ImGui::DragFloat(u8"通常時の長さ", &exhaust.idleLength, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"ブースト時の長さ", &exhaust.boostLength, 0.1f, 0.0f, 40.0f);
    ImGui::DragFloat(u8"伸縮の滑らかさ", &exhaust.lengthSmooth, 0.1f, 0.1f, 30.0f);

    ImGui::SeparatorText(u8"始動");
    ImGui::DragFloat(u8"始動までの待ち", &exhaust.startDelay, 0.01f, 0.0f, 2.0f, "%.2f 秒");
    ImGui::SetItemTooltip(u8"これより短い押下では炎もブラーも出ない");
    ImGui::DragFloat(u8"立ち上がり時間", &exhaust.spoolUpTime, 0.01f, 0.0f, 3.0f, "%.2f 秒");
    ImGui::DragFloat(u8"消えるまでの時間", &exhaust.spoolDownTime, 0.01f, 0.0f, 3.0f, "%.2f 秒");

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
        exhaust.startDelay = 0.25f;
        exhaust.spoolUpTime = 0.6f;
        exhaust.spoolDownTime = 0.4f;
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

    ImGui::SeparatorText(u8"最高速の段");
    ImGui::DragFloat(u8"上乗せする画角(度)", &camera.fovTopKick, 0.5f, 0.0f, 40.0f);
    ImGui::SetItemTooltip(u8"最高速に届いた瞬間に足し、最高速の間は保つ");
    ImGui::DragFloat(u8"広げる速さ", &camera.fovKickInSpeed, 0.5f, 1.0f, 60.0f);
    ImGui::SetItemTooltip(u8"大きいほど「ボッ」と一気に広がる");
    ImGui::DragFloat(u8"戻す速さ", &camera.fovKickOutSpeed, 0.1f, 0.5f, 30.0f);
    ImGui::DragFloat(u8"ブラーの上乗せ", &topSpeedBlur, 0.05f, 0.0f, 3.0f);
    ImGui::Text(u8"段の開き: %.2f", camera.GetFovKick01());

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

    ImGui::SeparatorText(u8"上下(デッドゾーン)");
    dragDeg(u8"上下のデッドゾーン(度)", &camera.pitchDeadzone, 30.0f,
            u8"この角度までは機体が画面内を上下に動き、背中・おなかが見える。"
            u8"機首上げ側は下の「上げ側」の上限より大きくしても効かない");
    ImGui::DragFloat(u8"上下: 超えた分を追う速さ", &camera.pitchFollowSpeed, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat(u8"上下: 中央へ戻る速さ", &camera.pitchRecenterSpeed, 0.02f, 0.0f, 10.0f);
    ImGui::SetItemTooltip(u8"デッドゾーン内でも、この速さで機体をレティクルの位置へ戻す。0で完全に静止");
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
    if (fabsf(camera.debugPitchLag) > camera.pitchDeadzone)
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), u8"→ 上下: 追従中");
    else
        ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), u8"→ 上下: デッドゾーン内");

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
        camera.pitchDeadzone = d.pitchDeadzone;
        camera.pitchFollowSpeed = d.pitchFollowSpeed;
        camera.pitchRecenterSpeed = d.pitchRecenterSpeed;
        camera.pitchMaxLag = d.pitchMaxLag;
        camera.screenMarginDeg = d.screenMarginDeg;
        camera.minDistanceRatio = d.minDistanceRatio;
        camera.maxDistanceRatio = d.maxDistanceRatio;
        camera.fovNormal = d.fovNormal;
        camera.fovBoost = d.fovBoost;
        camera.fovSmoothSpeed = d.fovSmoothSpeed;
        camera.fovTopKick = d.fovTopKick;
        camera.fovKickInSpeed = d.fovKickInSpeed;
        camera.fovKickOutSpeed = d.fovKickOutSpeed;
        topSpeedBlur = 0.8f;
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
        ImGui::SliderFloat(u8"細かい波の弱め方", &renderer.seaWave.octaveFalloff, 0.5f, 0.9f);
        ImGui::SetItemTooltip(u8"波を1本重ねるごとに強さを掛ける倍率。小さいほど細かい波が弱く、大きなうねりが主役になる。0.82より大きいと細かい峰の線が浮き彫りに見える");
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

void GameScene::DrawRockDebugUI()
{
    if (!rocks.HasModel())
    {
        ImGui::TextDisabled(u8"岩モデルが1つも読み込まれていません");
        return;
    }

    ImGui::Checkbox(u8"岩を置く", &rocks.enabled);
    ImGui::SetItemTooltip(u8"切ると描画も当たり判定も無くなる");
    ImGui::Text(u8"描いている岩: %d 個", (int)visibleRocks.size());

    ImGui::SeparatorText(u8"LOD(遠い岩を粗く描く)");
    ImGui::Checkbox(u8"LODを使う", &rockLodEnabled);
    ImGui::SetItemTooltip(u8"切ると全部の岩を元のメッシュで描く。見た目と重さを比べる用");
    ImGui::DragFloat(u8"LOD1にする距離", &rockLodDistance[0], 5.0f, 0.0f, rocks.drawDistance);
    ImGui::DragFloat(u8"LOD2にする距離", &rockLodDistance[1], 5.0f, 0.0f, rocks.drawDistance);
    if (rockLodDistance[1] < rockLodDistance[0]) rockLodDistance[1] = rockLodDistance[0];
    ImGui::Text(u8"描いた三角形: %d", rockTrianglesDrawn);
    ImGui::Text(u8"LOD0: %d 個 / LOD1: %d 個 / LOD2: %d 個",
                rockLodDrawnCount[0], rockLodDrawnCount[1], rockLodDrawnCount[2]);
    for (int i = 0; i < rocks.ModelCount(); i++)
    {
        const Model* m = rockFieldModels[i];
        ImGui::BulletText(u8"%s: LOD0 %u", rockModelDescs[rockFieldDescIndex[i]].label, m->GetLodIndexCount(0) / 3);
        for (int l = 1; l < m->GetLodCount(); l++)
        {
            ImGui::SameLine();
            ImGui::Text(u8"/ LOD%d %u", l, m->GetLodIndexCount(l) / 3);
        }
    }

    ImGui::SeparatorText(u8"モデルの割合");
    for (int i = 0; i < rocks.ModelCount(); i++)
    {
        ImGui::DragFloat(rockModelDescs[rockFieldDescIndex[i]].label, &rocks.ModelWeight(i), 0.05f, 0.0f, 10.0f);
    }
    ImGui::SetItemTooltip(u8"ほかのモデルとの比。岩を置くマスごとに、この比で乱数でモデルを選ぶ");

    ImGui::SeparatorText(u8"モデルの大きさ");
    for (int i = 0; i < rocks.ModelCount(); i++)
    {
        ImGui::PushID(i);
        ImGui::SliderFloat(rockModelDescs[rockFieldDescIndex[i]].label, &rocks.ModelSizeScale(i), 0.5f, 3.0f, u8"%.2f 倍");
        ImGui::PopID();
    }
    ImGui::SetItemTooltip(u8"高さ(最小～最大)に掛ける倍率。1で他の岩と同じ大きさ");
    if (rocks.ModelCount() < rockModelCount)
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), u8"【注意】読み込めなかった岩モデルがあります(出力ウィンドウを参照)");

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
    // 自機の前方の海面に出す。着弾させなくても見た目を確かめられるようにする
    XMFLOAT3 pp = plane.GetPosition();
    XMFLOAT3 fwd;
    XMStoreFloat3(&fwd, XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), plane.GetRotation()));
    const XMFLOAT3 testPos = { pp.x + fwd.x * 40.0f, seaLevel, pp.z + fwd.z * 40.0f };

    water.DrawSplashDebugUI(testPos);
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
