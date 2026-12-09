#pragma once
// 스프라이트 시트: 가로로 나란히 놓인 같은 크기의 프레임들을 한 장의 텍스처로 들고 있음.

#include <SDL3/SDL.h>

namespace vc::presentation
{
    class SpriteSheet
    {
    public:
        SpriteSheet() = default;
        ~SpriteSheet();

        SpriteSheet(const SpriteSheet&) = delete;
        SpriteSheet& operator=(const SpriteSheet&) = delete;

        // PNG를 불러와 frameW x frameH 칸으로 나눈다. 프레임 수 = 이미지 폭 / frameW.
        // frameW가 0이면 이미지 폭 (한 장짜리), frameH가 0이면 이미지 높이
        bool Load(SDL_Renderer* renderer, const char* path, int frameW, int frameH);

        // ※ 렌더러가 지워지기 "전에" 호출해야 한다
        void Destroy();

        // frame번째 칸을 (x, y)를 왼쪽 위로 하여 scale배로 그린다. flip이면 좌우 반전
        void Draw(SDL_Renderer* renderer, int frame, float x, float y, float scale, bool flip) const;

        bool IsLoaded() const { return m_texture != nullptr; }
        int GetFrameCount() const { return m_frameCount; }
        int GetFrameWidth() const { return m_frameW; }
        int GetFrameHeight() const { return m_frameH; }

        // 다음 Draw부터 색을 곱한다. (255,255,255) = 원래 색
        void SetTint(Uint8 r, Uint8 g, Uint8 b) const;
        // 다음 Draw부터 투명도를 곱한다. 255 = 원래 그대로
        void SetAlpha(Uint8 a) const;

        // 테두리: 그림 모양대로 도트 한 칸 바깥에 color로. 원래 그림보다 "먼저" 그려야 한다 (그림이 안쪽을 덮는다)
        void DrawOutline(SDL_Renderer* renderer, int frame, float x, float y, float scale, bool flip, SDL_Color color) const;

        SDL_Texture* GetTexture() const { return m_texture; }   // ImGui에 그릴 때 (얼굴 그림)
        int GetTopRow() const { return m_topRow; }              // 첫 칸에서 그림이 시작하는 맨 윗줄 (머리 꼭대기)

    private:
        // 보이는 곳 = 흰색. outTopRow = 첫 칸(폭 firstFrameW)의 맨 윗줄
        static SDL_Texture* CreateSilhouette(SDL_Renderer* renderer, SDL_Surface* source, int firstFrameW, int& outTopRow);

        SDL_Texture* m_texture = nullptr;
        int m_topRow = 0;
        SDL_Texture* m_outline = nullptr;   // 흰 그림자 (DrawOutline)
        int m_frameW = 0;
        int m_frameH = 0;
        int m_frameCount = 0;
    };
}