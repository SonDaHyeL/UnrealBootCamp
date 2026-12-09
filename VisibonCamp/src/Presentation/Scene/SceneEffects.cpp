#include "Presentation/Scene/SceneEffects.h"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "Presentation/RenderConstants.h"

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

    void DrawMissingArt(SDL_Renderer* r, const SDL_FRect& rect)
    {
        SDL_SetRenderDrawColor(r, 255, 0, 255, 140);   // 자홍색: 실제 그림에서는 안 쓰는 색이라 바로 눈에 띈다
        SDL_RenderFillRect(r, &rect);
        SDL_SetRenderDrawColor(r, 255, 0, 255, 255);
        SDL_RenderRect(r, &rect);
        SDL_RenderLine(r, rect.x, rect.y, rect.x + rect.w, rect.y + rect.h);
        SDL_RenderLine(r, rect.x + rect.w, rect.y, rect.x, rect.y + rect.h);
    }
}
