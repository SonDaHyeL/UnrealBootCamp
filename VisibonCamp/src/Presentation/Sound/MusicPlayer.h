#pragma once
// 배경음악: 캠프 전체에 깔리는 곡 (위치 없음).
// - 시간대(낮/밤)에 맞는 곡을 무작위로 고른다 (바로 전 곡은 피한다)
// - 한 곡이 끝나면 한동안 조용히 쉬었다가 다음 곡 (상주형이라 끝없이 이어지면 피곤하다)
// - 곡 도중 낮↔밤이 바뀌어 지금 곡이 안 맞으면, 다른 덱에서 새 곡을 올리며 겹쳐 바꾼다 (크로스페이드)
// - 플레이어 버튼: 다음 곡 (빠르게 겹쳐 바꾼다) · 멈춤/재생 · 한 곡 반복 (반복 중엔 쉬지도, 낮밤으로 바뀌지도 않는다)
// 곡 목록 · 쉬는 시간은 assets/data/sounds.json의 "music"에서

#include <random>
#include <string>
#include <vector>

#include "Presentation/Sound/SoundDefs.h"

namespace vc::platform { class Audio; }

namespace vc::presentation
{
    class MusicPlayer
    {
    public:
        void Init(platform::Audio& audio, MusicDef def);   // 파일이 있는 곡만 남긴다
        void Update(platform::Audio& audio, float hour, double dt);

        // ── 플레이어 버튼 ──
        bool HasTracks() const { return !m_tracks.empty(); }
        void Next(platform::Audio& audio);                    // 다음 곡 (쉬는 중이면 바로 튼다. 멈춰 있었으면 재생)
        void SetPaused(platform::Audio& audio, bool paused);  // 재생으로 돌아올 때 쉬는 중이었으면 바로 다음 곡
        bool IsPaused() const { return m_paused; }
        void SetRepeat(bool repeat) { m_repeat = repeat; }
        bool IsRepeat() const { return m_repeat; }

        // 지금 주로 들리는 곡 이름 (쉬는 중이면 빈 문자열)
        std::string GetCurrentTitle() const;
        // 지금 얼마나 들리나 0~1 (덱 페이드, 멈춤 · 쉬는 중이면 0). 음표 이펙트용 — 볼륨 설정은 곱하지 않음
        float GetAudibleLevel() const;
        // 지금 곡의 진행 0~1 (쉬는 중이거나 길이를 모르면 -1). 진행 바용
        float GetProgress(const platform::Audio& audio) const;

    private:
        struct Track
        {
            MusicTrackDef def;
            int music = -1;   // Audio의 곡 번호
        };
        struct Deck
        {
            int track = -1;         // m_tracks 번호 (-1 = 비어 있음)
            float fade = 0.0f;      // 0~1 (서서히 따라간다)
            float fadeTarget = 0.0f;
            float fadeSec = 1.0f;   // 이 덱이 0 ↔ 1을 오가는 시간 (보통 m_def.fadeSec, [다음 곡]은 짧게)
        };

        bool Fits(const Track& track, bool night) const;   // 지금 시간대에 어울리나
        int PickTrack(bool night);                          // 어울리는 곡 중 하나 (바로 전 곡은 피한다), 없으면 -1
        bool StartOn(platform::Audio& audio, int deck, int track, float fadeSec);
        // 지금 곡을 내리고 다른 덱에서 track을 올린다 (덱이 비어 있으면 지금 덱에서 바로)
        void CrossfadeTo(platform::Audio& audio, int track, float fadeSec);
        void ScheduleGap();                                 // 곡 사이 쉬는 시간을 새로 정한다

        MusicDef m_def;
        std::vector<Track> m_tracks;
        Deck m_decks[2];
        int m_current = 0;          // 지금 주로 들리는 덱
        int m_lastTrack = -1;
        double m_waitLeft = 0.0;    // 다음 곡까지 남은 쉬는 시간 (지금 덱이 비어 있을 때만 줄어든다)
        bool m_night = false;       // 마지막 Update의 시간대 ([다음 곡]이 쓴다)
        bool m_paused = false;
        bool m_repeat = false;
        std::mt19937 m_rng{ std::random_device{}() };
    };
}
