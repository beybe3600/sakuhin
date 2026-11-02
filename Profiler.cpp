#include "Profiler.h"
#include "imgui.h"
#include <Windows.h>
#include <string.h>
#include <stdio.h>
#include <algorithm>
#include <vector>

namespace
{
    long long QpcNow()
    {
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        return c.QuadPart;
    }
}

Profiler& Profiler::Get()
{
    static Profiler instance;
    return instance;
}

void Profiler::Init(ID3D11Device* dev, ID3D11DeviceContext* ctx)
{
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    secondsPerCount = 1.0 / static_cast<double>(freq.QuadPart);
    frameStart = prevFrameStart = QpcNow();

    device = dev;
    context = ctx;
    if (!device) return;

    D3D11_QUERY_DESC dd = {};
    dd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    D3D11_QUERY_DESC td = {};
    td.Query = D3D11_QUERY_TIMESTAMP;

    for (int i = 0; i < kQueryFrames; ++i)
    {
        if (FAILED(device->CreateQuery(&dd, &disjointQuery[i])) ||
            FAILED(device->CreateQuery(&td, &gpuStartQuery[i])) ||
            FAILED(device->CreateQuery(&td, &gpuEndQuery[i])))
        {
            // 1つでも作れなければGPU計測は諦め、CPU計測だけ続ける
            Shutdown();
            device = nullptr;
            context = nullptr;
            return;
        }
    }
}

void Profiler::Shutdown()
{
    for (int i = 0; i < kQueryFrames; ++i)
    {
        if (disjointQuery[i]) { disjointQuery[i]->Release(); disjointQuery[i] = nullptr; }
        if (gpuStartQuery[i]) { gpuStartQuery[i]->Release(); gpuStartQuery[i] = nullptr; }
        if (gpuEndQuery[i])   { gpuEndQuery[i]->Release();   gpuEndQuery[i] = nullptr; }
        queryIssued[i] = false;
    }
}

int Profiler::FindOrAddSection(const char* name)
{
    for (int i = 0; i < sectionCount; ++i)
    {
        if (strcmp(sections[i].name, name) == 0) return i;
    }
    if (sectionCount >= kMaxSections) return -1;

    const int idx = sectionCount++;
    strncpy_s(sections[idx].name, name, _TRUNCATE);
    return idx;
}

void Profiler::BeginFrame()
{
    // ON/OFFの切り替えはフレームの境目でだけ効かせる。
    // 描画途中(ImGuiのチェックボックス)で切り替わると、Begin側だけ通ってEnd側が
    // 素通りする区間ができてしまうため。
    enabled = enabledRequest;

    prevFrameStart = frameStart;
    frameStart = QpcNow();
    lastFrameSeconds = static_cast<float>((frameStart - prevFrameStart) * secondsPerCount);

    depth = 0;
    for (int i = 0; i < sectionCount; ++i)
    {
        sections[i].msThisFrame = 0.0;
        sections[i].calls = 0;
    }

    if (!device) return;

    // 2フレーム前に投げたクエリなら、GPUを待たずに結果を取れる
    const int readIndex = (queryFrame + 1) % kQueryFrames;
    if (queryIssued[readIndex])
    {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj = {};
        UINT64 t0 = 0, t1 = 0;
        if (context->GetData(disjointQuery[readIndex], &dj, sizeof(dj), 0) == S_OK &&
            context->GetData(gpuStartQuery[readIndex], &t0, sizeof(t0), 0) == S_OK &&
            context->GetData(gpuEndQuery[readIndex], &t1, sizeof(t1), 0) == S_OK)
        {
            if (!dj.Disjoint && dj.Frequency != 0 && t1 > t0)
            {
                gpuMs = static_cast<double>(t1 - t0) * 1000.0 / static_cast<double>(dj.Frequency);
                gpuValid = true;
            }
            queryIssued[readIndex] = false;
        }
    }
}

void Profiler::BeginGPU()
{
    if (!device || !enabled) return;
    context->Begin(disjointQuery[queryFrame]);
    context->End(gpuStartQuery[queryFrame]);
}

void Profiler::EndGPU()
{
    if (!device || !enabled) return;
    context->End(gpuEndQuery[queryFrame]);
    context->End(disjointQuery[queryFrame]);
    queryIssued[queryFrame] = true;
}

void Profiler::EndFrame()
{
    const double frameMs = (QpcNow() - frameStart) * secondsPerCount * 1000.0;

    if (!paused)
    {
        history[historyPos] = static_cast<float>(frameMs);
        historyPos = (historyPos + 1) % kHistory;
        if (historyFilled < kHistory) ++historyFilled;
    }

    // 表示がちらつかないよう、区間の値は指数移動平均でならす
    for (int i = 0; i < sectionCount; ++i)
    {
        sections[i].msSmoothed += (sections[i].msThisFrame - sections[i].msSmoothed) * 0.1;
    }

    if (device) queryFrame = (queryFrame + 1) % kQueryFrames;
}

void Profiler::PushSection(const char* name)
{
    if (!enabled || depth >= kMaxDepth) return;

    const int idx = FindOrAddSection(name);
    if (idx < 0) return;

    stackIndex[depth] = idx;
    stackStart[depth] = QpcNow();
    ++depth;
}

void Profiler::PopSection()
{
    if (!enabled || depth <= 0) return;

    --depth;
    const int idx = stackIndex[depth];
    const double ms = (QpcNow() - stackStart[depth]) * secondsPerCount * 1000.0;
    sections[idx].msThisFrame += ms;
    sections[idx].calls += 1;
}

void Profiler::DrawImGui()
{
    // ---- 履歴から統計を出す ----
    const int n = historyFilled;
    float avg = 0.0f, worst = 0.0f, best = 0.0f, low1 = 0.0f;
    if (n > 0)
    {
        best = 1e9f;
        std::vector<float> sorted;
        sorted.reserve(n);
        for (int i = 0; i < n; ++i)
        {
            const float v = history[(historyPos - n + i + kHistory) % kHistory];
            avg += v;
            worst = (std::max)(worst, v);
            best = (std::min)(best, v);
            sorted.push_back(v);
        }
        avg /= static_cast<float>(n);

        // 1% low: 遅かった側から1%の位置。平均が良くてもカクついていればここが跳ねる
        std::sort(sorted.begin(), sorted.end());
        const int k = static_cast<int>(sorted.size()) * 99 / 100;
        low1 = sorted[(std::min)(k, static_cast<int>(sorted.size()) - 1)];
    }

    const float fpsAvg = (avg > 0.0f) ? 1000.0f / avg : 0.0f;
    const float fpsLow = (low1 > 0.0f) ? 1000.0f / low1 : 0.0f;

    // ---- 見出し ----
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.95f, 0.60f, 1.0f));
    ImGui::Text("%.1f FPS", fpsAvg);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::Text(u8"   %.2f ms / フレーム", avg);

    ImGui::Text(u8"最速 %.2f ms   最遅 %.2f ms   1%% low %.1f FPS (%.2f ms)",
                best, worst, fpsLow, low1);

    // ---- フレーム時間のグラフ ----
    // 上限は実測の最悪値と16.7msの大きい方。60fpsのラインが常に画面内に入る
    const float plotMax = (std::max)(worst * 1.1f, 16.7f);
    char overlay[64];
    sprintf_s(overlay, "frame time (ms)  0 - %.1f", plotMax);
    ImGui::PlotLines("##frameGraph", history, kHistory, historyPos,
                     overlay, 0.0f, plotMax, ImVec2(-1.0f, 80.0f));

    // ---- 60fps予算に対する使用率 ----
    const float budget60 = 16.667f;
    const float ratio = avg / budget60;
    char barText[64];
    sprintf_s(barText, u8"60fps予算の %.0f%%", ratio * 100.0f);
    ImGui::ProgressBar((std::min)(ratio, 1.0f), ImVec2(-1.0f, 0.0f), barText);
    if (ratio > 1.0f)
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), u8"60fpsに間に合っていません");

    ImGui::Spacing();
    ImGui::Checkbox(u8"計測する", &enabledRequest);
    ImGui::SameLine();
    ImGui::Checkbox(u8"グラフを止める", &paused);
    if (vsyncFlag)
    {
        ImGui::SameLine();
        ImGui::Checkbox("VSync", vsyncFlag);
        ImGui::SetItemTooltip(u8"ONだとFPSはモニタのリフレッシュレートで頭打ちになる。\n"
                              u8"素の処理速度を見たいときはOFFにする");
    }

    // ---- CPU / GPU ----
    // フレーム時間にはPresentの垂直同期待ちが混ざる。VSyncがONだと
    // ここが「余った時間」を全部吸うので、律速の判定からは外す。
    ImGui::SeparatorText("CPU / GPU");
    const double cpuMs = avg;
    double presentMs = 0.0;
    for (int i = 0; i < sectionCount; ++i)
    {
        if (strcmp(sections[i].name, kPresentSection) == 0) { presentMs = sections[i].msSmoothed; break; }
    }
    const double cpuWorkMs = (std::max)(0.0, cpuMs - presentMs);

    ImGui::Text(u8"CPU(実処理) : %.2f ms", cpuWorkMs);
    ImGui::Text(u8"VSync待ち   : %.2f ms", presentMs);
    if (device && gpuValid)
    {
        ImGui::Text(u8"GPU         : %.2f ms", gpuMs);
        if (gpuMs > cpuWorkMs * 1.15)
            ImGui::TextDisabled(u8"→ GPU律速。シェーダ・解像度・描画枚数を疑う");
        else if (cpuWorkMs > gpuMs * 1.15)
            ImGui::TextDisabled(u8"→ CPU律速。下の内訳を見る");
        else
            ImGui::TextDisabled(u8"→ CPUとGPUがほぼ拮抗");
    }
    else if (device)
    {
        ImGui::TextDisabled(u8"GPU : 計測中...");
    }
    else
    {
        ImGui::TextDisabled(u8"GPU : 計測できません(クエリ未初期化)");
    }

    // ---- 区間の内訳 ----
    ImGui::SeparatorText(u8"CPUの内訳");
    if (sectionCount == 0)
    {
        ImGui::TextDisabled(u8"PROFILE_SCOPE()で囲んだ区間がここに並びます");
        return;
    }

    // 重い順に見たいので、表示用にインデックスを並べ替える
    int order[kMaxSections];
    for (int i = 0; i < sectionCount; ++i) order[i] = i;
    std::sort(order, order + sectionCount,
              [this](int a, int b) { return sections[a].msSmoothed > sections[b].msSmoothed; });

    if (ImGui::BeginTable("sections", 4,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn(u8"区間", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableSetupColumn("ms",     ImGuiTableColumnFlags_WidthStretch, 0.18f);
        ImGui::TableSetupColumn(u8"回数", ImGuiTableColumnFlags_WidthStretch, 0.12f);
        ImGui::TableSetupColumn(u8"割合", ImGuiTableColumnFlags_WidthStretch, 0.28f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < sectionCount; ++i)
        {
            const Section& s = sections[order[i]];
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(s.name);

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%.3f", s.msSmoothed);

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%d", s.calls);

            ImGui::TableSetColumnIndex(3);
            const float frac = (cpuMs > 0.0) ? static_cast<float>(s.msSmoothed / cpuMs) : 0.0f;
            char pct[32];
            sprintf_s(pct, "%.0f%%", frac * 100.0f);
            ImGui::ProgressBar((std::min)(frac, 1.0f), ImVec2(-1.0f, 0.0f), pct);
        }
        ImGui::EndTable();
    }

    ImGui::TextDisabled(u8"※入れ子の内側も含んだ時間。合計がCPU時間を超えることがあります");
}
