#include "Walker.h"

namespace vc::presentation
{
    void Walker::Update(double dt)
    {
        // 시간 기반 이동: fps가 바뀌어도 같은 속도로 걷는다
        centerX += speed * static_cast<float>(dir) * static_cast<float>(dt);

        // 범위 끝에 닿으면 방향 전환 (범위 밖으로 나간 만큼은 잘라냄)
        if (centerX > maxX)
        {
            centerX = maxX;
            dir = -1;
        }
        else if (centerX < minX)
        {
            centerX = minX;
            dir = 1;
        }

        animTime += dt;
    }

    int Walker::GetCurrentFrame(int frameCount) const
    {
        if (frameCount <= 0)
        {
            return 0;
        }
        // 초당 framesPerSecond장 속도로 0,1,2,3,0,1,...
        return static_cast<int>(animTime * framesPerSecond) % frameCount;
    }
}