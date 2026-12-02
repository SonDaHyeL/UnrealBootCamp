#pragma once
// 경로 도우미 (SDL 없이 순수 C++로 판정)

#include <filesystem>
#include <string>

namespace vc::core
{
    // UTF-8 문자열 → filesystem 경로 (한글 경로도 안전하게)
    std::filesystem::path PathFromUtf8(const std::string& utf8);

    // assets 폴더 기준 경로 (UTF-8 문자열). 예: AssetPath("sprites/travel.png")
    // 개발 중에는 프로젝트의 assets 원본을 바로 읽는다 (배포 때 exe 옆 복사 방식으로 바꿀 것)
    std::string AssetPath(const std::string& relative);
}