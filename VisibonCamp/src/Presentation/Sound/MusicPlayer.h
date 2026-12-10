#pragma once
// 배경음악: 캠프 전체에 깔리는 곡 (위치 없음).
// 곡 목록은 둘 중 하나:
//  - 기본 (캠프 음악): assets/data/sounds.json의 "music". 시간대(낮/밤)에 맞는 곡을 고르고, 곡 사이에 한동안 쉰다.
//    곡 도중 낮↔밤이 바뀌어 지금 곡이 안 맞으면, 다른 덱에서 새 곡을 올리며 겹쳐 바꾼다 (크로스페이드)
//  - 내 폴더: 사용자가 설정에서 고른 폴더의 곡들. 낮밤 구분 없이 섞어 틀고, 곡 사이에 거의 쉬지 않는다
// 곡 파일은 틀 때 열고 끝나면 닫는다 (폴더에 곡이 수백 개여도 늘 덱 두 개 몫만 열려 있다)
// 플레이어 버튼: 다음 곡 (빠르게 겹쳐 바꾼다) · 멈춤/재생 · 한 곡 반복 (반복 중엔 쉬지도, 낮밤으로 바뀌지도 않는다)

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
        void Init(platform::Audio& audio, MusicDef def);   // 기본 목록 (파일이 있는 곡만). 기본 목록으로 시작한다

        // ── 곡 목록 바꾸기 (지금 곡은 서서히 줄고 새 목록의 곡이 이어진다) ──
        void UseDefault(platform::Audio& audio);
        void UseFolder(platform::Audio& audio, const std::vector<std::string>& files);   // files = UTF-8 전체 경로
        bool IsUsingFolder() const { return m_usingFolder; }
        // 목록의 곡이 모두 열리지 않았다 (지워졌거나 읽을 수 없는 형식). 내 폴더라면 Game이 기본으로 되돌린다
        bool AllTracksFailed() const;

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
            std::string path;    // UTF-8 전체 경로
            std::string title;   // 말풍선에 보일 이름
            SoundTime time = SoundTime::Always;
            float volume = 1.0f;
            bool failed = false; // 열지 못했다 (다시 고르지 않는다)
        };
        struct Deck
        {
            int music = -1;         // Audio의 곡 번호 (-1 = 비어 있음). 이 덱이 열었고, 비울 때 닫는다
            int track = -1;         // 지금 목록의 곡 번호 (목록을 바꾸면 옛 곡은 -1: 내려가는 중)
            std::string title;
            float volume = 1.0f;    // 곡마다 크기
            float fade = 0.0f;      // 0~1 (서서히 따라간다)
            float fadeTarget = 0.0f;
            float fadeSec = 1.0f;   // 이 덱이 0 ↔ 1을 오가는 시간 (보통 m_def.fadeSec, [다음 곡]은 짧게)
            bool Busy() const { return music >= 0; }
        };

        bool Fits(int track, bool night) const;    // 지금 시간대에 어울리나
        int PickTrack(bool night);                  // 어울리는 곡 중 하나 (바로 전 곡 · 못 연 곡은 피한다), 없으면 -1
        // 곡을 열어 그 덱에서 튼다. 못 열면 그 곡을 failed로 표시하고 false
        bool StartOn(platform::Audio& audio, int deck, int track, float fadeSec);
        void ReleaseDeck(platform::Audio& audio, int deck);   // 멈추고 곡을 닫는다
        // 지금 곡을 내리고 다른 덱에서 track을 올린다 (덱이 비어 있으면 지금 덱에서 바로)
        void CrossfadeTo(platform::Audio& audio, int track, float fadeSec);
        void ScheduleGap();                                 // 곡 사이 쉬는 시간을 새로 정한다
        void SwitchTracks(platform::Audio& audio, std::vector<Track> tracks, const MusicDef& def);

        MusicDef m_defaultDef;              // 기본 목록의 쉬는 시간 · 페이드
        std::vector<Track> m_defaultTracks; // 기본 목록 (Init에서 한 번)
        MusicDef m_def;                     // 지금 목록의 쉬는 시간 · 페이드 (m_def.tracks는 쓰지 않는다)
        std::vector<Track> m_tracks;        // 지금 목록
        bool m_usingFolder = false;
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
