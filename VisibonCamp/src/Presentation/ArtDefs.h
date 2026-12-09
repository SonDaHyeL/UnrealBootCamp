#pragma once
// 화면에만 쓰는 정의 데이터 (그림 파일 · 색 · 배치). 시뮬레이션은 몰라도 되는 값들이라 GameData와 따로 둔다.
// DataLoader가 같은 json에서 GameData와 함께 채운다. 목록 번호는 GameData의 같은 목록과 같다
// (jobs[i] = GameData::jobs[i]의 그림). SDL 없이 순수 C++

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace vc::presentation
{
    // 모험가 그림의 자세 (상태별 스프라이트). 순서를 바꾸지 말 것 (배열 번호로 쓴다)
    enum class SpritePose { Walk, Rest, Idle };
    constexpr int kSpritePoseCount = 3;

    // 직업 그림 (jobs.json의 "sprites" · "tint")
    struct JobArt
    {
        std::array<std::string, kSpritePoseCount> sprites;   // 자세별 그림 (빈 것은 걷기 그림으로)
        std::array<std::uint8_t, 3> tint{ 255, 255, 255 };   // 전용 그림이 없을 때 대체 그림에 입힐 색 (RGB)
    };

    // 건물 그림 · 자리 (facilities.json)
    struct FacilityArt
    {
        int artWidth = 32;          // 그림 폭 (도트). 모든 단계 그림이 같은 폭 → 배치가 바뀌지 않게
        bool rightSide = false;     // 모닥불 오른쪽(성벽 쪽)에 세우나 ("side": "right")
        bool flip = false;          // 그림 좌우반전
        bool interactive = false;   // 띠에서 클릭하면 쪽지가 열리나 (아니면 장식)
    };

    struct ArtDefs
    {
        std::vector<JobArt> jobs;                   // [직업 번호]
        std::vector<FacilityArt> facilities;        // [시설 번호]
        std::vector<std::string> equipmentIcons;    // [장비 번호] → sprites/equips/{icon}.png
        std::vector<std::string> lootIcons;         // [전리품 번호] → sprites/items/{icon}.png
    };
}
