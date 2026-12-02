#include "Paths.h"

namespace vc::core
{
    std::filesystem::path PathFromUtf8(const std::string& utf8)
    {
        // char8_t로 넘겨야 Windows에서 UTF-8로 해석된다 (char로 넘기면 시스템 코드페이지로 해석 → 한글 깨짐)
        return std::filesystem::path(reinterpret_cast<const char8_t*>(utf8.c_str()));
    }

    std::string AssetPath(const std::string& relative)
    {
        // VC_ASSET_ROOT: vcxproj 전처리기 정의 ("<프로젝트 폴더>/assets/")
        return std::string(VC_ASSET_ROOT) + relative;
    }
}