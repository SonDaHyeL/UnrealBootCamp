// Visibon Camp — 기술 프로토타입 1단계
// 메인 게임 루프, 화면 그리기 담당
// 목표: 작업 표시줄 위에 투명 띠 창이 떠 있고, 가운데에 모닥불(임시 도형)이 타오른다.
//
// 임시 조작: 모닥불 띠를 클릭해 포커스를 준 뒤 ESC, 또는 우클릭 → 종료
// (트레이 아이콘이 생기면 종료는 트레이 메뉴로 옮긴다)

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cmath>

#include "Platform/StripWindow.h"

namespace
{
    constexpr int kStripHeight = 96;   // 기획서: 띠 높이 약 96px
    constexpr int kPixelScale = 3;     // 32x32 도트 x3 = 96px (미결정 — 띠 높이와 함께 조정)
    constexpr int kTargetFps = 15;     // 기획서: 애니메이션 12~15fps

    // 32x32 그리드 좌표(px, py, w, h)를 화면에 kPixelScale 배율로 칠한다.
    void FillPixels(SDL_Renderer* r, float originX, float originY, int px, int py, int w, int h)
    {
        const SDL_FRect rect{
            originX + static_cast<float>(px * kPixelScale),
            originY + static_cast<float>(py * kPixelScale),
            static_cast<float>(w * kPixelScale),
            static_cast<float>(h * kPixelScale)};
        SDL_RenderFillRect(r, &rect);
    }

    // 임시 모닥불: 32x32 칸 안에 통나무 + 흔들리는 불꽃. 스프라이트가 생기면 교체.
    void DrawPlaceholderCampfire(SDL_Renderer* r, float centerX, float bottomY, double timeSec)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        // 통나무 (갈색 / 그림자)
        SDL_SetRenderDrawColor(r, 110, 66, 38, 255);
        FillPixels(r, originX, originY, 6, 27, 20, 3);
        SDL_SetRenderDrawColor(r, 74, 42, 26, 255);
        FillPixels(r, originX, originY, 9, 29, 14, 2);

        // 불꽃: 프레임마다 높이를 살짝 흔든다
        const int flicker1 = static_cast<int>(std::round(std::sin(timeSec * 7.0) * 1.5));
        const int flicker2 = static_cast<int>(std::round(std::sin(timeSec * 11.0 + 1.3) * 1.5));

        SDL_SetRenderDrawColor(r, 214, 72, 32, 255);    // 바깥 불꽃 (빨강)
        FillPixels(r, originX, originY, 10, 15 + flicker1, 12, 12 - flicker1);
        SDL_SetRenderDrawColor(r, 244, 146, 44, 255);   // 중간 (주황)
        FillPixels(r, originX, originY, 12, 18 + flicker2, 8, 9 - flicker2);
        SDL_SetRenderDrawColor(r, 255, 226, 120, 255);  // 안쪽 (노랑)
        FillPixels(r, originX, originY, 14, 22 + flicker1, 4, 5 - flicker1);
    }
}

//SDL_Init → StripWindow 생성 → 루프 순서
int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    SDL_SetMainReady();

    SDL_SetAppMetadata("Visibon Camp", "0.1.0", "com.visibon.camp");
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    vc::platform::StripWindow strip;
    if (!strip.Create({.height = kStripHeight, .alwaysOnTop = true}))
    {
        SDL_Quit();
        return 1;
    }

    const Uint64 frameNs = SDL_NS_PER_SECOND / kTargetFps;
    const Uint64 startNs = SDL_GetTicksNS();
    bool running = true;

    while (running)
    {
        const Uint64 frameStartNs = SDL_GetTicksNS();

        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE)
                {
                    running = false;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (e.button.button == SDL_BUTTON_RIGHT)
                {
                    running = false;
                }
                break;
            // 모니터 구성·해상도·작업 표시줄이 바뀌면 다시 하단에 붙인다
            case SDL_EVENT_DISPLAY_ADDED:
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                strip.DockToWorkArea();
                break;
            default:
                break;
            }
        }

        // 모닥불 위치: 판정과 그리기가 같은 값을 써야 히트 박스가 그림과 겹친다
        const float fireCenterX = strip.GetWidth() * 0.5f;
        const float fireBottomY = static_cast<float>(strip.GetHeight());
        const SDL_FRect campfireRect{
            fireCenterX - 16.0f * kPixelScale,
            fireBottomY - 32.0f * kPixelScale,
            32.0f * kPixelScale,
            32.0f * kPixelScale};

        //전역 마우스 좌표를 읽음
        float gx, gy;
        SDL_GetGlobalMouseState(&gx, &gy);

        //창 기준 좌표로 바꿈
        int wx, wy;
        SDL_GetWindowPosition(strip.GetWindow(), &wx, &wy);
        const SDL_FPoint local{ gx - wx, gy - wy };

        //그 좌표가 "무언가 있는 영역" 안인지 검사
        const bool overSomething = SDL_PointInRectFloat(&local, &campfireRect);
        strip.SetClickThrough(!overSomething);


        //SDL_Renderer : SDL3에서 화면에 그림을 그리는 작업을 담당하는 렌더링 객체(구조체)
        // 알파 0으로 화면을 지워 투명하게 만든 뒤 DrawPlaceholderCampfire()를 불러서 랜더링함.
        SDL_Renderer* r = strip.GetRenderer();
        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);  // 완전 투명으로 지움
        SDL_RenderClear(r);

        const double timeSec = static_cast<double>(SDL_GetTicksNS() - startNs) / SDL_NS_PER_SECOND;
        DrawPlaceholderCampfire(r, fireCenterX, fireBottomY, timeSec);

        SDL_RenderPresent(r);

        // vsync 대신 프레임 제한 (저전력)
        const Uint64 elapsedNs = SDL_GetTicksNS() - frameStartNs;
        if (elapsedNs < frameNs)
        {
            SDL_DelayNS(frameNs - elapsedNs);
        }
    }

    strip.Destroy();
    SDL_Quit();
    return 0;
}
