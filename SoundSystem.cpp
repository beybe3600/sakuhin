#include "SoundSystem.h"
#include <Windows.h>
#include <Audio.h>      // DirectXTK。xaudio2.libのリンクもこのヘッダが指定する
#include <algorithm>
#include <string>
#include <vector>

using namespace DirectX;

namespace
{
    struct SeDef
    {
        const wchar_t* file;
        float volume;      // 素材ごとの音量の差をここで揃える
        int   maxVoices;   // 同時に鳴らせる数。超えたら一番古いものを止めて鳴らし直す。ループ音は1
        bool  loop;
    };

    // SeIdと同じ順に並べる
    const SeDef seTable[] =
    {
        { L"Assets/Sound/SE/explosion.wav",      1.0f, 4, false },  // Explosion。敵が続けて落ちても重ねて鳴らせるよう多めに
        { L"Assets/Sound/SE/missile_launch.wav", 0.8f, 4, false },  // MissileLaunch。自機と敵の分
        { L"Assets/Sound/SE/boost.wav",          0.6f, 1, true  },  // Boost
        { L"Assets/Sound/SE/gun_fire.wav",       0.7f, 1, true  },  // GunFire
    };
    static_assert(_countof(seTable) == (size_t)SeId::Count, "seTableをSeIdと同じ数・同じ順に並べる");

    std::unique_ptr<SoundEffect> LoadWave(AudioEngine* engine, const wchar_t* file)
    {
        // 素材がまだ揃っていない間も起動できるよう、無いファイルは飛ばす
        if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES)
        {
            OutputDebugStringW((std::wstring(L"[Sound] ファイルがありません: ") + file + L"\n").c_str());
            return nullptr;
        }
        try
        {
            return std::make_unique<SoundEffect>(engine, file);
        }
        catch (...)
        {
            OutputDebugStringW((std::wstring(L"[Sound] 読み込みに失敗しました: ") + file + L"\n").c_str());
            return nullptr;
        }
    }

    bool IsPlaying(SoundEffectInstance& v) { return v.GetState() == SoundState::PLAYING; }
}

struct SoundSystem::Impl
{
    struct Se
    {
        // 宣言の逆順に破棄されるので、インスタンス(voices)が元の音(effect)より先に消える
        std::unique_ptr<SoundEffect> effect;
        std::vector<std::unique_ptr<SoundEffectInstance>> voices;
        int next = 0;   // 全部鳴っていたら次に止めるもの
    };

    // engineは最後に破棄する必要があるので一番上に置く
    std::unique_ptr<AudioEngine> engine;
    Se se[(size_t)SeId::Count];
    ULONGLONG nextRetryTick = 0;   // 音声デバイスを失ったときに作り直しを試す時刻
};

SoundSystem::SoundSystem() : impl(std::make_unique<Impl>()) {}
SoundSystem::~SoundSystem() = default;

void SoundSystem::Init()
{
    AUDIO_ENGINE_FLAGS flags = AudioEngine_Default;
#ifdef _DEBUG
    flags |= AudioEngine_Debug;
#endif
    try
    {
        impl->engine = std::make_unique<AudioEngine>(flags);
    }
    catch (...)
    {
        OutputDebugStringA("[Sound] XAudio2の初期化に失敗しました。音なしで続けます\n");
        return;
    }
    if (!impl->engine->IsAudioDevicePresent())
    {
        OutputDebugStringA("[Sound] 音声デバイスがありません。音なしで続けます\n");
        return;
    }

    for (size_t i = 0; i < (size_t)SeId::Count; i++)
    {
        Impl::Se& s = impl->se[i];
        s.effect = LoadWave(impl->engine.get(), seTable[i].file);
        if (!s.effect) continue;
        const int n = seTable[i].loop ? 1 : (std::max)(1, seTable[i].maxVoices);
        for (int v = 0; v < n; v++)
            s.voices.push_back(s.effect->CreateInstance());
    }
}

void SoundSystem::Update()
{
    if (!impl->engine) return;

    // XAudio2の後始末。ヘッドホンを抜くなどして音声デバイスを失ったら、1秒ごとに作り直しを試す
    if (!impl->engine->Update() && impl->engine->IsCriticalError())
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= impl->nextRetryTick)
        {
            impl->nextRetryTick = now + 1000;
            impl->engine->Reset();
        }
    }
}

void SoundSystem::PlaySe(SeId id, float volume)
{
    Impl::Se& s = impl->se[(size_t)id];
    if (s.voices.empty() || seTable[(size_t)id].loop) return;

    // 空いている声を探す。全部鳴っていたら一番古いものを止めて使う
    int slot = -1;
    for (int i = 0; i < (int)s.voices.size(); i++)
        if (!IsPlaying(*s.voices[i])) { slot = i; break; }
    if (slot < 0)
    {
        slot = s.next;
        s.next = (s.next + 1) % (int)s.voices.size();
    }

    SoundEffectInstance& v = *s.voices[slot];
    v.Stop();
    v.SetVolume(volume * seTable[(size_t)id].volume * seVolume * masterVolume);
    v.Play();
}

void SoundSystem::SetLoop(SeId id, bool on, float volume)
{
    Impl::Se& s = impl->se[(size_t)id];
    if (s.voices.empty() || !seTable[(size_t)id].loop) return;

    SoundEffectInstance& v = *s.voices[0];
    if (!on)
    {
        if (IsPlaying(v)) v.Stop();
        return;
    }
    v.SetVolume(volume * seTable[(size_t)id].volume * seVolume * masterVolume);
    if (!IsPlaying(v)) v.Play(true);
}

void SoundSystem::StopAllSe()
{
    for (Impl::Se& s : impl->se)
        for (auto& v : s.voices) v->Stop();
}
