#include "Presentation/Ui/MusicNotes.h"

#include <algorithm>
#include <cmath>

namespace vc::presentation
{
    namespace
    {
        constexpr float kDot = 2.0f;            // 음표 도트 한 칸 (px)
        constexpr float kSwayPx = 5.0f;         // 좌우 흔들림 폭
        constexpr float kSwaySpeed = 3.0f;      // 흔들림 빠르기 (라디안/초)
        constexpr float kFadeInSec = 0.3f;
        constexpr float kFadeOutPart = 0.4f;    // 수명의 마지막 40% 동안 사라진다
        constexpr size_t kMaxNotes = 12;

        // 7x7 도트 ('X' = 칠함). 머리가 왼쪽 아래
        const char* const kEighth[7] = {   // ♪
            "...XX..",
            "...X.X.",
            "...X...",
            "...X...",
            "..XX...",
            ".XXX...",
            "..X....",
        };
        const char* const kBeamed[7] = {   // ♫
            "..XXXXX",
            "..X...X",
            "..X...X",
            "..X...X",
            ".XX..XX",
            "XXX.XXX",
            ".X...X.",
        };

        void FillPattern(SDL_Renderer* r, const char* const (&pattern)[7], float left, float top)
        {
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 7; ++col)
                    if (pattern[row][col] == 'X')
                    {
                        const SDL_FRect dot{ left + col * kDot, top + row * kDot, kDot, kDot };
                        SDL_RenderFillRect(r, &dot);
                    }
        }
    }

    void MusicNotes::Update(double dt, float level, SDL_FPoint origin)
    {
        const float step = static_cast<float>(dt);
        for (Note& note : m_notes) note.age += step;
        std::erase_if(m_notes, [](const Note& n) { return n.age >= n.life; });

        if (level <= 0.1f)
        {
            m_spawnLeft = std::min(m_spawnLeft, 0.4);   // 다시 들리기 시작하면 곧 하나
            return;
        }
        m_spawnLeft -= dt * level;   // 작게 들리는 동안(페이드)은 드문드문
        if (m_spawnLeft > 0.0 || m_notes.size() >= kMaxNotes) return;

        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        Note note;
        note.x = origin.x + (unit(m_rng) - 0.5f) * 10.0f - 3.5f * kDot;   // 가운데를 맞추고 조금씩 흩는다
        note.y = origin.y - 7.0f * kDot;
        note.life = 2.4f + unit(m_rng) * 0.8f;
        note.speed = 15.0f + unit(m_rng) * 7.0f;
        note.phase = unit(m_rng) * 6.2832f;
        note.variant = unit(m_rng) < 0.35f ? 1 : 0;
        m_notes.push_back(note);
        m_spawnLeft = 0.7 + unit(m_rng) * 0.6;
    }

    void MusicNotes::Draw(SDL_Renderer* r) const
    {
        if (m_notes.empty()) return;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (const Note& note : m_notes)
        {
            const float t = note.age / note.life;
            float alpha = std::min(1.0f, note.age / kFadeInSec);
            if (t > 1.0f - kFadeOutPart) alpha *= (1.0f - t) / kFadeOutPart;
            if (alpha <= 0.0f) continue;

            const float x = std::round(note.x + std::sin(note.age * kSwaySpeed + note.phase) * kSwayPx);
            const float y = std::round(note.y - note.age * note.speed);
            const auto& pattern = note.variant == 1 ? kBeamed : kEighth;
            const Uint8 a = static_cast<Uint8>(alpha * 255.0f);

            // 테두리 (짙은 가죽): 상하좌우로 한 칸씩 밀어 칠한 뒤 → 위에 양피지 색
            SDL_SetRenderDrawColor(r, 38, 24, 16, static_cast<Uint8>(a * 0.8f));
            FillPattern(r, pattern, x - kDot, y);
            FillPattern(r, pattern, x + kDot, y);
            FillPattern(r, pattern, x, y - kDot);
            FillPattern(r, pattern, x, y + kDot);
            SDL_SetRenderDrawColor(r, 240, 220, 170, a);
            FillPattern(r, pattern, x, y);
        }
    }
}
