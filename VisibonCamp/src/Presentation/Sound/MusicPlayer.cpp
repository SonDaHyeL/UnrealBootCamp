#include "Presentation/Sound/MusicPlayer.h"

#include <algorithm>

#include "Core/Paths.h"
#include "Platform/Audio.h"
#include "Presentation/Sound/SoundScape.h"   // NightWeight

namespace vc::presentation
{
    void MusicPlayer::Init(platform::Audio& audio, MusicDef def)
    {
        m_def = std::move(def);
        m_tracks.clear();
        for (const MusicTrackDef& trackDef : m_def.tracks)
        {
            const int music = audio.LoadMusic(core::AssetPath(trackDef.file));
            if (music < 0) continue;   // 파일이 없으면 그 곡만 빠진다
            m_tracks.push_back(Track{ trackDef, music });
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

    bool MusicPlayer::StartOn(platform::Audio& audio, int deck, int track)
    {
        if (!audio.PlayMusic(deck, m_tracks[track].music)) return false;
        m_decks[deck].track = track;
        m_decks[deck].fade = 0.0f;
        m_decks[deck].fadeTarget = 1.0f;
        m_lastTrack = track;
        return true;
    }

    void MusicPlayer::Update(platform::Audio& audio, float hour, double dt)
    {
        if (m_tracks.empty()) return;
        const bool night = NightWeight(hour) >= 0.5f;   // 노을 · 새벽의 한가운데에서 갈린다

        // 끝난 덱은 비운다. 주로 들리던 곡이 끝났으면 쉬는 시간을 잡는다
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (deck.track >= 0 && !audio.IsMusicBusy(i))
            {
                deck = Deck{};
                if (i == m_current)
                {
                    const float lo = std::min(m_def.gapMinSec, m_def.gapMaxSec);
                    const float hi = std::max(m_def.gapMinSec, m_def.gapMaxSec);
                    m_waitLeft = std::uniform_real_distribution<double>(lo, hi)(m_rng);
                }
            }
        }

        Deck& current = m_decks[m_current];
        if (current.track < 0)
        {
            // 쉬는 중: 시간이 다 되면 지금 시간대에 맞는 곡을 튼다
            m_waitLeft = std::max(0.0, m_waitLeft - dt);
            if (m_waitLeft <= 0.0)
            {
                const int track = PickTrack(night);
                if (track < 0 || !StartOn(audio, m_current, track)) m_waitLeft = 10.0;   // 맞는 곡이 없으면 잠시 뒤 다시
            }
        }
        else if (current.fadeTarget > 0.0f && !Fits(m_tracks[current.track], night))
        {
            // 곡 도중 낮↔밤이 바뀌었다: 지금 곡은 내리고, 다른 덱에서 맞는 곡을 올린다
            current.fadeTarget = 0.0f;
            const int other = 1 - m_current;
            const int track = PickTrack(night);
            if (track >= 0)
            {
                audio.StopMusic(other);   // (이전 크로스페이드의 남은 곡이 있으면 끊는다)
                if (StartOn(audio, other, track)) m_current = other;
            }
        }

        // 서서히 따라가기 (fadeSec 동안 0 ↔ 1), 다 줄어든 덱은 멈춘다
        const float step = static_cast<float>(dt) / m_def.fadeSec;
        for (int i = 0; i < 2; ++i)
        {
            Deck& deck = m_decks[i];
            if (deck.track < 0) continue;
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
