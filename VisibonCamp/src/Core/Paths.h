#pragma once
// 경로 도우미 (SDL 없이 순수 C++로 판정)

#include <filesystem>
#include <string>

namespace vc::core
{
    // UTF-8 문자열 → filesystem 경로 (한글 경로도 안전하게)
    std::filesystem::path PathFromUtf8(const std::string& utf8);
    // filesystem 경로 → UTF-8 문자열 (SDL · 저장 파일에 넘길 때)
    std::string PathToUtf8(const std::filesystem::path& path);

    // assets 폴더 기준 경로 (UTF-8 문자열). 예: AssetPath("sprites/travel.png")
    // 기준 폴더는 SetAssetRoot로 정한다 (안 정하면 개발용 VC_ASSET_ROOT = 프로젝트의 assets 원본)
    std::string AssetPath(const std::string& relative);

    // assets 기준 폴더 (UTF-8, 끝에 '/'가 없으면 붙인다). 첫 AssetPath 전에 부를 것
    void SetAssetRoot(std::string utf8Root);
    const std::string& GetAssetRoot();
}