#include "Platform/Audio.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <SDL3_mixer/SDL_mixer.h>

#include "Core/Paths.h"

namespace vc::platform
{
    namespace
    {
        constexpr int kSfxTrackCount = 8;          // 동시에 날 수 있는 효과음 수
        constexpr const char* kSfxTag = "sfx";     // 효과음 트랙에 붙이는 이름표 (버스 볼륨을 한 번에)
        constexpr const char* kAmbientTag = "ambient";
        constexpr const char* kMusicTag = "music";
        constexpr float kSilentGain = 0.002f;      // 이보다 작으면 안 들린다고 보고 루프를 잠시 멈춘다 (CPU 절약)
    }

    void Audio::ApplyPan(MIX_Track* track, float pan)
    {
        pan = std::clamp(pan, -1.0f, 1.0f);
        if (std::abs(pan) < 0.01f)
        {
            MIX_SetTrackStereo(track, nullptr);   // 가운데: 원래 소리 그대로
            return;
        }
        // 같은 크기로 들리게 좌우를 나눈다 (equal-power: 가운데에서 각 0.707)
        const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;   // 0 ~ π/2
        const MIX_StereoGains gains{ std::cos(angle) * 1.414f, std::sin(angle) * 1.414f };
        MIX_SetTrackStereo(track, &gains);
    }

    Audio::~Audio()
    {
        Shutdown();
    }

    bool Audio::Init()
    {
        if (m_mixer) return true;

        // 소리가 안 돼도 게임은 돌아야 하므로 SDL_Init과 따로 켠다
        if (!SDL_WasInit(SDL_INIT_AUDIO))
        {
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
            {
                SDL_Log("[audio] SDL audio init failed (sound off): %s", SDL_GetError());
                return false;
            }
            m_audioSubsystem = true;
        }

        if (!MIX_Init())
        {
            SDL_Log("[audio] MIX_Init failed (sound off): %s", SDL_GetError());
            Shutdown();
            return false;
        }
        m_mixInit = true;

        m_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);   // 기본 스피커, 형식은 장치에 맞춤
        if (!m_mixer)
        {
            SDL_Log("[audio] MIX_CreateMixerDevice failed (sound off): %s", SDL_GetError());
            Shutdown();
            return false;
        }

        for (int i = 0; i < kSfxTrackCount; ++i)
        {
            MIX_Track* track = MIX_CreateTrack(m_mixer);
            if (!track) break;
            MIX_TagTrack(track, kSfxTag);
            m_sfxTracks.push_back(track);
        }
        for (MIX_Track*& deck : m_musicDecks)
        {
            deck = MIX_CreateTrack(m_mixer);
            if (deck) MIX_TagTrack(deck, kMusicTag);
        }
        return true;
    }

    void Audio::Shutdown()
    {
        if (m_mixer)
        {
            MIX_DestroyMixer(m_mixer);   // 트랙도 함께 지워진다
            m_mixer = nullptr;
        }
        m_sfxTracks.clear();
        m_chains.clear();
        m_loops.clear();
        for (int i = 0; i < kMusicDeckCount; ++i)
        {
            m_musicDecks[i] = nullptr;   // 믹서와 함께 지워졌다
            m_musicDeckGain[i] = -1.0f;
        }
        for (MIX_Audio* music : m_music)
        {
            if (music) MIX_DestroyAudio(music);
        }
        m_music.clear();
        m_musicVolume = -1.0f;
        for (auto& [id, sound] : m_sounds)
        {
            if (sound.audio) MIX_DestroyAudio(sound.audio);
        }
        m_sounds.clear();
        for (auto& [path, audio] : m_loopAudio)
        {
            if (audio) MIX_DestroyAudio(audio);
        }
        m_loopAudio.clear();
        m_allPaused = false;
        m_ambientVolume = -1.0f;

        if (m_mixInit)
        {
            MIX_Quit();
            m_mixInit = false;
        }
        if (m_audioSubsystem)
        {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            m_audioSubsystem = false;
        }
        m_masterVolume = -1.0f;
        m_sfxVolume = -1.0f;
    }

    bool Audio::LoadSound(const std::string& id, const std::string& path, float volume, double minGapSec,
        const std::string& then, double thenDelaySec)
    {
        if (!m_mixer) return false;
        if (!std::filesystem::exists(core::PathFromUtf8(path)))   // 아직 소리 파일을 안 넣었으면 조용히 건너뛴다
        {
            SDL_Log("[audio] missing sound file for '%s'", id.c_str());
            return false;
        }

        MIX_Audio* audio = MIX_LoadAudio(m_mixer, path.c_str(), true);   // 효과음은 짧으니 미리 풀어 둔다
        if (!audio)
        {
            SDL_Log("[audio] failed to load '%s': %s", id.c_str(), SDL_GetError());
            return false;
        }

        Sound& sound = m_sounds[id];
        if (sound.audio) MIX_DestroyAudio(sound.audio);   // 같은 id를 다시 등록하면 교체
        sound.audio = audio;
        sound.volume = std::clamp(volume, 0.0f, 2.0f);
        sound.minGapSec = std::max(0.0, minGapSec);
        sound.then = (then == id) ? std::string{} : then;   // 자기 자신을 이으면 끝없이 돌아서 막는다
        sound.thenDelaySec = std::max(0.0, thenDelaySec);
        return true;
    }

    MIX_Track* Audio::PickSfxTrack()
    {
        if (m_sfxTracks.empty()) return nullptr;
        const int count = static_cast<int>(m_sfxTracks.size());
        for (int n = 0; n < count; ++n)
        {
            const int i = (m_nextTrack + n) % count;
            if (!MIX_TrackPlaying(m_sfxTracks[i]))
            {
                m_nextTrack = (i + 1) % count;
                return m_sfxTracks[i];
            }
        }
        MIX_Track* oldest = m_sfxTracks[m_nextTrack];   // 다 바쁘면 차례가 된 트랙을 끊고 쓴다
        m_nextTrack = (m_nextTrack + 1) % count;
        return oldest;
    }

    void Audio::Play(std::string_view id, float pan)
    {
        if (!m_mixer) return;
        const auto it = m_sounds.find(std::string(id));
        if (it == m_sounds.end() || !it->second.audio) return;

        Sound& sound = it->second;
        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
        if (now - sound.lastPlayed < sound.minGapSec) return;
        sound.lastPlayed = now;

        MIX_Track* track = PickSfxTrack();
        if (!track) return;

        MIX_SetTrackAudio(track, sound.audio);
        MIX_SetTrackGain(track, sound.volume);
        ApplyPan(track, pan);
        if (!MIX_PlayTrack(track, 0))
        {
            SDL_Log("[audio] play failed '%s': %s", it->first.c_str(), SDL_GetError());
            return;
        }

        std::erase_if(m_chains, [track](const Chain& c) { return c.track == track; });   // 이 트랙을 기다리던 옛 이음은 무효
        if (!sound.then.empty())
        {
            m_chains.push_back(Chain{ track, sound.then, pan, sound.thenDelaySec, -1.0 });
        }
    }

    void Audio::Update()
    {
        if (!m_mixer || m_allPaused || m_chains.empty()) return;
        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

        std::vector<std::pair<std::string, float>> ready;   // Play가 m_chains를 바꾸므로 모아 두었다가 튼다
        for (Chain& chain : m_chains)
        {
            if (chain.readyAt < 0.0 && !MIX_TrackPlaying(chain.track) && !MIX_TrackPaused(chain.track))
            {
                chain.readyAt = now + chain.delaySec;   // 앞 소리가 끝났다
            }
            if (chain.readyAt >= 0.0 && now >= chain.readyAt)
            {
                ready.emplace_back(chain.next, chain.pan);
                chain.track = nullptr;   // 지울 표시
            }
        }
        std::erase_if(m_chains, [](const Chain& c) { return c.track == nullptr; });
        for (const auto& [id, pan] : ready) Play(id, pan);
    }

    MIX_Audio* Audio::LoadLoopAudio(const std::string& path)
    {
        if (const auto it = m_loopAudio.find(path); it != m_loopAudio.end()) return it->second;   // 이미 읽은 파일

        if (!std::filesystem::exists(core::PathFromUtf8(path)))
        {
            SDL_Log("[audio] missing loop file: %s", path.c_str());
            return nullptr;
        }
        // 앰비언트는 길 수 있으니 미리 풀지 않고 재생하면서 읽는다 (메모리 절약)
        MIX_Audio* audio = MIX_LoadAudio(m_mixer, path.c_str(), false);
        if (!audio)
        {
            SDL_Log("[audio] failed to load loop %s: %s", path.c_str(), SDL_GetError());
            return nullptr;
        }
        m_loopAudio[path] = audio;
        return audio;
    }

    int Audio::AddLoop(const std::vector<std::string>& paths, bool repeat)
    {
        if (!m_mixer) return -1;

        Loop loop;
        for (const std::string& path : paths)
        {
            if (MIX_Audio* audio = LoadLoopAudio(path)) loop.variants.push_back(audio);   // 없는 파일은 빠진다
        }
        if (loop.variants.empty()) return -1;

        MIX_Track* track = MIX_CreateTrack(m_mixer);
        if (!track) return -1;
        MIX_TagTrack(track, kAmbientTag);
        MIX_SetTrackGain(track, 0.0f);
        loop.track = track;
        loop.repeat = repeat;
        loop.gain = 0.0f;

        if (repeat)   // 끝없이 도는 루프: 지금 바로 틀어 두고 멈춰 둔다 (SetLoop가 소리를 키울 때 잇는다)
        {
            MIX_SetTrackAudio(track, loop.variants[0]);
            const SDL_PropertiesID options = SDL_CreateProperties();
            SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
            const bool playing = MIX_PlayTrack(track, options);
            SDL_DestroyProperties(options);
            if (!playing)
            {
                SDL_Log("[audio] loop play failed %s: %s", paths.front().c_str(), SDL_GetError());
                MIX_DestroyTrack(track);
                return -1;
            }
            MIX_PauseTrack(track);
            loop.paused = true;
        }
        // 한 번씩 트는 것(repeat = false)은 PlayOnce를 부를 때까지 서 있는다

        m_loops.push_back(loop);
        return static_cast<int>(m_loops.size()) - 1;
    }

    int Audio::GetVariantCount(int index) const
    {
        if (index < 0 || index >= static_cast<int>(m_loops.size())) return 0;
        return static_cast<int>(m_loops[index].variants.size());
    }

    bool Audio::PlayOnce(int index, int variant)
    {
        if (!m_mixer || m_allPaused || index < 0 || index >= static_cast<int>(m_loops.size())) return false;
        Loop& loop = m_loops[index];
        if (loop.repeat || variant < 0 || variant >= static_cast<int>(loop.variants.size())) return false;

        MIX_SetTrackAudio(loop.track, loop.variants[variant]);
        MIX_SetTrackGain(loop.track, std::max(0.0f, loop.gain));
        if (!MIX_PlayTrack(loop.track, 0))
        {
            SDL_Log("[audio] play once failed: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    bool Audio::IsBusy(int index) const
    {
        if (index < 0 || index >= static_cast<int>(m_loops.size())) return false;
        MIX_Track* track = m_loops[index].track;
        return MIX_TrackPlaying(track) || MIX_TrackPaused(track);   // 창이 숨어 멈춘 동안도 "아직 끝나지 않음"
    }

    void Audio::SetLoop(int index, float gain, float pan)
    {
        if (!m_mixer || index < 0 || index >= static_cast<int>(m_loops.size())) return;
        Loop& loop = m_loops[index];
        gain = std::max(0.0f, gain);

        if (gain < kSilentGain)
        {
            if (!loop.repeat)
            {
                // 한 번씩 트는 소리: 안 들릴 만큼 작아졌으면 끊는다 (다음에 처음부터 다시)
                if (MIX_TrackPlaying(loop.track)) MIX_StopTrack(loop.track, 0);
            }
            else if (!loop.paused)
            {
                MIX_PauseTrack(loop.track);
                loop.paused = true;
            }
            loop.gain = 0.0f;
            return;
        }

        if (std::abs(gain - loop.gain) > 0.001f)
        {
            MIX_SetTrackGain(loop.track, gain);
            loop.gain = gain;
        }
        if (std::abs(pan - loop.pan) > 0.01f)
        {
            ApplyPan(loop.track, pan);
            loop.pan = pan;
        }
        if (loop.repeat && loop.paused && !m_allPaused)
        {
            MIX_ResumeTrack(loop.track);
            loop.paused = false;
        }
    }

    void Audio::PauseAll()
    {
        if (!m_mixer || m_allPaused) return;
        MIX_PauseAllTracks(m_mixer);
        m_allPaused = true;
    }

    void Audio::ResumeAll()
    {
        if (!m_mixer || !m_allPaused) return;
        m_allPaused = false;
        MIX_ResumeAllTracks(m_mixer);
        // 소리가 0이라 멈춰 뒀던 루프는 다시 멈춘다 (다음 SetLoop가 필요하면 잇는다)
        for (Loop& loop : m_loops)
        {
            if (loop.repeat && loop.paused) MIX_PauseTrack(loop.track);
        }
        // 사용자가 멈춘 음악도 다시 멈춘다
        for (int i = 0; i < kMusicDeckCount; ++i)
        {
            if (m_musicDeckPaused[i] && m_musicDecks[i]) MIX_PauseTrack(m_musicDecks[i]);
        }
    }

    void Audio::PauseMusic(int deck)
    {
        if (!m_mixer || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return;
        if (MIX_TrackPlaying(m_musicDecks[deck])) MIX_PauseTrack(m_musicDecks[deck]);
        m_musicDeckPaused[deck] = true;
    }

    float Audio::GetMusicProgress(int deck) const
    {
        if (!m_mixer || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return -1.0f;
        const int song = m_musicDeckSong[deck];
        if (song < 0 || song >= static_cast<int>(m_music.size()) || !m_music[song] || !IsMusicBusy(deck)) return -1.0f;
        MIX_Track* track = m_musicDecks[deck];
        const Sint64 durationFrames = MIX_GetAudioDuration(m_music[song]);
        if (durationFrames <= 0) return -1.0f;   // 길이를 모름 (스트리밍 등)
        const Sint64 durationMs = MIX_AudioFramesToMS(m_music[song], durationFrames);
        const Sint64 positionMs = MIX_TrackFramesToMS(track, MIX_GetTrackPlaybackPosition(track));
        if (durationMs <= 0 || positionMs < 0) return -1.0f;
        return std::clamp(static_cast<float>(positionMs) / static_cast<float>(durationMs), 0.0f, 1.0f);
    }

    void Audio::ResumeMusic(int deck)
    {
        if (!m_mixer || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return;
        m_musicDeckPaused[deck] = false;
        if (!m_allPaused && MIX_TrackPaused(m_musicDecks[deck])) MIX_ResumeTrack(m_musicDecks[deck]);
    }

    int Audio::LoadMusic(const std::string& path)
    {
        if (!m_mixer) return -1;
        if (!std::filesystem::exists(core::PathFromUtf8(path)))
        {
            SDL_Log("[audio] missing music file: %s", path.c_str());
            return -1;
        }
        MIX_Audio* music = MIX_LoadAudio(m_mixer, path.c_str(), false);   // 곡은 길어서 재생하면서 푼다
        if (!music)
        {
            SDL_Log("[audio] failed to load music %s: %s", path.c_str(), SDL_GetError());
            return -1;
        }
        // 닫아 둔 빈 자리가 있으면 거기에 (곡을 틀 때마다 열고 닫으니 목록이 끝없이 늘지 않게)
        for (int i = 0; i < static_cast<int>(m_music.size()); ++i)
        {
            if (!m_music[i])
            {
                m_music[i] = music;
                return i;
            }
        }
        m_music.push_back(music);
        return static_cast<int>(m_music.size()) - 1;
    }

    void Audio::UnloadMusic(int music)
    {
        if (music < 0 || music >= static_cast<int>(m_music.size()) || !m_music[music]) return;
        for (int i = 0; i < kMusicDeckCount; ++i)
        {
            if (m_musicDeckSong[i] != music || !m_musicDecks[i]) continue;
            MIX_StopTrack(m_musicDecks[i], 0);
            MIX_SetTrackAudio(m_musicDecks[i], nullptr);
            m_musicDeckSong[i] = -1;
            m_musicDeckPaused[i] = false;
        }
        MIX_DestroyAudio(m_music[music]);
        m_music[music] = nullptr;
    }

    bool Audio::PlayMusic(int deck, int music)
    {
        if (!m_mixer || m_allPaused || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return false;
        if (music < 0 || music >= static_cast<int>(m_music.size()) || !m_music[music]) return false;

        MIX_Track* track = m_musicDecks[deck];
        MIX_SetTrackAudio(track, m_music[music]);
        MIX_SetTrackGain(track, 0.0f);   // 크기는 MusicPlayer가 서서히 올린다
        m_musicDeckGain[deck] = 0.0f;
        m_musicDeckPaused[deck] = false;
        m_musicDeckSong[deck] = music;
        if (!MIX_PlayTrack(track, 0))
        {
            SDL_Log("[audio] music play failed: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    void Audio::SetMusicGain(int deck, float gain)
    {
        if (!m_mixer || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return;
        gain = std::max(0.0f, gain);
        if (std::abs(gain - m_musicDeckGain[deck]) < 0.001f) return;
        MIX_SetTrackGain(m_musicDecks[deck], gain);
        m_musicDeckGain[deck] = gain;
    }

    void Audio::StopMusic(int deck)
    {
        if (!m_mixer || deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return;
        MIX_StopTrack(m_musicDecks[deck], 0);
        m_musicDeckPaused[deck] = false;
    }

    bool Audio::IsMusicBusy(int deck) const
    {
        if (deck < 0 || deck >= kMusicDeckCount || !m_musicDecks[deck]) return false;
        return MIX_TrackPlaying(m_musicDecks[deck]) || MIX_TrackPaused(m_musicDecks[deck]);
    }

    void Audio::SetMusicVolume(float volume)
    {
        volume = std::clamp(volume, 0.0f, 1.0f);
        if (!m_mixer || volume == m_musicVolume) return;
        MIX_SetTagGain(m_mixer, kMusicTag, volume);
        m_musicVolume = volume;
    }

    void Audio::SetAmbientVolume(float volume)
    {
        volume = std::clamp(volume, 0.0f, 1.0f);
        if (!m_mixer || volume == m_ambientVolume) return;
        MIX_SetTagGain(m_mixer, kAmbientTag, volume);
        m_ambientVolume = volume;
    }

    void Audio::SetMasterVolume(float volume)
    {
        volume = std::clamp(volume, 0.0f, 1.0f);
        if (!m_mixer || volume == m_masterVolume) return;
        MIX_SetMixerGain(m_mixer, volume);
        m_masterVolume = volume;
    }

    void Audio::SetSfxVolume(float volume)
    {
        volume = std::clamp(volume, 0.0f, 1.0f);
        if (!m_mixer || volume == m_sfxVolume) return;
        MIX_SetTagGain(m_mixer, kSfxTag, volume);
        m_sfxVolume = volume;
    }
}
