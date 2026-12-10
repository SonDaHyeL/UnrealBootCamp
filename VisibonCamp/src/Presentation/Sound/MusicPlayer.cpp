#include "Presentation/Sound/MusicPlayer.h"

#include <algorithm>

#include "Core/Paths.h"
#include "Platform/Audio.h"
#include "Presentation/Sound/SoundScape.h"   // NightWeight

namespace vc::presentation
{
    namespace
    {
        constexpr float kSkipFadeSec = 1.2f;   // [다음 곡]: 기다리지 않게 빠르게 겹쳐 바꾼다
    }

    void MusicPlayer::Init(platform::Audio& audio, MusicDef def)
    {
        m_def = std::move(def);
        m_tracks.clear();
        for (const MusicTrackDef& trackDef : m_def.tracks)
        {
            const int music = audio.LoadMusic(core::AssetPath(trackDef.file));
            if (music < 0) continue;   // 파일이 없으면 그 곡만 빠진다
            Track track{ trackDef, music };
            if (track.def.title.empty())   // 이름이 없으면 파일 이름 (폴더 · 확장자 빼고. UTF-8 그대로 자른다)
            {
                std::string name = trackDef.file;
                const size_t slash = name.find_last_of("/\\");
                if (slash != std::string::npos) name.erase(0, slash + 1);
                const size_t dot = name.find_last_of('.');
                if (dot != std::string::npos && dot > 0) name.erase(dot);
                track.def.title = std::move(name);
            }
            m_tracks.push_back(std::move(track));
        }
        m_def.fadeSec = std::max(0.1f, m_def.fadeSec);
        m_waitLeft = std::max(0.0f, m_def.firstDelaySec);
        m_current = 0;
        m_lastTrack = -1;
        for (Deck& deck : m_decks) deck = Deck{};
    }

    bool MusicPlayer::Fits(const Track& track, bool night) const
    {
        switch (track.def.time)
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
            if (Fits(m_tracks[i], night)) candidates.push_back(i);
        }
        if (candidates.size() > 1) std::erase(candidates, m_lastTrack);   // 같은 곡이 연달아 나오지 않게
        if (candidates.empty()) return -1;
        return candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(m_rng)];
    }

    bool MusicPlayer::StartOn(platform::Audio& audio, int deck, int track, float fadeSec)
    {
        if (!audio.PlayMusic(deck, m_tracks[track].music)) return false;
        m_decks[deck].track = track;
        m_decks[deck].fade = 0.0f;
        m_decks[deck].fadeTarget = 1.0f;
        m_decks[deck].fadeSec = fadeSec;
        m_lastTrack = track;
        return true;
    }

    void MusicPlayer::CrossfadeTo(platform::Audio& audio, int track, float fadeSec)
    {
        Deck& current = m_decks[m_current];
        if (current.track < 0)   // 쉬는 중: 지금 덱에서 바로
        {
            if (!StartOn(audio, m_current, track, fadeSec)) ScheduleGap();
            return;
        }
        current.fadeTarget = 0.0f;
        current.fadeSec = fadeSec;
        const int other = 1 - m_current;
        audio.StopMusic(other);   // (이전 크로스페이드의 남은 곡이 있으면 끊는다)
        m_decks[other] = Deck{};
        if (StartOn(audio, other, track, fadeSec)) m_current = other;
    }

    void MusicPlayer::ScheduleGap()
    {
        const float lo = std::min(m_def.gapMinSec, m_def.gapMaxSec);
        const float hi = std::max(m_def.gapMinSec, m_def.gapMaxSec);
        m_waitLeft = std::uniform_real_distribution<double>(lo, hi)(m_rng);
    }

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
            if (m_decks[i].track < 0) continue;
            if (paused) audio.PauseMusic(i);
            else        audio.ResumeMusic(i);
        }
        // 재생을 눌렀는데 곡 사이에서 쉬는 중이었다면 바로 다음 곡
        if (!paused && m_decks[m_current].track < 0) m_waitLeft = 0.0;
    }

    std::string MusicPlayer::GetCurrentTitle() const
    {
        const Deck& deck = m_decks[m_current];
        return deck.track >= 0 ? m_tracks[deck.track].def.title : std::string{};
    }

    float MusicPlayer::GetProgress(const platform::Audio& audio) const
    {
        if (m_decks[m_current].track < 0) return -1.0f;
        return audio.GetMusicProgress(m_current);
    }

    float MusicPlayer::GetAudibleLevel() const
    {
        if (m_paused) return 0.0f;
        float level = 0.0f;
        for (const Deck& deck : m_decks)
        {
            if (deck.track >= 0) level = std::max(level, deck.fade);
        }
        return level;
    }

    void MusicPlayer::Update(platform::Audio& audio, float hour, double dt)
    {
        m_night = NightWeight(hour) >= 0.5f;   // 노을 · 새벽의 한가운데에서 갈린다
        if (m_tracks.empty() || m_paused) return;   // 멈춤: 곡도 · 쉬는 시간도 · 페이드도 그 자리에

        // 끝난 덱은 비운다. 주로 들리던 곡이 끝났으면: 반복이면 같은 곡을 바로, 아니면 쉬는 시간을 잡는다
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (deck.track < 0 || audio.IsMusicBusy(i)) continue;
            const int ended = deck.track;
            const bool wasRising = deck.fadeTarget > 0.0f;   // 내려가던 곡(바뀌는 중)은 반복하지 않는다
            deck = Deck{};
            if (i != m_current) continue;
            if (m_repeat && wasRising && StartOn(audio, i, ended, m_def.fadeSec))
            {
                deck.fade = 1.0f;   // 이어 붙이기: 다시 서서히 올리지 않는다
                continue;
            }
            ScheduleGap();
        }

        Deck& current = m_decks[m_current];
        if (current.track < 0)
        {
            // 쉬는 중: 시간이 다 되면 지금 시간대에 맞는 곡을 튼다
            m_waitLeft = std::max(0.0, m_waitLeft - dt);
            if (m_waitLeft <= 0.0)
            {
                const int track = PickTrack(m_night);
                if (track < 0 || !StartOn(audio, m_current, track, m_def.fadeSec)) m_waitLeft = 10.0;   // 맞는 곡이 없으면 잠시 뒤 다시
            }
        }
        else if (!m_repeat && current.fadeTarget > 0.0f && !Fits(m_tracks[current.track], m_night))
        {
            // 곡 도중 낮↔밤이 바뀌었다: 지금 곡은 내리고, 다른 덱에서 맞는 곡을 올린다 (반복 중이면 그대로 둔다)
            const int track = PickTrack(m_night);
            if (track >= 0) CrossfadeTo(audio, track, m_def.fadeSec);
            else current.fadeTarget = 0.0f;
        }

        // 서서히 따라가기 (덱의 fadeSec 동안 0 ↔ 1), 다 줄어든 덱은 멈춘다
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (deck.track < 0) continue;
            const float step = static_cast<float>(dt) / std::max(0.1f, deck.fadeSec);
            if (deck.fade < deck.fadeTarget) deck.fade = std::min(deck.fadeTarget, deck.fade + step);
            else                             deck.fade = std::max(deck.fadeTarget, deck.fade - step);

            audio.SetMusicGain(i, deck.fade * m_tracks[deck.track].def.volume);
            if (deck.fadeTarget <= 0.0f && deck.fade <= 0.0f)
            {
                audio.StopMusic(i);
                deck = Deck{};
            }
        }
    }
}
