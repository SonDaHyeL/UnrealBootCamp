#pragma once
// 장면 효과: 스프라이트 위 · 뒤에 덧그리는 것들 (빛 번짐 · 유물 칸 · 말풍선 · 그림 없음 표시)
// (예전 PlaceholderArt: 도형으로 그리던 임시 건물 · 장식은 모두 실제 그림으로 바뀌어 지웠다)

#include <vector>

#include <SDL3/SDL.h>
#include "Presentation/Lighting.h"

struct ImDrawList;   // 전방 선언: 포인터로만 받으니 imgui.h 전체가 필요 없다

namespace vc::presentation
{
    // 모닥불 뒤 은은한 빛 (귀환 알림). flare(0~1)가 클수록 진하다
    void DrawCampfireGlow(SDL_Renderer* r, float centerX, float bottomY, float flare);

    // 횃불 불꽃 둘레의 은은한 빛. glow(0~1) = 밤의 정도 (낮엔 안 그림)
    void DrawTorchGlow(SDL_Renderer* r, float centerX, float bottomY, float glow);

    // 진열대 위의 유물 칸 (진열대 그림 위에 얹는다). 칸 위치: 32x32 기준 x = 8 + 3k, y = 18 / 25
    // found[i] = i번 유물을 찾았나. 찾은 칸은 고유 색으로 은은하게 빛난다 (최대 12칸)
    void DrawRelicGems(SDL_Renderer* r, float centerX, float bottomY,
        const std::vector<bool>& found, double timeSec, const Lighting& light, float fireX);

    // 말풍선: (x, y)가 왼쪽 위. alpha(0~1)로 흐려짐. ImGui::NewFrame() ~ Render() 사이에서 호출
    void DrawSpeechBubble(ImDrawList* drawList, float x, float y, const char* text, float alpha, bool tail = true);

    // 그림 파일이 없는 물체: 눈에 띄는 자홍색 사각형 + X (빠진 파일을 바로 알아보게)
    void DrawMissingArt(SDL_Renderer* r, const SDL_FRect& rect);
}
