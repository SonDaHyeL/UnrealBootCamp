#pragma once
// Data 계층: assets/data/*.json 을 읽어 GameData를 채운다.

#include <filesystem>
#include <string>

#include "Presentation/ArtDefs.h"
#include "Simulation/GameData.h"

namespace vc::data
{
    // dataDir 안의 jobs.json, regions.json, events.json 을 읽는다.
    // 같은 파일에서 화면용 값(그림 · 배치)은 art에 따로 채운다 (목록 번호는 out과 같다)
    // 실패하면 out · art는 그대로 두고 false + error에 이유
    bool LoadGameData(const std::filesystem::path& dataDir, vc::sim::GameData& out,
        vc::presentation::ArtDefs& art, std::string& error);
}
