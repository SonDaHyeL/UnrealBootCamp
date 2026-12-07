#pragma once
// 배경 레이어: 시간대 조명 계산 + 하늘 그러데이션 + 별 + 원경 + 땅. 띠 장면(StripScene)과 분리되어 있다.

#include <memory>
#include <vector>

#include <SDL3/SDL.h>

#include "Presentation/DisplaySettings.h"
#include "Presentation/Lighting.h"
#include "Presentation/RenderConstants.h"   // StripLayout
#include "Presentation/SpriteSheet.h"

namespace vc::presentation
{
    class BackgroundLayer
    {
    public:
        BackgroundLayer() = default;
        ~BackgroundLayer();
        BackgroundLayer(const BackgroundLayer&) = delete;
        BackgroundLayer& operator=(const BackgroundLayer&) = delete;

        // 원경 그림 불러오기 (assets/sprites/far/). 파일이 없는 원경은 실루엣 대체 그림 또는 안 그림
        void LoadArt(SDL_Renderer* renderer);
        void Destroy();   // 렌더러보다 먼저

        // 지금 시각(또는 미리보기 시각)으로 조명을 계산
        void Update(const DisplaySettings& settings);

        const Lighting& GetLighting() const { return m_lighting; }
        float GetHour() const { return m_hour; }

        // 띠 장면보다 먼저 그린다. contentLeft/Right: 캠프가 차지하는 범위 (세계 좌표)
        void DrawBack(SDL_Renderer* r, const StripLayout& layout, const DisplaySettings& settings,
            float cameraX, float contentLeft, float contentRight, int campStage) const;   // campStage: 어떤 원경이 보일지 정한다

    private:
        static float LocalHour();                  // 실제 시각 0~24
        static Lighting LightingAt(float hour);    // 키프레임 사이를 섞는다

        // 원경: 목록(kFarArts)에서 지금 단계에 맞는 것마다 그림, 그림이 없으면 대체 실루엣
        void DrawFarView(SDL_Renderer* r, const StripLayout& layout, float cameraX, int campStage) const;
        void DrawFallbackCastle(SDL_Renderer* r, const StripLayout& layout, float cameraX, float parallax, bool complete) const;

        // 밤하늘 별: 저장해 둘 필요 없이 칸마다 해시로 자리를 정한다 (매 프레임 같은 자리)
        void DrawStars(SDL_Renderer* r, const StripLayout& layout, float cameraX,
            float contentLeft, float contentRight) const;
        static float NightAmount(float hour);      // 0(낮) ~ 1(한밤)

        std::vector<std::unique_ptr<SpriteSheet>> m_farSheets;   // kFarArts와 같은 순서 (SpriteSheet는 복사 · 이동이 안 돼서 포인터로)
        Lighting m_lighting;
        float m_hour = 12.0f;
    };
}
