// Visibon Camp — 진입점
// 게임의 흐름은 App/Game에 있다. 여기서는 만들고 · 준비하고 · 돌리기만 한다.
// (정리는 Game의 소멸자가 한다: 정상 종료든 초기화 실패든 자동으로)

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include "App/Game.h"

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    SDL_SetMainReady();

    vc::app::Game game;
    if (!game.Init())
    {
        return 1;   // game이 사라지면서 소멸자가 된 만큼만 정리한다
    }
    game.Run();
    return 0;       // 여기서도 소멸자가 저장 · 정리
}