#include "SpriteSheet.h"

#include <SDL3_image/SDL_image.h>

namespace vc::presentation
{
    SpriteSheet::~SpriteSheet()
    {
        Destroy();
    }

    bool SpriteSheet::Load(SDL_Renderer* renderer, const char* path, int frameW, int frameH)
    {
        Destroy();  // 다시 불러오는 경우 이전 텍스처 정리

        // IMG_LoadTexture: 파일 → 서피스 → 텍스처를 한 번에
        m_texture = IMG_LoadTexture(renderer, path);
        if (!m_texture)
        {
            SDL_Log("IMG_LoadTexture failed (%s): %s", path, SDL_GetError());
            return false;
        }

        // 도트가 흐려지지 않게 "가장 가까운 픽셀"로 확대 (안 하면 3배 확대 시 뭉개짐)
        SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_NEAREST);

        float texW = 0.0f;
        float texH = 0.0f;
        SDL_GetTextureSize(m_texture, &texW, &texH);

        m_frameW = (frameW > 0) ? frameW : static_cast<int>(texW);   // 0이면 한 장짜리 그림 (이미지 폭 그대로)
        m_frameH = (frameH > 0) ? frameH : static_cast<int>(texH);   // 0이면 이미지 높이 그대로 (32 또는 48 그림)
        m_frameCount = static_cast<int>(texW) / m_frameW;
        if (m_frameCount <= 0 || static_cast<int>(texH) < m_frameH)
        {
            SDL_Log("Sprite sheet too small (%s): %dx%d", path, static_cast<int>(texW), static_cast<int>(texH));
            Destroy();
            return false;
        }
        return true;
    }

    void SpriteSheet::Destroy()
    {
        if (m_texture)
        {
            SDL_DestroyTexture(m_texture);
            m_texture = nullptr;
        }
        m_frameCount = 0;
    }

    void SpriteSheet::Draw(SDL_Renderer* renderer, int frame, float x, float y, float scale, bool flip) const
    {
        if (!m_texture || m_frameCount == 0)
        {
            return;
        }

        frame %= m_frameCount;   // 범위를 넘는 번호가 와도 안전하게
        if (frame < 0)
        {
            frame += m_frameCount;
        }

        // src: 시트에서 잘라낼 칸, dst: 화면에 그릴 위치·크기
        const SDL_FRect src{
            static_cast<float>(frame * m_frameW), 0.0f,
            static_cast<float>(m_frameW), static_cast<float>(m_frameH) };
        const SDL_FRect dst{
            x, y,
            m_frameW * scale, m_frameH * scale };

        SDL_RenderTextureRotated(renderer, m_texture, &src, &dst,
            0.0, nullptr,
            flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }


    void SpriteSheet::SetTint(Uint8 r, Uint8 g, Uint8 b) const
    {
        if (m_texture)
        {
            SDL_SetTextureColorMod(m_texture, r, g, b);
        }
    }

    void SpriteSheet::SetAlpha(Uint8 a) const
    {
        if (m_texture)
        {
            SDL_SetTextureAlphaMod(m_texture, a);
        }
    }
}