#pragma once
// 세이브(save.json) 불러오기: 백업(.bak) · 깨진 파일 보관 · 옛 형식 정리까지. 저장 자체는 Game::Save (core::WriteJsonAtomic)

#include <filesystem>

#include <SDL3/SDL.h>

#include "Simulation/Camp.h"

namespace vc::app
{
    // 성공 → save.json.bak에 복사. 옛 형식 → 지우고 새 게임. 깨짐 → .broken-<시각>으로 보관 뒤 .bak으로.
    // 그래도 안 되면 camp는 새 게임 그대로. 새 게임이 되는 경우는 알림 창으로 알린다 (window = 알림 창의 부모)
    void LoadCampOrBackup(sim::Camp& camp, const std::filesystem::path& savePath, SDL_Window* window);
}
