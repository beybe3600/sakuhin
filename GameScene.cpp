#include "GameScene.h"
#include <stdio.h>
#include "imgui.h"
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include "Profiler.h"
#include "Collision.h"
#include <cstdlib>

namespace
{
    // ---- 表示用の書体の加工 ----
    // フォントを同梱せずに、Windows標準のBahnschrift(細めのDIN系)を
    // 「太く・幅を詰めて・少し前傾した」HUD風の字形に寄せる。
    // ImGuiでは字形そのものを変えられないため、太さは横へずらした重ね描きで出し、
    // 幅と傾きは描いた後の頂点を変形して出す
    constexpr float kDisplayCondense = 0.84f;   // 横幅の倍率。1で元の幅
    constexpr float kDisplaySlant    = 0.12f;   // 前傾の強さ(文字の高さに対して上端が右へ寄る割合)。0で直立
    constexpr float kDisplayBold     = 0.035f;  // 太らせる量(文字サイズに対する割合)。0で元の太さ
    constexpr int   kDisplayBoldMaxSteps = 8;   // 重ね描きの最大枚数-1。大きな画面で描きすぎないための上限

    // 重ね描きしたときに、文字の内側が元の1枚と同じ濃さになるよう1枚あたりの不透明度を下げる。
    // n枚重ねた不透明度は 1-(1-a)^n なので、その逆を取る。
    // そのままだとフェードや光のにじみが重ねた枚数ぶん濃くなってしまう
    ImU32 SplitAlpha(ImU32 col, int copies)
    {
        const float a = ((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        const float each = 1.0f - powf(1.0f - a, 1.0f / (float)copies);
        return (col & ~IM_COL32_A_MASK) | ((ImU32)(each * 255.0f + 0.5f) << IM_COL32_A_SHIFT);
    }

    // 1文字ぶんの送り幅。太らせたぶんだけ広げる(加工前の幅)
    float GlyphAdvance(ImFont* font, float size, const char* p)
    {
        return font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, p + 1).x + size * kDisplayBold;
    }

    // 字間を空けて1文字ずつ描く。ImGuiのAddTextには字間の指定がないため。
    // 英字(ASCII)だけを想定し、1バイトを1文字として扱う
    // 返す幅は加工後(幅を詰めた後)の値。中央寄せはこの値で計算する
    float SpacedTextWidth(ImFont* font, float size, const char* text, float tracking)
    {
        float w = 0.0f;
        int count = 0;
        for (const char* p = text; *p; ++p, ++count)
            w += GlyphAdvance(font, size, p);
        if (count > 1) w += tracking * (count - 1);
        return w * kDisplayCondense;
    }

    void DrawSpacedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col,
                        const char* text, float tracking)
    {
        const int vtxStart = dl->VtxBuffer.Size;

        // 太らせる。1px刻みで横へずらして重ね、縦の線を太くする(隙間が出ないよう1pxより粗くしない)
        const float bold = size * kDisplayBold;
        const int steps = (std::min)(kDisplayBoldMaxSteps, (std::max)(1, (int)ceilf(bold)));
        const ImU32 each = SplitAlpha(col, steps + 1);

        float x = pos.x;
        for (const char* p = text; *p; ++p)
        {
            for (int i = 0; i <= steps; i++)
                dl->AddText(font, size, ImVec2(x + bold * i / steps, pos.y), each, p, p + 1);
            x += GlyphAdvance(font, size, p) + tracking;
        }

        // 描いた頂点を変形する。左端を基準に幅を詰め、文字の縦の中ほどを軸に前傾させる。
        // 縁取りやにじみでずらして描いた分も同じ変形になるので、ずれ幅はそのまま保たれる
        const float pivotY = pos.y + size * 0.55f;
        for (int i = vtxStart; i < dl->VtxBuffer.Size; i++)
        {
            ImVec2& v = dl->VtxBuffer[i].pos;
            v.x = pos.x + (v.x - pos.x) * kDisplayCondense + (pivotY - v.y) * kDisplaySlant;
        }
    }

    // 縁取り。周囲8方向へずらして縁の色で描いてから、本体を重ねる。
    // 明るい空の上でも暗い海の上でも文字の形が読めるようにする
    void DrawOutlinedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos,
                          ImU32 fill, ImU32 outline, float thickness, const char* text, float tracking)
    {
        for (int i = 0; i < 8; i++)
        {
            const float a = i * XM_PIDIV4;
            DrawSpacedText(dl, font, size,
                ImVec2(pos.x + cosf(a) * thickness, pos.y + sinf(a) * thickness), outline, text, tracking);
        }
        DrawSpacedText(dl, font, size, pos, fill, text, tracking);
    }

    // 光のにじみ。円周上へ少しずつずらして薄く重ねる。radiusの内側と外側の2周で柔らかくする
    void DrawGlow(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col,
                  float radius, const char* text, float tracking)
    {
        for (int ring = 1; ring <= 2; ring++)
        {
            const float r = radius * ring * 0.5f;
            for (int i = 0; i < 12; i++)
            {
                const float a = i * (XM_2PI / 12.0f);
                DrawSpacedText(dl, font, size,
                    ImVec2(pos.x + cosf(a) * r, pos.y + sinf(a) * r), col, text, tracking);
            }
        }
    }

    // 横いっぱいの帯。中心が濃く、上下へ向かって透明になる
    void DrawBand(ImDrawList* dl, float width, float centerY, float halfHeight, float alpha)
    {
        const ImU32 clear = IM_COL32(0, 0, 0, 0);
        const ImU32 dark  = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, alpha));
        dl->AddRectFilledMultiColor(ImVec2(0.0f, centerY - halfHeight), ImVec2(width, centerY),
                                    clear, clear, dark, dark);
        dl->AddRectFilledMultiColor(ImVec2(0.0f, centerY), ImVec2(width, centerY + halfHeight),
                                    dark, dark, clear, clear);
    }

    // 中央が濃く、両端へ向かって消える横線
    void DrawFadingLine(ImDrawList* dl, float x0, float x1, float y, float thickness, ImVec4 col)
    {
        const float mid = (x0 + x1) * 0.5f;
        const ImU32 edge   = ImGui::GetColorU32(ImVec4(col.x, col.y, col.z, 0.0f));
        const ImU32 center = ImGui::GetColorU32(col);
        dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(mid, y + thickness), edge, center, center, edge);
        dl->AddRectFilledMultiColor(ImVec2(mid, y), ImVec2(x1, y + thickness), center, edge, edge, center);
    }
}

// 自機(F-16)の各位置は、Assets/F16/F-16.obj の実測値 × playerModelScale(0.2)
// ノズルの出口(Thrusterの後端)
const XMFLOAT3 GameScene::engineOffsets[engineCount] = {
    { 0.0f, -0.121f, -2.422f },
};

// 敵機(StarSparrow)のノズル。StarSparrow01.obj の後端の円(中心 0,-30,-540 半径約62) × modelScale(0.005)
const XMFLOAT3 GameScene::enemyEngineOffset = { 0.0f, -0.15f, -2.70f };

// 敵の炎の強さ。追尾の速度(combatSpeed)で下限、離脱の最高速で全開
static float EnemyExhaustThrottle(const Enemy& e, float minThrottle)
{
    const XMFLOAT3& v = e.velocity;
    const float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    const float lo = e.combatSpeed;
    const float hi = e.combatSpeed * e.breakawaySpeedMul;
    const float t = (std::min)(1.0f, (std::max)(0.0f, (speed - lo) / (std::max)(hi - lo, 0.001f)));
    return minThrottle + (1.0f - minThrottle) * t;
}

// 機銃の銃口(Gunの前端)。機首の左側
const XMFLOAT3 GameScene::gunOffsets[gunCount] = {
    { -0.305f, -0.051f, 1.16f },
};
// AVMT300.objはBlenderの原点から離れた場所に、機首を-X方向に向けて置かれている。
// ゲーム側は「+Zが前方」で位置は中心基準なので、描画時にまとめて補正する。
// 値は頂点の実測(バウンディングボックスの中心と全長)。
static const XMFLOAT3 missileModelCenter = { -2.101f, 7.146f, 10.873f };

// 翼下のパイロン。FBXに付いていたAIM-120の中心
const XMFLOAT3 GameScene::missileOffsets[2] = {
    { 1.06f, -0.35f, -0.313f },
    {-1.06f, -0.35f, -0.313f },
};

// 翼端(ミサイルレールの付け根あたり)
const XMFLOAT3 GameScene::wingVaporOffsets[2] = {
    { 1.62f, -0.11f, -0.5f },
    {-1.62f, -0.11f, -0.5f },
};
void GameScene::Init()
{
    firstPlaneUpdate = true;
    prevPlanePos = { 0.0f, 0.0f, 0.0f };
    if (!exhaust.Create(renderer))
        OutputDebugStringA("噴射炎メッシュの作成に失敗しました\n");
    if (!enemyExhaust.Create(renderer))
        OutputDebugStringA("敵機の噴射炎メッシュの作成に失敗しました\n");
    water.Clear();
    effects.Clear();
    enemies.clear();

    // タイトルから始める。Enterが押されるまで自機は動かない
    phase = Phase::Title;
    prevEnterState = false;
    adjustMode = false;
    pressEnterBlinkTime = 0.0f;
    titleOrbitAngle = 0.0f;
    titleTextAlpha = 0.0f;
    titleFadeInTimer = 0.0f;
    titleFramingInitialized = false;
    titleFlybyTimer = titleFlybyIntervalMin;
    titleLookYaw = 0.0f;
    titleLookPitch = 0.0f;
    startIntro = {};

    resultKind = ResultKind::Clear;
    resultTimer = 0.0f;
    resultTextAlpha = 0.0f;
    resultOrbitAngle = 0.0f;

    ceilingTimer = 0.0f;
    ceilingDanger = 0.0f;
    damageFlash = 0.0f;
    hitMarkTimer = 0.0f;
    ResetDodge();
    audio.Reset();

    // 自機はF-16。マテリアル名は.mtlのnewmtl名(Blenderのマテリアル名)と同じ
    if (playerModel.LoadFromFile(renderer, "Assets/F16/F-16.obj"))
    {
        playerModel.SetMaterialTexture(renderer, "Body",        L"Assets/F16/Textures/Body.png");
        playerModel.SetMaterialTexture(renderer, "Canopy",      L"Assets/F16/Textures/Canopy.png");
        playerModel.SetMaterialTexture(renderer, "Cockpit",     L"Assets/F16/Textures/Cockpit.png");
        playerModel.SetMaterialTexture(renderer, "Thruster",    L"Assets/F16/Textures/Thruster.png");
        playerModel.SetMaterialTexture(renderer, "Accessories", L"Assets/F16/Textures/Accessories.png");
        playerModel.SetMaterialTexture(renderer, "Window",      L"Assets/F16/Textures/Window.png");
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
    rockFieldModels.clear();
    rockFieldDescIndex.clear();
    for (int i = 0; i < rockModelCount; i++)
    {
        const RockModelDesc& desc = rockModelDescs[i];
        Model& model = rockModels[i];

        std::vector<std::string> exclude;
        if (desc.excludeShape) exclude.push_back(desc.excludeShape);
        const std::vector<int> lodGrids(std::begin(rockLodGrids), std::end(rockLodGrids));
        if (!model.LoadFromFile(renderer, desc.path, exclude, rockTextureUScale, lodGrids) || !model.IsReady())
        {
            OutputDebugStringA("岩モデルの読み込みに失敗しました: ");
            OutputDebugStringA(desc.path);
            OutputDebugStringA("\n");
            continue;
        }
        model.LoadTexture(renderer, rockTexturePath);

        // 当たり判定は岩1つずつの箱にする。群れ全体を1つの箱にすると、岩の間の海面でもぶつかってしまう。
        // 穴あき岩は穴の上・左・右が別の部品になっているので、穴の所には箱ができない
        std::vector<RockField::Box> boxes;
        for (const ObjPartBounds& part : model.GetParts())
            boxes.push_back({ part.min, part.max });
        if (rocks.AddModel(model.GetBoundsMin(), model.GetBoundsMax(), boxes, desc.weight, desc.sizeScale) < 0) continue;

        rockFieldModels.push_back(&model);
        rockFieldDescIndex.push_back(i);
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
    // 併用型: 遠くからミサイルを1発撃ち、そのまま突っ込んで機銃も撃つ。
    // ミサイルの射程(missileFireRange)より索敵が短いと、撃つ前に近づきすぎる
    e2.weapon = EnemyWeapon::GunAndMissile;
    e2.sightRadius = 130.0f;
    e2.loseSightRadius = 170.0f;
    enemies.push_back(e2);

    // 3体目以降。巡回の中心をずらし、開始直後に全員から同時に見つからないようにする
    Enemy e3 = e1;   // 機銃型
    e3.position     = { -70.0f, 20.0f, 110.0f };
    e3.patrolCenter = { -70.0f, 20.0f, 130.0f };
    enemies.push_back(e3);

    Enemy e4 = e1;   // 機銃型
    e4.position     = { 70.0f, 5.0f, 50.0f };
    e4.patrolCenter = { 70.0f, 5.0f, 70.0f };
    enemies.push_back(e4);

    Enemy e5 = e1;   // 機銃型
    e5.position     = { 0.0f, 30.0f, 160.0f };
    e5.patrolCenter = { 0.0f, 30.0f, 180.0f };
    enemies.push_back(e5);

    // 炎のちらつきを機体ごとにずらす
    for (size_t i = 0; i < enemies.size(); i++)
        enemies[i].exhaust.flickerPhase = (float)i * 1.7f;

    // タイトルの戦闘デモ。戦場の中心は敵の巡回中心の平均にして、自機が敵から離れすぎないようにする
    titlePilot.Reset();
    if (!enemies.empty())
    {
        XMFLOAT3 c = { 0.0f, 0.0f, 0.0f };
        for (const auto& e : enemies)
        {
            c.x += e.patrolCenter.x; c.y += e.patrolCenter.y; c.z += e.patrolCenter.z;
        }
        const float inv = 1.0f / (float)enemies.size();
        titlePilot.params.arenaCenter = { c.x * inv, c.y * inv, c.z * inv };
    }

    // ★空・海・炎テクスチャはWinMain側でRenderer初期化直後に1回だけ読み込むので、ここでは何もしない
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

// 敵機銃の警告。ミサイル警報(赤い三角)と見分けられるよう、色はオレンジ、形は円周上の弧にする
void GameScene::DrawGunWarningHud(const XMMATRIX& view, const XMMATRIX& proj)
{
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 sz = io.DisplaySize;
    const float time = (float)ImGui::GetTime();   // 点滅は実時間
    ImFont* font = ImGui::GetFont();
    const ImVec2 c(sz.x * 0.5f, sz.y * 0.5f);
    const float R = (std::min)(sz.x, sz.y) * 0.36f;   // ミサイルの三角(0.32)より外側
    hitMarkTimer = (std::max)(0.0f, hitMarkTimer - io.DeltaTime);

    // 世界の点が、画面中心から見て上を0・右回りを正としたどの角度にあるか
    auto AngleOf = [&](const XMFLOAT3& p) {
        const XMVECTOR v = XMVector3TransformCoord(XMLoadFloat3(&p), view);
        return atan2f(XMVectorGetX(v), XMVectorGetY(v));
    };
    // 円周上の弧。ImGuiの角度は右が0・下回りが正なので、上を0にした角度から-90度ずらす
    auto Arc = [&](float ang, float halfWidth, float radius, ImU32 col, float thickness) {
        const float a = ang - XM_PIDIV2;
        dl->PathArcTo(c, radius, a - halfWidth, a + halfWidth, 16);
        dl->PathStroke(col, 0, thickness);
    };

    // ---- 狙っている敵 ----
    const XMFLOAT3 planePos = plane.GetPosition();
    const XMVECTOR ppos = XMLoadFloat3(&planePos);
    bool anyAimed = false;
    for (const auto& e : enemies)
    {
        if (e.isDestroyed || e.state != EnemyState::Attack) continue;
        if (e.GetAttackPhase() != AttackPhase::Engage) continue;

        const XMVECTOR toPlayer = ppos - XMLoadFloat3(&e.position);
        const float dist = XMVectorGetX(XMVector3Length(toPlayer));
        const float range = e.fireRange * gunWarnParams.rangeMul;
        if (dist > range || dist < 0.0001f) continue;

        const XMVECTOR forward = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), e.rotation);
        const float cosAim = XMVectorGetX(XMVector3Dot(forward, toPlayer / dist));
        const float cosLimit = cosf(e.fireHalfAngle * gunWarnParams.angleMul);
        if (cosAim < cosLimit) continue;
        anyAimed = true;

        // 近いほど・正面に捉えているほど濃くする
        const float near01 = 1.0f - dist / range;
        const float aim01  = (cosAim - cosLimit) / (std::max)(1.0f - cosLimit, 0.0001f);
        const float pulse  = 0.7f + 0.3f * sinf(time * 12.0f);
        const int alpha = (int)(255.0f * (0.45f + 0.55f * (std::max)(near01, aim01)) * pulse);
        const ImU32 orange = IM_COL32(255, 150, 30, alpha);

        // 画面内に見えている敵は機体をひし形で囲む。見えていなければ方向の弧を出す
        const XMVECTOR vp = XMVector3TransformCoord(XMLoadFloat3(&e.position), view);
        bool drawn = false;
        if (XMVectorGetZ(vp) > 0.0f)
        {
            const XMVECTOR cp = XMVector3TransformCoord(vp, proj);
            const float sx = (XMVectorGetX(cp) * 0.5f + 0.5f) * sz.x;
            const float sy = (-XMVectorGetY(cp) * 0.5f + 0.5f) * sz.y;
            if (sx > 0.0f && sx < sz.x && sy > 0.0f && sy < sz.y)
            {
                const float s = 22.0f;
                dl->AddQuad(ImVec2(sx, sy - s), ImVec2(sx + s, sy), ImVec2(sx, sy + s), ImVec2(sx - s, sy), orange, 2.5f);
                drawn = true;
            }
        }
        if (!drawn)
            Arc(AngleOf(e.position), 0.22f, R, orange, 6.0f);
    }

    if (anyAimed && fmodf(time, 0.5f) < 0.35f)
    {
        const char* text = u8"機銃警告";
        const float fs = 26.0f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, text);
        // ミサイル警報(画面高さの0.2)と重ならないよう少し上に出す
        dl->AddText(font, fs, ImVec2((sz.x - ts.x) * 0.5f, sz.y * 0.14f), IM_COL32(255, 150, 30, 255), text);
    }

    // ---- 被弾方向 ----
    if (hitMarkTimer > 0.0f)
    {
        const float k = hitMarkTimer / gunWarnParams.hitMarkTime;
        Arc(AngleOf(lastHitFrom), 0.35f, R + 10.0f, IM_COL32(255, 40, 40, (int)(230.0f * k)), 10.0f);
    }
}

void GameScene::DrawOverlayText(OverlayStyle style, float alpha)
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

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // main.cppが2つめに読み込んだ大きな文字用の書体。無ければUIフォントで描く
    ImFont* font = (io.Fonts->Fonts.Size > 1) ? io.Fonts->Fonts[1] : io.Fonts->Fonts[0];

    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const float s = H / 720.0f;   // 高さ720pxを基準にした倍率。ウィンドウの大きさが変わっても配置を保つ
    auto col = [alpha](float r, float g, float b, float a) {
        return ImGui::GetColorU32(ImVec4(r, g, b, a * alpha));
    };

    ImVec4 subTint = { 0.92f, 0.96f, 1.0f, 1.0f };   // PRESS ENTERの色

    if (style == OverlayStyle::Title)
    {
        // ---- BLACK IMPULSE ----
        // 名前の通り「BLACK」は黒、「IMPULSE」はアフターバーナーの炎の色。
        // 明るい空の上でも読めるよう、黒には白い縁、オレンジには暗い縁を付ける
        const float size = 92.0f * s;
        // フェードに合わせて字間をわずかに動かす。現れるときは詰まり、消えるときは広がる
        const float tracking = size * (0.10f + 0.08f * (1.0f - alpha));
        const char* left = "BLACK";
        const char* right = "IMPULSE";
        const float wl = SpacedTextWidth(font, size, left, tracking);
        const float wr = SpacedTextWidth(font, size, right, tracking);
        const float total = wl + tracking + wr;
        const float x0 = (W - total) * 0.5f;
        const float y = H * 0.26f;

        DrawOutlinedText(dl, font, size, ImVec2(x0, y),
            col(0.05f, 0.06f, 0.08f, 1.0f), col(0.85f, 0.92f, 1.0f, 0.9f), 2.0f * s, left, tracking);

        const ImVec2 rp(x0 + wl + tracking, y);
        DrawGlow(dl, font, size, rp, col(1.0f, 0.45f, 0.10f, 0.10f), 10.0f * s, right, tracking);
        DrawOutlinedText(dl, font, size, rp,
            col(1.0f, 0.62f, 0.20f, 1.0f), col(0.05f, 0.06f, 0.08f, 0.8f), 2.0f * s, right, tracking);

        // 下の細い線。炎の色で、両端へ向かって消える
        DrawFadingLine(dl, x0 - 40.0f * s, x0 + total + 40.0f * s, y + size * 1.08f, 2.0f * s,
            ImVec4(1.0f, 0.55f, 0.15f, 0.85f * alpha));
    }
    else
    {
        // ---- CLEAR / GAME OVER ----
        // 横いっぱいの暗い帯を敷いて、燃える機体や海の上でも文字を浮かせる
        const bool over = (style == OverlayStyle::GameOver);
        const char* text = over ? "GAME OVER" : "CLEAR";
        const float size = 96.0f * s;
        // 現れるときに広い字間から詰まってくる。決着の一言を印象づける
        const float tracking = size * (0.08f + 0.35f * (1.0f - alpha));
        const float w = SpacedTextWidth(font, size, text, tracking);
        const float y = H * 0.28f;
        const float centerY = y + size * 0.55f;

        DrawBand(dl, W, centerY, size * 0.95f, 0.55f * alpha);

        // GAME OVERは血の赤、CLEARは空の水色
        const ImVec4 accent = over ? ImVec4(0.95f, 0.15f, 0.10f, 1.0f) : ImVec4(0.35f, 0.80f, 1.0f, 1.0f);
        DrawFadingLine(dl, 0.0f, W, centerY - size * 0.80f, 1.5f * s, ImVec4(accent.x, accent.y, accent.z, 0.8f * alpha));
        DrawFadingLine(dl, 0.0f, W, centerY + size * 0.80f, 1.5f * s, ImVec4(accent.x, accent.y, accent.z, 0.8f * alpha));

        const ImVec2 pos((W - w) * 0.5f, y);
        DrawGlow(dl, font, size, pos, col(accent.x, accent.y, accent.z, 0.12f), 12.0f * s, text, tracking);
        if (over)
            DrawOutlinedText(dl, font, size, pos,
                col(0.92f, 0.18f, 0.12f, 1.0f), col(0.12f, 0.0f, 0.0f, 0.9f), 2.5f * s, text, tracking);
        else
            DrawOutlinedText(dl, font, size, pos,
                col(0.96f, 0.98f, 1.0f, 1.0f), col(0.02f, 0.08f, 0.18f, 0.9f), 2.0f * s, text, tracking);

        if (over) subTint = { 1.0f, 0.86f, 0.82f, 1.0f };
    }

    // ---- PRESS ENTER ----
    // 小さく、字間を大きく空けて静かに置く。入力待ちのときだけ明滅させ、カメラ移動中は止めてそのまま消す
    const bool waitingInput = (phase == Phase::Title || phase == Phase::Result);
    const float blink = waitingInput ? (0.55f + 0.45f * sinf(pressEnterBlinkTime * 3.2f)) : 1.0f;

    const char* sub = "PRESS ENTER";
    const float subSize = 26.0f * s;
    const float subTracking = subSize * 0.45f;
    const float sw = SpacedTextWidth(font, subSize, sub, subTracking);
    DrawOutlinedText(dl, font, subSize, ImVec2((W - sw) * 0.5f, H * 0.66f),
        col(subTint.x, subTint.y, subTint.z, blink), col(0.0f, 0.0f, 0.0f, 0.6f * blink),
        1.5f * s, sub, subTracking);

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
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
    playerMissileFiredThisFrame = false;
    enemyMissileFiredThisFrame = false;
    gunFiringThisFrame = false;

    sceneTime += wdt;
    UpdateWaveSim(wdt);
    // 着水はPlayingでもResultでも起きるので、フェーズの外で回す
    water.UpdateSplash(wdt);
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
    case Phase::StartIntro: UpdateStartIntro(dt); break;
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

    // フェーズの切り替えもこのフレームの出来事も出そろった後で、音へ渡す
    UpdateAudio();
}

void GameScene::UpdateAudio()
{
    AudioFrameState s;
    s.playing            = (phase == Phase::Playing);
    s.playerMissileFired = playerMissileFiredThisFrame;
    s.enemyMissileFired  = enemyMissileFiredThisFrame;
    s.boosting           = plane.IsBoosting();
    s.gunFiring          = gunFiringThisFrame;
    audio.Update(s);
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
    case Phase::StartIntro:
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
    gunFx.Clear();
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

    // 撃墜時のカメラを起点にする。入った瞬間に視点が飛ばない
    fallCamStartEye    = camera.position;
    fallCamStartLookAt = camera.GetFollowLookAt();
    fallCamStartUp     = camera.GetFollowUp();

    // カメラがいた側から見下ろす。真下・真上にいて水平の向きが取れないときは、進行方向の後ろ側にする
    const XMFLOAT3 pp = plane.GetPosition();
    float dx = fallCamStartEye.x - pp.x, dz = fallCamStartEye.z - pp.z;
    if (dx * dx + dz * dz < 1.0f)
    {
        const XMFLOAT3 v = plane.GetVelocity();
        dx = -v.x; dz = -v.z;
        if (dx * dx + dz * dz < 1e-4f) { dx = 0.0f; dz = -1.0f; }
    }
    fallCamAngle = atan2f(dx, dz);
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

    water.UpdateVapor(wdt);
    exhaust.Update(planeExhaust, wdt, 0.0f);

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
    exhaust.Update(planeExhaust, dt, 1.0f);   // 噴射炎を全開にする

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
    pressEnterBlinkTime += dt;   // PRESS ENTERの明滅に使う
    resultTimer += dt;
    resultOrbitAngle += resultOrbitSpeed * dt;

    // 敵は巡回だけ続けさせる（UpdateAIではないので撃ってこない）
    for (auto& e : enemies)
        e.UpdatePatrolOnly(dt);

    // ★残った翼端の水蒸気は更新を回して自然に消えるようにする。
    //   止めると空中で固まったまま残り続ける。
    water.UpdateVapor(dt);

    if (resultKind == ResultKind::Clear)
    {
        // クリアは飛び立ち。機体もカメラもここで動かす(周回はしない)
        UpdateClearFlyOff(dt);
    }
    else
    {
    // 決着後はスロットルを戻し、炎を通常サイズへ縮める
    exhaust.Update(planeExhaust, dt, 0.0f);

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

    // 調整モード中はEnterをImGuiの入力欄(数値の確定など)に使うので、画面を進めない
    bool enterHeld = !adjustMode && (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    if (enterHeld && !prevEnterState)
    {
        RequestSceneChange(SceneID::Title); // 新しいGameSceneが作られ、タイトルから始まる
    }
    prevEnterState = enterHeld;
}

// タイトルカメラの注視点を求める。機体は動き続けるので、値が跳ねないよう毎フレーム補間する。
void GameScene::UpdateTitleFraming(float dt)
{
    // 注視点は自機と、自機の近くにいる敵の重心。自機を2倍で数える。
    // 遠くの敵まで入れると、自機がカメラのそばを通っても画面の外を向いてしまう
    const XMFLOAT3 pp = plane.GetPosition();
    XMFLOAT3 center = { pp.x * 2.0f, pp.y * 2.0f, pp.z * 2.0f };
    float weight = 2.0f;
    for (const auto& e : enemies)
    {
        if (e.isDestroyed) continue;
        const float dx = e.position.x - pp.x, dy = e.position.y - pp.y, dz = e.position.z - pp.z;
        if (dx * dx + dy * dy + dz * dz > titleLookRange * titleLookRange) continue;
        center.x += e.position.x; center.y += e.position.y; center.z += e.position.z;
        weight += 1.0f;
    }
    center.x /= weight; center.y /= weight; center.z /= weight;

    if (!titleFramingInitialized)
    {
        titleCenter = center;
        titleFramingInitialized = true;
        return;
    }

    const float t = 1.0f - expf(-titleFramingSmooth * dt);
    titleCenter.x += (center.x - titleCenter.x) * t;
    titleCenter.y += (center.y - titleCenter.y) * t;
    titleCenter.z += (center.z - titleCenter.z) * t;
}

// タイトルカメラの首の角度を決める。基準は「カメラから戦場の中心を見る向き」で、
// そこから機体(titleCenter)の方へ、弱めに・上限つきで・ゆっくり首を振る
void GameScene::UpdateTitleLook(float dt)
{
    XMFLOAT3 eye, unused;
    GetTitleCameraPose(eye, unused);   // 目の位置だけ使う(注視点はこの関数で決める角度から作る)
    const XMFLOAT3& c = titlePilot.params.arenaCenter;

    // 水平の向き(yaw)と上下の向き(pitch)。pitchは上が正
    auto yawOf   = [](float x, float z) { return atan2f(x, z); };
    auto pitchOf = [](float x, float y, float z) { return atan2f(y, sqrtf(x * x + z * z)); };

    const float bx = c.x - eye.x, by = c.y - eye.y, bz = c.z - eye.z;
    const float tx = titleCenter.x - eye.x, ty = titleCenter.y - eye.y, tz = titleCenter.z - eye.z;

    float wantYaw = 0.0f, wantPitch = 0.0f;
    // 機体がカメラにほぼ重なっているときは向きが決まらないので、今の首の角度のままにする
    if (tx * tx + ty * ty + tz * tz > 1.0f)
    {
        const float dYaw = remainderf(yawOf(tx, tz) - yawOf(bx, bz), XM_2PI);   // -π～π
        const float dPitch = pitchOf(tx, ty, tz) - pitchOf(bx, by, bz);

        // 真後ろ付近は追わない。左右どちらから振り向くかが毎フレーム入れ替わって首が暴れるため。
        // 中心の方へ戻しておけば、機体が前へ出てきたときにまた捉えられる
        if (fabsf(dYaw) < titleLookBehindAngle)
        {
            wantYaw   = (std::max)(-titleLookMaxYaw,   (std::min)(titleLookMaxYaw,   dYaw   * titleLookFollow));
            wantPitch = (std::max)(-titleLookMaxPitch, (std::min)(titleLookMaxPitch, dPitch * titleLookFollow));
        }
    }
    else
    {
        wantYaw = titleLookYaw;
        wantPitch = titleLookPitch;
    }

    // 滑らかに寄せたうえで、1フレームに回せる量に上限をかける
    const float t = 1.0f - expf(-titleLookSmooth * dt);
    const float maxStep = titleLookTurnRate * dt;
    titleLookYaw   = MoveToward(titleLookYaw,   titleLookYaw   + (wantYaw   - titleLookYaw)   * t, maxStep);
    titleLookPitch = MoveToward(titleLookPitch, titleLookPitch + (wantPitch - titleLookPitch) * t, maxStep);
}

void GameScene::GetTitleCameraPose(XMFLOAT3& outEye, XMFLOAT3& outLookAt) const
{
    // 戦場の中心のまわりを固定の距離でゆっくり回る。
    // 向きは「戦場の中心を見る向き」に首振り(titleLookYaw/Pitch)を足したもの
    const XMFLOAT3& c = titlePilot.params.arenaCenter;
    float angle = titleBaseAngle + titleOrbitAngle;
    outEye.x = c.x + sinf(angle) * titleCamDistance;
    outEye.y = c.y + titleCamHeight;
    outEye.z = c.z + cosf(angle) * titleCamDistance;

    const float bx = c.x - outEye.x, by = c.y - outEye.y, bz = c.z - outEye.z;
    const float yaw   = atan2f(bx, bz) + titleLookYaw;
    const float pitch = atan2f(by, sqrtf(bx * bx + bz * bz)) + titleLookPitch;
    const float lookDist = 50.0f;   // 注視点までの距離。向きだけが意味を持つので値は何でもよい
    outLookAt = { outEye.x + sinf(yaw) * cosf(pitch) * lookDist,
                  outEye.y + sinf(pitch) * lookDist,
                  outEye.z + cosf(yaw) * cosf(pitch) * lookDist };
}

void GameScene::UpdateTitle(float dt)
{
    pressEnterBlinkTime += dt;
    titleOrbitAngle += titleOrbitSpeed * dt;

    // タイトル文字のフェードイン。最初はうっすら、後半ほど早く濃くなる(2乗カーブ)
    titleFadeInTimer += dt;
    {
        const float t = (std::min)(1.0f, (std::max)(0.0f,
            (titleFadeInTimer - titleFadeInDelay) / titleFadeInTime));
        titleTextAlpha = t * t;
    }

    // 自機は思考役(TitlePilot)が決めた方向へ飛ぶ。Updateではなく専用の関数を使うことで、
    // タイトル中にキー入力が効いてしまうのを防いでいる。
    // 射撃(fire)はまだ武器へつないでいない。タイトルで当たり判定を回す段階でつなぐ
    float planeThrottle = titlePlaneMinThrottle;
    {
        // ときどき機体をカメラのそばへ通す。カメラの視線の少し先・少し横の点を通らせる
        titleFlybyTimer -= dt;
        if (titleFlybyTimer <= 0.0f && !titlePilot.IsFlybyActive())
        {
            XMFLOAT3 camEye, camLook;
            GetTitleCameraPose(camEye, camLook);
            const float fx = camLook.x - camEye.x, fz = camLook.z - camEye.z;
            const float fl = (std::max)(sqrtf(fx * fx + fz * fz), 0.001f);
            const float side = (rand() & 1) ? 1.0f : -1.0f;   // 左右どちらを通すか
            const XMFLOAT3 point = {
                camEye.x + fx / fl * titleFlybyAhead + fz / fl * titleFlybySide * side,
                camEye.y - 3.0f,
                camEye.z + fz / fl * titleFlybyAhead - fx / fl * titleFlybySide * side };
            titlePilot.StartFlyby(point);

            const float r = rand() / (float)RAND_MAX;
            titleFlybyTimer = titleFlybyIntervalMin + (titleFlybyIntervalMax - titleFlybyIntervalMin) * r;
        }

        XMFLOAT3 threatPos;
        const float tti = FindMissileThreat(threatPos);
        XMFLOAT3 aim;
        XMStoreFloat3(&aim, plane.GetAimDirection());
        // デモの速度は自機の速度そのもの。手で写すとImGuiで自機を変えたときにずれる
        titlePilot.params.cruiseSpeed = plane.idleSpeed;
        titlePilot.params.attackSpeed = plane.baseSpeed;
        titlePilot.params.boostSpeed  = plane.baseSpeed * plane.boostMultiplier;
        titlePilot.params.bulletSpeed = weapon.bulletSpeed;
        const TitlePilotOutput out = titlePilot.Update(
            dt, plane.GetPosition(), plane.GetVelocity(), aim, enemies, tti, threatPos);
        plane.UpdateTitleCombat(dt, out.desiredDir, out.speed, out.startRoll);

        // 炎の長さはデモの速度に合わせる。巡航でも消えないよう下限を設ける
        const float lo = titlePilot.params.cruiseSpeed;
        const float hi = titlePilot.params.boostSpeed;
        const float t = (std::min)(1.0f, (std::max)(0.0f, (out.speed - lo) / (std::max)(hi - lo, 0.001f)));
        planeThrottle = titlePlaneMinThrottle + (1.0f - titlePlaneMinThrottle) * t;
    }

    // 敵はプレイ中と同じ攻撃ルーチンで自機を狙う。
    // 視界の外にいても追わせ続けて、巡回に戻ってデモが止まらないようにする
    {
        const XMFLOAT3 planePos = plane.GetPosition();
        const XMFLOAT3 planeVel = plane.GetVelocity();
        UpdateEnemySeparation();
        for (auto& e : enemies)
        {
            e.EngagePlayer(planePos);
            e.UpdateAI(dt, planePos, planeVel);
            enemyMissileFiredThisFrame |= e.missileFiredThisFrame;
        }
        ResolveEnemyOverlap();
    }

    // 当たり判定と見た目はプレイ中と同じ流れ。火花・爆発・水しぶき・ミサイル回避はそのまま出る。
    // 海面・岩・危険空域・撃墜の判定は呼ばない(タイトルではフェーズを動かさない)
    EmitMissileTrails();
    hitEvents.clear();
    ResolveCollisions();
    plane.hp = plane.maxHp;   // タイトルでは落とさない。被弾の見た目だけ出す
    HandleHitEvents();

    exhaust.Update(planeExhaust, dt, planeThrottle);
    for (auto& e : enemies)
        enemyExhaust.Update(e.exhaust, dt, EnemyExhaustThrottle(e, enemyMinThrottle));

    // フレーミングは移動後の位置で計算する
    UpdateTitleFraming(dt);
    UpdateTitleLook(dt);

    XMFLOAT3 eye, lookAt;
    GetTitleCameraPose(eye, lookAt);
    camera.SetPose(eye, lookAt);

    // 調整モード中はEnterをImGuiの入力欄(数値の確定など)に使うので、画面を進めない
    bool enterHeld = !adjustMode && (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    if (enterHeld && !prevEnterState)
    {
        // デモの攻撃をプレイへ持ち越さない。飛んでいる弾を消し、敵を巡回へ戻す
        ClearProjectiles();
        for (auto& e : enemies) e.Disengage();
        plane.hp = plane.maxHp;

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

    phase = Phase::StartIntro;
}

// 開始演出。Rush → Settle の順に進み、最後にPlayingへ渡す
void GameScene::UpdateStartIntro(float dt)
{
    const StartIntroParams& p = startIntroParams;
    StartIntroState& s = startIntro;

    pressEnterBlinkTime += dt;
    s.timer += dt;
    s.totalTimer += dt;

    // 敵は巡回だけ。撃ってこない
    for (auto& e : enemies)
        e.UpdatePatrolOnly(dt);

    // 演出中にもう一度Enterを押したら、収まりの段階まで飛ばす。
    // タイトルでの押しっぱなしはprevEnterStateが真のままなので反応しない
    // 調整モード中はEnterをImGuiの入力欄(数値の確定など)に使うので、画面を進めない
    const bool enterHeld = !adjustMode && (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    const bool skip = enterHeld && !prevEnterState;
    prevEnterState = enterHeld;

    // ---- 自機：クリアの飛び立ちと同じ直進。旋回をやめ、姿勢を水平へ戻す ----
    s.speed = (std::max)(plane.idleSpeed, s.speed - s.decel * dt);
    plane.UpdateFlyOff(dt, s.speed);

    // 噴射炎は走り込みの勢いに合わせる。減速するにつれて縮む
    float throttle = 0.0f;
    if (s.step == StartIntroState::Step::Rush && p.rushSpeed > plane.idleSpeed)
        throttle = (s.speed - plane.idleSpeed) / (p.rushSpeed - plane.idleSpeed);
    exhaust.Update(planeExhaust, dt, throttle);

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
        titleTextAlpha = (std::min)(titleTextAlpha, 1.0f - (std::min)(1.0f, s.timer / p.textFadeTime));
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
            hitMarkTimer = 0.0f;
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

    // 調整モードの切り替え。Enterはタイトル・リザルトで画面を進めるのに使うので、別のキーにする。
    // タイトルからでも調整できるよう、フェーズに関係なく切り替える
    if (KeyPressed(VK_F1))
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

// 全員の位置から先に計算してから動かす。順に動かしながら計算すると、先に動いた敵の位置を後の敵が見て偏る
void GameScene::UpdateEnemySeparation()
{
    const int n = (int)enemies.size();
    for (int i = 0; i < n; i++)
    {
        Enemy& a = enemies[i];
        XMVECTOR sep = XMVectorZero();
        if (!a.isDestroyed)
        {
            const XMVECTOR pa = XMLoadFloat3(&a.position);
            for (int j = 0; j < n; j++)
            {
                if (i == j || enemies[j].isDestroyed) continue;   // 撃墜機は空中で止まっているので除外
                const XMVECTOR d = pa - XMLoadFloat3(&enemies[j].position);
                const float len = XMVectorGetX(XMVector3Length(d));
                if (len < 0.001f || len >= a.separationRadius) continue;
                sep += (d / len) * (1.0f - len / a.separationRadius);   // 近いほど強く
            }
        }
        XMStoreFloat3(&a.separation, sep);
    }
}

// 移動の後に呼ぶ。曲げる方式で間に合わなかった重なりだけを、半分ずつ押し戻して解消する
void GameScene::ResolveEnemyOverlap()
{
    const int n = (int)enemies.size();
    for (int i = 0; i < n; i++)
    {
        for (int j = i + 1; j < n; j++)
        {
            Enemy& a = enemies[i];
            Enemy& b = enemies[j];
            if (a.isDestroyed || b.isDestroyed) continue;
            const float minDist = (std::max)(a.minSeparation, b.minSeparation);
            const XMVECTOR d = XMLoadFloat3(&a.position) - XMLoadFloat3(&b.position);
            const float len = XMVectorGetX(XMVector3Length(d));
            if (len >= minDist || len < 0.001f) continue;
            const XMVECTOR push = (d / len) * ((minDist - len) * 0.5f);
            XMStoreFloat3(&a.position, XMLoadFloat3(&a.position) + push);
            XMStoreFloat3(&b.position, XMLoadFloat3(&b.position) - push);

            // 押し戻しで天井/床を越えないよう、FlyTowardと同じ上下限に収め直す
            a.position.y = (std::max)(a.minAltitude, (std::min)(a.maxAltitude, a.position.y));
            b.position.y = (std::max)(b.minAltitude, (std::min)(b.maxAltitude, b.position.y));
        }
    }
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
    // 音は見た目と同じ出来事から鳴らす。何を鳴らすかはGameAudioが決める
    audio.OnHitEvents(hitEvents);

    for (const HitEvent& ev : hitEvents)
    {
        switch (ev.kind)
        {
        case HitEvent::Kind::BulletHitSea:  water.SpawnSplash(ev.pos, 1.0f);                     break;
        case HitEvent::Kind::MissileHitSea: water.SpawnSplash(ev.pos, water.splash.missileScale); break;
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
            water.SpawnSplash(ev.pos, water.splash.crashScale);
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
        case HitEvent::Kind::EnemyMissileHitSea: water.SpawnSplash(ev.pos, water.splash.missileScale); break;
        case HitEvent::Kind::EnemyMissileHitPlayer:
            effects.SpawnImpact(ev.pos, ev.dir, ev.vel, effects.missileImpactScale, true);
            camera.AddShake(shakeOnPlayerHit);
            break;
        case HitEvent::Kind::PlayerHit:
            // 1フレームに複数発当たっても、上限(shakeMax)があるので揺れすぎない
            camera.AddShake(shakeOnPlayerHit);
            // 弾の進行方向を逆にたどった点を、被弾方向マーカーの向きに使う
            lastHitFrom = { ev.pos.x - ev.dir.x * 60.0f, ev.pos.y - ev.dir.y * 60.0f, ev.pos.z - ev.dir.z * 60.0f };
            hitMarkTimer = gunWarnParams.hitMarkTime;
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

Renderer::ShockRing GameScene::MakeSonicBoomRing() const
{
    Renderer::ShockRing ring;
    const SonicBoomParams& p = sonicBoomParams;
    if (sonicBoomTime < 0.0f || p.duration <= 0.0f) return ring;

    const float t = (std::min)(sonicBoomTime / p.duration, 1.0f);
    // 半径は出始めが速く、外へ行くほど緩む。「ボッ」と弾けて広がる感じにする
    const float grow = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    // 強さは2乗で減らす。出始めの一瞬をはっきり見せ、消え際は目立たせない
    const float fade = (1.0f - t) * (1.0f - t);

    ring.radius = p.maxRadius * grow;
    ring.width = p.widthStart + (p.widthEnd - p.widthStart) * t;
    ring.distort = p.distort * fade;
    ring.bright = p.bright * fade;
    return ring;
}

void GameScene::UpdatePlaying(float dt)
{
    // 世界側(自機・敵・弾・煙)はスロー時に遅くなる。カメラ・FOVは実時間のdtのまま
    const float wdt = dt * worldTimeScale;

    PROFILE_BEGIN(u8"自機・カメラ");
    // 自機はキーボードを直接読まない。入力の作り方(キーボード・コントローラー)はここだけが知っている
    auto held = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    PlaneInput input;
    input.forward   = held('W');
    input.boost     = held(VK_SHIFT);
    input.bankLeft  = held('A');
    input.bankRight = held('D');
    input.roll      = held(VK_SPACE);
    plane.Update(wdt, input);
    // 右クリックを押している間だけ後方確認。調整モード中はマウスをUIに使うので無効
    const bool lookBack = !adjustMode && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    // カメラは照準の向きだけを見る。入力がマウスでもコントローラーでも同じように動く
    camera.FollowTarget(plane.GetPosition(), plane.GetAimDirection(), dt, plane.IsBoosting(), lookBack);
    // 巡航速度を0、ブースト速度を1として画角を決める。ImGuiで倍率1にしても0除算しないようガード
    const float boostSpeed = plane.baseSpeed * plane.boostMultiplier;
    const float speedRange = (std::max)(boostSpeed - plane.baseSpeed, 0.001f);
    // ブーストは徐々に加速するので、画角も実速度に沿って広がる。
    // 最高速に届いた瞬間からは、もう一段広げてその角度を保つ
    camera.UpdateFov((plane.GetCurrentSpeed() - plane.baseSpeed) / speedRange, dt,
                     plane.IsAtTopSpeed());

    // 最高速に届いた瞬間にソニックブームを出す。画角の段と同じく実時間で進める
    const bool atTopSpeed = plane.IsAtTopSpeed();
    if (atTopSpeed && !wasAtTopSpeed) sonicBoomTime = 0.0f;
    wasAtTopSpeed = atTopSpeed;
    if (sonicBoomTime >= 0.0f)
    {
        sonicBoomTime += dt;
        if (sonicBoomTime >= sonicBoomParams.duration) sonicBoomTime = -1.0f;
    }
    PROFILE_END();

    // 機銃はミサイル選択中は撃たない(ミサイルは下のTryFireで押した瞬間に撃つ)。
    // weapon.Update()自体は毎フレーム呼ぶので、切り替えても飛んでいる弾は進み続ける
    bool triggerHeld = !adjustMode && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool firing = triggerHeld && (currentWeapon == WeaponType::Gun);
    gunFiringThisFrame = firing;
    XMVECTOR forwardV = plane.GetAimDirection();

    XMFLOAT3 planePos = plane.GetPosition();
    XMVECTOR planePosV = XMLoadFloat3(&planePos);

    std::vector<XMFLOAT3> gunWorldPositions;
    for (int i = 0; i < gunCount; i++)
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

    // 機銃の見た目。銃口の位置と向き、撃ったかどうかの数値だけを渡す
    {
        XMFLOAT3 aimDir;
        XMStoreFloat3(&aimDir, XMVector3Normalize(forwardV));
        const bool fired = weapon.FiredThisFrame();
        gunFx.Update(wdt, gunWorldPositions[0], aimDir, fired);   // 機銃は1門(gunCount)
        if (fired)
        {
            for (const auto& muzzle : gunWorldPositions)
                effects.EmitGunSmoke(muzzle, aimDir, plane.GetVelocity());
        }
    }

    // 飛翔中のミサイルは、選択中かどうかに関わらず進める。
    // ここを分岐の中に入れると、武器を切り替えた瞬間に空中で静止する
    missiles.UpdateMissiles(wdt, enemies);

    // ロックが進むのはミサイルを選んでいる間だけ
    if (currentWeapon == WeaponType::Missile)
    {
        missiles.UpdateLockOn(wdt, planePos, forwardV, enemies);
        playerMissileFiredThisFrame = missiles.TryFire(triggerPressed, missileWorldPositions, forwardV);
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

        // エンジンの煙は廃止した(噴射炎はHDRの発光とブルームで見せる)。翼端の水蒸気だけ出す
        water.EmitWingVapor(currentWingPos, planeVel, backwardDir);
    }
    else
    {
        // ★ブーストを切って移動したあと再開したときに、
        //   離れた2点を結んで長い線が出てしまわないようリセットする
        water.ResetWingVapor();
    }

    PROFILE_BEGIN(u8"敵AI");
    UpdateEnemySeparation();
    for (auto& e : enemies)
    {
        e.UpdateAI(wdt, planePos, plane.GetVelocity());
        enemyMissileFiredThisFrame |= e.missileFiredThisFrame;
    }
    ResolveEnemyOverlap();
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

    PROFILE_BEGIN(u8"水蒸気パーティクル更新");
    water.UpdateVapor(wdt);
    PROFILE_END();

    // 炎はパーティクルではなく1つの円錐メッシュ。長さだけを更新する
    exhaust.Update(planeExhaust, wdt, plane.IsBoosting() ? 1.0f : 0.0f);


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
    // 斜め上の離れた位置から機体を見下ろす。撃墜時のカメラから寄せていく
    {
        fallCamAngle += fallCamOrbitSpeed * dt;
        const XMFLOAT3 pp = plane.GetPosition();
        XMFLOAT3 eye = { pp.x + sinf(fallCamAngle) * fallCamRadius,
                         pp.y + fallCamHeight,
                         pp.z + cosf(fallCamAngle) * fallCamRadius };
        const float t = (std::min)(1.0f, fallTimer / (std::max)(fallCamBlendTime, 0.001f));
        const float ease = t * t * (3.0f - 2.0f * t);
        auto lerp3 = [ease](const XMFLOAT3& a, const XMFLOAT3& b) {
            return XMFLOAT3{ a.x + (b.x - a.x) * ease, a.y + (b.y - a.y) * ease, a.z + (b.z - a.z) * ease };
        };
        eye = lerp3(fallCamStartEye, eye);
        eye.y = (std::max)(eye.y, seaLevel + 3.0f);   // 海に潜らない
        camera.SetPose(eye, lerp3(fallCamStartLookAt, pp), lerp3(fallCamStartUp, { 0.0f, 1.0f, 0.0f }));
    }

    // 敵は巡回だけ続けさせる(UpdateAIではないので撃ってこない)。Resultと同じ
    for (auto& e : enemies)
        e.UpdatePatrolOnly(dt);

    water.UpdateVapor(dt);
    exhaust.Update(planeExhaust, dt, 0.0f);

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
    {
        EnterResult(ResultKind::GameOver);
        // 落下中は追従カメラを使っていないので、Resultへの補間は今の見下ろし視点から始める
        resultStartUp = { 0.0f, 1.0f, 0.0f };
        resultStartLookAt = plane.GetPosition();
    }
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
    MatrixBuffer skyMb;
    skyMb.world = XMMatrixTranspose(
        backgroundScale * XMMatrixTranslation(camera.position.x, 100.0f, camera.position.z));
    skyMb.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyMb.proj = XMMatrixTranspose(backgroundProj);
    renderer.SetMatrix(skyMb);
    renderer.DrawSky(camera.position);

    MatrixBuffer seaMb;
    seaMb.world = XMMatrixTranspose(
        backgroundScale * XMMatrixTranslation(camera.position.x, -100.0f, camera.position.z));
    seaMb.view = XMMatrixTranspose(camera.GetViewMatrix());
    seaMb.proj = XMMatrixTranspose(backgroundProj);
    renderer.SetMatrix(seaMb);
    // 海面に漂う霧。海と岩で同じ値を使うので、海を描く前に1回だけ渡す。
    // 霧の色は空と海の地平線の色にそろえる。岩を消す距離の終わりは、岩を描く距離に合わせる
    renderer.sceneFog.fadeEnd = rocks.drawDistance;
    renderer.SetSceneFog(camera.position, renderer.skySettings.horizonColor, seaLevel);
    renderer.DrawSea(camera.position, sceneTime);
    // 雲は不透明物の後にボリュームで描く(下の「雲(ボリューム)」)

    PROFILE_END();

    PROFILE_BEGIN(u8"モデル(自機・敵)");
    XMFLOAT3 planePos = plane.GetPosition();
    XMMATRIX rot = XMMatrixRotationQuaternion(plane.GetRotation());
    MatrixBuffer mb;
    mb.world = XMMatrixTranspose(
        XMMatrixScaling(playerModelScale, playerModelScale, playerModelScale) * rot *
        XMMatrixTranslation(planePos.x, planePos.y, planePos.z));
    mb.view = XMMatrixTranspose(camera.GetViewMatrix());
    mb.proj = XMMatrixTranspose(proj);
    // 撃墜後も落下中は機体を描く。海に突っ込んだら消す
    if (IsPlaneVisible())
    {
        // 自機は太陽光で照らす(テクスチャの色だけだと暗く沈んで見えるため)
        renderer.SetModelLight(camera.position);
        playerModel.DrawLit(renderer, mb);
    }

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
    if (rocks.HasModel())
    {
        // このOBJは面の向き(頂点の並び順)が逆向きで、てっぺんの蓋だけ正しい向きと混ざっている。
        // 裏面を省くと外側の面が消えて空洞に見えるので、岩だけ両面を描く。
        // 中身の詰まった形なので、内側の面は手前の面に深度で隠れる
        renderer.SetBackfaceCulling(false);
        const XMMATRIX view = camera.GetViewMatrix();
        rocks.Gather(camera.position, rocks.drawDistance, visibleRocks);
        rockTrianglesDrawn = 0;
        for (int& n : rockLodDrawnCount) n = 0;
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
            // 遠い岩ほど粗いメッシュ(LOD)で描く。遠くは霧で薄くなるので形の差は目立たない
            Model* m = rockFieldModels[r.model];
            int lod = 0;
            if (rockLodEnabled)
            {
                const float dx = r.pos.x - camera.position.x;
                const float dy = r.pos.y - camera.position.y;
                const float dz = r.pos.z - camera.position.z;
                const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                if      (dist > rockLodDistance[1]) lod = 2;
                else if (dist > rockLodDistance[0]) lod = 1;
            }
            lod = (std::min)(lod, m->GetLodCount() - 1);
            m->DrawWithFog(renderer, rmb, lod);
            rockTrianglesDrawn += (int)(m->GetLodIndexCount(lod) / 3);
            rockLodDrawnCount[lod]++;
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
    XMFLOAT3 nozzles[engineCount];
    const bool drawExhaust = !plane.IsDead();   // 撃墜後は炎を出さない。engineOnScreenがfalseのままなのでブラーも切れる
    if (drawExhaust)
    {
        for (int i = 0; i < engineCount; i++)
        {
            XMVECTOR localOffset = XMVectorSet(
                engineOffsets[i].x, engineOffsets[i].y, engineOffsets[i].z, 0.0f);
            XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
            XMStoreFloat3(&nozzles[i], XMLoadFloat3(&planePos) + worldOffset);
        }

        // ブラーの中心は3ノズルの平均をスクリーンへ投影したもの。
        // カメラの後ろ(w<=0)に回ったときは投影が反転するのでブラーを切る
        XMVECTOR center = XMVectorZero();
        for (int i = 0; i < engineCount; i++) center += XMLoadFloat3(&nozzles[i]);
        center = XMVectorScale(center, 1.0f / engineCount);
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
    // 自機の弾は半透明の最後(GunEffects)で光の筋として描く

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
        exhaust.Draw(renderer, planeExhaust, nozzles, engineCount, plane.GetRotation(),
                     camera.GetViewMatrix(),
                     proj);
    }
    // 敵機の炎はタイトル中だけ。状態は各Enemyが持ち、メッシュはenemyExhaustを使い回す
    if (phase == Phase::Title)
    {
        for (const auto& e : enemies)
        {
            if (e.isDestroyed) continue;
            XMFLOAT3 nozzle;
            XMStoreFloat3(&nozzle, XMLoadFloat3(&e.position) +
                XMVector3Rotate(XMLoadFloat3(&enemyEngineOffset), e.rotation));
            enemyExhaust.Draw(renderer, e.exhaust, &nozzle, 1, e.rotation,
                              camera.GetViewMatrix(), proj);
        }
    }
    PROFILE_END();

    PROFILE_BEGIN(u8"水蒸気・水しぶき描画");
    water.Draw(renderer, camera.GetViewMatrix(), proj);
    PROFILE_END();

    PROFILE_BEGIN(u8"エフェクト描画");
    effects.Draw(renderer, camera.GetViewMatrix(), proj);
    PROFILE_END();

    // 機銃の曳光弾と発射炎。弾の型はGunEffectsへ渡さず、位置・向き・飛んだ距離に変換する
    PROFILE_BEGIN(u8"機銃の光");
    tracerList.clear();
    for (const auto& b : weapon.GetBullets())
    {
        XMVECTOR v = XMLoadFloat3(&b.velocity);
        const float speed = XMVectorGetX(XMVector3Length(v));
        if (speed < 0.0001f) continue;
        GunEffects::Tracer t;
        t.head = b.position;
        XMStoreFloat3(&t.dir, v / speed);
        t.traveled = speed * b.lifeTime;
        tracerList.push_back(t);
    }
    gunFx.Draw(renderer, tracerList, IsPlaneVisible(), camera.GetViewMatrix(), proj);
    PROFILE_END();

    // 3Dはここまで。外周を放射状に流しながらバックバッファへ移し、以降のHUDは流さない。
    // 強さは噴射炎の伸び具合に合わせ、炎の始動待ちや立ち上がりと同じタイミングで出す。
    // ブースト中に決着するとintensityが最後の値で固まるので、プレイ中だけ掛ける
    PROFILE_BEGIN(u8"疾走ブラー");
    renderer.ResolveScene(engineScreenUV.x, engineScreenUV.y,
                          (phase == Phase::Playing && engineOnScreen)
                              ? exhaust.GetBoostAmount(planeExhaust)
                                + camera.GetFovKick01() * topSpeedBlur
                              : 0.0f,
                          speedBlurSettings,
                          (phase == Phase::Playing && engineOnScreen)
                              ? MakeSonicBoomRing() : Renderer::ShockRing{});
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
        DrawGunWarningHud(camera.GetViewMatrix(), proj);

        // ロック枠はミサイルを選んでいる間だけ。常時出すと画面が散らかる
        if (currentWeapon == WeaponType::Missile)
        {
            DrawLockOnHud(camera.GetViewMatrix(), proj);
        }
    }
    PROFILE_END();

    // 文字は3D世界の上に重ねる
    if (phase == Phase::Title || phase == Phase::StartIntro)
    {
        DrawOverlayText(OverlayStyle::Title, titleTextAlpha);
    }
    else if (phase == Phase::Result)
    {
        DrawOverlayText(resultKind == ResultKind::Clear ? OverlayStyle::Clear : OverlayStyle::GameOver,
                        resultTextAlpha);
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