#include "BackgroundLayer.h"

#include <cmath>
#include <iterator>

namespace vc::presentation
{
    namespace
    {
        struct LightKey
        {
            float hour;
            Lighting light;
        };

        // 시간대 키프레임 (그 사이 시각은 부드럽게 섞인다). 0시와 24시는 같아야 하루가 이어진다
        const Lighting kNight{ { 120, 130, 190, 255 }, 1.0f,{ 30, 40, 80, 255 },    0.45f };
        const Lighting kDawn{ { 255, 215, 200, 255 }, 0.4f,{ 240, 170, 150, 255 }, 0.30f };
        const Lighting kDay{ { 255, 255, 255, 255 }, 0.0f,{ 120, 170, 230, 255 }, 0.20f };
        const Lighting kDusk{ { 255, 190, 150, 255 }, 0.6f,{ 230, 120, 80, 255 },  0.35f };

        const LightKey kKeys[] = {
            { 0.0f, kNight },{ 5.0f, kNight },{ 6.5f, kDawn },{ 8.0f, kDay },
            { 17.0f, kDay },{ 18.5f, kDusk },{ 20.0f, kNight },{ 24.0f, kNight },
        };

        Uint8 LerpByte(Uint8 a, Uint8 b, float t)
        {
            return static_cast<Uint8>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t);
        }

        SDL_Color LerpColor(SDL_Color a, SDL_Color b, float t)
        {
            return SDL_Color{ LerpByte(a.r, b.r, t), LerpByte(a.g, b.g, t), LerpByte(a.b, b.b, t), 255 };
        }
    }

    float BackgroundLayer::LocalHour()
    {
        SDL_Time now = 0;
        SDL_DateTime dt{};
        if (!SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &dt, true))   // true = 내 컴퓨터의 지역 시각
        {
            return 12.0f;   // 실패하면 낮으로
        }
        return static_cast<float>(dt.hour) + static_cast<float>(dt.minute) / 60.0f + static_cast<float>(dt.second) / 3600.0f;
    }

    Lighting BackgroundLayer::LightingAt(float hour)
    {
        for (size_t i = 0; i + 1 < std::size(kKeys); ++i)
        {
            const LightKey& a = kKeys[i];
            const LightKey& b = kKeys[i + 1];
            if (hour > b.hour) continue;

            const float t = (b.hour > a.hour) ? (hour - a.hour) / (b.hour - a.hour) : 0.0f;   // a → b 사이 몇 %인지
            Lighting out;
            out.tint = LerpColor(a.light.tint, b.light.tint, t);
            out.glow = a.light.glow + (b.light.glow - a.light.glow) * t;
            out.sky = LerpColor(a.light.sky, b.light.sky, t);
            out.skyAlpha = a.light.skyAlpha + (b.light.skyAlpha - a.light.skyAlpha) * t + 0.25f;
            return out;
        }
        return kNight;
    }

    void BackgroundLayer::Update(const DisplaySettings& settings)
    {
        m_hour = settings.useRealTime ? LocalHour() : settings.previewHour;
        m_lighting = settings.lighting ? LightingAt(m_hour) : Lighting{};   // 조명을 끄면 흰색 = 원래 색
    }

    void BackgroundLayer::DrawBack(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
        float cameraX, float contentLeft, float contentRight) const
    {
        // 캠프가 있는 폭에만 그린다 (화면 전체를 덮지 않게)
        const float left = contentLeft - cameraX;
        const float width = contentRight - contentLeft;

        // ── 하늘: 아래(진함) → 위(투명)로 옅어지는 띠 ──
        if (settings.sky && m_lighting.skyAlpha > 0.0f)
        {
            constexpr int kBands = 12;   // 그라데이션을 12칸으로 나눠 칠한다
            const float height = layout.fireBottomY - layout.stripTop;
            for (int band = 0; band < kBands; ++band)
            {
                const float t = static_cast<float>(band + 1) / kBands;           // 0(위) → 1(아래)
                const Uint8 alpha = static_cast<Uint8>(255.0f * m_lighting.skyAlpha * t * t);   // 제곱: 위쪽이 빨리 옅어짐
                SDL_SetRenderDrawColor(r, m_lighting.sky.r, m_lighting.sky.g, m_lighting.sky.b, alpha);
                const SDL_FRect rect{ left, layout.stripTop + height * band / kBands, width, height / kBands + 1.0f };
                SDL_RenderFillRect(r, &rect);
            }
        }

        // ── 땅: 캠프 아래 한 줄 ──
        if (settings.ground)
        {
            const SDL_Color dirt = LitColor({ 90, 70, 50, 220 }, m_lighting, layout.fireCenterX, layout.fireCenterX);
            const SDL_Color edge = LitColor({ 110, 90, 60, 230 }, m_lighting, layout.fireCenterX, layout.fireCenterX);
            const SDL_FRect ground{ left, layout.fireBottomY - 6.0f, width, 6.0f };
            const SDL_FRect top{ left, layout.fireBottomY - 6.0f, width, 2.0f };
            SDL_SetRenderDrawColor(r, dirt.r, dirt.g, dirt.b, dirt.a);
            SDL_RenderFillRect(r, &ground);
            SDL_SetRenderDrawColor(r, edge.r, edge.g, edge.b, edge.a);
            SDL_RenderFillRect(r, &top);
        }
    }
}