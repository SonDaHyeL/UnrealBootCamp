#pragma once
// 소리 정의 (assets/data/sounds.json): 효과음 · 앰비언트 · 배경음악. 무엇을 어디에 둘지만 담는다.
// Data/SoundLoader가 채우고, Game이 Audio · SoundScape · MusicPlayer에 넘긴다. SDL 없이 순수 C++

#include <string>
#include <vector>

namespace vc::presentation
{
    // 효과음 하나 ("sfx")
    struct SfxDef
    {
        std::string id;
        std::string file;              // assets 기준 경로
        float volume = 1.0f;           // 기본 크기
        double minGapSec = 0.1;        // 같은 소리가 이보다 자주 나면 무시
        std::string then;              // 끝나면 이어서 낼 소리 id (예: build → complete)
        double thenDelaySec = 0.0;
    };

    // 소리 나는 곳의 기준
    enum class SoundAnchor
    {
        Campfire,    // 모닥불
        LeftEdge,    // 캠프 왼쪽 끝 (풀숲 · 들판)
        RightEdge,   // 캠프 오른쪽 끝
        Global,      // 어디서나 같은 크기, 가운데 (바람 · 비)
        Birds,       // 날고 있는 새 떼를 따라간다 (없으면 조용)
        Dragon,      // 날고 있는 용을 따라간다 (없으면 조용)
    };

    // 언제 들리나 (노을 · 새벽에는 서서히 바뀐다)
    enum class SoundTime { Always, Day, Night };

    struct AmbientDef
    {
        std::string id;
        std::vector<std::string> files;   // assets 기준 경로. 여러 개면 매번 하나를 골라 튼다
        float gapMinSec = 0.0f;        // 한 번씩 트는 소리: 끝나고 다음까지 쉬는 시간 (무작위 범위)
        float gapMaxSec = 0.0f;
        float volume = 1.0f;           // 가장 가까이 있을 때 크기 (0~1)
        SoundAnchor anchor = SoundAnchor::Global;
        float offset = 0.0f;           // 기준에서 더 옮길 거리 (px, 세계 좌표. 음수 = 왼쪽)
        float radius = 1200.0f;        // 이 거리 밖에서는 안 들린다 (Global은 무시)
        SoundTime time = SoundTime::Always;
        float flareBoost = 1.0f;       // 모닥불이 타오르는 동안(귀환) 크기 배율

        // 파일이 여러 개이거나 쉬는 시간이 있으면 "한 번씩": 고르고 → 틀고 → 쉬고 → 다시 고른다
        // 아니면 파일 하나를 끝없이 돌린다
        bool IsOneShot() const { return files.size() > 1 || gapMaxSec > 0.0f; }
    };

    struct MusicTrackDef
    {
        std::string file;              // assets 기준 경로
        std::string title;             // 플레이어 말풍선에 보일 곡 이름 (비어 있으면 파일 이름)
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

    struct SoundDefs
    {
        std::vector<SfxDef> sfx;
        std::vector<AmbientDef> ambient;
        MusicDef music;
    };
}
