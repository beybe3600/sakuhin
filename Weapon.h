#pragma once
#include <DirectXMath.h>
#include <vector>
#include "Bullet.h"   // Bulletの定義をここから取得
#include "Enemy.h"
using namespace DirectX;

class Weapon
{
public:
    void Update(float dt, bool triggerHeld, const std::vector<XMFLOAT3>& origins,
        XMVECTOR forwardDir, const std::vector<Enemy>& enemies);
    const std::vector<Bullet>& GetBullets() const { return bullets; }
    // このフレームに弾を撃ったか。見た目(発射炎・煙)を出すためにGameSceneが読む
    bool FiredThisFrame() const { return firedThisFrame; }
    void RemoveBulletAt(size_t index);

    // 決着時に飛んでいる弾を消す。
    // Result中は弾を更新しないため、残すと空中で静止したまま描かれ続ける。
    void Clear() { bullets.clear(); }

    // ===== 調整用パラメータ =====
    // デバッグウィンドウから実行中に触るため公開している(Enemyと同じ流儀)
    float fireInterval = 0.07f;
    // 自機のブースト(90)を大きく上回ること。弾は機体の速度を引き継がないので、
    // ここが近いとダッシュ中に自分の弾を追い越してしまう
    float bulletSpeed = 220.0f;
    float bulletLifeTime = 3.0f;
    int bulletDamage = 1;

    // ホーミングは「照準補正」の域にとどめる。
    // 強くするとミサイルとの差別化が消えるので旋回率は低く抑える。
    // 逆に半径を削ると「近いのに曲がらない」不連続な体感になるため、半径は残す。
    float homingRadius = 40.0f;
    float homingTurnRate = XM_PI * 1.0f;   // 180度/秒

private:
    void Fire(const std::vector<XMFLOAT3>& origins, XMVECTOR forwardDir);
    void UpdateMovement(float dt, const std::vector<Enemy>& enemies);
    std::vector<Bullet> bullets;
    float fireCooldown = 0.0f;
    bool firedThisFrame = false;
};