#pragma once
// 개발자 도구 (시연 · 테스트용): 기다리지 않고 원정 · 시간 · 캠프 단계 · 자원 등을 바로 바꾸는 작은 창.
// F9 또는 트레이 메뉴 [개발자 도구]로 연다. 창 왼쪽 위 (HUD 창들은 오른쪽부터 열린다).
// 그리기(ImGui 프레임 안)에서는 누른 것만 모아 두고, Game이 화면을 다 그린 뒤 Apply로 캠프에 적용한다.

#include <functional>
#include <vector>

#include <SDL3/SDL.h>

#include "Simulation/Camp.h"

namespace vc::app
{
    class DevTools
    {
    public:
        void Toggle() { m_open = !m_open; m_confirmReset = false; }
        bool IsOpen() const { return m_open; }
        bool Contains(SDL_FPoint point) const;   // 열려 있고 마우스가 창 위에 있나 (클릭 통과 · 휠용)

        // ImGui 프레임 안에서 (Hud::DrawWindows와 같은 프레임)
        void Draw(const sim::Camp& camp, sim::TimeSec now);

        struct ApplyResult
        {
            bool changed = false;   // 캠프를 하나라도 바꿨다
            bool reset = false;     // 게임을 처음부터 (Game이 세이브 백업 · 장면 · 패널을 새로 시작해야 한다)
        };
        // 그리기가 끝난 뒤. 모아 둔 명령을 캠프에 적용한다.
        // beforeReset: 리셋 직전에 부른다 (Game이 지금 세이브를 백업). 리셋 뒤 남은 명령은 버린다
        ApplyResult Apply(sim::Camp& camp, const std::function<void()>& beforeReset = {});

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
            ResetGame,         // 전설까지 비운 새 게임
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
        bool m_confirmReset = false;   // [게임 리셋]을 한 번 눌렀다 → "정말?" 줄을 보여 준다
        std::vector<Pending> m_pending;
    };
}
