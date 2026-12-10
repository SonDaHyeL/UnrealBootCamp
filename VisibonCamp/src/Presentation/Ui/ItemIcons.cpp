#include "Presentation/Ui/ItemIcons.h"

#include <algorithm>
#include <filesystem>

#include <SDL3_image/SDL_image.h>

#include "Core/Paths.h"

namespace vc::presentation
{
    namespace
    {
        // 파일 하나 → 텍스처 + 투명하지 않은 부분. 파일이 없거나 못 읽으면 false
        bool LoadTrimmed(SDL_Renderer* renderer, const std::string& relative, Portrait& out)
        {
            const std::string path = vc::core::AssetPath(relative);
            if (!std::filesystem::exists(vc::core::PathFromUtf8(path))) return false;
            SDL_Surface* loaded = IMG_Load(path.c_str());
            if (!loaded) return false;
            SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
            SDL_DestroySurface(loaded);
            if (!rgba) return false;

            int minX = rgba->w, minY = rgba->h, maxX = -1, maxY = -1;
            if (SDL_LockSurface(rgba))
            {
                for (int y = 0; y < rgba->h; ++y)
                {
                    const Uint8* row = static_cast<const Uint8*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch;
                    for (int x = 0; x < rgba->w; ++x)
                    {
                        if (row[x * 4 + 3] == 0) continue;
                        minX = std::min(minX, x); maxX = std::max(maxX, x);
                        minY = std::min(minY, y); maxY = std::max(maxY, y);
                    }
                }
                SDL_UnlockSurface(rgba);
            }
            if (maxX < 0) { minX = 0; minY = 0; maxX = rgba->w - 1; maxY = rgba->h - 1; }   // 다 투명하면 통째로

            out.texture = SDL_CreateTextureFromSurface(renderer, rgba);
            SDL_DestroySurface(rgba);
            if (!out.texture) return false;
            SDL_SetTextureScaleMode(out.texture, SDL_SCALEMODE_NEAREST);
            out.src = SDL_FRect{ static_cast<float>(minX), static_cast<float>(minY),
                                 static_cast<float>(maxX - minX + 1), static_cast<float>(maxY - minY + 1) };
            return true;
        }
    }

    void ItemIcons::Load(SDL_Renderer* renderer, const vc::sim::GameData& data, const ArtDefs& art)
    {
        Destroy();
        auto add = [&](const std::string& id, const std::string& relative)
            {
                Portrait icon;
                if (LoadTrimmed(renderer, relative, icon)) m_icons.emplace(id, icon);
            };
        // 그림 이름 목록은 데이터와 같은 순서 ([장비 번호] · [전리품 번호])
        for (size_t i = 0; i < data.equipment.size() && i < art.equipmentIcons.size(); ++i)
        {
            add(data.equipment[i].id, "sprites/equips/" + art.equipmentIcons[i] + ".png");
        }
        for (size_t i = 0; i < data.lootItems.size() && i < art.lootIcons.size(); ++i)
        {
            add(data.lootItems[i].id, "sprites/items/" + art.lootIcons[i] + ".png");
        }
    }

    void ItemIcons::Destroy()
    {
        for (auto& [id, icon] : m_icons)
        {
            if (icon.texture) SDL_DestroyTexture(icon.texture);
        }
        m_icons.clear();
    }
}
