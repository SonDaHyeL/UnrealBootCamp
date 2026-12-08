#pragma once
// 설정 파일(settings.json) 읽기 · 쓰기. 세이브(save.json)와 따로 둔다.

#include <filesystem>

#include "Presentation/DisplaySettings.h"

namespace vc::app
{
    // 파일이 없거나 깨졌으면 기본값. 없는 키는 기본값 (새 설정이 생겨도 옛 파일이 그대로 읽힌다)
    presentation::DisplaySettings LoadSettings(const std::filesystem::path& path);

    // 임시 파일에 쓴 뒤 교체. 실패하면 false
    bool SaveSettings(const std::filesystem::path& path, const presentation::DisplaySettings& settings);
}
