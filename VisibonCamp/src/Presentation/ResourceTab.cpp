#include "Presentation/ResourceTab.h"

#include <algorithm>
#include <string>

#include "Presentation/RenderConstants.h"

namespace vc::presentation
{
    namespace
    {
        using vc::sim::Resource;
        using vc::sim::ResourceBag;
        using vc::sim::kResourceCount;

        constexpr float kDot = static_cast<float>(kPixelScale);   // 도트 하나 = 3px (띠 그림과 같은 크기)

        // 도트 단위 배치
        constexpr int kBorder = 1;     // 가죽 테두리
        constexpr int kPad = 1;        // 테두리 안쪽 여백
        constexpr int kRowDots = 7;    // 한 줄 높이 (아이콘 · 숫자 5도트 + 위아래 1도트)
        constexpr int kArrowDots = 3;  // 화살표 칸
        constexpr int kIconDots = 5;
        constexpr int kDigitDots = 3;  // 숫자 하나 너비 (+ 사이 1도트)

        // 펼쳤을 때 위에서부터의 순서 (금화는 맨 아래 = 닫힌 탭 자리)
        constexpr Resource kOpenOrder[kResourceCount] = {
            Resource::ManaShard, Resource::Leather, Resource::Ore, Resource::Wood, Resource::Gold };

        // ── 색 ──
        constexpr SDL_Color kLeather{ 38, 24, 16, 235 };        // 테두리 (메뉴 버튼과 같은 짙은 가죽)
        constexpr SDL_Color kParchment{ 232, 212, 164, 240 };   // 양피지
        constexpr SDL_Color kParchmentHover{ 246, 230, 186, 245 };
        constexpr SDL_Color kInk{ 66, 44, 26, 255 };            // 숫자 · 화살표
        constexpr SDL_Color kRule{ 150, 120, 80, 160 };         // 펼쳤을 때 금화 줄 위 구분선

        void SetColor(SDL_Renderer* r, SDL_Color c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); }

        // (x, y) = 그림의 왼쪽 위(px), (dx, dy) = 도트 위치
        void Dot(SDL_Renderer* r, float x, float y, int dx, int dy)
        {
            const SDL_FRect rect{ x + static_cast<float>(dx) * kDot, y + static_cast<float>(dy) * kDot, kDot, kDot };
            SDL_RenderFillRect(r, &rect);
        }

        // ── 3x5 도트 숫자 (줄마다 3비트, 왼쪽이 높은 비트) ──
        constexpr unsigned char kDigits[10][5] = {
            { 7, 5, 5, 5, 7 },   // 0
            { 2, 6, 2, 2, 7 },   // 1
            { 7, 1, 7, 4, 7 },   // 2
            { 7, 1, 7, 1, 7 },   // 3
            { 5, 5, 7, 1, 1 },   // 4
            { 7, 4, 7, 1, 7 },   // 5
            { 7, 4, 7, 5, 7 },   // 6
            { 7, 1, 2, 2, 2 },   // 7
            { 7, 5, 7, 5, 7 },   // 8
            { 7, 5, 7, 1, 7 },   // 9
        };

        void DrawDigit(SDL_Renderer* r, float x, float y, int digit)
        {
            for (int row = 0; row < 5; ++row)
                for (int col = 0; col < 3; ++col)
                    if (kDigits[digit][row] & (4 >> col)) Dot(r, x, y, col, row);
        }

        int DigitCount(int value)
        {
            return static_cast<int>(std::to_string(std::max(0, value)).size());
        }

        int NumberDots(int digits) { return digits * (kDigitDots + 1) - 1; }

        // 오른쪽 끝(right, px)에 맞춰 숫자를 쓴다
        void DrawNumber(SDL_Renderer* r, float right, float y, int value, SDL_Color ink = kInk)
        {
            const std::string text = std::to_string(std::max(0, value));
            float x = right - static_cast<float>(NumberDots(static_cast<int>(text.size()))) * kDot;
            SetColor(r, ink);
            for (char ch : text)
            {
                DrawDigit(r, x, y, ch - '0');
                x += static_cast<float>(kDigitDots + 1) * kDot;
            }
        }

        // ── 임시 자원 아이콘 (5x5 도트). '.' = 비움 ──
        SDL_Color IconColor(char c)
        {
            switch (c)
            {
            case 'D': return { 70, 48, 20, 255 };     // 금화 테두리
            case 'Y': return { 236, 186, 58, 255 };   // 금화
            case 'y': return { 255, 236, 140, 255 };  // 금화 반짝임
            case 'o': return { 186, 128, 32, 255 };   // 금화 그늘
            case 'B': return { 112, 70, 38, 255 };    // 나무 껍질
            case 'R': return { 196, 146, 88, 255 };   // 나이테
            case 'l': return { 232, 198, 140, 255 };  // 나이테 가운데
            case 'G': return { 112, 112, 120, 255 };  // 광석 돌
            case 'g': return { 168, 168, 176, 255 };  // 돌 밝은 면
            case 'b': return { 88, 168, 228, 255 };   // 광맥
            case 'L': return { 164, 104, 56, 255 };   // 가죽
            case 'h': return { 208, 148, 88, 255 };   // 가죽 밝은 면
            case 'C': return { 80, 190, 226, 255 };   // 마나 조각
            case 'c': return { 200, 244, 255, 255 };  // 마나 빛
            case 'W': return { 252, 244, 222, 255 };  // 두루마리 종이
            case 'k': return { 66, 44, 26, 255 };     // 두루마리 글씨
            default:  return { 0, 0, 0, 0 };
            }
        }

        const char* const* IconRows(Resource resource)
        {
            static const char* const gold[5]    = { ".DDD.", "DyYYD", "DYYYD", "DYYoD", ".DDD." };
            static const char* const wood[5]    = { ".....", ".BBR.", "BBRlR", "BBRlR", ".BBR." };
            static const char* const ore[5]     = { "..G..", ".GgG.", "GGbGG", "GgGbG", ".GGG." };
            static const char* const leather[5] = { "L...L", "LLLLL", ".LhL.", ".LLL.", "L...L" };
            static const char* const mana[5]    = { "..C..", ".CcC.", ".CcC.", ".CCC.", "..C.." };
            switch (resource)
            {
            case Resource::Gold:      return gold;
            case Resource::Wood:      return wood;
            case Resource::Ore:       return ore;
            case Resource::Leather:   return leather;
            case Resource::ManaShard: return mana;
            default:                  return gold;
            }
        }

        void DrawIcon(SDL_Renderer* r, float x, float y, const char* const* rows)
        {
            for (int row = 0; row < 5; ++row)
            {
                for (int col = 0; col < 5; ++col)
                {
                    const char c = rows[row][col];
                    if (c == '.') continue;
                    SetColor(r, IconColor(c));
                    Dot(r, x, y, col, row);
                }
            }
        }

        void DrawResourceIcon(SDL_Renderer* r, float x, float y, Resource resource)
        {
            DrawIcon(r, x, y, IconRows(resource));
        }

        // 양피지 탭 바탕 (테두리 네 모서리를 빼서 둥글게). 반환 = 안쪽 양피지 칸
        SDL_FRect DrawTabBackground(SDL_Renderer* r, const SDL_FRect& rect, bool bright)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SetColor(r, kLeather);
            const SDL_FRect wide{ rect.x, rect.y + kDot, rect.w, rect.h - kDot * 2.0f };
            const SDL_FRect tall{ rect.x + kDot, rect.y, rect.w - kDot * 2.0f, rect.h };
            SDL_RenderFillRect(r, &wide);
            SDL_RenderFillRect(r, &tall);
            SetColor(r, bright ? kParchmentHover : kParchment);
            const SDL_FRect inner{ rect.x + kDot, rect.y + kDot, rect.w - kDot * 2.0f, rect.h - kDot * 2.0f };
            SDL_RenderFillRect(r, &inner);
            return inner;
        }

        constexpr int kMaxBadge = 99;   // 안 읽은 줄이 이보다 많아도 99로
        constexpr SDL_Color kBadgeInk{ 176, 48, 40, 255 };

        // ▲(펼치기) / ▼(접기). 3x2 도트
        void DrawArrow(SDL_Renderer* r, float x, float y, bool up)
        {
            SetColor(r, kInk);
            const int tip = up ? 0 : 1;
            const int base = up ? 1 : 0;
            Dot(r, x, y, 1, tip);
            for (int i = 0; i < 3; ++i) Dot(r, x, y, i, base);
        }

        int MaxDigits(const ResourceBag& inventory)
        {
            int digits = 1;
            for (int i = 0; i < kResourceCount; ++i)
                digits = std::max(digits, DigitCount(inventory.amounts[i]));
            return digits;
        }

        int WidthDots(const ResourceBag& inventory)
        {
            return kBorder + kPad + kArrowDots + 1 + kIconDots + 2 + NumberDots(MaxDigits(inventory)) + kPad + kBorder;
        }
    }

    float ResourceTabExtraHeight()
    {
        return static_cast<float>((kResourceCount - 1) * kRowDots) * kDot;
    }

    SDL_FRect ResourceTabRect(float right, float centerY, const ResourceBag& inventory, bool open)
    {
        const int rows = open ? kResourceCount : 1;
        const float width = static_cast<float>(WidthDots(inventory)) * kDot;
        const float height = static_cast<float>(kBorder * 2 + rows * kRowDots) * kDot;
        const float bottom = centerY + static_cast<float>(kRowDots) * kDot * 0.5f + static_cast<float>(kBorder) * kDot;
        return SDL_FRect{ right - width, bottom - height, width, height };
    }

    void DrawResourceTab(SDL_Renderer* r, const SDL_FRect& rect, const ResourceBag& inventory, bool open, bool hover)
    {
        const SDL_FRect inner = DrawTabBackground(r, rect, hover);

        const int rows = open ? kResourceCount : 1;
        const float rowH = static_cast<float>(kRowDots) * kDot;
        const float left = rect.x + static_cast<float>(kBorder + kPad) * kDot;
        const float numberRight = rect.x + rect.w - static_cast<float>(kBorder + kPad) * kDot;
        for (int i = 0; i < rows; ++i)
        {
            const Resource resource = open ? kOpenOrder[i] : Resource::Gold;
            const bool goldRow = (i == rows - 1);   // 맨 아래 줄 = 금화 (화살표도 여기)
            const float rowTop = rect.y + kDot + static_cast<float>(i) * rowH;
            const float contentY = rowTop + kDot;   // 5도트 내용의 윗변

            if (open && goldRow)
            {
                SetColor(r, kRule);
                const SDL_FRect rule{ inner.x + kDot, rowTop, inner.w - kDot * 2.0f, 1.0f };
                SDL_RenderFillRect(r, &rule);
            }
            if (goldRow) DrawArrow(r, left, contentY + kDot * 1.5f, !open);
            DrawResourceIcon(r, left + static_cast<float>(kArrowDots + 1) * kDot, contentY, resource);
            DrawNumber(r, numberRight, contentY, inventory[resource]);
        }
    }

    // ───────── 일지 버튼 ─────────

    SDL_FRect JournalButtonRect(float right, float centerY, int unread)
    {
        const int badge = std::min(unread, kMaxBadge);
        const int badgeDots = badge > 0 ? 1 + NumberDots(DigitCount(badge)) : 0;
        const int widthDots = kBorder + kPad + kIconDots + badgeDots + kPad + kBorder;
        const float width = static_cast<float>(widthDots) * kDot;
        const float height = static_cast<float>(kBorder * 2 + kRowDots) * kDot;
        return SDL_FRect{ right - width, centerY - height * 0.5f, width, height };
    }

    void DrawJournalButton(SDL_Renderer* r, const SDL_FRect& rect, int unread, bool open, bool hover)
    {
        DrawTabBackground(r, rect, hover || open);   // 열려 있으면 눌린 듯 밝게

        // 두루마리: 위아래 나무 막대 + 종이 + 글씨 두 줄
        static const char* const scroll[5] = { "BWWWB", ".WkW.", ".WWW.", ".WkW.", "BWWWB" };
        const float left = rect.x + static_cast<float>(kBorder + kPad) * kDot;
        const float contentY = rect.y + static_cast<float>(kBorder + 1) * kDot;
        DrawIcon(r, left, contentY, scroll);

        const int badge = std::min(unread, kMaxBadge);
        if (badge > 0)
        {
            const float right = rect.x + rect.w - static_cast<float>(kBorder + kPad) * kDot;
            DrawNumber(r, right, contentY, badge, kBadgeInk);
        }
    }
}
