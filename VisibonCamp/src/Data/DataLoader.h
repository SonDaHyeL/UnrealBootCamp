#pragma once
// Data 계층: assets/data/*.json 을 읽어 GameData를 채운다.

#include <filesystem>
#include <string>

#include "Simulation/GameData.h"

namespace vc::data
{
    // dataDir 안의 jobs.json, regions.json, events.json 을 읽는다.
    // 실패하면 out은 그대로 두고 false + error에 이유
    bool LoadGameData(const std::filesystem::path& dataDir, vc::sim::GameData& out, std::string& error);
}
