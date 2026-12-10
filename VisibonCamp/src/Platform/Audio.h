#pragma once
// 소리 (SDL3_mixer). 장치를 못 열거나 파일이 없어도 게임은 그대로 돈다 → 그 소리만 안 난다.
//
// 효과음: 이름(id)으로 등록해 두고 Play("return")처럼 부른다.
// 루프(앰비언트): AddLoop로 끝없이 도는 트랙을 만들고, 매 프레임 SetLoop로 크기 · 좌우만 바꾼다.
//   (껐다 켰다 하면 "툭" 끊기므로 계속 돌리고, 한동안 0이면 그때만 잠시 멈춰 둔다)
// 소리 묶음(버스)마다 볼륨: 전체(master) × 효과음(sfx) / 앰비언트(ambient). 다음 단계에서 음악 버스가 붙는다.

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

typedef struct MIX_Mixer MIX_Mixer;   // SDL_mixer.h를 헤더에 끌어오지 않게
typedef struct MIX_Audio MIX_Audio;
typedef struct MIX_Track MIX_Track;

namespace vc::platform
{
    class Audio
    {
    public:
        Audio() = default;
        ~Audio();
        Audio(const Audio&) = delete;
        Audio& operator=(const Audio&) = delete;

        bool Init();        // 실패하면 false, 이후 모든 호출은 아무 일도 안 한다
        void Shutdown();    // SDL_Quit 전에. 여러 번 불려도 안전
        bool IsReady() const { return m_mixer != nullptr; }

        // 효과음 등록. path = UTF-8. 파일이 없으면 false (로그만)
        // volume: 이 소리의 기본 크기 / minGapSec: 같은 소리가 이 간격보다 자주 나면 무시 (겹쳐서 시끄럽지 않게)
        // then: 이 소리가 끝나면 이어서 낼 소리 id (예: build → complete), thenDelaySec만큼 쉬었다가
        bool LoadSound(const std::string& id, const std::string& path, float volume, double minGapSec,
            const std::string& then = {}, double thenDelaySec = 0.0);

        // 효과음 재생. pan: -1(왼쪽) ~ 0(가운데) ~ +1(오른쪽). 등록 안 된 id면 조용히 무시
        void Play(std::string_view id, float pan = 0.0f);

        // 매 프레임: 끝난 소리의 "이어서 낼 소리"를 튼다
        void Update();

        // 앰비언트 트랙 하나 만들기 (크기 0으로 시작). 반환 = 번호, 실패하면 -1
        // repeat = true: paths[0]을 끝없이 돈다 (모닥불 · 풀벌레)
        // repeat = false: 서 있다가 PlayOnce로 paths 중 하나를 한 번 튼다 (새소리처럼 골라서 · 쉬었다가)
        // 같은 파일을 여러 곳에 두어도 된다 (소리 데이터는 한 번만 읽는다). 없는 파일은 빠진다
        int AddLoop(const std::vector<std::string>& paths, bool repeat);
        // gain: 0~1 (이 트랙의 지금 크기), pan: -1 ~ +1. 매 프레임 불러도 된다
        void SetLoop(int loop, float gain, float pan);

        int GetVariantCount(int loop) const;     // 고를 수 있는 파일 수
        bool PlayOnce(int loop, int variant);    // repeat = false 트랙에서 variant번 파일을 처음부터 한 번
        bool IsBusy(int loop) const;             // 아직 소리가 나는 중 (또는 창이 숨어 멈춘 중)

        // ── 배경음악: 덱(deck) 두 개로 곡을 겹쳐 바꾼다 (크로스페이드). 언제 무엇을 틀지는 MusicPlayer가 정한다 ──
        static constexpr int kMusicDeckCount = 2;
        int LoadMusic(const std::string& path);              // 반환 = 곡 번호, 파일이 없거나 실패하면 -1 (path = UTF-8 전체 경로)
        void UnloadMusic(int music);                         // 곡을 닫는다 (그 곡을 틀던 덱은 멈춘다). 번호는 다음 LoadMusic이 다시 쓴다
        bool PlayMusic(int deck, int music);                 // 그 덱에서 곡을 처음부터 한 번 (크기 0에서 시작)
        void SetMusicGain(int deck, float gain);             // 0~1, 매 프레임 불러도 됨
        void StopMusic(int deck);
        bool IsMusicBusy(int deck) const;                    // 아직 곡이 끝나지 않음 (창이 숨어 멈춘 중 · 멈춤 중 포함)
        // 사용자의 [멈춤]: 그 자리에서 멈췄다가 잇는다. 창을 숨겼다 켜도(ResumeAll) 멈춘 채로 남는다
        void PauseMusic(int deck);
        void ResumeMusic(int deck);
        float GetMusicProgress(int deck) const;              // 그 덱 곡의 진행 0~1 (곡이 없거나 길이를 모르면 -1)

        // 버스 볼륨 (0~1). 값이 바뀔 때만 실제로 적용 → 매 프레임 불러도 됨
        void SetMasterVolume(float volume);
        void SetSfxVolume(float volume);
        void SetAmbientVolume(float volume);
        void SetMusicVolume(float volume);

        // 창이 숨겨졌을 때 (전체화면 앱 · 트레이) 모든 소리를 멈추고, 다시 보이면 잇는다
        void PauseAll();
        void ResumeAll();

    private:
        struct Loop
        {
            MIX_Track* track = nullptr;
            std::vector<MIX_Audio*> variants;   // 고를 수 있는 소리들 (m_loopAudio가 가지고 있다)
            bool repeat = true;     // 끝없이 도는 루프인가 (false = 한 번씩)
            bool paused = false;    // 소리가 0이라 잠시 멈춰 둠 (repeat일 때만)
            float gain = -1.0f;     // 마지막으로 적용한 값
            float pan = 2.0f;
        };
        std::vector<Loop> m_loops;
        std::unordered_map<std::string, MIX_Audio*> m_loopAudio;   // 파일 경로 → 소리 데이터 (루프끼리 나눠 쓴다)
        bool m_allPaused = false;
        float m_ambientVolume = -1.0f;

        std::vector<MIX_Audio*> m_music;                        // 곡들 (LoadMusic 순서)
        MIX_Track* m_musicDecks[kMusicDeckCount] = {};
        float m_musicDeckGain[kMusicDeckCount] = { -1.0f, -1.0f };
        bool m_musicDeckPaused[kMusicDeckCount] = {};           // PauseMusic으로 멈춰 둔 덱
        int m_musicDeckSong[kMusicDeckCount] = { -1, -1 };      // 덱에 걸린 곡 번호 (진행 바용)
        float m_musicVolume = -1.0f;

        static void ApplyPan(MIX_Track* track, float pan);
        MIX_Audio* LoadLoopAudio(const std::string& path);   // 이미 읽었으면 그것을, 없으면 nullptr

        struct Sound
        {
            MIX_Audio* audio = nullptr;
            float volume = 1.0f;
            double minGapSec = 0.0;
            double lastPlayed = -1.0e9;   // 마지막으로 낸 시각 (초, SDL_GetTicks 기준)
            std::string then;             // 끝나면 이어서 낼 소리 (비어 있으면 없음)
            double thenDelaySec = 0.0;
        };

        // 이어서 낼 소리를 기다리는 중 (앞 소리가 나는 트랙이 끝나기를)
        struct Chain
        {
            MIX_Track* track = nullptr;   // 앞 소리가 나는 트랙 (다른 소리가 이 트랙을 쓰면 Play가 이 이음을 지운다)
            std::string next;
            float pan = 0.0f;
            double delaySec = 0.0;
            double readyAt = -1.0;        // 앞 소리가 끝난 뒤 낼 시각 (-1 = 아직 나는 중)
        };
        std::vector<Chain> m_chains;

        MIX_Track* PickSfxTrack();   // 쉬고 있는 효과음 트랙 (다 바쁘면 가장 오래된 것을 끊고 쓴다)

        MIX_Mixer* m_mixer = nullptr;
        bool m_audioSubsystem = false;   // SDL_INIT_AUDIO를 직접 켰나 (→ 끌 때 끈다)
        bool m_mixInit = false;
        std::unordered_map<std::string, Sound> m_sounds;
        std::vector<MIX_Track*> m_sfxTracks;   // 동시에 날 수 있는 효과음 수만큼
        int m_nextTrack = 0;
        float m_masterVolume = -1.0f;   // 마지막으로 적용한 값 (-1 = 아직)
        float m_sfxVolume = -1.0f;
    };
}
