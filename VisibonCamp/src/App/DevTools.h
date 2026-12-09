#pragma once
// 개발자 도구 (시연 · 테스트용): 기다리지 않고 원정 · 시간 · 캠프 단계 · 자원 등을 바로 바꾸는 작은 창.
// F9 또는 트레이 메뉴 [개발자 도구]로 연다. 창 왼쪽 위 (HUD 창들은 오른쪽부터 열린다).
// 그리기(ImGui 프레임 안)에서는 누른 것만 모아 두고, Game이 화면을 다 그린 뒤 Apply로 캠프에 적용한다.

#include <vector>

#include <SDL3/SDL.h>

#include "Simulation/Camp.h"

namespace vc::app
{
    class DevTools
    {
    public:
        void Toggle() { m_open = !m_open; }
        bool IsOpen() const { return m_open; }
        bool Contains(SDL_FPoint point) const;   // 열려 있고 마우스가 창 위에 있나 (클릭 통과 · 휠용)

        // ImGui 프레임 안에서 (Hud::DrawWindows와 같은 프레임)
        void Draw(const sim::Camp& camp, sim::TimeSec now);

        // 그리기가 끝난 뒤. 모아 둔 명령을 캠프에 적용하고, 하나라도 했으면 true
        bool Apply(sim::Camp& camp);

    private:
        enum class Command
        {
            SkipTime,          // value = 초
            FinishExpeditions,
            UnlockRegions,
            SetCampStage,      // value = 단계
            AddGold,           // value = 양
            AddMaterials,      // value = 재료마다 양
            RestAll,
            RefreshCandidates,
            SpawnMercenary,
            BuildAll,
            MaxFacilities,
            TriggerEnding,
            AddEmbers,         // value = 양
            Close,
        };
        struct Pending
        {
            Command command;
            sim::TimeSec value = 0;
        };

        SDL_FRect Rect() const;
        void Push(Command command, sim::TimeSec value = 0) { m_pending.push_back({ command, value }); }

        bool m_open = false;
        std::vector<Pending> m_pending;
    };
}
