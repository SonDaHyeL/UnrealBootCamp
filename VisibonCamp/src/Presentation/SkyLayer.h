#pragma once
// 머리 공간의 하늘: 해 · 달이 캠프 위 반원을 따라 땅선 아래에서 떠올라 땅선 아래로 지고,
// 낮에는 가끔 새 떼가 날아간다. 해 · 달은 카메라를 10%만 따라가고, 새는 화면에 고정 (아주 먼 하늘).
// 장면 물체가 아니라 클릭은 그대로 통과한다

#include <random>
#include <vector>

#include <SDL3/SDL.h>

#include "Presentation/DisplaySettings.h"
#include "Presentation/RenderConstants.h"   // StripLayout

namespace vc::presentation
{
    class SkyLayer
    {
    public:
        // hour: 0~24 (BackgroundLayer::GetHour → 보기 탭의 미리보기 시각도 따른다)
        void Update(const StripLayout& layout, const DisplaySettings& settings, float hour, double dt, double appTime);

        // 띠 장면보다 먼저 (높은 지붕 뒤로 지나가게)
        // cameraX: 해 · 달이 아주 살짝 따라 움직이게 (StripScene::GetCameraX)
        void Draw(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
            float cameraX, double appTime) const;

        // 지금 날고 있는 새 떼(dragon = false) 또는 용(true)의 화면 x (가운데). 없으면 false
        // → 앰비언트가 새 소리를 새 떼에 붙여 따라가게 한다
        bool GetFlyerScreenX(bool dragon, float& outX) const;

    private:
        struct Bird
        {
            float x = 0.0f;        // 화면 x
            float height = 0.0f;   // 띠 윗변에서 위로 (패널이 열려 창이 커져도 같은 자리에 보이게)
            float phase = 0.0f;    // 날갯짓 · 오르내림이 새마다 조금씩 어긋나게
            bool dragon = false;   // 새 대신 용 (가끔 한 마리만)
            double nextBreath = 0.0;     // 용: 다음에 불을 뿜을 시각
            double breathStart = -1.0;   // 용: 지금 뿜는 불이 시작된 시각 (-1 = 아직 안 뿜음)
        };

        void SpawnFlock(const StripLayout& layout, double appTime);
        void SpawnDragon(const StripLayout& layout, double appTime, bool toRight);
        void DrawSunOrMoon(SDL_Renderer* r, const StripLayout& layout, float cameraX) const;
        void DrawBirds(SDL_Renderer* r, const StripLayout& layout, double appTime) const;

        std::vector<Bird> m_birds;
        float m_flockSpeed = 0.0f;      // 픽셀/초. 부호 = 방향 (+ 오른쪽으로)
        float m_hour = 12.0f;
        double m_nextFlockTime = -1.0;  // 다음 새 떼가 나올 수 있는 시각 (-1 = 아직 안 정함)
        double m_nextNightDragonTime = -1.0;   // 밤에 다음 용이 나올 수 있는 시각

        std::mt19937 m_rng{ std::random_device{}() };   // 연출용 (저장 안 함)
        float Random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }
    };
}