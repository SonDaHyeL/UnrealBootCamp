#include "SkyLayer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Presentation/Lighting.h"   // LerpColor

namespace vc::presentation
{
    namespace
    {
        constexpr float kPi = 3.14159265f;
        constexpr float kSunScale = 3.0f;      // 띠와 같은 도트 크기
        constexpr float kBirdScale = 2.0f;     // 새는 멀리 있으니 조금 작게
        constexpr float kMinHeadroom = 24.0f;  // 머리 공간이 이보다 낮으면 하늘을 안 그린다
        constexpr float kArcRadiusX = 320.0f;  // 해 · 달이 지나는 반원의 가로 반지름 (화면 픽셀)
        constexpr float kSkyParallax = 0.1f;   // 카메라의 10%만 따라간다 (원경 성보다도 멀리)

        // 도트 그림: 글자 하나 = 한 칸, '.' = 빈칸
        // 해: o 테두리 · c 몸통 · h 빛나는 곳
        constexpr const char* kSun[] = {
            "..oooo..",
            ".ohhcco.",
            "ohhcccco",
            "occcccco",
            "occcccco",
            "occcccco",
            ".occcco.",
            "..oooo..",
        };
        // 초승달: m 밝은 면 · s 안쪽 그늘
        constexpr const char* kMoon[] = {
            "..mmmm..",
            ".mmms...",
            "mmms....",
            "mmms....",
            "mmms....",
            "mmms....",
            ".mmms...",
            "..mmmm..",
        };
        constexpr float kBodyCells = 8.0f;    // 해 · 달 그림의 칸 수

        // 새: 날개 올림 / 펼침 두 장면
        constexpr const char* kBirdUp[] = { "#...#", ".#.#.", "..#.." };
        constexpr const char* kBirdFlat[] = { ".....", "##.##", "..#.." };

        // 용 (오른쪽을 본다): b 몸 · w 날개 · f 배 · e 눈. 두 장면의 몸통 줄(3~5)은 같은 자리
        constexpr const char* kDragonUp[] = {
            ".......ww.......",
            "......www.......",
            ".....wwww.......",
            "....wwwww...bbb.",
            "bb.bbbbbbbbbbebb",
            ".bbbbffffffbb...",
            "......b...b.....",
            "................",
            "................",
        };
        constexpr const char* kDragonDown[] = {
            "................",
            "................",
            "................",
            "............bbb.",
            "bb.bbbbbbbbbbebb",
            ".bbbbffffffbb...",
            "....wwwww.b.....",
            ".....wwww.......",
            "......ww........",
        };
        constexpr float kDragonChance = 0.1f;   // 새 떼 대신 용이 나올 확률 (10번에 한 번쯤)
        // 밤의 용: 새가 없는 밤엔 용만, 낮보다 드물게 (초)
        constexpr float kNightDragonFirstMin = 60.0f;    // 밤에 켜거나 밤이 된 뒤 첫 용까지
        constexpr float kNightDragonFirstMax = 180.0f;
        constexpr float kNightDragonGapMin = 180.0f;     // 그다음부터 3~8분에 한 번
        constexpr float kNightDragonGapMax = 480.0f;
        constexpr float kDragonScale = 4.0f;    // 용 도트 크기 (새의 2배) → 64 × 36 px
        constexpr float kDragonWidth = 16.0f * kDragonScale;
        constexpr float kDragonHeight = 9.0f * kDragonScale;
        constexpr float kDragonMouthRow = 4.5f; // 그림에서 입이 있는 줄 (머리 "ebb"의 가운데)

        // 불 뿜기
        constexpr double kBreathSec = 1.2;      // 한 번 뿜는 시간
        constexpr float kFlameCells = 11.0f;    // 가장 길게 뻗을 때 불덩이 수
        constexpr float kFlameReach = 60.0f;    // 불길이 그림 밖으로 나가는 최대 거리 (사라질 때 여유)

        // 입에서 앞으로 뿜는 불. progress 0~1 (확 뻗었다가 잦아든다), dir +1 오른쪽 / -1 왼쪽
        void DrawDragonFire(SDL_Renderer* r, float mouthX, float mouthY, float dir, float progress, float time)
        {
            const float length = std::sin(kPi * progress) * kFlameCells;
            const int puffs = static_cast<int>(length);
            for (int i = 0; i < puffs; ++i)
            {
                const float k = static_cast<float>(i) / kFlameCells;   // 0 입 ~ 1 불길 끝
                const float size = std::round(kBirdScale * (1.5f + k * 4.0f));   // 멀수록 크게 퍼진다
                const float flicker = std::sin(time * 25.0f + i * 1.7f) * kBirdScale * (0.5f + k * 2.0f);
                const float cx = mouthX + dir * (i + 0.5f) * kBirdScale * 2.5f;
                const float cy = mouthY + flicker + k * kBirdScale * 2.0f;   // 끝으로 갈수록 살짝 아래로
                SDL_Color c = (k < 0.3f) ? SDL_Color{ 255, 236, 140, 255 }    // 입 근처: 노랑
                            : (k < 0.65f) ? SDL_Color{ 250, 150, 50, 255 }   // 가운데: 주황
                                          : SDL_Color{ 210, 64, 40, 255 };   // 끝: 빨강
                c.a = static_cast<Uint8>(255.0f * (1.0f - k * 0.55f));
                SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
                const SDL_FRect puff{ std::round(cx - size * 0.5f), std::round(cy - size * 0.5f), size, size };
                SDL_RenderFillRect(r, &puff);
            }
        }

        // 도트 그림 그리기. palette(글자) → 색 (알파 0이면 안 그림). flip이면 좌우 반전
        template <size_t N, typename Palette>
        void DrawDots(SDL_Renderer* r, const char* const (&rows)[N], float x, float y, float scale, Palette palette,
            bool flip = false)
        {
            for (size_t row = 0; row < N; ++row)
            {
                const int width = static_cast<int>(std::strlen(rows[row]));
                for (int col = 0; col < width; ++col)
                {
                    const SDL_Color c = palette(rows[row][col]);
                    if (c.a == 0) continue;
                    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
                    const int drawCol = flip ? width - 1 - col : col;
                    const SDL_FRect dot{ x + drawCol * scale, y + row * scale, scale, scale };
                    SDL_RenderFillRect(r, &dot);
                }
            }
        }

        // 땅선(지평선) 높이. 해 · 달은 이 아래로 내려가면 잘려서 "땅 밑으로" 진다
        float HorizonY(const StripLayout& layout)
        {
            return layout.fireBottomY - 6.0f;   // BackgroundLayer의 땅 윗변과 같은 줄
        }

        // t: 0 뜨는 순간 · 0.5 정오 · 1 지는 순간 → 그림의 왼쪽 위
        // 캠프 위의 반원(타원)을 따라 간다. 양 끝에선 그림이 지평선 아래에 완전히 숨어 있다
        SDL_FPoint ArcPosition(const StripLayout& layout, float cameraX, float t, float size)
        {
            const float centerX = layout.fireCenterX - cameraX * kSkyParallax;   // 반원의 가운데 (모닥불 위)
            const float horizon = HorizonY(layout);
            const float top = layout.skyTop + 2.0f;                  // 정오에 그림 윗변이 닿는 곳
            const float rise = horizon - top;                        // 그림 윗변 기준으로 오르는 높이

            const float angle = kPi * (1.0f - t);                    // π (왼쪽 지평선) → 0 (오른쪽 지평선)
            const float x = centerX + kArcRadiusX * std::cos(angle) - size * 0.5f;
            const float y = horizon - rise * std::sin(angle);        // 그림 윗변: 지평선 → 꼭대기 → 지평선
            return SDL_FPoint{ x, y };
        }
    }

    void SkyLayer::Update(const StripLayout& layout, const DisplaySettings& settings, float hour, double dt, double appTime)
    {
        m_hour = hour;

        // 날고 있는 새: 앞으로. 반대편 화면 밖으로 나가면 사라진다
        for (Bird& bird : m_birds)
        {
            bird.x += m_flockSpeed * static_cast<float>(dt);
            if (bird.dragon && appTime >= bird.nextBreath)   // 용: 이따금 불을 뿜는다
            {
                bird.breathStart = appTime;
                bird.nextBreath = appTime + kBreathSec + Random(2.5f, 6.0f);
            }
        }
        std::erase_if(m_birds, [&](const Bird& bird)
            {
                const float margin = bird.dragon ? kDragonWidth + kFlameReach : 40.0f;   // 그림 · 불길이 다 나간 뒤에
                return m_flockSpeed > 0.0f ? bird.x > layout.width + margin : bird.x < -margin;
            });

        // 새 떼: 낮에만, 앞의 떼가 다 지나간 뒤, 간격을 두고
        if (m_nextFlockTime < 0.0) m_nextFlockTime = appTime + Random(8.0f, 20.0f);   // 켜고 나서 금방 한 번
        const bool headroom = layout.stripTop - layout.skyTop >= kMinHeadroom;
        const bool daytime = hour >= 6.5f && hour <= 18.5f;
        // 밤의 용 시계: 낮엔 비워 두고, 밤이 되면(또는 밤에 켜면) 그때부터 첫 용까지 잰다
        if (daytime) m_nextNightDragonTime = -1.0;
        else if (m_nextNightDragonTime < 0.0) m_nextNightDragonTime = appTime + Random(kNightDragonFirstMin, kNightDragonFirstMax);
        if (settings.birds && headroom && daytime && m_birds.empty() && appTime >= m_nextFlockTime)
        {
            SpawnFlock(layout, appTime);
            m_nextFlockTime = appTime + Random(45.0f, 150.0f);
        }
        // 밤: 새는 자고, 이따금 용만 날아간다 (낮보다 드물게)
        else if (settings.birds && headroom && !daytime && m_birds.empty() && appTime >= m_nextNightDragonTime)
        {
            SpawnDragon(layout, appTime, Random(0.0f, 1.0f) < 0.5f);
            m_nextNightDragonTime = appTime + Random(kNightDragonGapMin, kNightDragonGapMax);
        }
    }

    void SkyLayer::SpawnDragon(const StripLayout& layout, double appTime, bool toRight)
    {
        // 용 한 마리: 새보다 크고, 더 느긋하게, 머리 공간 높이 날아간다
        const float dir = toRight ? 1.0f : -1.0f;
        const float headroom = layout.stripTop - layout.skyTop;
        m_flockSpeed = dir * Random(25.0f, 35.0f);
        Bird dragon;
        dragon.dragon = true;
        dragon.x = toRight ? -kDragonWidth - 8.0f : layout.width + 8.0f;   // 화면 밖에서 완전히 숨은 채로 시작
        dragon.height = std::clamp(Random(kDragonHeight + 4.0f, headroom - 2.0f), kDragonHeight, headroom);
        dragon.phase = Random(0.0f, 2.0f * kPi);
        dragon.nextBreath = appTime + Random(1.5f, 4.0f);   // 화면에 들어온 뒤 첫 불
        m_birds.push_back(dragon);
    }

    void SkyLayer::SpawnFlock(const StripLayout& layout, double appTime)
    {
        const bool toRight = Random(0.0f, 1.0f) < 0.5f;
        const float dir = toRight ? 1.0f : -1.0f;
        const float headroom = layout.stripTop - layout.skyTop;

        // 가끔은 새 떼 대신 용 한 마리
        if (Random(0.0f, 1.0f) < kDragonChance)
        {
            SpawnDragon(layout, appTime, toRight);
            return;
        }

        m_flockSpeed = dir * Random(35.0f, 60.0f);
        const float baseHeight = Random(14.0f, headroom - 8.0f);
        const float startX = toRight ? -20.0f : layout.width + 20.0f;
        const int count = static_cast<int>(Random(1.0f, 4.99f));   // 1~4마리

        float x = startX;
        for (int i = 0; i < count; ++i)
        {
            Bird bird;
            bird.x = x;
            bird.height = std::clamp(baseHeight + Random(-5.0f, 5.0f), 10.0f, headroom - 6.0f);
            bird.phase = Random(0.0f, 2.0f * kPi);
            m_birds.push_back(bird);
            x -= dir * Random(12.0f, 22.0f);   // 뒤따르는 새는 조금 뒤에서
        }
    }

    bool SkyLayer::GetFlyerScreenX(bool dragon, float& outX) const
    {
        float sum = 0.0f;
        int count = 0;
        for (const Bird& bird : m_birds)
        {
            if (bird.dragon != dragon) continue;
            // bird.x는 그림 왼쪽 끝 → 가운데로 (새 5도트, 용 16도트)
            sum += bird.x + (dragon ? kDragonWidth : 5.0f * kBirdScale) * 0.5f;
            ++count;
        }
        if (count == 0) return false;
        outX = sum / static_cast<float>(count);   // 새 떼는 무리의 가운데
        return true;
    }

    void SkyLayer::Draw(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
        float cameraX, double appTime) const
    {
        if (layout.stripTop - layout.skyTop < kMinHeadroom) return;   // 머리 공간이 없으면 하늘도 없다
        if (settings.skyBodies) DrawSunOrMoon(r, layout, cameraX);
        if (settings.birds) DrawBirds(r, layout, appTime);
    }

    void SkyLayer::DrawSunOrMoon(SDL_Renderer* r, const StripLayout& layout, float cameraX) const
    {
        const float size = kBodyCells * kSunScale;

        // 지평선 아래는 그리지 않는다 → 땅 밑에서 떠오르고 땅 밑으로 진다
        const SDL_Rect clip{ 0, 0, static_cast<int>(layout.width), static_cast<int>(HorizonY(layout)) };
        SDL_SetRenderClipRect(r, &clip);

        if (m_hour >= 6.0f && m_hour < 18.0f)   // 해: 6시 뜸 → 12시 꼭대기 → 18시 짐
        {
            const float t = (m_hour - 6.0f) / 12.0f;
            const float high = std::sin(kPi * t);   // 0 지평선 ~ 1 정오
            const SDL_Color core = LerpColor({ 255, 140, 70, 255 }, { 255, 220, 100, 255 }, high);   // 낮을수록 붉게
            const SDL_Color rim = LerpColor({ 220, 90, 50, 255 }, { 245, 170, 60, 255 }, high);
            const SDL_Color shine{ 255, 245, 205, 255 };
            const SDL_FPoint p = ArcPosition(layout, cameraX, t, size);
            DrawDots(r, kSun, p.x, p.y, kSunScale, [&](char c)
                {
                    if (c == 'c') return core;
                    if (c == 'o') return rim;
                    if (c == 'h') return shine;
                    return SDL_Color{ 0, 0, 0, 0 };
                });
        }
        else   // 달: 18시 뜸 → 0시 꼭대기 → 6시 짐
        {
            const float h = (m_hour < 6.0f) ? m_hour + 24.0f : m_hour;
            const float t = (h - 18.0f) / 12.0f;
            const SDL_FPoint p = ArcPosition(layout, cameraX, t, size);
            DrawDots(r, kMoon, p.x, p.y, kSunScale, [](char c)
                {
                    if (c == 'm') return SDL_Color{ 238, 236, 214, 255 };
                    if (c == 's') return SDL_Color{ 186, 192, 204, 255 };
                    return SDL_Color{ 0, 0, 0, 0 };
                });
        }

        SDL_SetRenderClipRect(r, nullptr);   // 자르기 해제 (뒤에 그릴 것들에 영향 없게)
    }

    void SkyLayer::DrawBirds(SDL_Renderer* r, const StripLayout& layout, double appTime) const
    {
        auto ink = [](char c) { return c == '#' ? SDL_Color{ 55, 45, 50, 230 } : SDL_Color{ 0, 0, 0, 0 }; };
        auto dragonColor = [](char c)
            {
                switch (c)
                {
                case 'b': return SDL_Color{ 150, 40, 40, 255 };    // 몸
                case 'w': return SDL_Color{ 105, 28, 34, 255 };    // 날개 (몸보다 어둡게)
                case 'f': return SDL_Color{ 222, 142, 70, 255 };   // 배
                case 'e': return SDL_Color{ 255, 220, 80, 255 };   // 눈
                default:  return SDL_Color{ 0, 0, 0, 0 };
                }
            };
        const bool facingLeft = m_flockSpeed < 0.0f;   // 그림은 오른쪽을 본다 → 왼쪽으로 날면 뒤집는다

        for (const Bird& bird : m_birds)
        {
            const float time = static_cast<float>(appTime);
            if (bird.dragon)   // 용: 느린 날갯짓(초당 1.2번), 크게 오르내림, 이따금 불
            {
                const float bob = std::sin(time * 1.2f + bird.phase) * 3.0f;
                const bool wingsUp = std::fmod(time * 2.4f + bird.phase, 2.0f) < 1.0f;
                const float y = layout.stripTop - bird.height + bob;
                if (wingsUp) DrawDots(r, kDragonUp, bird.x, y, kDragonScale, dragonColor, facingLeft);
                else         DrawDots(r, kDragonDown, bird.x, y, kDragonScale, dragonColor, facingLeft);

                const double breath = appTime - bird.breathStart;
                if (bird.breathStart >= 0.0 && breath < kBreathSec)
                {
                    const float mouthX = facingLeft ? bird.x : bird.x + kDragonWidth;   // 머리 쪽 끝
                    const float mouthY = y + kDragonMouthRow * kDragonScale;
                    DrawDragonFire(r, mouthX, mouthY, facingLeft ? -1.0f : 1.0f,
                        static_cast<float>(breath / kBreathSec), time);
                }
                continue;
            }

            const float bob = std::sin(time * 2.0f + bird.phase) * 2.0f;                 // 살짝 오르내림
            const bool wingsUp = std::fmod(time * 5.0f + bird.phase, 2.0f) < 1.0f;       // 초당 2.5번 날갯짓
            const float y = layout.stripTop - bird.height + bob;
            if (wingsUp) DrawDots(r, kBirdUp, bird.x, y, kBirdScale, ink);
            else         DrawDots(r, kBirdFlat, bird.x, y, kBirdScale, ink);
        }
    }
}