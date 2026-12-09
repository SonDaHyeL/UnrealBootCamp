#include "Presentation/Scene/Walker.h"

namespace vc::presentation
{
    void Walker::Update(double dt)
    {
        animTime += dt;
        const float travelSpeed = 200.0f; //원정 출입 속도 (목표 속도를 따로 주지 않았을 때)
        const float moveSpeed = hasTarget ? (targetSpeed > 0.0f ? targetSpeed : travelSpeed) : speed;
        const float step = moveSpeed * static_cast<float>(dt);
       

        //목표 지점이 있다면 목표 지점으로 이동한다.
        if (hasTarget) {
            dir = (targetX >= centerX) ? 1 : -1;
            centerX += step * static_cast<float>(dir);

            //목표 지점을 지나치면 도착 처리!
            if ((dir > 0 && centerX >= targetX) || (dir < 0 && centerX <= targetX)) {
                centerX = targetX;
                hasTarget = false;
            }
            return;
        }

        // 따로 목표 지점이 없다면 범위 안에서 왕복한다. 
        // 범위 끝에 닿으면 방향 전환 (범위 밖으로 나간 만큼은 잘라냄)
        centerX += step * static_cast<float>(dir);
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