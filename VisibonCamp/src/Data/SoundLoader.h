#pragma once
// Data 계층: assets/data/sounds.json → SoundDefs (효과음 · 앰비언트 · 배경음악).
// 게임 데이터와 달리 틀려도 게임은 계속한다: 항목마다 따로 읽어, 틀린 항목만 빼고 warnings에 이유를 남긴다

#include <filesystem>
#include <string>
#include <vector>

#include "Presentation/Sound/SoundDefs.h"

namespace vc::data
{
    // 파일이 없거나 JSON 문법이 깨졌으면 false (out은 비어 있다). 항목 하나가 틀린 것은 warnings에만
    bool LoadSoundDefs(const std::filesystem::path& file, vc::presentation::SoundDefs& out,
        std::vector<std::string>& warnings);
}
