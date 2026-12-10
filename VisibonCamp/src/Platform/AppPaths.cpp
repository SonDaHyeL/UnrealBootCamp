#include "AppPaths.h"

#include <SDL3/SDL.h>

#include "Core/Paths.h"

namespace vc::platform
{
    namespace
    {
        // %APPDATA%\Visibon\VisibonCamp\ (실패하면 빈 경로 = 현재 폴더)
        std::filesystem::path GetPrefFolder()
        {
            char* pref = SDL_GetPrefPath("Visibon", "VisibonCamp");
            if (!pref)
            {
                SDL_Log("SDL_GetPrefPath failed: %s", SDL_GetError());
                return {};
            }
            const std::filesystem::path folder = vc::core::PathFromUtf8(pref);   // SDL은 UTF-8을 준다
            SDL_free(pref);   // SDL이 할당한 메모리는 SDL_free로
            return folder;
        }
    }

    std::filesystem::path GetSavePath()
    {
#ifdef _DEBUG
        return GetPrefFolder() / "save.debug.json";   // 개발용 45배속 세이브는 따로 (Release 세이브와 섞이지 않게)
#else
        return GetPrefFolder() / "save.json";
#endif
    }

    std::filesystem::path GetSettingsPath()
    {
        return GetPrefFolder() / "settings.json";
    }

    void ResolveAssetRoot()
    {
        // SDL3의 SDL_GetBasePath는 SDL이 가진 문자열을 준다 (free 하지 않음). 끝에 '\'가 붙어 있다
        if (const char* base = SDL_GetBasePath())
        {
            const std::string root = std::string(base) + "assets/";
            std::error_code ec;
            if (std::filesystem::is_directory(vc::core::PathFromUtf8(root + "data"), ec))
            {
                vc::core::SetAssetRoot(root);
            }
        }
        else
        {
            SDL_Log("SDL_GetBasePath failed: %s", SDL_GetError());
        }
        SDL_Log("[assets] %s", vc::core::GetAssetRoot().c_str());
    }
}
