#include "Presentation/Scene/SpriteSheet.h"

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

        // 파일 → 서피스 (윤곽선용 흰 그림자도 여기서 만든다) → 텍스처
        SDL_Surface* loaded = IMG_Load(path);
        if (!loaded)
        {
            SDL_Log("IMG_Load failed (%s): %s", path, SDL_GetError());
            return false;
        }
        m_texture = SDL_CreateTextureFromSurface(renderer, loaded);
        if (!m_texture)
        {
            SDL_Log("SDL_CreateTextureFromSurface failed (%s): %s", path, SDL_GetError());
            SDL_DestroySurface(loaded);
            return false;
        }
        m_outline = CreateSilhouette(renderer, loaded, frameW > 0 ? frameW : loaded->w, m_topRow);   // 실패해도 그림은 그대로 (윤곽선만 안 나온다)
        SDL_DestroySurface(loaded);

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
        if (m_outline)
        {
            SDL_DestroyTexture(m_outline);
            m_outline = nullptr;
        }
        m_frameCount = 0;
    }

    SDL_Texture* SpriteSheet::CreateSilhouette(SDL_Renderer* renderer, SDL_Surface* source, int firstFrameW, int& outTopRow)
    {
        // 보이는 픽셀(알파 > 0)은 불투명한 흰색, 나머지는 투명. 색은 그릴 때 곱해서 입힌다
        // 겸사겸사 첫 칸에서 그림이 시작하는 맨 윗줄도 찾는다 (얼굴 그림을 자를 때)
        outTopRow = 0;
        bool topFound = false;
        SDL_Surface* mask = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
        if (!mask) return nullptr;
        if (SDL_LockSurface(mask))
        {
            for (int y = 0; y < mask->h; ++y)
            {
                Uint8* row = static_cast<Uint8*>(mask->pixels) + y * mask->pitch;
                for (int x = 0; x < mask->w; ++x)
                {
                    Uint8* p = row + x * 4;   // RGBA32 = 메모리 순서 R, G, B, A
                    const bool visible = p[3] > 0;
                    if (visible && !topFound && x < firstFrameW)
                    {
                        outTopRow = y;
                        topFound = true;
                    }
                    p[0] = p[1] = p[2] = 255;
                    p[3] = visible ? 255 : 0;
                }
            }
            SDL_UnlockSurface(mask);
        }
        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, mask);
        SDL_DestroySurface(mask);
        if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        return texture;
    }

    void SpriteSheet::DrawOutline(SDL_Renderer* renderer, int frame, float x, float y, float scale, bool flip,
        SDL_Color color) const
    {
        if (!m_outline || m_frameCount == 0) return;
        frame %= m_frameCount;
        if (frame < 0) frame += m_frameCount;

        const SDL_FRect src{ static_cast<float>(frame * m_frameW), 0.0f,
                             static_cast<float>(m_frameW), static_cast<float>(m_frameH) };
        SDL_SetTextureColorMod(m_outline, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(m_outline, color.a);
        // 도트 한 칸씩 상하좌우로 밀어서 그린다 → 위에 원래 그림을 그리면 가장자리 한 칸만 남는다
        constexpr int kOffsets[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
        for (const auto& o : kOffsets)
        {
            const SDL_FRect dst{ x + o[0] * scale, y + o[1] * scale, m_frameW * scale, m_frameH * scale };
            SDL_RenderTextureRotated(renderer, m_outline, &src, &dst, 0.0, nullptr,
                flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        }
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

        // 패널(ImGui)이 같은 텍스처로 얼굴을 그리면 확대 방식이 바뀔 수 있어서, 그릴 때마다 도트 그대로로
        SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_NEAREST);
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