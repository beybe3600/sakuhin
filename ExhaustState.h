#pragma once

// 噴射炎1本ぶんの「今の状態」。機体ごとに1つ持つ。
// GPU資源は持たないので、コピーしてよい(Enemyをvectorに入れても安全)。
// 状態を進める計算と描画は ExhaustCone が行う。ここは値を持つだけ
struct ExhaustState
{
    float currentLength = 0.0f;
    float elapsed       = 0.0f;
    float spool         = 0.0f;   // エンジンの回り具合 0〜1。throttleを遅れて追う
    float startHoldTime = 0.0f;   // 炎が消えている状態で入力が続いている時間
    float flickerPhase  = 0.0f;   // ちらつきの位相。機体ごとにずらし、揃って点滅しないようにする
};
