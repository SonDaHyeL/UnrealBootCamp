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
        return GetPrefFolder() / "save.json";
    }

    std::filesystem::path GetSettingsPath()
    {
        return GetPrefFolder() / "settings.json";
    }
}
