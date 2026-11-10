#pragma once
#include <DirectXMath.h>

// 当たり判定の結果。判定側は「何が起きたか」だけを記録し、見た目には関与しない。
// GameSceneが毎フレーム集め、エフェクト(水しぶき・火花・爆発)はこれを読んで出す。
struct HitEvent
{
    enum class Kind
    {
        BulletHitEnemy,   // 自機弾が敵に当たった
        MissileHitEnemy,  // ミサイルが敵に当たった(近接信管)
        EnemyKilled,      // 敵が撃墜された。撃墜の経路(弾・ミサイル・デバッグ操作)は問わない
        BulletHitSea,     // 自機弾が海面に落ちた
        MissileHitSea,    // ミサイルが海面に落ちた
        PlayerHit,        // 敵弾が自機に当たった
        EnemyMissileHitPlayer,  // 敵ミサイルが自機に当たった(近接信管)
        EnemyMissileEvaded,     // 敵ミサイルがロール中の自機を通過した(回避成功)
        EnemyMissileHitSea,     // 敵ミサイルが海面に落ちた
        PlayerKilled,     // 自機のHPが0になった。原因(敵弾・墜落・デバッグ操作)は問わない
        PlayerHitSea,     // 自機が海面に突っ込んだ。撃墜後の落下でも、生きたまま突っ込んでも同じ
        PlayerHitRock,    // 自機が海上の岩にぶつかった。海面と同じく、撃墜後の落下でも生きたままでも同じ
        PlayerCeilingDamage // 上限高度より上の危険空域でHPが1減った
    };

    Kind kind;
    DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };  // 当たった点(線分が箱や海面に入った点)
    DirectX::XMFLOAT3 dir = { 0.0f, 0.0f, 1.0f };  // 当てたものの進行方向(正規化済み)
    DirectX::XMFLOAT3 vel = { 0.0f, 0.0f, 0.0f };  // 当たった側の速度。撃墜なら敵の速度
    int enemyIndex = -1;                            // 敵が関わるイベントのみ
};
