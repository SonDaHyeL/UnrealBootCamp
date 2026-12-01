#pragma once
// 결정적 난수기 (SplitMix64).
// 같은 시드 → 어떤 PC·컴파일러에서도 같은 수열. 원정 결과를 시드로 재현하기 위해 직접 구현한다.
// (std::uniform_int_distribution은 컴파일러마다 결과가 달라서 쓰지 않음)

#include <cstdint>

namespace vc::sim
{
    class Rng
    {
    public:
        explicit Rng(std::uint64_t seed) : m_state(seed) {}

        // 64비트 난수 하나
        std::uint64_t Next()
        {
            std::uint64_t z = (m_state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }

        // [lo, hi] 범위 정수 (양 끝 포함). 예: RangeInt(1, 6) = 주사위
        int RangeInt(int lo, int hi)
        {
            const std::uint64_t span = static_cast<std::uint64_t>(hi - lo + 1);
            return lo + static_cast<int>(Next() % span);
        }

    private:
        std::uint64_t m_state;
    };
}