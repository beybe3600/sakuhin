#pragma once
#include <algorithm>

// ミサイル回避の演出と判定。時間のうち「世界時間」と書いたものは、スローの影響を受ける秒数
struct DodgeParams
{
    float alertTime   = 3.0f;   // 着弾までこれ以下(世界時間)で警報
    float slowTime    = 0.8f;   // 着弾までこれ以下(世界時間)でスロー
    float slowScale   = 0.3f;   // スロー中の世界の速さ
    float slowIn      = 0.15f;  // 通常からスローへ落とす実時間
    float slowOut     = 0.25f;  // スローから戻す実時間
    float successTextTime = 1.2f; // 「回避成功」を出す実時間
};

enum class DodgePhase
{
    Idle,
    Alert,   // 警報だけ。世界は通常の速さ
    Slow     // スロー。ロールの合図を出す
};

struct DodgeState
{
    DodgePhase phase = DodgePhase::Idle;
    float scale = 1.0f;          // 回避スローによる世界の速さ。1が通常
    float tti = 1.0e9f;          // 最も近いミサイルの着弾までの時間(世界時間)。無ければ巨大値
    float threatPos[3] = { 0.0f, 0.0f, 0.0f };   // そのミサイルの位置(方向表示用)
    float successTimer = 0.0f;   // 「回避成功」の残り実時間
};

inline float MoveToward(float v, float target, float maxDelta)
{
    if (v < target) return (std::min)(v + maxDelta, target);
    return (std::max)(v - maxDelta, target);
}