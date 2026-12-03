#pragma once
// 좌우로 왕복하며 걷는 캐릭터의 위치·방향·애니메이션 시간.
// (그리기는 하지 않음 → main에서 SpriteSheet로 그린다)

namespace vc::presentation
{
    struct Walker
    {
        float centerX = 0.0f;       // 캐릭터 가운데의 x (띠 창 기준 픽셀)
        float speed = 30.0f;        // 초당 이동 픽셀
        int dir = 1;                // +1 오른쪽, -1 왼쪽
        float minX = 0.0f;          // 왕복 범위
        float maxX = 0.0f;
        double animTime = 0.0;      // 걷기 시작부터 흐른 시간(초)
        float framesPerSecond = 8.0f;

        bool hasTarget = false; //목표지점 여부 지정. True면 목표지점(targetX)로 걸어감
        float targetX = 0.0f; //목표지점!
        float targetSpeed = 0.0f;   // 목표로 갈 때의 속도 (0이면 travelSpeed: 원정 출입처럼 빠르게)

        // dt: 지난 프레임부터 흐른 시간(초)
        void Update(double dt);

        int GetCurrentFrame(int frameCount) const;

        // 스프라이트가 오른쪽을 보고 그려졌다고 가정 → 왼쪽으로 갈 때 반전
        bool IsFacingLeft() const { return dir < 0; }

        // 모험가가 x까지 걸어가기 시작.
        // moveSpeed: 0이면 빠르게 (원정 출입), 값을 주면 그 속도로 (자리 · 대화 상대에게 천천히)
        void WalkTo(float x, float moveSpeed = 0.0f) { hasTarget = true; targetX = x; targetSpeed = moveSpeed; }
        bool HasArrived() const { return !hasTarget; } //모험가가 목표까지 걸어갔늦지 검사함. 
    };
}