#include "Paths.h"

namespace vc::core
{
    std::filesystem::path PathFromUtf8(const std::string& utf8)
    {
        // char8_t로 넘겨야 Windows에서 UTF-8로 해석된다 (char로 넘기면 시스템 코드페이지로 해석 → 한글 깨짐)
        return std::filesystem::path(reinterpret_cast<const char8_t*>(utf8.c_str()));
    }

    std::string PathToUtf8(const std::filesystem::path& path)
    {
        const std::u8string s = path.u8string();
        return std::string(s.begin(), s.end());
    }

    namespace
    {
        std::string& AssetRootStorage()
        {
            // 기본값 = VC_ASSET_ROOT: vcxproj 전처리기 정의 ("<프로젝트 폴더>/assets/", 개발용)
#ifdef VC_ASSET_ROOT
            static std::string root = VC_ASSET_ROOT;
#else
            static std::string root = "assets/";   // 현재 폴더 기준
#endif
            return root;
        }
    }

    void SetAssetRoot(std::string utf8Root)
    {
        if (!utf8Root.empty() && utf8Root.back() != '/' && utf8Root.back() != '\\') utf8Root += '/';
        AssetRootStorage() = std::move(utf8Root);
    }

    const std::string& GetAssetRoot()
    {
        return AssetRootStorage();
    }

    std::string AssetPath(const std::string& relative)
    {
        return AssetRootStorage() + relative;
    }
}