#include "Presentation/Sound/MusicPlayer.h"

#include <algorithm>
#include <filesystem>

#include <SDL3/SDL.h>

#include "Core/Paths.h"
#include "Platform/Audio.h"
#include "Presentation/Sound/SoundScape.h"   // NightWeight

namespace vc::presentation
{
    namespace
    {
        constexpr float kSkipFadeSec = 1.2f;   // [다음 곡] · 목록 바꾸기: 기다리지 않게 빠르게 겹쳐 바꾼다

        // 내 폴더: 직접 고른 음악이니 곡 사이에 거의 쉬지 않는다
        MusicDef FolderDef()
        {
            MusicDef def;
            def.gapMinSec = 1.0f;
            def.gapMaxSec = 2.0f;
            def.firstDelaySec = 0.0f;
            def.fadeSec = 2.0f;
            return def;
        }

        // 경로에서 곡 이름: 폴더 · 확장자를 뺀다 (UTF-8 그대로 자른다)
        std::string TitleFromPath(std::string name)
        {
            const size_t slash = name.find_last_of("/\\");
            if (slash != std::string::npos) name.erase(0, slash + 1);
            const size_t dot = name.find_last_of('.');
            if (dot != std::string::npos && dot > 0) name.erase(dot);
            return name;
        }
    }

    void MusicPlayer::Init(platform::Audio& audio, MusicDef def)
    {
        (void)audio;   // 곡은 틀 때 연다
        m_defaultDef = std::move(def);
        m_defaultDef.fadeSec = std::max(0.1f, m_defaultDef.fadeSec);
        m_defaultTracks.clear();
        for (const MusicTrackDef& trackDef : m_defaultDef.tracks)
        {
            Track track;
            track.path = core::AssetPath(trackDef.file);
            std::error_code ec;
            if (!std::filesystem::exists(core::PathFromUtf8(track.path), ec))   // 파일이 없으면 그 곡만 빠진다
            {
                SDL_Log("[audio] missing music file: %s", track.path.c_str());
                continue;
            }
            track.title = trackDef.title.empty() ? TitleFromPath(trackDef.file) : trackDef.title;
            track.time = trackDef.time;
            track.volume = trackDef.volume;
            m_defaultTracks.push_back(std::move(track));
        }

        m_tracks = m_defaultTracks;
        m_def = m_defaultDef;
        m_usingFolder = false;
        m_waitLeft = std::max(0.0f, m_def.firstDelaySec);
        m_current = 0;
        m_lastTrack = -1;
        for (Deck& deck : m_decks) deck = Deck{};
    }

    // ───────── 곡 목록 ─────────

    void MusicPlayer::UseDefault(platform::Audio& audio)
    {
        if (!m_usingFolder) return;
        m_usingFolder = false;
        SwitchTracks(audio, m_defaultTracks, m_defaultDef);
    }

    void MusicPlayer::UseFolder(platform::Audio& audio, const std::vector<std::string>& files)
    {
        std::vector<Track> tracks;
        tracks.reserve(files.size());
        for (const std::string& file : files)
        {
            Track track;
            track.path = file;
            track.title = TitleFromPath(file);
            tracks.push_back(std::move(track));
        }
        m_usingFolder = true;
        SwitchTracks(audio, std::move(tracks), FolderDef());
    }

    void MusicPlayer::SwitchTracks(platform::Audio& audio, std::vector<Track> tracks, const MusicDef& def)
    {
        m_tracks = std::move(tracks);
        m_def = def;
        m_lastTrack = -1;
        for (Deck& deck : m_decks) deck.track = -1;   // 틀던 곡은 옛 목록 것: 이제 내려가기만 한다

        if (m_paused)
        {
            // 멈춘 동안 바꿨다: 옛 곡은 바로 닫고, 재생을 누르면 새 목록에서 시작
            for (int i = 0; i < platform::Audio::kMusicDeckCount; ++i) ReleaseDeck(audio, i);
            m_waitLeft = 0.0;
            return;
        }
        int track = PickTrack(m_night);
        if (track < 0) track = PickTrack(!m_night);
        if (track >= 0)
        {
            CrossfadeTo(audio, track, kSkipFadeSec);
            return;
        }
        for (Deck& deck : m_decks) deck.fadeTarget = 0.0f;   // 틀 곡이 없으면 지금 곡만 내린다
        m_waitLeft = 0.0;
    }

    bool MusicPlayer::AllTracksFailed() const
    {
        if (m_tracks.empty()) return false;
        return std::all_of(m_tracks.begin(), m_tracks.end(), [](const Track& t) { return t.failed; });
    }

    // ───────── 고르기 · 틀기 ─────────

    bool MusicPlayer::Fits(int track, bool night) const
    {
        if (track < 0 || track >= static_cast<int>(m_tracks.size())) return true;
        switch (m_tracks[track].time)
        {
        case SoundTime::Day:   return !night;
        case SoundTime::Night: return night;
        default:               return true;
        }
    }

    int MusicPlayer::PickTrack(bool night)
    {
        std::vector<int> candidates;
        for (int i = 0; i < static_cast<int>(m_tracks.size()); ++i)
        {
            if (!m_tracks[i].failed && Fits(i, night)) candidates.push_back(i);
        }
        if (candidates.size() > 1) std::erase(candidates, m_lastTrack);   // 같은 곡이 연달아 나오지 않게
        if (candidates.empty()) return -1;
        return candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(m_rng)];
    }

    bool MusicPlayer::StartOn(platform::Audio& audio, int deck, int track, float fadeSec)
    {
        ReleaseDeck(audio, deck);
        Track& def = m_tracks[track];
        const int music = audio.LoadMusic(def.path);   // 곡은 틀 때 연다 (mp3는 여는 데 잠깐 걸릴 수 있다)
        if (music < 0 || !audio.PlayMusic(deck, music))
        {
            if (music >= 0) audio.UnloadMusic(music);
            SDL_Log("[audio] music skipped (cannot open/play): %s", def.path.c_str());
            def.failed = true;
            return false;
        }
        Deck& d = m_decks[deck];
        d.music = music;
        d.track = track;
        d.title = def.title;
        d.volume = def.volume;
        d.fade = 0.0f;
        d.fadeTarget = 1.0f;
        d.fadeSec = fadeSec;
        m_lastTrack = track;
        return true;
    }

    void MusicPlayer::ReleaseDeck(platform::Audio& audio, int deck)
    {
        Deck& d = m_decks[deck];
        if (!d.Busy()) return;
        audio.StopMusic(deck);
        audio.UnloadMusic(d.music);
        d = Deck{};
    }

    void MusicPlayer::CrossfadeTo(platform::Audio& audio, int track, float fadeSec)
    {
        Deck& current = m_decks[m_current];
        if (!current.Busy())   // 쉬는 중: 지금 덱에서 바로
        {
            if (!StartOn(audio, m_current, track, fadeSec)) ScheduleGap();
            return;
        }
        current.fadeTarget = 0.0f;
        current.fadeSec = fadeSec;
        const int other = 1 - m_current;
        ReleaseDeck(audio, other);   // (이전 크로스페이드의 남은 곡이 있으면 끊는다)
        if (StartOn(audio, other, track, fadeSec)) m_current = other;
    }

    void MusicPlayer::ScheduleGap()
    {
        const float lo = std::min(m_def.gapMinSec, m_def.gapMaxSec);
        const float hi = std::max(m_def.gapMinSec, m_def.gapMaxSec);
        m_waitLeft = std::uniform_real_distribution<double>(lo, hi)(m_rng);
    }

    // ───────── 플레이어 버튼 ─────────

    void MusicPlayer::Next(platform::Audio& audio)
    {
        if (m_tracks.empty()) return;
        if (m_paused) SetPaused(audio, false);
        // 지금 시간대에 맞는 곡 (없으면 아무 곡이나: 누른 사람은 뭔가 나오길 기대한다)
        int track = PickTrack(m_night);
        if (track < 0) track = PickTrack(!m_night);
        if (track < 0) return;
        CrossfadeTo(audio, track, kSkipFadeSec);
    }

    void MusicPlayer::SetPaused(platform::Audio& audio, bool paused)
    {
        if (paused == m_paused) return;
        m_paused = paused;
        for (int i = 0; i < platform::Audio::kMusicDeckCount; ++i)
        {
            if (!m_decks[i].Busy()) continue;
            if (paused) audio.PauseMusic(i);
            else        audio.ResumeMusic(i);
        }
        // 재생을 눌렀는데 곡 사이에서 쉬는 중이었다면 바로 다음 곡
        if (!paused && !m_decks[m_current].Busy()) m_waitLeft = 0.0;
    }

    std::string MusicPlayer::GetCurrentTitle() const
    {
        const Deck& deck = m_decks[m_current];
        return deck.Busy() ? deck.title : std::string{};
    }

    float MusicPlayer::GetProgress(const platform::Audio& audio) const
    {
        if (!m_decks[m_current].Busy()) return -1.0f;
        return audio.GetMusicProgress(m_current);
    }

    float MusicPlayer::GetAudibleLevel() const
    {
        if (m_paused) return 0.0f;
        float level = 0.0f;
        for (const Deck& deck : m_decks)
        {
            if (deck.Busy()) level = std::max(level, deck.fade);
        }
        return level;
    }

    // ───────── 매 프레임 ─────────

    void MusicPlayer::Update(platform::Audio& audio, float hour, double dt)
    {
        m_night = NightWeight(hour) >= 0.5f;   // 노을 · 새벽의 한가운데에서 갈린다
        if (m_paused) return;   // 멈춤: 곡도 · 쉬는 시간도 · 페이드도 그 자리에
        if (m_tracks.empty() && !m_decks[0].Busy() && !m_decks[1].Busy()) return;

        // 끝난 덱은 비운다. 주로 들리던 곡이 끝났으면: 반복이면 같은 곡을 바로, 아니면 쉬는 시간을 잡는다
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (!deck.Busy() || audio.IsMusicBusy(i)) continue;
            const bool wasRising = deck.fadeTarget > 0.0f && deck.track >= 0;   // 내려가던 곡(바뀌는 중)은 반복하지 않는다
            if (i == m_current && m_repeat && wasRising && audio.PlayMusic(i, deck.music))
            {
                deck.fade = 1.0f;   // 이어 붙이기: 다시 서서히 올리지 않는다
                deck.fadeTarget = 1.0f;
                continue;
            }
            ReleaseDeck(audio, i);
            if (i == m_current) ScheduleGap();
        }

        Deck& current = m_decks[m_current];
        if (!current.Busy())
        {
            // 쉬는 중: 시간이 다 되면 지금 시간대에 맞는 곡을 튼다
            m_waitLeft = std::max(0.0, m_waitLeft - dt);
            if (m_waitLeft <= 0.0)
            {
                const int track = PickTrack(m_night);
                if (track < 0 || !StartOn(audio, m_current, track, m_def.fadeSec))
                    m_waitLeft = (track < 0) ? 10.0 : 0.5;   // 맞는 곡이 없으면 잠시 뒤, 못 연 곡이면 곧 다른 곡
            }
        }
        else if (!m_repeat && current.track >= 0 && current.fadeTarget > 0.0f && !Fits(current.track, m_night))
        {
            // 곡 도중 낮↔밤이 바뀌었다: 지금 곡은 내리고, 다른 덱에서 맞는 곡을 올린다 (반복 중이면 그대로 둔다)
            const int track = PickTrack(m_night);
            if (track >= 0) CrossfadeTo(audio, track, m_def.fadeSec);
            else current.fadeTarget = 0.0f;
        }

        // 서서히 따라가기 (덱의 fadeSec 동안 0 ↔ 1), 다 줄어든 덱은 멈추고 닫는다
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (!deck.Busy()) continue;
            const float step = static_cast<float>(dt) / std::max(0.1f, deck.fadeSec);
            if (deck.fade < deck.fadeTarget) deck.fade = std::min(deck.fadeTarget, deck.fade + step);
            else                             deck.fade = std::max(deck.fadeTarget, deck.fade - step);

            audio.SetMusicGain(i, deck.fade * deck.volume);
            if (deck.fadeTarget <= 0.0f && deck.fade <= 0.0f)
            {
                ReleaseDeck(audio, i);
                if (i == m_current) ScheduleGap();   // 주로 들리던 곡을 내렸다 (맞는 곡이 없을 때) → 쉬었다가 다시
            }
        }
    }
}
