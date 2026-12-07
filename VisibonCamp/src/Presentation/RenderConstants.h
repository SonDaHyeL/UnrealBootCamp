#pragma once
// 그림 크기 공통 상수 + 이번 프레임 띠의 배치(StripLayout).
// 장면 · 배경 · 하늘 · 임시 그림이 함께 쓴다 (서로의 헤더를 include하지 않아도 되게 여기에 모아 둔다)

#include <SDL3/SDL.h>

namespace vc::presentation
{
    constexpr int kPixelScale = 3;     // 32x32 도트 x3 = 96px (미결정 — 띠 높이와 함께 조정)
    constexpr int kSpriteSize = 32;    // 도트 한 칸 크기

    // 화면에 그려지는 스프라이트 크기 (컴파일할 때 계산됨 → 매 프레임 계산할 필요 없음)
    constexpr float kSpriteDrawSize = static_cast<float>(kSpriteSize * kPixelScale);

    // 이번 프레임 띠의 배치 (창 크기에서 한 번 계산해 히트 판정과 그리기가 같이 쓴다)
    struct StripLayout
    {
        float width = 0.0f;
        float skyTop = 0.0f;        // 머리 공간의 윗변 (해 · 새를 그릴 수 있는 맨 위)
        float stripTop = 0.0f;      // 띠의 윗변 (= 머리 공간의 아랫변. 패널이 열리면 그만큼 아래)
        float fireCenterX = 0.0f;
        float fireBottomY = 0.0f;
        float bubbleY = 0.0f;       // 말풍선 윗변 (머리 공간이 있으면 그 안으로 올린다)
        SDL_FRect campfireRect{};

        static StripLayout Make(int windowWidth, int panelHeight, int headroom, int stripHeight)
        {
            StripLayout layout;
            layout.width = static_cast<float>(windowWidth);
            layout.skyTop = static_cast<float>(panelHeight);
            layout.stripTop = static_cast<float>(panelHeight + headroom);
            layout.fireCenterX = layout.width * 0.5f;
            layout.fireBottomY = layout.stripTop + static_cast<float>(stripHeight);
            // 말풍선(약 22px)이 머리 공간에 들어가면 위로 올려서 모험가 머리를 가리지 않게
            layout.bubbleY = (headroom >= 28) ? layout.stripTop - 26.0f : layout.stripTop + 2.0f;
            layout.campfireRect = SDL_FRect{
                layout.fireCenterX - 16.0f * kPixelScale,
                layout.fireBottomY - 32.0f * kPixelScale,
                32.0f * kPixelScale,
                32.0f * kPixelScale };
            return layout;
        }
    };
}
