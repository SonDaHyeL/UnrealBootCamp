#pragma once
// 배경 레이어: 시간대 조명 계산 + 땅 + 하늘. 띠 장면(StripScene)과 분리되어 있다.
// (나중에 변두리 성&거대한 성의 원경, 패럴랙스도 여기에)

#include <SDL3/SDL.h>

#include "Presentation/DisplaySettings.h"
#include "Presentation/Lighting.h"
#include "Presentation/StripScene.h"   // StripLayout

namespace vc::presentation
{
    class BackgroundLayer
    {
    public:
        // 지금 시각(또는 미리보기 시각)으로 조명을 계산
        void Update(const DisplaySettings& settings);

        const Lighting& GetLighting() const { return m_lighting; }
        float GetHour() const { return m_hour; }

        // 띠 장면보다 먼저 그린다. contentLeft/Right: 캠프가 차지하는 범위 (세계 좌표)
        void DrawBack(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
            float cameraX, float contentLeft, float contentRight, int campStage) const;   // campStage: 원경 성의 모습을 정한다

    private:
        static float LocalHour();                  // 실제 시각 0~24
        static Lighting LightingAt(float hour);    // 키프레임 사이를 섞는다
        void DrawFarCastle(SDL_Renderer* r, const StripLayout& layout, float cameraX, int campStage) const;
        // 밤하늘 별: 저장해 둘 필요 없이 칸마다 해시로 자리를 정한다 (매 프레임 같은 자리)
        void DrawStars(SDL_Renderer* r, const StripLayout& layout, float cameraX,
            float contentLeft, float contentRight) const;
        static float NightAmount(float hour);      // 0(낮) ~ 1(한밤)
        Lighting m_lighting;
        float m_hour = 12.0f;
    };
}