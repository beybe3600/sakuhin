#pragma once
#include <memory>
#include "SoundIds.h"

// 音の再生だけを受け持つ。ゲームのこと(フェーズ・HitEventなど)は何も知らない。
// 「いつ何を鳴らすか」はGameAudioが決め、ここは言われたIDを鳴らすだけ。
//
// GameSceneはリトライのたびに作り直されるので、これはmain.cppで1つだけ作り、参照で渡す。
// こうしておくとwavを読み直さずに済む。
//
// 中身はDirectXTKのAudio(XAudio2)。Audio.hはここでは読み込まず、SoundSystem.cppに閉じ込める
class SoundSystem
{
public:
    SoundSystem();
    ~SoundSystem();
    SoundSystem(const SoundSystem&) = delete;
    SoundSystem& operator=(const SoundSystem&) = delete;

    // 音声デバイスの初期化とwavの読み込み。
    // デバイスが無い・ファイルが無いときも止まらず、その音だけ鳴らない状態で動く
    void Init();
    // 毎フレーム1回。XAudio2の後始末と、音声デバイスを失ったときの作り直し
    void Update();

    // 一回きりの効果音。volumeは表の音量に掛ける倍率
    void PlaySe(SeId id, float volume = 1.0f);
    // ループ音。毎フレーム呼んでよい。onの間だけ鳴り、音量は呼ぶたびに更新する
    void SetLoop(SeId id, bool on, float volume = 1.0f);
    void StopAllSe();

    // ---- 音量(0～1) ----
    float masterVolume = 1.0f;
    float seVolume     = 0.8f;

private:
    struct Impl;                 // DirectXTKの型をヘッダに出さないため、中身はcppで定義する
    std::unique_ptr<Impl> impl;
};
