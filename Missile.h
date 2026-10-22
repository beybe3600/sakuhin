#pragma once
#include <DirectXMath.h>
#include <vector>
#include "Enemy.h"
using namespace DirectX;

// ロックオンの進み具合。ミサイルを選んでいる間だけ進む。
// 機銃に切り替えても Locked は維持されるが、Acquiring は捨てる
// (削りかけの敵に機銃で追撃してから撃つ、という流れを壊さないため)。
enum class LockState
{
    None,       // 対象なし
    Acquiring,  // 対象を捉えている最中。progressが溜まっていく
    Locked      // 完了。撃てば追尾する
};

// 飛翔中のミサイル1発ぶん。
// Bulletと分けているのは、追尾対象と誘導の有無という状態を持つため。
struct Missile
{
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 velocity = { 0.0f, 0.0f, 0.0f };
    // 前フレームの位置。当たり判定と煙の軌跡はこことpositionを結んだ線分で扱う
    XMFLOAT3 prevPosition = { 0.0f, 0.0f, 0.0f };

    // enemiesの添字。-1なら無誘導で直進する。
    // enemiesはInit()以外で要素が動かない(eraseされず、撃破はisDestroyedフラグ)ので、
    // 添字で持っても壊れない。
    int targetIndex = -1;

    float lifeTime = 0.0f;
    int damage = 5;
};

// ロックオンと、撃ったミサイルの管理。
//
// 誘導は比例航法(Proportional Navigation)。視線の回転角速度に比例した
// 横加速度をかけることで、目標の未来位置へ自然に先回りする。
// 「絶対に追尾する」仕様だが必中ではなく、maxLateralAccelで曲がりきれないと
// 行き過ぎ(オーバーシュート)て大きく回り込んでから再突入する。
class MissileLauncher
{
public:
    // ミサイルを選んでいる間だけ呼ぶ。ロックの取得・維持・喪失をまとめて見る
    void UpdateLockOn(float dt, const XMFLOAT3& selfPos, XMVECTOR forwardDir,
                      const std::vector<Enemy>& enemies);

    // 選択中かどうかに関わらず毎フレーム呼ぶ。
    // ここを止めると、武器を切り替えた瞬間にミサイルが空中で静止する。
    void UpdateMissiles(float dt, const std::vector<Enemy>& enemies);

    // triggerPressedは「押した瞬間」。Lockedなら追尾、そうでなければ直進で撃つ
    void TryFire(bool triggerPressed, const std::vector<XMFLOAT3>& origins, XMVECTOR forwardDir);

    // 機銃へ切り替えたときに呼ぶ。確定済みロックは残し、進行中のものだけ捨てる
    void AbortAcquiring();

    void ClearLock();

    // 決着時。Result中は更新しないので、残すと空中で静止したまま描かれ続ける
    void Clear()
    {
        missiles.clear();
        ClearLock();
        for (int i = 0; i < hardpointCount; i++) hardpointLoaded[i] = true;
        reloadTimer = 0.0f;
    }

    void RemoveMissileAt(size_t index);

    const std::vector<Missile>& GetMissiles() const { return missiles; }
    LockState GetLockState() const { return lockState; }
    int   GetLockTargetIndex() const { return lockTargetIndex; }
    float GetLockProgress() const { return (lockTime > 0.0f) ? (lockTimer / lockTime) : 1.0f; }

    // 搭載中のミサイルは自機に固定なので、位置は持たずフラグだけを持つ。
    // 描画側が自機の姿勢からパイロンのワールド座標を毎フレーム求める。
    bool IsHardpointLoaded(int index) const
    {
        return (index >= 0 && index < hardpointCount) && hardpointLoaded[index];
    }
    int GetRemaining() const;
    float GetReloadProgress() const { return (reloadTime > 0.0f) ? (reloadTimer / reloadTime) : 1.0f; }

    // ===== 調整用パラメータ =====
    // デバッグウィンドウから実行中に触るため公開している(Enemyと同じ流儀)

    // ロック距離は敵のfireRange(45)より少し外に置く。
    // ロック完了までに敵の射程へ入るので、一方的に撃てる作業にならない。
    float lockRange = 140.0f;
    float loseLockRange = 180.0f;            // 一度掴んだらここまで粘る(ヒステリシス)
    float lockHalfAngle = XM_PI / 3.0f;      // 60度。真後ろの敵を拾わないための前方条件
    float loseLockHalfAngle = XM_PI * 5.0f / 12.0f;  // 75度
    float lockTime = 1.2f;                   // これだけ捉え続けるとLocked
    float lockDecayRate = 2.0f;              // 外したとき進行度が戻る速さ。即0にしない

    float fireInterval = 0.8f;
    float missileSpeed = 60.0f;
    float missileLifeTime = 10.0f;
    int   missileDamage = 5;

    // 比例航法の航法定数。大きいほど早く先回りする。実機でも3〜5程度
    float navConstant = 4.0f;

    // 横加速度の上限。これがミサイルの旋回性能そのもの。
    // 下げるほど曲がりきれず、大きくオーバーシュートするようになる
    float maxLateralAccel = 260.0f;

    // 高速なので点で当てると擦り抜ける。この距離まで寄ったら起爆する
    float proximityFuse = 4.0f;

    // 空のパイロン1本あたりの再装填時間。
    // これが無いと1ゲーム2発で打ち止めになる。
    float reloadTime = 4.0f;

private:
    // 前方コーンと距離の条件を満たしているか。取得と維持で条件を変えるため引数で受ける
    bool IsTrackable(const std::vector<Enemy>& enemies, int index,
                     XMVECTOR selfPos, XMVECTOR forward,
                     float range, float halfAngle) const;

    // 条件を満たすうち、最も画面中心に近い(角度が小さい)敵を選ぶ
    int FindTarget(const std::vector<Enemy>& enemies,
                   XMVECTOR selfPos, XMVECTOR forward) const;

    void Home(Missile& m, const Enemy& target, float dt) const;

    std::vector<Missile> missiles;
    float fireCooldown = 0.0f;
    int   hardpointIndex = 0;   // 左右の翼から交互に撃つ

    // 翼下のパイロン。残っているかどうかだけを持つ
    static constexpr int hardpointCount = 2;
    bool  hardpointLoaded[hardpointCount] = { true, true };
    float reloadTimer = 0.0f;

    LockState lockState = LockState::None;
    int   lockTargetIndex = -1;
    float lockTimer = 0.0f;

    // lockTimerが「どの敵に対して」溜まったものかを覚えておく。
    // 一瞬見失ってすぐ捉え直したときは進行度を活かしたいが、
    // 別の敵へ乗り換えたときまで引き継ぐと、溜めた進行度がそのまま
    // 別の敵のロックに化けて即Lockedになってしまう。
    int   lockTimerOwner = -1;
};
