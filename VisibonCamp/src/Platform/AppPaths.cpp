#include "AppPaths.h"

#include <SDL3/SDL.h>

#include "Core/Paths.h"

namespace vc::platform
{
    std::filesystem::path GetSavePath()
    {
        char* pref = SDL_GetPrefPath("Visibon", "VisibonCamp");
        if (!pref)
        {
            SDL_Log("SDL_GetPrefPath failed: %s", SDL_GetError());
            return "save.json";   // 실패 시 현재 폴더
        }
        const std::filesystem::path folder = vc::core::PathFromUtf8(pref);   // SDL은 UTF-8을 준다
        SDL_free(pref);   // SDL이 할당한 메모리는 SDL_free로
        return folder / "save.json";
    }
}