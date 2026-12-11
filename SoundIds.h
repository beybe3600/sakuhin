#pragma once

// 鳴らす音の一覧。ゲームの処理はこのIDだけを知っていればよい。
// ファイル名・音量・同時発音数はSoundSystem.cppの表(seTable)で決める。
// 音を増やすときは、ここと表の両方に同じ順で足す(static_assertで数だけは確かめている)
enum class SeId
{
    Explosion,      // 撃墜(自機・敵)
    MissileLaunch,  // ミサイルの発射(自機・敵)
    Boost,          // 自機のブースト中(ループ)
    GunFire,        // 自機の機銃を撃っている間(ループ)

    Count
};
