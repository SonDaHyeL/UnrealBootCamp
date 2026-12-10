#pragma once
// 게임이 두 개 켜지지 않게 막는다 (둘이 같은 save.json을 번갈아 덮어쓰지 않게)
// Win32 이름 있는 뮤텍스를 쓴다. 프로그램이 끝나거나 죽으면 Windows가 알아서 풀어 준다

namespace vc::platform
{
    class SingleInstance
    {
    public:
        SingleInstance() = default;
        ~SingleInstance();
        SingleInstance(const SingleInstance&) = delete;
        SingleInstance& operator=(const SingleInstance&) = delete;

        // 처음 켜진 거면 true. 이미 다른 게임이 켜져 있으면 false
        // (Debug와 Release는 세이브가 따로라 이름도 따로: 둘은 같이 켤 수 있다)
        bool Acquire();

    private:
        void* m_mutex = nullptr;   // HANDLE (헤더에 Windows.h를 퍼뜨리지 않으려고 void*)
    };
}
