#include "SingleInstance.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace vc::platform
{
    namespace
    {
        // Local\ = 지금 로그인한 사용자 세션 안에서만 (세이브도 사용자별 %APPDATA%라서)
#ifdef _DEBUG
        constexpr const wchar_t* kMutexName = L"Local\\Visibon.VisibonCamp.SingleInstance.Debug";
#else
        constexpr const wchar_t* kMutexName = L"Local\\Visibon.VisibonCamp.SingleInstance";
#endif
    }

    SingleInstance::~SingleInstance()
    {
        if (m_mutex) CloseHandle(static_cast<HANDLE>(m_mutex));
    }

    bool SingleInstance::Acquire()
    {
        if (m_mutex) return true;
        HANDLE mutex = CreateMutexW(nullptr, FALSE, kMutexName);
        if (!mutex)
        {
            return true;   // 뮤텍스를 못 만들면 막지 않는다 (확인 못 했다고 게임을 못 켜게 하지는 않게)
        }
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(mutex);   // 먼저 켜진 게임의 것이다
            return false;
        }
        m_mutex = mutex;
        return true;
    }
}
