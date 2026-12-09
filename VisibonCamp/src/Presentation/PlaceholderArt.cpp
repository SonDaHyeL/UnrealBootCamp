#include "PlaceholderArt.h"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "RenderConstants.h"

namespace vc::presentation
{
    namespace
    {
        // 32x32 그리드 좌표(px, py, w, h)를 화면에 kPixelScale 배율로 칠한다. (이 파일 안에서만 사용)
        void FillPixels(SDL_Renderer* r, float originX, float originY, int px, int py, int w, int h)
        {
            const SDL_FRect rect{
                originX + static_cast<float>(px * kPixelScale),
                originY + static_cast<float>(py * kPixelScale),
                static_cast<float>(w * kPixelScale),
                static_cast<float>(h * kPixelScale) };
            SDL_RenderFillRect(r, &rect);
        }
        // 조명을 입힌 색으로 칠하기 준비
        void SetLitColor(SDL_Renderer* r, SDL_Color base, const Lighting& light, float x, float fireX)
        {
            const SDL_Color c = LitColor(base, light, x, fireX);
            SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        }
    }

    void DrawCampfireGlow(SDL_Renderer* r, float centerX, float bottomY, float flare)
    {
        if (flare <= 0.0f) return;
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;
        SDL_SetRenderDrawColor(r, 255, 170, 60, static_cast<Uint8>(70.0f * flare));   // 반투명
        FillPixels(r, originX, originY, 4, 6, 24, 24);
    }

    void DrawPlaceholderCampfire(SDL_Renderer* r, float centerX, float bottomY, double timeSec, float flare)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        DrawCampfireGlow(r, centerX, bottomY, flare);   // 타오를 때 뒤쪽에 은은한 빛

        // 통나무
        SDL_SetRenderDrawColor(r, 110, 66, 38, 255);
        FillPixels(r, originX, originY, 6, 27, 20, 3);
        SDL_SetRenderDrawColor(r, 74, 42, 26, 255);
        FillPixels(r, originX, originY, 9, 29, 14, 2);

        const int flicker1 = static_cast<int>(std::round(std::sin(timeSec * 7.0) * 1.5));
        const int flicker2 = static_cast<int>(std::round(std::sin(timeSec * 11.0 + 1.3) * 1.5));
        const int boost = static_cast<int>(std::round(flare * 7.0f));   // 최대 7칸 더 높게
        const int widen = boost / 3;                                     // 바깥 불꽃은 조금 넓게

        SDL_SetRenderDrawColor(r, 214, 72, 32, 255);    // 바깥 (빨강)
        FillPixels(r, originX, originY, 10 - widen, 15 + flicker1 - boost, 12 + widen * 2, 12 - flicker1 + boost);
        SDL_SetRenderDrawColor(r, 244, 146, 44, 255);   // 중간 (주황)
        FillPixels(r, originX, originY, 12, 18 + flicker2 - boost, 8, 9 - flicker2 + boost);
        SDL_SetRenderDrawColor(r, 255, 226, 120, 255);  // 안쪽 (노랑)
        FillPixels(r, originX, originY, 14, 22 + flicker1 - boost / 2, 4, 5 - flicker1 + boost / 2);
    }

    void DrawTorchGlow(SDL_Renderer* r, float centerX, float bottomY, float glow)
    {
        if (glow <= 0.0f) return;
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;
        // 바깥 (넓고 옅게) + 안쪽 (좁고 조금 진하게) → 불꽃 둘레가 둥글게 밝아 보인다
        SDL_SetRenderDrawColor(r, 255, 170, 60, static_cast<Uint8>(30.0f * glow));
        FillPixels(r, originX, originY, 8, 0, 16, 16);
        SDL_SetRenderDrawColor(r, 255, 170, 60, static_cast<Uint8>(35.0f * glow));
        FillPixels(r, originX, originY, 11, 1, 10, 9);
    }

    void DrawPlaceholderTorch(SDL_Renderer* r, float centerX, float bottomY, double timeSec, float phase)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        // 기둥 (어두운 나무: 조명을 안 받아도 밤에 혼자 밝아 보이지 않게)
        SDL_SetRenderDrawColor(r, 70, 48, 32, 255);
        FillPixels(r, originX, originY, 15, 9, 2, 21);
        // 횃대 머리 (쇠)
        SDL_SetRenderDrawColor(r, 60, 60, 68, 255);
        FillPixels(r, originX, originY, 14, 7, 4, 2);

        // 불꽃: 바깥(빨강) → 안쪽(노랑). 모닥불과 같은 색
        const int flicker = static_cast<int>(std::round(std::sin(timeSec * 9.0 + phase) * 1.2));
        SDL_SetRenderDrawColor(r, 214, 72, 32, 255);
        FillPixels(r, originX, originY, 14, 2 + flicker, 4, 5 - flicker);
        SDL_SetRenderDrawColor(r, 255, 226, 120, 255);
        FillPixels(r, originX, originY, 15, 4 + flicker, 2, 3 - flicker);
    }

    void DrawPlaceholderBuilding(SDL_Renderer* r, float centerX, float bottomY, int variant, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        static const SDL_Color kWalls[] = { { 150, 110, 70, 255 },{ 120, 120, 140, 255 },{ 140, 100, 60, 255 } };
        const SDL_Color wall = kWalls[variant % 3];

        SetLitColor(r, wall, light, centerX, fireX); // 벽
        FillPixels(r, originX, originY, 6, 16, 20, 14);
        SetLitColor(r, { 150, 50, 40, 255 }, light, centerX, fireX); // 지붕 
        FillPixels(r, originX, originY, 4, 13, 24, 3);
        FillPixels(r, originX, originY, 7, 10, 18, 3);
        FillPixels(r, originX, originY, 10, 7, 12, 3);
        SetLitColor(r, { 60, 40, 25, 255 }, light, centerX, fireX); // 문
        FillPixels(r, originX, originY, 14, 22, 4, 8);
    }

    void DrawPlaceholderTent(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;
        
        SetLitColor(r, { 200, 180, 130, 255 }, light, centerX, fireX);   // 천 (위로 갈수록 좁아짐)
        FillPixels(r, originX, originY, 14, 12, 4, 3);
        FillPixels(r, originX, originY, 11, 15, 10, 4);
        FillPixels(r, originX, originY, 8, 19, 16, 5);
        FillPixels(r, originX, originY, 5, 24, 22, 6);
        SetLitColor(r, { 90, 70, 50, 255 }, light, centerX, fireX);      // 입구
        FillPixels(r, originX, originY, 14, 23, 4, 7);
    }

    void DrawPlaceholderFence(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        SetLitColor(r, { 120, 85, 50, 255 }, light, centerX, fireX);
        FillPixels(r, originX, originY, 6, 20, 3, 10);    // 기둥
        FillPixels(r, originX, originY, 22, 20, 3, 10);
        FillPixels(r, originX, originY, 4, 22, 24, 2);    // 가로대
        FillPixels(r, originX, originY, 4, 26, 24, 2);
    }

    void DrawPlaceholderSign(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        SetLitColor(r, { 96, 66, 40, 255 }, light, centerX, fireX);    // 기둥
        FillPixels(r, originX, originY, 15, 16, 2, 14);
        SetLitColor(r, { 156, 112, 66, 255 }, light, centerX, fireX);  // 판자 (오른쪽 끝이 화살표)
        FillPixels(r, originX, originY, 9, 12, 12, 5);
        FillPixels(r, originX, originY, 21, 13, 1, 3);
        FillPixels(r, originX, originY, 22, 14, 1, 1);
        SetLitColor(r, { 92, 62, 38, 255 }, light, centerX, fireX);    // 판자에 새긴 글씨 (짧은 줄 둘)
        FillPixels(r, originX, originY, 11, 13, 7, 1);
        FillPixels(r, originX, originY, 11, 15, 5, 1);
    }

    void DrawPlaceholderNoticeBoard(SDL_Renderer* r, float centerX, float bottomY, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        SetLitColor(r, { 96, 66, 40, 255 }, light, centerX, fireX);    // 기둥 둘
        FillPixels(r, originX, originY, 7, 12, 2, 18);
        FillPixels(r, originX, originY, 23, 12, 2, 18);
        SetLitColor(r, { 130, 60, 44, 255 }, light, centerX, fireX);   // 작은 지붕
        FillPixels(r, originX, originY, 5, 8, 22, 2);
        FillPixels(r, originX, originY, 7, 7, 18, 1);
        SetLitColor(r, { 156, 112, 66, 255 }, light, centerX, fireX);  // 판
        FillPixels(r, originX, originY, 6, 10, 20, 11);
        SetLitColor(r, { 236, 222, 186, 255 }, light, centerX, fireX); // 붙은 종이
        FillPixels(r, originX, originY, 8, 12, 4, 5);
        FillPixels(r, originX, originY, 14, 11, 5, 4);
        FillPixels(r, originX, originY, 20, 13, 4, 6);
        FillPixels(r, originX, originY, 13, 16, 4, 4);
        SetLitColor(r, { 190, 60, 50, 255 }, light, centerX, fireX);   // 종이를 꽂은 핀
        FillPixels(r, originX, originY, 9, 12, 1, 1);
        FillPixels(r, originX, originY, 16, 11, 1, 1);
        FillPixels(r, originX, originY, 21, 13, 1, 1);
    }

    void DrawPlaceholderRelicShelf(SDL_Renderer* r, float centerX, float bottomY,
        const std::vector<bool>& found, double timeSec, const Lighting& light, float fireX)
    {
        const float originX = centerX - 10.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        // 나무 틀: 기둥 둘 + 지붕
        SetLitColor(r, { 105, 72, 44, 255 }, light, centerX, fireX);
        FillPixels(r, originX, originY, 6, 13, 2, 17);    // 왼쪽 기둥
        FillPixels(r, originX, originY, 25, 13, 2, 17);   // 오른쪽 기둥
        FillPixels(r, originX, originY, 5, 12, 23, 2);    // 지붕
        // 선반 두 줄 (조금 밝은 나무)
        SetLitColor(r, { 140, 100, 62, 255 }, light, centerX, fireX);
        FillPixels(r, originX, originY, 8, 20, 17, 1);    // 윗선반
        FillPixels(r, originX, originY, 8, 27, 17, 1);    // 아랫선반

        // 유물 칸: 이 임시 틀은 32칸 격자에서 6도트 오른쪽으로 옮겨져 있으니(-10) 칸도 같이 옮긴다
        DrawRelicGems(r, centerX + 6.0f * kPixelScale, bottomY, found, timeSec, light, fireX);
    }

    void DrawRelicGems(SDL_Renderer* r, float centerX, float bottomY,
        const std::vector<bool>& found, double timeSec, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;   // 32x32 격자 기준 (진열대 스프라이트와 같은 자리)
        const float originY = bottomY - 32.0f * kPixelScale;

        // 유물 칸: 선반마다 6칸 (2x2 도트, 1칸 간격)
        constexpr int kSlotsPerShelf = 6;
        constexpr int kMaxSlots = kSlotsPerShelf * 2;
        static const SDL_Color kGems[kMaxSlots] = {
            { 170, 220, 255, 255 }, { 220, 220, 235, 255 }, { 255, 200, 90, 255 },  { 120, 255, 170, 255 },
            { 200, 160, 120, 255 }, { 180, 240, 255, 255 }, { 240, 210, 130, 255 }, { 90, 200, 220, 255 },
            { 255, 120, 70, 255 },  { 255, 215, 60, 255 },  { 170, 130, 255, 255 }, { 255, 60, 60, 255 },
        };

        const int slots = std::min(static_cast<int>(found.size()), kMaxSlots);   // 유물이 12개를 넘으면 앞 12개만
        for (int i = 0; i < slots; ++i)
        {
            const int px = 8 + (i % kSlotsPerShelf) * 3;
            const int py = (i < kSlotsPerShelf) ? 18 : 25;   // 선반 바로 위에 올려 둔다

            if (found[i])
            {
                // 찾은 유물: 조명을 받지 않고(밤에도 보이게) 칸마다 다른 박자로 은은하게 깜빡인다
                const SDL_Color& c = kGems[i];
                const float pulse = 0.8f + 0.2f * static_cast<float>(std::sin(timeSec * 2.0 + i * 1.7));
                SDL_SetRenderDrawColor(r, static_cast<Uint8>(c.r * pulse), static_cast<Uint8>(c.g * pulse),
                    static_cast<Uint8>(c.b * pulse), 255);
            }
            else
            {
                SetLitColor(r, { 60, 45, 32, 255 }, light, centerX, fireX);   // 빈 자리
            }
            FillPixels(r, originX, originY, px, py, 2, 2);
        }
    }

    void DrawPlaceholderWall(SDL_Renderer* r, float centerX, float bottomY, bool gate, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        SetLitColor(r, { 130, 130, 140, 255 }, light, centerX, fireX);   // 돌벽
        FillPixels(r, originX, originY, 1, 14, 30, 16);
        for (int x = 1; x < 31; x += 8)                                   // 위쪽 요철 (총안)
        {
            FillPixels(r, originX, originY, x, 10, 4, 4);
        }
        SetLitColor(r, { 100, 100, 112, 255 }, light, centerX, fireX);   // 돌 틈 (가로줄)
        FillPixels(r, originX, originY, 1, 21, 30, 1);

        if (gate)   // 성문: 아치 모양의 어두운 입구 + 나무 문
        {
            SetLitColor(r, { 50, 40, 35, 255 }, light, centerX, fireX);
            FillPixels(r, originX, originY, 11, 19, 10, 11);
            FillPixels(r, originX, originY, 12, 17, 8, 2);
            SetLitColor(r, { 110, 75, 45, 255 }, light, centerX, fireX);
            FillPixels(r, originX, originY, 12, 20, 8, 10);
        }
    }

    void DrawPlaceholderTower(SDL_Renderer* r, float centerX, float bottomY, bool flag, const Lighting& light, float fireX)
    {
        const float originX = centerX - 16.0f * kPixelScale;
        const float originY = bottomY - 32.0f * kPixelScale;

        SetLitColor(r, { 125, 125, 138, 255 }, light, centerX, fireX);   // 몸통
        FillPixels(r, originX, originY, 9, 6, 14, 24);
        FillPixels(r, originX, originY, 8, 4, 3, 3);                     // 꼭대기 요철
        FillPixels(r, originX, originY, 14, 4, 4, 3);
        FillPixels(r, originX, originY, 21, 4, 3, 3);
        SetLitColor(r, { 40, 35, 45, 255 }, light, centerX, fireX);      // 창문
        FillPixels(r, originX, originY, 14, 12, 4, 6);

        if (flag)
        {
            SetLitColor(r, { 90, 70, 50, 255 }, light, centerX, fireX);  // 깃대
            FillPixels(r, originX, originY, 15, 0, 1, 4);
            SetLitColor(r, { 200, 50, 50, 255 }, light, centerX, fireX); // 깃발
            FillPixels(r, originX, originY, 16, 0, 6, 3);
        }
    }

    void DrawSpeechBubble(ImDrawList* drawList, float x, float y, const char* text, float alpha, bool tail)
    {
        const ImVec2 textSize = ImGui::CalcTextSize(text);
        const float padX = 6.0f;
        const float padY = 3.0f;
        const ImVec2 min{ x, y };
        const ImVec2 max{ x + textSize.x + padX * 2.0f, y + textSize.y + padY * 2.0f };

        auto withAlpha = [alpha](int rr, int gg, int bb, int aa)
            {
                return IM_COL32(rr, gg, bb, static_cast<int>(static_cast<float>(aa) * alpha));
            };
        const ImU32 background = withAlpha(255, 250, 235, 240);
        const ImU32 border = withAlpha(60, 40, 25, 255);

        drawList->AddRectFilled(min, max, background, 4.0f);
        drawList->AddRect(min, max, border, 4.0f);
        if (tail)
        {
            drawList->AddTriangleFilled(ImVec2(min.x + 6.0f, max.y - 1.0f), ImVec2(min.x + 14.0f, max.y - 1.0f),
                ImVec2(min.x + 1.0f, max.y + 6.0f), background);
        }
        drawList->AddText(ImVec2(min.x + padX, min.y + padY), withAlpha(40, 30, 20, 255), text);
    }

    
}