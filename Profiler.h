#pragma once
#include <d3d11.h>

// フレーム時間・FPS・区間ごとのCPU時間・GPU時間をまとめて測る計測器。
//
// 使い方:
//   main.cpp   ... ループ先頭で BeginFrame()、Present後に EndFrame()
//   測りたい所 ... PROFILE_SCOPE(u8"名前"); で囲む(スコープを抜けると自動で止まる)
//
// 区間は「入れ子の内側も含めた時間(inclusive)」で記録する。
// 同じ名前を1フレームに何度呼んでも合算され、呼び出し回数も数える。
class Profiler
{
public:
    static Profiler& Get();

    static constexpr int kMaxSections = 32;   // 登録できる区間の数
    static constexpr int kHistory = 240;      // グラフの履歴。60fpsで約4秒ぶん
    static constexpr int kMaxDepth = 16;      // 入れ子の深さ上限

    // Present待ちだけは「CPUが働いている時間」から差し引きたいので、
    // 名前を決め打ちにして特別扱いする
    static constexpr const char* kPresentSection = u8"Present(VSync待ち)";

    // GPU計測用のクエリを作る。deviceがnullptrならGPU計測だけ無効になる
    void Init(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();

    void BeginFrame();   // フレーム開始。前回のBeginFrameからの経過を1フレームとして扱う
    void EndFrame();     // フレーム終了。GPUクエリの回収もここで行う

    // 描画命令を積み始める前と、Presentの直前で呼ぶ
    void BeginGPU();
    void EndGPU();

    void PushSection(const char* name);
    void PopSection();

    void DrawImGui();    // 計測結果をImGuiに出す(Begin/Endは呼ばない。タブの中身として使う)

    // 直近フレームの秒数。main.cppのdtとして使える(QueryPerformanceCounter精度)
    float GetLastFrameSeconds() const { return lastFrameSeconds; }

    bool  enabled = true;         // 実際に計測しているか(フレーム境界でのみ更新)
    bool  enabledRequest = true;  // UIからの要求。次のBeginFrameで反映される
    bool* vsyncFlag = nullptr;    // RendererのVSyncフラグを指すとUIから切り替えられる

private:
    Profiler() = default;

    struct Section
    {
        char   name[32] = {};
        double msThisFrame = 0.0;   // このフレームの合計
        double msSmoothed = 0.0;    // 表示用に平滑化した値
        int    calls = 0;
    };

    int FindOrAddSection(const char* name);

    Section     sections[kMaxSections];
    int         sectionCount = 0;

    long long   stackStart[kMaxDepth] = {};
    int         stackIndex[kMaxDepth] = {};
    int         depth = 0;

    long long   frameStart = 0;
    long long   prevFrameStart = 0;
    double      secondsPerCount = 0.0;
    float       lastFrameSeconds = 0.0f;

    float       history[kHistory] = {};   // フレーム時間(ms)の履歴
    int         historyPos = 0;
    int         historyFilled = 0;
    bool        paused = false;           // グラフを止めて読みたいとき

    // ---- GPU計測(タイムスタンプクエリ) ----
    // GPUは数フレーム遅れて結果が出るので、3フレームぶんを持ち回して待ちを作らない
    static constexpr int kQueryFrames = 3;
    ID3D11Device*        device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ID3D11Query*         disjointQuery[kQueryFrames] = {};
    ID3D11Query*         gpuStartQuery[kQueryFrames] = {};
    ID3D11Query*         gpuEndQuery[kQueryFrames] = {};
    bool                 queryIssued[kQueryFrames] = {};
    int                  queryFrame = 0;
    double               gpuMs = 0.0;
    bool                 gpuValid = false;
};

// スコープを抜けたら自動で計測を閉じる補助クラス
struct ProfileScopeGuard
{
    explicit ProfileScopeGuard(const char* name) { Profiler::Get().PushSection(name); }
    ~ProfileScopeGuard() { Profiler::Get().PopSection(); }
};

#define PROFILE_CONCAT_INNER(a, b) a##b
#define PROFILE_CONCAT(a, b) PROFILE_CONCAT_INNER(a, b)

// スコープ全体を測るとき
#define PROFILE_SCOPE(name) ProfileScopeGuard PROFILE_CONCAT(profileScope_, __LINE__)(name)

// 既存コードを{}で囲み直したくないとき。必ず対で書く
#define PROFILE_BEGIN(name) Profiler::Get().PushSection(name)
#define PROFILE_END()       Profiler::Get().PopSection()
