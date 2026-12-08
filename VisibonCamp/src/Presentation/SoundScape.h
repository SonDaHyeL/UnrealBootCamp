#pragma once
// 앰비언트: 장면 위의 "소리 나는 곳"과 "듣는 곳(화면 가운데)"으로 각 루프의 크기 · 좌우를 정한다.
// 예) 왼쪽 끝으로 스크롤하면 모닥불은 작아지고 오른쪽에서 들리며, 밤이면 풀벌레가 커진다.
// 무엇을 어디에 둘지는 assets/data/sounds.json의 "ambient"에서 (코드 수정 없이 조정)

#include <random>
#include <string>
#include <vector>

namespace vc::platform { class Audio; }

namespace vc::presentation
{
    // 소리 나는 곳의 기준
    enum class SoundAnchor
    {
        Campfire,    // 모닥불
        LeftEdge,    // 캠프 왼쪽 끝 (풀숲 · 들판)
        RightEdge,   // 캠프 오른쪽 끝
        Global,      // 어디서나 같은 크기, 가운데 (바람 · 비)
        Birds,       // 날고 있는 새 떼를 따라간다 (없으면 조용)
        Dragon,      // 날고 있는 용을 따라간다 (없으면 조용)
    };

    // 언제 들리나 (노을 · 새벽에는 서서히 바뀐다)
    enum class SoundTime { Always, Day, Night };

    struct AmbientDef
    {
        std::string id;
        std::vector<std::string> files;   // assets 기준 경로. 여러 개면 매번 하나를 골라 튼다
        float gapMinSec = 0.0f;        // 한 번씩 트는 소리: 끝나고 다음까지 쉬는 시간 (무작위 범위)
        float gapMaxSec = 0.0f;
        float volume = 1.0f;           // 가장 가까이 있을 때 크기 (0~1)
        SoundAnchor anchor = SoundAnchor::Global;
        float offset = 0.0f;           // 기준에서 더 옮길 거리 (px, 세계 좌표. 음수 = 왼쪽)
        float radius = 1200.0f;        // 이 거리 밖에서는 안 들린다 (Global은 무시)
        SoundTime time = SoundTime::Always;
        float flareBoost = 1.0f;       // 모닥불이 타오르는 동안(귀환) 크기 배율

        // 파일이 여러 개이거나 쉬는 시간이 있으면 "한 번씩": 고르고 → 틀고 → 쉬고 → 다시 고른다
        // 아니면 파일 하나를 끝없이 돌린다
        bool IsOneShot() const { return files.size() > 1 || gapMaxSec > 0.0f; }
    };

    // 이번 프레임에 소리를 정하는 데 필요한 장면 정보 (모두 세계 좌표)
    struct SoundListener
    {
        float listenerX = 0.0f;       // 듣는 곳 = 화면 가운데
        float halfWidth = 1.0f;       // 화면 반폭 (좌우 계산)
        float fireX = 0.0f;
        float contentLeft = 0.0f;     // 캠프가 차지하는 범위
        float contentRight = 0.0f;
        float hour = 12.0f;           // 0~24 (보기 설정의 미리보기 시각도 따른다)
        bool flaring = false;         // 모닥불이 크게 타오르는 중
        bool birdsFlying = false;     // 새 떼가 하늘에 있나 (있으면 birdsX가 그 가운데)
        float birdsX = 0.0f;
        bool dragonFlying = false;
        float dragonX = 0.0f;
    };

    class SoundScape
    {
    public:
        // 루프를 만든다 (파일이 없는 것은 빠진다)
        void Init(platform::Audio& audio, std::vector<AmbientDef> defs);
        // 목표 크기로 서서히 따라간다 (스크롤 · 시간대가 바뀌어도 부드럽게)
        void Update(platform::Audio& audio, const SoundListener& listener, double dt);

    private:
        struct Emitter
        {
            AmbientDef def;
            int loop = -1;          // Audio의 루프 번호
            float gain = 0.0f;      // 지금 크기 (부드럽게 따라가는 값)
            float pan = 0.0f;       // 지금 좌우 (따라갈 대상이 사라져도 줄어드는 동안은 그 자리에서)

            // 한 번씩 트는 소리
            bool oneShot = false;
            bool wasBusy = false;   // 지난 프레임에 소리가 나고 있었나 (끝난 순간을 알려고)
            double waitLeft = 0.0;  // 다음 소리까지 남은 쉬는 시간
            int lastVariant = -1;
        };
        void UpdateOneShot(platform::Audio& audio, Emitter& e, double dt);   // 끝났으면 쉬었다가 하나 골라 튼다

        std::vector<Emitter> m_emitters;
        std::mt19937 m_rng{ std::random_device{}() };   // 소리 고르기 · 쉬는 시간 (연출용)
    };

    // 밤 정도: 낮 0 ~ 밤 1 (18~20시 서서히 어두워지고, 5~7시 서서히 밝아진다)
    float NightWeight(float hour);
}
