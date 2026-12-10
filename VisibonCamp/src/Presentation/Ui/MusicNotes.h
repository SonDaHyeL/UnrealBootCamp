#pragma once
// 음표 이펙트: 배경음악이 들리는 동안 음악 플레이어 버튼 위로 ♪ · ♫가 살랑거리며 떠올랐다 사라진다.
// 그림 파일 없이 도트로 그린다 (폰트에 음표 글자가 없을 수 있어서). 버튼 줄과 같이 ImGui 밖에서 SDL로.

#include <random>
#include <vector>

#include <SDL3/SDL.h>

namespace vc::presentation
{
    class MusicNotes
    {
    public:
        // level: 지금 음악이 얼마나 들리나 0~1 (0이면 새 음표가 안 생긴다. 떠 있던 것은 마저 사라진다)
        // origin: 음표가 생기는 곳 (창 좌표, 보통 플레이 버튼 윗변 가운데)
        void Update(double dt, float level, SDL_FPoint origin);
        void Draw(SDL_Renderer* r) const;
        void Clear() { m_notes.clear(); }

    private:
        struct Note
        {
            float x = 0.0f;       // 생긴 곳 (흔들림은 그릴 때 더한다)
            float y = 0.0f;
            float age = 0.0f;
            float life = 1.0f;
            float speed = 18.0f;  // 위로 px/초
            float phase = 0.0f;   // 좌우 흔들림 시작 위치
            int variant = 0;      // 0 = ♪, 1 = ♫
        };
        std::vector<Note> m_notes;
        double m_spawnLeft = 0.0;   // 다음 음표까지
        std::mt19937 m_rng{ std::random_device{}() };
    };
}
