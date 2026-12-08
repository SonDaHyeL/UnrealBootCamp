#pragma once
// 재화 탭: 메뉴 버튼 왼쪽의 작은 양피지 탭. 닫혀 있으면 금화만, 누르면 위로 펼쳐져 자원 다섯 가지를 다 보여 준다.
// ImGui 밖에서 SDL로 도트를 찍어 그린다 (패널이 닫혀 있어도 ImGui 프레임을 돌리지 않게).
// 아이콘 · 숫자는 임시로 코드에 박은 도트 그림이다 → 나중에 이미지로 바꿀 땐 DrawResourceIcon · DrawDigit만 고치면 된다.

#include <SDL3/SDL.h>

#include <vector>

#include "Simulation/Expedition.h"
#include "Simulation/Inventory.h"

namespace vc::presentation
{
    // 펼쳤을 때 위로 늘어나는 높이 (px). 이만큼 창을 위로 키워야 잘리지 않는다
    float ResourceTabExtraHeight();

    // 탭의 자리. right = 탭 오른쪽 끝, centerY = 금화 줄(닫힌 탭)의 세로 가운데.
    // 펼치면 아래쪽(금화 줄)은 그대로 두고 위로 늘어난다. 너비는 가장 긴 숫자에 맞춘다 (열고 닫아도 같은 너비)
    SDL_FRect ResourceTabRect(float right, float centerY, const vc::sim::ResourceBag& inventory, bool open);

    void DrawResourceTab(SDL_Renderer* r, const SDL_FRect& rect, const vc::sim::ResourceBag& inventory,
        bool open, bool hover);

    // 마우스(p)가 올라간 줄의 자원과 그 줄의 세로 가운데 (말풍선 자리). 탭 밖이면 false
    bool ResourceTabRowAt(const SDL_FRect& rect, bool open, SDL_FPoint p,
        vc::sim::Resource& outResource, float& outCenterY);

    // ── 일지 버튼: 재화 탭 왼쪽의 같은 양피지 탭. 두루마리 아이콘 + 안 읽은 줄 수(빨간 숫자, 0이면 안 보임) ──
    SDL_FRect JournalButtonRect(float right, float centerY, int unread);
    void DrawJournalButton(SDL_Renderer* r, const SDL_FRect& rect, int unread, bool open, bool hover);

    // ── 원정 탭: 일지 버튼 왼쪽. 깃발 + 원정마다 작은 진행 막대(최대 3개, 귀환이 빠른 순) + 다음 귀환까지 남은 시간 ──
    // 원정이 없으면 그리지 않는다 (Game이 가린다). 너비는 고정 (시간이 바뀌어도 흔들리지 않게)
    SDL_FRect ExpeditionTabRect(float right, float centerY);
    void DrawExpeditionTab(SDL_Renderer* r, const SDL_FRect& rect,
        const std::vector<vc::sim::Expedition>& expeditions, vc::sim::TimeSec now, bool hover);
}
