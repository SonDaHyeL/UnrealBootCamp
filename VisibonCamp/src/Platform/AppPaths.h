#pragma once
// SDL에 의존하는 경로 (그래서 Core가 아니라 Platform)

#include <filesystem>

namespace vc::platform
{
    // %APPDATA%\Visibon\VisibonCamp\save.json (폴더는 SDL이 만들어 준다)
    std::filesystem::path GetSavePath();

    // %APPDATA%\Visibon\VisibonCamp\settings.json (세이브와 따로)
    std::filesystem::path GetSettingsPath();
}
