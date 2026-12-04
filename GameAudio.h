#pragma once
#include <vector>
#include "SoundSystem.h"
#include "HitEvent.h"

// GameAudioに毎フレーム渡す「今どうなっているか」。
// GameSceneはここを埋めるだけで、どの音を鳴らすかは知らない
struct AudioFrameState
{
    bool playing             = false;  // 通常のゲームプレイ中(Phase::Playing)
    bool playerMissileFired  = false;  // このフレームに自機がミサイルを撃った
    bool enemyMissileFired   = false;  // このフレームにどれかの敵がミサイルを撃った
    bool boosting            = false;  // 自機がブースト中
};

// ゲームの出来事を音に置き換える係。「何が起きたら何を鳴らすか」はここだけに書く。
// ルールはまだ仮で、今は次の3つだけ:
//   ・自機/敵の撃墜           → Explosion
//   ・自機/敵のミサイル発射   → MissileLaunch
//   ・プレイ中の自機のブースト → Boost(鳴らし続ける)
class GameAudio
{
public:
    explicit GameAudio(SoundSystem& sound) : sound(sound) {}

    void Reset();   // GameScene::Init(リトライ含む)で呼ぶ
    void OnHitEvents(const std::vector<HitEvent>& events);
    void Update(const AudioFrameState& s);

private:
    SoundSystem& sound;
};
