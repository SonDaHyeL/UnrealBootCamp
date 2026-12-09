#pragma once
// SDL에 의존하는 경로 (그래서 Core가 아니라 Platform)

#include <filesystem>

namespace vc::platform
{
    // %APPDATA%\Visibon\VisibonCamp\save.json (폴더는 SDL이 만들어 준다)
    std::filesystem::path GetSavePath();

    // %APPDATA%\Visibon\VisibonCamp\settings.json (세이브와 따로)
    std::filesystem::path GetSettingsPath();

    // assets 폴더를 정한다: exe 옆에 assets\data가 있으면 그것 (배포),
    // 없으면 개발용 기본값 (VC_ASSET_ROOT = 프로젝트의 assets 원본). 데이터를 읽기 전에 한 번
    void ResolveAssetRoot();
}
