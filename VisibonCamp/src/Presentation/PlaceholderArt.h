#pragma once
// 임시 그림 모음 (진짜 스프라이트가 생기기 전까지 도형으로 그린다)

#include <vector>

#include <SDL3/SDL.h>
#include "Presentation/Lighting.h"

struct ImDrawList;   // 전방 선언: 포인터로만 받으니 imgui.h 전체가 필요 없다

namespace vc::presentation
{
    // 모닥불. flare(0~1)가 클수록 크게 타오른다 (귀환 알림)
    void DrawPlaceholderCampfire(SDL_Renderer* r, 
        float centerX, float bottomY, double timeSec, float flare);

    // 건물: 벽 + 계단식 지붕 + 문. variant로 벽 색이 바뀐다
    void DrawPlaceholderBuilding(SDL_Renderer* r, 
        float centerX, float bottomY, int variant, 
        const Lighting& light, float fireX);

    // 성벽 한 칸 (변두리 성부터). gate = true면 가운데에 성문 (거대한 성)
    void DrawPlaceholderWall(SDL_Renderer* r, float centerX, float bottomY, bool gate, const Lighting& light, float fireX);
    // 망루. flag = true면 꼭대기에 깃발 (거대한 성)
    void DrawPlaceholderTower(SDL_Renderer* r, float centerX, float bottomY, bool flag, const Lighting& light, float fireX);
    
    
    // 말풍선: (x, y)가 왼쪽 위. alpha(0~1)로 흐려짐. ImGui::NewFrame() ~ Render() 사이에서 호출
    void DrawSpeechBubble(ImDrawList* drawList, float x, float y, const char* text, float alpha, bool tail = true);

    // 천막 (캠프 단계부터)
    void DrawPlaceholderTent(SDL_Renderer* r, 
        float centerX, float bottomY, 
        const Lighting& light, float fireX);
    // 목책 한 칸 (작은 마을 단계부터)
    void DrawPlaceholderFence(SDL_Renderer* r,
        float centerX, float bottomY,
        const Lighting& light, float fireX);

    // 모닥불 뒤 은은한 빛 (귀환 알림). 임시 그림 · 스프라이트 둘 다 쓴다
    void DrawCampfireGlow(SDL_Renderer* r, float centerX, float bottomY, float flare);

    // 횃불 (작은 마을 단계부터). 스스로 빛나서 조명을 받지 않는다. phase: 횃불마다 깜빡임 박자를 어긋나게
    void DrawPlaceholderTorch(SDL_Renderer* r, float centerX, float bottomY, double timeSec, float phase);
    // 횃불 불꽃 둘레의 은은한 빛. glow(0~1) = 밤의 정도 (낮엔 안 그림). 임시 그림 · 스프라이트 둘 다 쓴다
    void DrawTorchGlow(SDL_Renderer* r, float centerX, float bottomY, float glow);

    // 진열대 위의 유물 칸만 (진열대 그림 위에 얹는다). 칸 위치: 32x32 기준 x = 8 + 3k, y = 18 / 25
    void DrawRelicGems(SDL_Renderer* r, float centerX, float bottomY,
        const std::vector<bool>& found, double timeSec, const Lighting& light, float fireX);

    // 표지판 (캠프 단계): 기둥 하나 + 화살표 모양 판자. 누르면 동료 모집
    void DrawPlaceholderSign(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX);
    // 게시판 (작은 마을부터): 기둥 둘 + 작은 지붕 + 종이 몇 장 붙은 판
    void DrawPlaceholderNoticeBoard(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX);

    // 유물 진열대: found[i] = i번 유물을 찾았나. 찾은 칸은 고유 색으로 은은하게 빛난다 (최대 12칸)
    void DrawPlaceholderRelicShelf(SDL_Renderer* r,
        float centerX, float bottomY,
        const std::vector<bool>& found, double timeSec,
        const Lighting& light, float fireX);


    
    
    
}