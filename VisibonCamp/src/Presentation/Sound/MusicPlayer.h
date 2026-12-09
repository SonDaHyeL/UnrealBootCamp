#pragma once
// 배경음악: 캠프 전체에 깔리는 곡 (위치 없음).
// - 시간대(낮/밤)에 맞는 곡을 무작위로 고른다 (바로 전 곡은 피한다)
// - 한 곡이 끝나면 한동안 조용히 쉬었다가 다음 곡 (상주형이라 끝없이 이어지면 피곤하다)
// - 곡 도중 낮↔밤이 바뀌어 지금 곡이 안 맞으면, 다른 덱에서 새 곡을 올리며 겹쳐 바꾼다 (크로스페이드)
// 곡 목록 · 쉬는 시간은 assets/data/sounds.json의 "music"에서

#include <random>
#include <string>
#include <vector>

#include "Presentation/Sound/SoundScape.h"   // SoundTime

namespace vc::platform { class Audio; }

namespace vc::presentation
{
    struct MusicTrackDef
    {
        std::string file;              // assets 기준 경로
        SoundTime time = SoundTime::Always;
        float volume = 1.0f;           // 곡마다 크기 맞추기 (0~1)
    };

    struct MusicDef
    {
        std::vector<MusicTrackDef> tracks;
        float gapMinSec = 30.0f;       // 곡이 끝나고 다음 곡까지 쉬는 시간 (무작위 범위)
        float gapMaxSec = 180.0f;
        float firstDelaySec = 8.0f;    // 켜고 나서 첫 곡까지
        float fadeSec = 4.0f;          // 들어올 때 · 바뀔 때 서서히 커지고 작아지는 시간
    };

    class MusicPlayer
    {
    public:
        void Init(platform::Audio& audio, MusicDef def);   // 파일이 있는 곡만 남긴다
        void Update(platform::Audio& audio, float hour, double dt);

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
        };

        bool Fits(const Track& track, bool night) const;   // 지금 시간대에 어울리나
        int PickTrack(bool night);                          // 어울리는 곡 중 하나 (바로 전 곡은 피한다), 없으면 -1
        bool StartOn(platform::Audio& audio, int deck, int track);

        MusicDef m_def;
        std::vector<Track> m_tracks;
        Deck m_decks[2];
        int m_current = 0;          // 지금 주로 들리는 덱
        int m_lastTrack = -1;
        double m_waitLeft = 0.0;    // 다음 곡까지 남은 쉬는 시간 (지금 덱이 비어 있을 때만 줄어든다)
        std::mt19937 m_rng{ std::random_device{}() };
    };
}
