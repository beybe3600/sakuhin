#include "Radar.h"
#include "imgui.h"
#include <cmath>

namespace
{
    // 盤面の色。緑系で統一し、脅威だけ赤で割り込ませる
    constexpr int lineR = 90;
    constexpr int lineG = 255;
    constexpr int lineB = 170;
}

void Radar::Draw(const XMFLOAT3& selfPos, XMVECTOR selfRot,
                 const std::vector<RadarBlip>& blips) const
{
    ImGuiIO& io = ImGui::GetIO();

    // 画面全体を覆う透明ウィンドウに直接描く。
    // 入力を取らないのでゲーム操作の邪魔にならない(DrawOverlayTextと同じ作り)
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##Radar", nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoFocusOnAppearing);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 center(io.DisplaySize.x - radius - margin,
                        io.DisplaySize.y - radius - margin);

    // ---- 盤面 ----
    dl->AddCircleFilled(center, radius, IM_COL32(0, 30, 20, 130), 64);
    dl->AddCircle(center, radius, IM_COL32(lineR, lineG, lineB, 200), 64, 1.5f);
    dl->AddCircle(center, radius * 0.5f, IM_COL32(lineR, lineG, lineB, 60), 48, 1.0f);
    dl->AddLine(ImVec2(center.x - radius, center.y),
                ImVec2(center.x + radius, center.y), IM_COL32(lineR, lineG, lineB, 50));
    dl->AddLine(ImVec2(center.x, center.y - radius),
                ImVec2(center.x, center.y + radius), IM_COL32(lineR, lineG, lineB, 50));

    // 自機マーカー。前方を画面の上に固定しているので常に上向きでよい
    dl->AddTriangleFilled(ImVec2(center.x, center.y - 7.0f),
                          ImVec2(center.x - 5.0f, center.y + 5.0f),
                          ImVec2(center.x + 5.0f, center.y + 5.0f),
                          IM_COL32(255, 255, 255, 230));

    // ---- 自機の向きをXZ平面のヨー角に落とす ----
    // 真上や真下を向くと前方ベクトルのXZ成分が消えて向きが定まらないので、
    // そのときは機体の上方向の逆で代用する(宙返り中に盤面が暴れないように)
    const XMMATRIX rotMat = XMMatrixRotationQuaternion(selfRot);
    const XMVECTOR fwd = XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotMat);
    float fx = XMVectorGetX(fwd);
    float fz = XMVectorGetZ(fwd);
    if (fx * fx + fz * fz < 1e-6f)
    {
        const XMVECTOR up = XMVector3TransformNormal(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), rotMat);
        fx = -XMVectorGetX(up);
        fz = -XMVectorGetZ(up);
    }
    const float yaw = atan2f(fx, fz);
    const float sy = sinf(yaw);
    const float cy = cosf(yaw);

    const float blink = 0.55f + 0.45f * sinf(static_cast<float>(ImGui::GetTime()) * 8.0f);
    const float scale = (range > 0.0001f) ? (radius / range) : 0.0f;

    for (const auto& b : blips)
    {
        const float dx = b.position.x - selfPos.x;
        const float dy = b.position.y - selfPos.y;
        const float dz = b.position.z - selfPos.z;

        // ヨーの分だけ逆回転させ、自機の前方が常に +rz(画面の上)へ来るようにする
        const float rx = cy * dx - sy * dz;
        const float rz = sy * dx + cy * dz;
        const float dist = sqrtf(rx * rx + rz * rz);

        // 高度差で色を振り分ける。脅威は赤の点滅にして最優先で気づけるようにする
        int cr = lineR, cg = lineG, cb = lineB;
        int alpha = 235;
        if (dy > altThreshold)        { cr = 110; cg = 190; cb = 255; }
        else if (dy < -altThreshold)  { cr = 255; cg = 180; cb = 90;  }
        if (b.isThreat)
        {
            cr = 255; cg = 70; cb = 70;
            alpha = static_cast<int>(120.0f + 135.0f * blink);
        }
        const ImU32 col = IM_COL32(cr, cg, cb, alpha);

        if (dist <= range)
        {
            // 範囲内: 円の中に実際の相対位置を打つ
            const ImVec2 dot(center.x + rx * scale, center.y - rz * scale);
            dl->AddCircleFilled(dot, blipSize, col, 12);

            // 高度差の目印。上にいるなら上へ、下にいるなら下へ短い線を伸ばす
            if (dy > altThreshold)
                dl->AddLine(ImVec2(dot.x, dot.y - blipSize - 1.0f),
                            ImVec2(dot.x, dot.y - blipSize - 5.0f), col, 1.5f);
            else if (dy < -altThreshold)
                dl->AddLine(ImVec2(dot.x, dot.y + blipSize + 1.0f),
                            ImVec2(dot.x, dot.y + blipSize + 5.0f), col, 1.5f);
        }
        else
        {
            // 範囲外: 位置は出せないので、円周上に方向だけを三角形で示す。
            // distはrangeより大きいと確定しているのでゼロ除算にはならない
            const float inv = 1.0f / dist;
            const ImVec2 dir(rx * inv, -rz * inv);
            const ImVec2 side(-dir.y, dir.x);
            const float tipR = radius - 2.0f;
            const ImVec2 tip(center.x + dir.x * tipR, center.y + dir.y * tipR);
            const ImVec2 base(tip.x - dir.x * arrowSize * 1.8f,
                              tip.y - dir.y * arrowSize * 1.8f);
            dl->AddTriangleFilled(tip,
                ImVec2(base.x + side.x * arrowSize, base.y + side.y * arrowSize),
                ImVec2(base.x - side.x * arrowSize, base.y - side.y * arrowSize), col);
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}
