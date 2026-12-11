#include "GameAudio.h"

void GameAudio::Reset()
{
    // リトライでGameSceneが作り直されても、前の回のループ音が残らないようにする
    sound.SetLoop(SeId::Boost, false);
    sound.SetLoop(SeId::GunFire, false);
}

void GameAudio::OnHitEvents(const std::vector<HitEvent>& events)
{
    for (const HitEvent& ev : events)
    {
        switch (ev.kind)
        {
        case HitEvent::Kind::EnemyKilled:
        case HitEvent::Kind::PlayerKilled:
            sound.PlaySe(SeId::Explosion);
            break;
        default:
            break;
        }
    }
}

void GameAudio::Update(const AudioFrameState& s)
{
    // 同じフレームに何機撃っても1回だけ鳴らす(重ねると音が割れるため)
    if (s.playerMissileFired || s.enemyMissileFired)
        sound.PlaySe(SeId::MissileLaunch);

    // 状態を毎フレーム見て鳴らす/止めるので、撃墜やリザルトへ移った瞬間に自然に止まる
    sound.SetLoop(SeId::Boost, s.playing && s.boosting);
    sound.SetLoop(SeId::GunFire, s.playing && s.gunFiring);
}
