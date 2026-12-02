#pragma once
// 그림 크기 관련 공통 상수 (main, PlaceholderArt,이후 StripScene이 함께 쓴다)

namespace vc::presentation
{
    constexpr int kPixelScale = 3;     // 32x32 도트 x3 = 96px (미결정 — 띠 높이와 함께 조정)
    constexpr int kSpriteSize = 32;    // 도트 한 칸 크기

    // 화면에 그려지는 스프라이트 크기 (컴파일할 때 계산됨 → 매 프레임 계산할 필요 없음)
    constexpr float kSpriteDrawSize = static_cast<float>(kSpriteSize * kPixelScale);
}