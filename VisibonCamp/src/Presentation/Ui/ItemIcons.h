#pragma once

// 장비 · 전리품 그림 (패널 아이콘). 장면과 따로: 데이터가 같으면 한 번만 불러와 끝까지 쓴다
// 그림 파일: 장비 = sprites/equips/{icon}.png, 전리품 = sprites/items/{icon}.png (ArtDefs의 icon 이름)

#include <string>
#include <unordered_map>

#include <SDL3/SDL.h>

#include "Presentation/ArtDefs.h"
#include "Presentation/Ui/Panel/CampPanel.h"   // Portrait
#include "Simulation/GameData.h"

namespace vc::presentation
{
    class ItemIcons
    {
    public:
        ItemIcons() = default;
        ~ItemIcons() { Destroy(); }
        ItemIcons(const ItemIcons&) = delete;
        ItemIcons& operator=(const ItemIcons&) = delete;

        // 16 · 32도트 등 크기가 섞여 있어도 같은 크기로 보이게, 투명하지 않은 부분만 잘라 쓴다
        void Load(SDL_Renderer* renderer, const vc::sim::GameData& data, const ArtDefs& art);
        void Destroy();   // 렌더러보다 먼저

        // 아이템 id → 그림. 그림이 없는 아이템은 빠져 있다 (패널은 등급 색 네모 + 첫 글자로 그린다)
        const std::unordered_map<std::string, Portrait>& GetAll() const { return m_icons; }

    private:
        std::unordered_map<std::string, Portrait> m_icons;   // 텍스처는 이 객체가 가진다
    };
}
