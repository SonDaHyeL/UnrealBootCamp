#include "BackgroundLayer.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <string>

#include "Core/Paths.h"
#include "Simulation/GameData.h"   // CampStage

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

        // ── 원경 ──
        constexpr float kFarFromFire = 1.0e6f;     // LitColor에 넘길 "모닥불에서 아주 먼 x" → 시간대 색만 받는다
        constexpr double kFarFps = 4.0;            // 여러 프레임인 원경 그림의 애니메이션 빠르기 (깃발 펄럭임 등)
        constexpr int kAnyStage = 99;              // maxStage에 쓰면 "그 뒤로 계속"

        // 그림 파일이 없을 때 대신 그릴 것
        enum class FarFallback { None, OuterCastle, GreatCastle };

        // 원경 하나 = 그림 한 장. 지금 캠프 단계가 [minStage, maxStage]이면 보인다.
        // 그림은 assets/sprites/far/에. 바닥(땅선)에 맞춰 세우고, 가운데가 offsetX에 온다
        struct FarArt
        {
            const char* file;
            int minStage;
            int maxStage;
            float offsetX;     // 모닥불 → 그림 가운데 (세계 좌표, 음수 = 왼쪽)
            float parallax;    // 카메라를 이만큼만 따라간다 (작을수록 멀리)
            float scale;       // 도트 배율 (띠는 3배. 작을수록 멀리)
            Uint8 alpha;       // 흐린 정도 (작을수록 멀리)
            int frameW;        // 프레임 폭 (도트). 0 = 한 장짜리 그림
            FarFallback fallback;
        };

        // 새 원경을 넣으려면 여기에 한 줄 + 그림 파일. 목록 순서대로 그린다 (뒤에 적을수록 앞에 보인다)
        // 예) 작은 마을 단계부터 왼쪽 멀리 마을:
        //     { "village.png", vc::sim::CampStage::Village, kAnyStage, -650.0f, 0.3f, 2.0f, 130, 0, FarFallback::None },
        constexpr FarArt kFarArts[] = {
            { "village.png", vc::sim::CampStage::Village, kAnyStage,
            0.0f, 0.3f, 5.0f, 200, 128, FarFallback::None },   // 작은 마을: 모닥불 뒤 가운데 (128×24도트 × 3)
            { "outer_castle.png", vc::sim::CampStage::OuterCastle, vc::sim::CampStage::OuterCastle,
              756.0f, 0.4f, 4.75f, 150, 0, FarFallback::OuterCastle },   // 변두리 성: 성의 일부 (32도트 × 3 = 96px)
            // 3배율: 45도트 × 3 = 135px → 띠(90px) 위 머리 공간(48px)까지 솟는다. 머리 공간을 끄면 위가 잘린다
            { "great_castle.png", vc::sim::CampStage::GreatCastle, kAnyStage,
              790.0f, 0.4f, 3.0f, 150, 128, FarFallback::GreatCastle },   // 거대한 성: 완성 (128폭 4프레임, 깃발)
        };

        // ── 대체 실루엣 성 (그림이 없을 때) ──
        constexpr float kFarOffsetX = 700.0f;      // 모닥불에서 오른쪽으로, 실루엣의 기준점 (세계 좌표)
        constexpr float kFarUnit = 2.0f;           // 실루엣도 2배율
        constexpr Uint8 kFarAlpha = 150;           // 흐릿하게

        struct FarBlock { float x, y, w, h; };     // 단위: kFarUnit, y는 바닥에서 위로

        // 변두리 성: 성의 일부만 (벽 + 탑 둘)
        constexpr FarBlock kFarPartial[] = {
            { 0, 0, 60, 14 },      // 성벽
            { -6, 0, 12, 26 },     // 왼쪽 탑
            { 50, 0, 12, 22 },     // 오른쪽 탑 (짓는 중이라 낮다)
        };
        // 거대한 성: 성벽 + 탑 넷 + 가운데 본성
        constexpr FarBlock kFarComplete[] = {
            { -10, 0, 100, 16 },   // 성벽
            { -16, 0, 14, 30 },    // 탑
            { 20, 0, 12, 34 },
            { 56, 0, 12, 34 },
            { 92, 0, 14, 30 },
            { 32, 0, 24, 40 },     // 본성 (가장 높다)
        };
        // 깃발 꼭대기가 땅(6px) + 45칸 × 2 = 96px → 띠 높이 안에 딱 들어간다 (넘으면 위가 잘린다)
        constexpr FarBlock kFarFlag[] = {
            { 43, 40, 1, 5 },      // 깃대
            { 44, 42, 6, 3 },      // 깃발
        };

        // ── 별 ──
        constexpr float kStarCellW = 36.0f;        // 세계 좌표 칸 너비. 칸마다 별이 하나 있거나 없다
        constexpr float kStarCellH = 12.0f;        // 칸 높이
        constexpr float kStarDensity = 0.28f;      // 칸 중 별이 있는 비율
        constexpr float kStarHorizonGap = 10.0f;   // 땅선 바로 위는 비운다 (지평선 근처는 흐려서 안 보임)
        constexpr float kTwoPi = 6.2831853f;

        // 칸 번호 → 고정된 난수 (저장하지 않아도 매 프레임 같은 별이 같은 자리에)
        Uint32 Hash(int x, int y)
        {
            Uint32 h = static_cast<Uint32>(x) * 374761393u + static_cast<Uint32>(y) * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return h ^ (h >> 16);
        }

        float Byte01(Uint32 h, int byteIndex)   // 해시의 n번째 바이트 → 0~1
        {
            return static_cast<float>((h >> (byteIndex * 8)) & 0xFF) / 255.0f;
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

    float BackgroundLayer::NightAmount(float hour)
    {
        if (hour >= 20.0f || hour < 5.0f) return 1.0f;                // 한밤
        if (hour >= 18.5f) return (hour - 18.5f) / 1.5f;               // 해질녘: 서서히 나타난다
        if (hour < 6.5f) return 1.0f - (hour - 5.0f) / 1.5f;           // 새벽: 서서히 사라진다
        return 0.0f;                                                   // 낮
    }

    void BackgroundLayer::DrawStars(SDL_Renderer* r, const StripLayout& layout, float cameraX,
        float contentLeft, float contentRight) const
    {
        const float night = NightAmount(m_hour);
        if (night <= 0.0f) return;

        const float top = layout.skyTop + 2.0f;
        const float bottom = layout.fireBottomY - 6.0f - kStarHorizonGap;
        const float height = bottom - top;
        if (height <= 0.0f) return;

        // 화면에 보이면서 캠프 폭 안인 칸만
        const float left = std::max(contentLeft, cameraX);
        const float right = std::min(contentRight, cameraX + layout.width);
        if (right <= left) return;
        const int firstCol = static_cast<int>(std::floor(left / kStarCellW));
        const int lastCol = static_cast<int>(std::floor(right / kStarCellW));
        const int rows = static_cast<int>(height / kStarCellH) + 1;

        const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;

        for (int col = firstCol; col <= lastCol; ++col)
        {
            for (int row = 0; row < rows; ++row)
            {
                const Uint32 a = Hash(col, row);
                const Uint32 b = Hash(col + 7919, row * 31 + 17);
                if (Byte01(a, 0) > kStarDensity) continue;   // 이 칸엔 별 없음

                const float worldX = (static_cast<float>(col) + Byte01(a, 1)) * kStarCellW;
                const float y = top + (static_cast<float>(row) + Byte01(a, 2)) * kStarCellH;
                if (worldX < contentLeft || worldX > contentRight || y > bottom) continue;

                // 위쪽일수록 또렷, 지평선 쪽은 옅게
                const float up = (bottom - y) / height;                        // 1(위) → 0(아래)
                const float fade = std::min(1.0f, up * 1.6f);

                const float base = 0.30f + 0.45f * Byte01(a, 3);              // 별마다 밝기가 다르다
                const float speed = 0.6f + 1.4f * Byte01(b, 0);                // 반짝이는 빠르기
                const float twinkle = 0.70f + 0.30f * std::sin(time * speed + Byte01(b, 1) * kTwoPi);
                const float alpha = 255.0f * night * base * twinkle * fade;
                if (alpha < 4.0f) continue;

                // 대부분 흰빛, 가끔 따뜻하거나 차가운 빛
                const float tone = Byte01(b, 2);
                SDL_Color color{ 235, 235, 250, 255 };
                if (tone < 0.15f) color = { 255, 235, 190, 255 };
                else if (tone > 0.85f) color = { 195, 215, 255, 255 };

                const float size = (Byte01(b, 3) > 0.88f) ? 2.0f : 1.0f;      // 드물게 큰 별
                const SDL_FRect rect{ std::floor(worldX - cameraX), std::floor(y), size, size };
                SDL_SetRenderDrawColor(r, color.r, color.g, color.b, static_cast<Uint8>(alpha));
                SDL_RenderFillRect(r, &rect);
            }
        }
    }

    // ───────── 원경 그림 ─────────

    BackgroundLayer::~BackgroundLayer()
    {
        Destroy();
    }

    void BackgroundLayer::LoadArt(SDL_Renderer* renderer)
    {
        m_farSheets.clear();
        for (const FarArt& art : kFarArts)
        {
            m_farSheets.push_back(std::make_unique<SpriteSheet>());
            const std::string path = vc::core::AssetPath(std::string("sprites/far/") + art.file);
            if (!std::filesystem::exists(vc::core::PathFromUtf8(path))) continue;   // 없으면 대체 그림
            m_farSheets.back()->Load(renderer, path.c_str(), art.frameW, 0);
        }
    }

    void BackgroundLayer::Destroy()
    {
        m_farSheets.clear();   // unique_ptr → SpriteSheet 소멸자가 텍스처를 지운다
    }

    void BackgroundLayer::DrawFarView(SDL_Renderer* r, const StripLayout& layout, float cameraX, int campStage) const
    {
        const float bottom = layout.fireBottomY - 6.0f;   // 땅 위
        // 모닥불 빛은 안 받는다 (멀어서) → 시간대 색만
        const SDL_Color lit = LitColor({ 255, 255, 255, 255 }, m_lighting, kFarFromFire, 0.0f);
        const int frame = static_cast<int>(static_cast<double>(SDL_GetTicks()) / 1000.0 * kFarFps);

        for (size_t i = 0; i < std::size(kFarArts); ++i)
        {
            const FarArt& art = kFarArts[i];
            if (campStage < art.minStage || campStage > art.maxStage) continue;

            const SpriteSheet* sheet = (i < m_farSheets.size()) ? m_farSheets[i].get() : nullptr;
            if (!sheet || !sheet->IsLoaded())
            {
                // 그림이 없으면 대체 실루엣 (없으면 안 그림)
                if (art.fallback != FarFallback::None)
                {
                    DrawFallbackCastle(r, layout, cameraX, art.parallax, art.fallback == FarFallback::GreatCastle);
                }
                continue;
            }

            // 패럴랙스: 카메라를 덜 따라간다 → 스크롤할 때 천천히 지나간다
            const float centerX = layout.fireCenterX + art.offsetX - cameraX * art.parallax;
            const float w = static_cast<float>(sheet->GetFrameWidth()) * art.scale;
            const float h = static_cast<float>(sheet->GetFrameHeight()) * art.scale;
            sheet->SetTint(lit.r, lit.g, lit.b);
            sheet->SetAlpha(art.alpha);
            sheet->Draw(r, frame, std::floor(centerX - w * 0.5f), bottom - h, art.scale, false);
            sheet->SetAlpha(255);
        }
    }

    void BackgroundLayer::DrawFallbackCastle(SDL_Renderer* r, const StripLayout& layout, float cameraX,
        float parallax, bool complete) const
    {
        // 패럴랙스: 카메라를 덜 따라간다 → 스크롤할 때 천천히 지나간다
        const float baseX = layout.fireCenterX + kFarOffsetX - cameraX * parallax;
        const float bottom = layout.fireBottomY - 6.0f;   // 땅 위

        auto drawBlocks = [&](const FarBlock* blocks, size_t count, SDL_Color color)
            {
                const SDL_Color lit = LitColor(color, m_lighting, kFarFromFire, 0.0f);   // 모닥불 빛은 안 받는다 (멀어서) → 시간대 색만
                SDL_SetRenderDrawColor(r, lit.r, lit.g, lit.b, kFarAlpha);
                for (size_t i = 0; i < count; ++i)
                {
                    const FarBlock& b = blocks[i];
                    const SDL_FRect rect{ baseX + b.x * kFarUnit, bottom - (b.y + b.h) * kFarUnit,
                                          b.w * kFarUnit, b.h * kFarUnit };
                    SDL_RenderFillRect(r, &rect);
                }
            };

        const SDL_Color silhouette{ 80, 90, 120, 255 };   // 먼 산처럼 푸르스름한 회색
        if (complete)
        {
            drawBlocks(kFarComplete, std::size(kFarComplete), silhouette);
            drawBlocks(kFarFlag, std::size(kFarFlag), { 170, 70, 70, 255 });
        }
        else
        {
            drawBlocks(kFarPartial, std::size(kFarPartial), silhouette);
        }
    }

    void BackgroundLayer::DrawBack(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
        float cameraX, float contentLeft, float contentRight, int campStage) const
    {
        // 캠프가 있는 폭에만 그린다 (화면 전체를 덮지 않게)
        const float left = contentLeft - cameraX;
        const float width = contentRight - contentLeft;

        // ── 하늘: 아래(진함) → 위(투명)로 옅어지는 띠. 머리 공간이 있으면 그 꼭대기부터 ──
        if (settings.sky && m_lighting.skyAlpha > 0.0f)
        {
            constexpr int kBands = 16;   // 높이가 늘어난 만큼 칸도 조금 더 잘게 (계단이 덜 보이게)
            const float top = layout.skyTop;                 // 머리 공간을 끄면 = stripTop
            const float height = layout.fireBottomY - top;
            for (int band = 0; band < kBands; ++band)
            {
                const float t = static_cast<float>(band + 1) / kBands;           // 0(위) → 1(아래)
                // 제곱: 위쪽이 빨리 옅어진다 (세제곱은 너무 옅었다)
                const Uint8 alpha = static_cast<Uint8>(255.0f * m_lighting.skyAlpha * t * t);
                SDL_SetRenderDrawColor(r, m_lighting.sky.r, m_lighting.sky.g, m_lighting.sky.b, alpha);
                const SDL_FRect rect{ left, top + height * band / kBands, width, height / kBands + 1.0f };
                SDL_RenderFillRect(r, &rect);
            }
        }

        // ── 별: 하늘 앞, 해 · 달 · 원경 뒤 ──
        if (settings.stars)
        {
            DrawStars(r, layout, cameraX, contentLeft, contentRight);
        }

        // ── 원경: 하늘 앞, 땅 뒤 ──
        if (settings.farView)
        {
            DrawFarView(r, layout, cameraX, campStage);
        }

        // ── 땅: 캠프 아래 한 줄 ──
        if (settings.ground)
        {
            // 땅은 캠프 전체에 깔리므로 모닥불 빛 없이 시간대 색만
            const SDL_Color dirt = LitColor({ 90, 70, 50, 220 }, m_lighting, kFarFromFire, 0.0f);
            const SDL_Color edge = LitColor({ 110, 90, 60, 230 }, m_lighting, kFarFromFire, 0.0f);
            const SDL_FRect ground{ left, layout.fireBottomY - 6.0f, width, 6.0f };
            const SDL_FRect top{ left, layout.fireBottomY - 6.0f, width, 2.0f };
            SDL_SetRenderDrawColor(r, dirt.r, dirt.g, dirt.b, dirt.a);
            SDL_RenderFillRect(r, &ground);
            SDL_SetRenderDrawColor(r, edge.r, edge.g, edge.b, edge.a);
            SDL_RenderFillRect(r, &top);
        }
    }
}