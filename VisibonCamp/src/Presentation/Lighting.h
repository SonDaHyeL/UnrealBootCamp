#pragma once
// 조명: 시간대에 따라 물체에 곱할 빛의 색과 모닥불 빛의 세기.
// 기본값 = 낮(흰색, 모닥불 빛 없음) → 조명을 빼도 원래 색으로 그려진다


#include <SDL3/SDL.h>

namespace vc::presentation {
	struct Lighting
	{
		SDL_Color tint{ 255,255,255,255 }; //물체에 곱할 빛의 색상. 낮은 기본 흰색(본래 색상)
		float glow = 0.0f; //모닥불 빛의 세기. 기본 0.0f ~ 1.0f까지 변화(밤)
		SDL_Color sky{ 0,0,0,255 }; //하늘의 색상
		float skyAlpha = 0.0f;                  // 하늘의 진하기 0~1

		// 횃불 같은 작은 빛 (화면 x). StripScene::Draw가 매 프레임 채운다. 세기는 glow를 따른다 (밤에만)
		static constexpr int kMaxLamps = 12;
		float lampX[kMaxLamps]{};
		int lampCount = 0;
	};

	// a → b 사이를 t(0~1)만큼 섞은 색 (알파도 함께)
	inline SDL_Color LerpColor(SDL_Color a, SDL_Color b, float t)
	{
		auto mix = [t](Uint8 x, Uint8 y)
			{
				return static_cast<Uint8>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t);
			};
		return SDL_Color{ mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a) };
	}

	// base 색에 조명을 입힌다: 빛의 색을 곱하고, 모닥불(fireX) 가까이면 따뜻한 빛 쪽으로 끌어당긴다
	inline SDL_Color LitColor(SDL_Color base, const Lighting& light, float x, float fireX) {
        constexpr float kGlowRadius = 260.0f;   // 모닥불 빛이 닿는 거리
        constexpr float kGlowStrength = 0.6f;   // 가장 가까울 때 따뜻한 빛으로 60%까지

        auto mul = [](Uint8 a, Uint8 b) { return static_cast<float>(a) * static_cast<float>(b) / 255.0f; };

        // 1) 빛의 색 곱하기
        float r = mul(base.r, light.tint.r);
        float g = mul(base.g, light.tint.g);
        float b = mul(base.b, light.tint.b);

        constexpr float kLampRadius = 110.0f;   // 횃불 빛이 닿는 거리 (모닥불보다 좁게)
        constexpr float kLampStrength = 0.55f;  // 횃불 빛의 세기 (모닥불 대비)

        // 2) 모닥불 · 횃불 가까이면 따뜻한 빛 (255, 190, 140)을 받은 색 쪽으로.
        //    빛끼리 더하지 않고 가장 가까운(센) 빛만 쓴다 → 여러 개가 겹쳐도 모닥불보다 밝아지지 않는다
        float closeness = SDL_max(0.0f, 1.0f - SDL_fabsf(x - fireX) / kGlowRadius);
        for (int i = 0; i < light.lampCount; ++i)
        {
            const float lamp = SDL_max(0.0f, 1.0f - SDL_fabsf(x - light.lampX[i]) / kLampRadius) * kLampStrength;
            closeness = SDL_max(closeness, lamp);
        }
        const float t = closeness * light.glow * kGlowStrength;
        r += (mul(base.r, 255) - r) * t;
        g += (mul(base.g, 190) - g) * t;
        b += (mul(base.b, 140) - b) * t;

        return SDL_Color{ static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b), base.a };
	}
}