#include "Presentation/Scene/StripScene.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <numeric>     // std::iota
#include <string>

#include <imgui.h>
#include <SDL3_image/SDL_image.h>

#include "Core/Paths.h"
#include "Presentation/Scene/SceneEffects.h"
#include "Presentation/RenderConstants.h"

namespace vc::presentation
{
    namespace
    {
        using vc::sim::AdventurerState;

        // 모닥불 중심에서 좌우로 걸어갈 거리(px).
        // 대화 위치(모닥불 ± 165 ± 55 = 최대 220)가 범위 안에 들도록 230
        // (범위 밖에 있다가 걷기 시작하면 Walker가 범위 끝으로 잘라 내서 순간이동처럼 보인다)
        constexpr float kWalkRange = 230.0f;
        // 사람이 많아지면 캠프 전체 범위를 넓힌다: 2명 넘는 한 명마다 +kWalkRangePerExtra (최대 kWalkRangeMax)
        constexpr float kWalkRangePerExtra = 100.0f;
        constexpr float kWalkRangeMax = 1500.0f;
        // 돌아다닐 때: 범위 안의 아무 지점을 골라 걸어가고, 닿으면 또 다른 지점을 고른다 (서로 오가며 마주친다)
        constexpr float kHomeFireGap = 75.0f;   // 원정에서 돌아와 설 자리가 모닥불에서 떨어질 최소 거리
        constexpr float kHomeSpread = 90.0f;    // 그 바깥으로 흩어지는 폭 (사람이 많아 걷는 범위가 넓어져도 모닥불 곁에 선다)

        float GetWalkRange(int count)
        {
            return std::min(kWalkRangeMax, kWalkRange + kWalkRangePerExtra * static_cast<float>(std::max(0, count - 2)));
        }
        constexpr double kHoverDelaySec = 0.35;   // 이만큼 머물러야 말풍선 (지나가기만 할 땐 안 뜬다)
        constexpr double kFlareSec = 2.5;      // 귀환 시 모닥불이 타오르는 시간
        constexpr double kBubbleSec = 6.0;     // 말풍선 표시 시간 (마지막 1초는 흐려짐)


        constexpr float kCameraFollow = 8.0f;     // 카메라가 목표를 따라가는 빠르기
        constexpr float kEdgeMargin = 40.0f;      // 캠프 양 끝 여백

        // 시설 · 장식 배치 (Update와 Draw가 같은 값을 쓰도록 한 곳에)
        // 모닥불 → 첫 건물 (왼쪽). 유물 진열대(-235)와 첫 건물 사이가 붙어 보이지 않게 300에서 조금 더 뗐다
        // (진열대를 모닥불 쪽으로 옮기면 앉을 자리(-170)와 겹쳐서, 건물 쪽을 민다)
        constexpr float kFirstBuildingOffset = 355.0f;
        constexpr float kBuildingOverlap = 6.0f;   // 이웃 건물과 겹치는 폭 (32도트 건물끼리면 간격 90 = 예전과 같다)
        // 왼쪽 건물 사이 틈 (px): 2~5 사이에서 건물마다 조금씩 다르게 (너무 붙어 보이지 않게, 줄 맞춘 듯 딱딱하지 않게)
        // 시설 번호로 정해서 매 프레임 · 껐다 켜도 같은 자리
        float LeftBuildingGap(int facilityIndex)
        {
            return 2.0f + static_cast<float>((facilityIndex * 3) % 4);   // 2, 5, 4, 3, 2, 5, ...
        }
        constexpr float kRelicShelfOffset = -235.0f;   // 유물 진열대: 모닥불 왼쪽, 첫 건물(-310) 앞
        // 캠프 단계: 표지판 (작은 마을부터 게시판). 모닥불 오른쪽, 앉는 자리(170)와 천막 사이. 누르면 동료 모집 쪽지
        constexpr float kNoticeBoardOffset = 228.0f;
        constexpr float kTentOffsets[] = { 312.0f, 396.0f };   // 캠프 단계: 천막 (오른쪽, 게시판 뒤로 조금 밀었다)
        constexpr float kFenceStart = 480.0f;                  // 작은 마을: 목책
        // 변두리 성: 성벽 3칸 + 망루 (목책 오른쪽)
        constexpr float kWallStart = 920.0f;
        constexpr float kWallSpacing = 90.0f;
        constexpr int kWallCount = 3;

        constexpr float kFenceSpacing = 78.0f;
        constexpr int kFenceCount = 6;
        // 왼쪽 끝 목책: 오른쪽의 절반 길이. 마지막 왼쪽 건물 바깥에 좌우반전해서 세운다
        constexpr int kLeftFenceCount = kFenceCount / 2;
        constexpr float kLeftFenceGap = 12.0f;   // 마지막 왼쪽 건물과 목책 사이 틈 (px)
        // 오른쪽 건물: 마지막 목책(32도트 = 폭 96)의 오른쪽 끝부터
        constexpr float kRightBuildingStart = kFenceStart + kFenceSpacing * (kFenceCount - 1) + 48.0f;
        // 작은 마을: 횃불 (장식, 클릭 투과). 오른쪽은 목책 0 · 4번 자리, 왼쪽은 왼쪽 목책 양 끝 + 건물 사이
        // 앉는 자리(±110, ±170)는 피한다
        constexpr float kTorchOffsets[] = {
            kFenceStart, kFenceStart + kFenceSpacing * 4,
        };
        constexpr size_t kTorchEveryBuildings = 3;   // 왼쪽 건물 사이: 건물 3개마다 하나

        // 쉬는 모험가: 돌아다니기 <-> 앉아 쉬기 (초, 무작위 범위)
        constexpr double kWalkActivityMin = 15.0;
        constexpr double kWalkActivityMax = 60.0;
        constexpr double kRestActivityMin = 15.0;
        constexpr double kRestActivityMax = 45.0;
        // 걷기가 끝날 때 앉는 대신 그 자리에 멈춰 서 있을 확률(%)과 서 있는 시간(초)
        constexpr int kStandChancePercent = 40;
        constexpr double kStandActivityMin = 10.0;
        constexpr double kStandActivityMax = 15.0;

        // 모닥불 주변 앉을 자리 (모닥불 기준 거리). 간격 60 < 그림 폭 96 → 살짝 겹쳐 앉는다
        // 110 이상: 모닥불(±48)과 모험가(±48)가 겹치지 않는 거리
        constexpr float kSeatOffsets[] = { -170.0f, -110.0f, 110.0f, 170.0f};
        constexpr int kSeatCount = static_cast<int>(std::size(kSeatOffsets));
        constexpr SDL_Color kHighlightColor{ 255, 255, 255, 235 };   // 내려놓으면 인터랙션할 대상의 테두리
        constexpr float kSeatSnap = 30.0f;   // 모험가를 이만큼 안쪽에 내려놓으면 그 자리에 앉힌다 (자리 사이 60px의 절반)

        // 모닥불 대화
        constexpr float kTalkHalfGap = 40.0f;          // 마주 선 두 사람의 가운데로부터의 거리 (사이 80px)
        constexpr float kTalkFireGap = 75.0f;          // 모닥불 중심에서 가까운 사람까지 최소 거리
                                                       // (실제 그림은 칸보다 좁아서 모닥불 ±30, 사람 ±30 정도)
        constexpr float kTalkWalkMultiplier = 1.4f;    // 대화하러 갈 때: 평소보다 살짝 빠르게

        // 자세별 애니메이션 빠르기 (걷기는 Walker의 framesPerSecond)
        constexpr double kRestFps = 2.0;   // 앉아서 숨 쉬는 정도로 천천히
        constexpr double kIdleFps = 3.0;

        // 직업별 임시 색 (직업 그림이 없어서 대체 그림을 쓸 때만). jobs.json의 "tint"
        SDL_Color JobTint(const ArtDefs& art, int job)
        {
            if (job < 0 || job >= static_cast<int>(art.jobs.size())) return { 255, 255, 255, 255 };
            const auto& tint = art.jobs[job].tint;
            return { tint[0], tint[1], tint[2], 255 };
        }

        // 32x32 칸 중 그림이 있는 범위(left ~ right 칸, top ~ 30번째 칸)를 세계 좌표 사각형으로 (판정용)
        SDL_FRect ArtRect(float centerX, float bottomY, int left, int top, int right)
        {
            const float s = static_cast<float>(kPixelScale);
            return SDL_FRect{ centerX + static_cast<float>(left - 16) * s, bottomY + static_cast<float>(top - 32) * s,
                              static_cast<float>(right - left) * s, static_cast<float>(30 - top) * s };
        }

        // 장식 그림 파일 (assets/sprites/decor/). StripScene::DecorArt와 같은 순서
        constexpr const char* kDecorFiles[] = {
            "campfire.png", "tent.png", "fence.png", "wall.png", "wall_gate.png",
            "tower.png", "tower_flag.png", "relic_shelf.png", "torch.png",
            "sign.png", "notice_board.png",
        };
        constexpr double kArtFps = 6.0;   // 여러 프레임인 건물 · 장식 그림의 애니메이션 빠르기

        // 스프라이트가 차지하는 세계 좌표 사각형 (아래 2줄 여백 제외) — 판정용
        SDL_FRect SpriteRect(const SpriteSheet& sheet, float centerX, float bottomY)
        {
            const float s = static_cast<float>(kPixelScale);
            const float w = static_cast<float>(sheet.GetFrameWidth()) * s;
            const float h = static_cast<float>(sheet.GetFrameHeight() - 2) * s;
            return SDL_FRect{ centerX - w * 0.5f, bottomY - 2.0f * s - h, w, h };
        }

        // 머리 위 느낌표 (정리할 게 있다). 노란 '!' + 짙은 테두리, 아래 끝 = bottomY. 천천히 위아래로 떠 있다
        // 스스로 빛나는 표시라 조명을 받지 않는다 (밤에도 보이게)
        void DrawAlertMark(SDL_Renderer* r, float centerX, float bottomY, double appTime)
        {
            static constexpr const char* kMark[] = {
                "OOO",
                "OYO",
                "OYO",
                "OYO",
                "OOO",
                "OYO",
                "OOO",
            };
            constexpr int kRows = 7;
            const float s = static_cast<float>(kPixelScale);
            const float bob = (std::fmod(appTime, 1.2) < 0.6) ? 0.0f : s;   // 1도트씩 오르내림
            const float left = centerX - 1.5f * s;
            const float top = bottomY - kRows * s - bob;

            for (int row = 0; row < kRows; ++row)
            {
                for (int col = 0; col < 3; ++col)
                {
                    const char c = kMark[row][col];
                    if (c == 'O') SDL_SetRenderDrawColor(r, 60, 36, 18, 255);
                    else SDL_SetRenderDrawColor(r, 255, 214, 72, 255);
                    const SDL_FRect dot{ left + col * s, top + row * s, s, s };
                    SDL_RenderFillRect(r, &dot);
                }
            }
        }

        // 정리 대기 중인 전리품 주머니 (7x7 도트, 아래 끝 = bottomY). 끈 위로 금빛이 반짝이고 가끔 들썩인다
        void DrawLootPouch(SDL_Renderer* r, float x, float bottomY, double appTime, const Lighting& light, float fireX)
        {
            static constexpr const char* kPouch[] = {
                "..D.D..",
                "...T...",
                ".BBBBB.",
                "BBbBBBB",
                "BbBBBBB",
                "BBBBBBd",
                ".BBBBd.",
            };
            constexpr int kRows = 7;
            const float s = static_cast<float>(kPixelScale);

            // 2초에 한 번 톡 튀어 오른다 (1도트)
            const double phase = std::fmod(appTime, 2.0);
            const float hop = (phase < 0.25) ? s : 0.0f;
            const float top = bottomY - kRows * s - hop;
            const float centerX = x + 3.5f * s;

            for (int row = 0; row < kRows; ++row)
            {
                for (int col = 0; kPouch[row][col] != '\0'; ++col)
                {
                    SDL_Color base{};
                    switch (kPouch[row][col])
                    {
                    case 'B': base = { 150, 100, 50, 255 }; break;   // 가죽
                    case 'b': base = { 196, 146, 84, 255 }; break;   // 밝은 면
                    case 'd': base = { 104, 68, 34, 255 }; break;    // 그늘
                    case 'D': base = { 90, 60, 30, 255 }; break;     // 묶은 끈
                    case 'T': base = { 214, 176, 88, 255 }; break;   // 금빛 매듭
                    default: continue;
                    }
                    const SDL_Color c = LitColor(base, light, centerX, fireX);
                    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
                    const SDL_FRect dot{ x + col * s, top + row * s, s, s };
                    SDL_RenderFillRect(r, &dot);
                }
            }

            // 입구 위로 금화가 반짝 (밤에도 보이게 조명을 받지 않는다)
            if (std::fmod(appTime, 1.4) < 0.7)
            {
                SDL_SetRenderDrawColor(r, 255, 226, 120, 255);
                const SDL_FRect glint{ x + 5.0f * s, top - s, s, s };
                SDL_RenderFillRect(r, &glint);
            }
        }
    }

    // ───────── 준비 & 정리 ─────────

    StripScene::~StripScene()
    {
        Destroy();
    }

    void StripScene::Init(SDL_Renderer* renderer, const vc::sim::Camp& camp, const ArtDefs& art, float stripWidth)
    {
        m_art = art;
        // 그림 불러오기
        m_fallbackSheet.Load(renderer, vc::core::AssetPath("sprites/travel.png").c_str(), kSpriteSize, kSpriteSize);
        m_jobSheets.clear();
        for (const JobArt& def : m_art.jobs)   // 직업 순서대로 (Adventurer::job 번호 = 이 목록 번호)
        {
            auto& sheets = *m_jobSheets.emplace_back(std::make_unique<JobSheets>());
            for (int pose = 0; pose < kSpritePoseCount; ++pose)
            {
                const std::string& relative = def.sprites[pose];
                if (relative.empty()) continue;   // 이 자세 그림은 아직 없음
                const std::string path = vc::core::AssetPath(relative);
                if (!std::filesystem::exists(vc::core::PathFromUtf8(path)))
                {
                    SDL_Log("Job sprite not found: %s", relative.c_str());
                    continue;
                }
                sheets[pose].Load(renderer, path.c_str(), kSpriteSize, kSpriteSize);
            }
        }
        LoadObjectArt(renderer, camp.GetData());   // 건물 · 장식 그림 (없으면 "그림 없음" 표시)

        // 모험가 배치 + 그림 정하기 (직업은 바뀌지 않으니 여기서 한 번만)
        m_views.clear();
        for (int i = 0; i < camp.GetAdventurerCount(); ++i)
        {
            AddView(camp.GetData(), camp.GetAdventurer(i), stripWidth * 0.5f - 150.0f + 100.0f * i, false);   // 모닥불 주변에 흩어 놓기
        }
        m_departing.clear();
    }

    void StripScene::AddView(const vc::sim::GameData& data, const vc::sim::Adventurer& adventurer, float startX, bool walkIn)
    {
        const int i = static_cast<int>(m_views.size());
        AdventurerView& view = m_views.emplace_back();
        view.id = adventurer.id;

        view.walker.centerX = startX;
        view.walker.speed = 24.0f + 4.0f * (i % 6);   // 속도를 조금씩 달리해 겹치지 않게
        view.walker.dir = (i % 2 == 0) ? 1 : -1;
        // 원정 중에 껐다 켰으면 화면 밖에서 시작. 새로 들어온 사람도 화면 밖(Away)에서 → 쉬는 중이니 걸어 들어온다
        if (walkIn || adventurer.state == AdventurerState::OnExpedition)
        {
            view.visual = Visual::Away;
        }
        view.pendingBubble = walkIn;   // 새 얼굴: 자리에 서면 인사 말풍선
        if (walkIn) view.bubbleText = adventurer.mercenary ? "일감 있소?" : "잘 부탁해요!";

        // 그림 정하기: 걷기 그림이 기준. 다른 자세 그림이 없으면 걷기 그림의 첫 칸으로 서 있는다
        static const JobSheets kNoSheets{};   // 직업 번호가 이상할 때 (전부 안 불러온 그림 → 대체 그림)
        const bool validJob = adventurer.job >= 0 && adventurer.job < static_cast<int>(m_jobSheets.size());
        const JobSheets& own = validJob ? *m_jobSheets[adventurer.job] : kNoSheets;
        const SpriteSheet& ownWalk = own[static_cast<int>(SpritePose::Walk)];
        const SpriteSheet* walk = ownWalk.IsLoaded() ? &ownWalk
            : (m_fallbackSheet.IsLoaded() ? &m_fallbackSheet : nullptr);
        view.tinted = (walk == &m_fallbackSheet);
        view.tint = view.tinted ? JobTint(m_art, adventurer.job) : SDL_Color{ 255, 255, 255, 255 };

        for (int pose = 0; pose < kSpritePoseCount; ++pose)
        {
            const bool isWalk = (pose == static_cast<int>(SpritePose::Walk));
            if (!view.tinted && own[pose].IsLoaded())
            {
                view.sprites[pose] = PoseSprite{ &own[pose], true };   // 그 자세 전용 그림
            }
            else
            {
                view.sprites[pose] = PoseSprite{ walk, isWalk };       // 없으면 걷기 그림 (걷기 외엔 첫 칸 고정)
            }
        }
        view.activityUntil = RandomRange(3.0, 10.0);   // 처음엔 잠깐 걷다가 앉는다
    }

    void StripScene::Destroy()
    {
        for (SpriteSheet& sheet : m_decorSheets) sheet.Destroy();
        m_buildingSheets.clear();   // unique_ptr가 지워지면서 SpriteSheet 소멸자가 텍스처를 정리
        DestroyEquipmentIcons();
        m_jobSheets.clear();   // unique_ptr가 지워지면서 텍스처 정리
        m_fallbackSheet.Destroy();
        for (AdventurerView& view : m_views)
        {
            for (PoseSprite& sprite : view.sprites) sprite.sheet = nullptr;   // 지운 그림을 가리키지 않게
        }
    }

    // ───────── 갱신 ─────────
    //귀환 시 모닥불 쪽으로 오게 함.
    void StripScene::OnReturned(const std::vector<int>& adventurers, double appTime)
    {
        for (int index : adventurers)
        {
            FocusCampfire();
            m_flareUntil = appTime + kFlareSec;   // 모닥불이 크게 타오른다
            if (index >= 0 && index < static_cast<int>(m_views.size()))
            {
                m_views[index].pendingBubble = true;   // 걸어 들어와 자리에 서면 말풍선
                m_views[index].bubbleText = "다녀왔어요!";
            }
        }
    }

    void StripScene::SyncAdventurers(const vc::sim::Camp& camp)
    {
        // 빠른 길: 사람 수와 순서(id)가 그대로면 할 일이 없다 (거의 모든 프레임)
        const int count = camp.GetAdventurerCount();
        bool same = static_cast<int>(m_views.size()) == count;
        for (int i = 0; same && i < count; ++i) same = m_views[i].id == camp.GetAdventurer(i).id;
        if (same) return;

        // Camp 순서대로 다시 늘어놓는다. remap[옛 번호] = 새 번호 (떠났으면 -1)
        std::vector<AdventurerView> old = std::move(m_views);
        m_views.clear();
        std::vector<int> remap(old.size(), -1);
        const float offscreenX = m_layout.width + kSpriteDrawSize;   // 오른쪽 화면 밖 (지난 Update의 배치)
        for (int i = 0; i < count; ++i)
        {
            const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);
            int found = -1;
            for (int j = 0; j < static_cast<int>(old.size()); ++j)
            {
                if (remap[j] < 0 && old[j].id == adventurer.id) { found = j; break; }
            }
            if (found >= 0)
            {
                remap[found] = i;
                m_views.push_back(std::move(old[found]));
            }
            else   // 새 얼굴 (고용 · 합류 · 용병): 오른쪽 화면 밖에서 걸어 들어온다
            {
                AddView(camp.GetData(), adventurer, offscreenX, true);
                FocusCampfire();
            }
        }
        for (int j = 0; j < static_cast<int>(old.size()); ++j)
        {
            if (remap[j] < 0) LeaveScene(old[j]);   // 떠난 사람
        }

        // 번호로 들고 있던 것들을 새 번호로 (떠난 사람이면 -1)
        const auto moved = [&](int index) { return index >= 0 && index < static_cast<int>(remap.size()) ? remap[index] : -1; };
        m_followAdventurer = moved(m_followAdventurer);   // 따라가던 사람이 떠났으면 멈춘다
        m_carried = moved(m_carried);                     // 들고 있던 사람이 떠났으면 놓는다
        if (m_talk.active)
        {
            m_talk.a = moved(m_talk.a);
            m_talk.b = moved(m_talk.b);
            if (m_talk.a < 0 || m_talk.b < 0) m_talk = Talk{};   // 대화하던 사람이 떠났다
            else for (vc::sim::TalkLine& line : m_talk.lines) line.speaker = moved(line.speaker);
        }
        if (m_hasHighlight && m_highlight.kind == DropTarget::Kind::Adventurer)
        {
            m_highlight.index = moved(m_highlight.index);
            if (m_highlight.index < 0) m_hasHighlight = false;
        }
        m_drawOrder.clear();   // 다음 Update에서 다시 만든다
    }

    void StripScene::LeaveScene(const AdventurerView& view)
    {
        // 화면에 보이던 사람이면 오른쪽 밖으로 걸어 나가는 그림을 남긴다
        if (view.visual != Visual::Away)
        {
            Departing leaving;
            leaving.walker = view.walker;
            leaving.walker.minX = -1.0e6f;   // 왕복 범위에 막히지 않게
            leaving.walker.maxX = 1.0e6f;
            leaving.walker.WalkTo(m_layout.width + kSpriteDrawSize);
            leaving.sheet = view.sprites[static_cast<int>(SpritePose::Walk)].sheet;
            leaving.tint = view.tint;   // Camp에서는 이미 빠졌으니 그림을 정할 때 기억해 둔 색으로
            // (높이는 그릴 때 그 프레임의 배치로 정한다: view.rect는 첫 Update 전엔 0이라,
            //  켜자마자 계약이 끝난 용병이 허공에 떠서 걸어 나가곤 했다)
            if (leaving.sheet) m_departing.push_back(leaving);
        }
    }

    void StripScene::ScrollBy(float dx)
    {
        m_cameraTarget += dx;   // 범위 제한은 Update에서 (캠프 크기를 그때 알 수 있으니까)
        m_followAdventurer = -1;   // 직접 굴리면 따라가기를 멈춘다
    }

    void StripScene::FocusCampfire()
    {
        m_cameraTarget = 0.0f;
        m_followAdventurer = -1;
    }

    void StripScene::Update(const vc::sim::Camp& camp, const StripLayout& layout, double dt, double appTime)
    {
        m_layout = layout;
        const float offscreenX = layout.width + kSpriteDrawSize;   // 오른쪽 화면 밖

        // 그림 목록을 Camp와 맞춘다 (새로 온 사람은 걸어 들어오고, 떠난 사람은 걸어 나간다). 보통은 Game이 이미 불렀다
        SyncAdventurers(camp);

        // ── 모닥불 대화: 끝났거나 누가 자리를 떴으면 종료 (모험가를 움직이기 전에) ──
        if (m_talk.active)
        {
            const bool someoneLeft =
                camp.GetAdventurer(m_talk.a).state != AdventurerState::Resting ||
                camp.GetAdventurer(m_talk.b).state != AdventurerState::Resting;
            const bool finished = m_talk.started &&
                appTime >= m_talk.startTime + m_talk.lineSec * static_cast<double>(m_talk.lines.size());
            if (someoneLeft || finished)
            {
                m_talk = Talk{};
            }
        }

        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)   // 용병 표시 (계약 · 정식 영입으로 바뀐다)
        {
            m_views[i].mercenary = camp.GetAdventurer(i).mercenary;
            m_views[i].contracted = camp.GetAdventurer(i).contracted;
        }
        // 떠나는 사람: 화면 밖에 닿으면 지운다
        // 목표는 매 프레임 지금 화면 폭으로 (첫 Update 전에 떠나면 m_layout.width가 아직 0이라서)
        for (Departing& leaving : m_departing)
        {
            leaving.walker.WalkTo(offscreenX);
            leaving.walker.Update(dt);
        }
        std::erase_if(m_departing, [](const Departing& d) { return d.walker.HasArrived(); });

        const float walkRange = GetWalkRange(static_cast<int>(m_views.size()));
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            AdventurerView& view = m_views[i];
            // 모두 같은 범위(모닥불 ± walkRange) 안을 자유롭게 돌아다닌다
            view.walker.minX = layout.fireCenterX - walkRange;
            view.walker.maxX = layout.fireCenterX + walkRange;

            // 들려 있거나 떨어지는 중: 걷기 · 앉기 · 대화 대신 마우스를 따르거나 떨어진다
            if (i == m_carried && camp.GetAdventurer(i).state == AdventurerState::OnExpedition) m_carried = -1;   // 원정을 떠나면 놓는다
            if (i == m_carried || view.liftY > 0.0f)
            {
                UpdateCarried(view, i == m_carried, dt, appTime);
                continue;
            }
            // 원정에서 돌아오거나 새로 온 사람이 설 자리: 모닥불 곁 (모닥불과는 겹치지 않게). 돌아오기 시작하는 순간에만 쓴다
            // (걷는 범위 전체에서 고르면 사람이 많을 때 왼쪽 끝까지 달려가 인사한다)
            float homeX = layout.fireCenterX;
            if (view.visual == Visual::Away)
            {
                const float side = (RandomRange(0.0, 1.0) < 0.5) ? -1.0f : 1.0f;
                const float spread = std::min(kHomeSpread, std::max(0.0f, walkRange - kHomeFireGap));   // 걷는 범위는 넘지 않게
                homeX += side * static_cast<float>(RandomRange(kHomeFireGap, kHomeFireGap + spread));
            }
            const AdventurerState simState = camp.GetAdventurer(i).state;
            const bool talking = IsInTalk(i);
            const bool talkStarted = talking && m_talk.started;

            const bool atCamp = simState == AdventurerState::Resting || simState == AdventurerState::Injured;
            if (!atCamp)   // 원정 · 귀환이면 앉아 있지 않고, 자리도 비운다
            {
                view.sitting = false;
                view.seat = -1;
            }
            if (!atCamp || talking || simState == AdventurerState::Injured)   // 대화 · 부상이면 서 있기 · 혼잣말 걸음을 멈춘다
            {
                view.standing = false;
                view.hasLookAt = false;
                view.monologueWalking = false;
            }

            // 혼잣말 장소에 도착: 멈춰 서서 말한다 (말이 끝나고 조금 더 서 있다가 다시 걷는다)
            if (view.monologueWalking && view.visual == Visual::Patrol && view.walker.HasArrived())
            {
                view.monologueWalking = false;
                view.standing = true;
                view.activityUntil = appTime + view.monologueSec + 1.5;
                view.bubbleText = std::move(view.monologueText);
                view.monologueText.clear();
                view.bubbleUntil = appTime + view.monologueSec;
            }

            if (view.visual == Visual::Patrol && atCamp && !talking && !view.monologueWalking)
            {
                const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);
                const bool injured = simState == AdventurerState::Injured;
                const double tiredness = (adventurer.fatigue >= 50.0) ? 1.5 : 1.0;   // 지치면 더 오래 쉬고 덜 걷는다

                if (view.seat >= 0 && !view.sitting && view.walker.HasArrived())   // 자리에 도착 → 앉는다
                {
                    view.sitting = true;
                    view.activityUntil = appTime + RandomRange(kRestActivityMin, kRestActivityMax) * tiredness;
                }
                else if (injured)   // 다쳤다: 바로 자리를 찾아 앉고, 나을 때까지 일어나지 않는다
                {
                    if (!view.sitting && view.seat < 0)
                    {
                        const int seat = FindFreeSeat(view.walker.centerX - layout.fireCenterX);
                        if (seat >= 0)
                        {
                            view.seat = seat;
                            view.walker.WalkTo(layout.fireCenterX + kSeatOffsets[seat], view.walker.speed);
                        }
                        else
                        {
                            view.sitting = true;               // 자리가 없으면 그 자리에 주저앉는다
                            view.walker.hasTarget = false;
                        }
                    }
                    view.activityUntil = appTime + kRestActivityMin;   // 나으면 조금 더 쉬다가 일어난다
                }
                else if (appTime >= view.activityUntil)
                {
                    if (view.sitting)
                    {
                        view.sitting = false;
                        view.seat = -1;
                        view.activityUntil = appTime + RandomRange(kWalkActivityMin, kWalkActivityMax) / tiredness;
                    }
                    else if (view.standing)   // 서 있다가 다시 걷는다
                    {
                        view.standing = false;
                        view.hasLookAt = false;
                        view.activityUntil = appTime + RandomRange(kWalkActivityMin, kWalkActivityMax) / tiredness;
                    }
                    else if (view.seat < 0 && RandomRange(0.0, 100.0) < kStandChancePercent)
                    {
                        view.standing = true;   // 걷다가 그 자리에 멈춰 선다
                        view.walker.hasTarget = false;
                        view.activityUntil = appTime + RandomRange(kStandActivityMin, kStandActivityMax);
                    }
                    else if (view.seat < 0)
                    {
                        const int seat = FindFreeSeat(view.walker.centerX - layout.fireCenterX);
                        if (seat >= 0)
                        {
                            view.seat = seat;
                            view.walker.WalkTo(layout.fireCenterX + kSeatOffsets[seat], view.walker.speed);
                        }
                        else
                        {
                            view.activityUntil = appTime + 3.0;
                        }
                    }
                }
            }

            // 멈춰 있는 경우: 대화 중 · 전리품을 들고 기다림 · 앉아 쉼
            const bool holdingStill = view.visual == Visual::Patrol &&
                (talkStarted || simState == AdventurerState::Returned || ((view.sitting || view.standing) && !talking));

            if (holdingStill)
            {
                if (talkStarted)   // 상대를 바라본다
                {
                    const int partner = (i == m_talk.a) ? m_talk.b : m_talk.a;
                    view.walker.dir = (m_views[partner].walker.centerX >= view.walker.centerX) ? 1 : -1;
                }
                else   // 전리품을 들고 기다리거나 앉아 쉴 때: 모닥불을 바라본다 (건물 앞 혼잣말이면 건물을)
                {
                    const float lookX = (view.standing && view.hasLookAt) ? view.lookAtX : layout.fireCenterX;
                    if (std::abs(lookX - view.walker.centerX) > 4.0f) view.walker.dir = (lookX >= view.walker.centerX) ? 1 : -1;
                }
            }
            else
            {
                // 돌아다니기: 목표에 닿았으면 범위 안의 다른 지점을 골라 걸어간다
                // (늘 목표가 있으니 Walker의 범위 끝 잘라 내기 · 순간이동도 생기지 않는다)
                if (view.visual == Visual::Patrol && atCamp && !talking && view.seat < 0 && !view.walker.hasTarget &&
                    !view.monologueWalking)
                {
                    const float target = static_cast<float>(RandomRange(view.walker.minX, view.walker.maxX));
                    view.walker.WalkTo(target, view.walker.speed);
                }
                UpdateView(view, simState, dt, offscreenX, homeX);   // 걷기 · 떠나기 · 돌아오기
            }

            // 자세 정하기 (그림만 바뀌고 게임 상태는 그대로)
            SpritePose pose = SpritePose::Walk;
            if (view.visual == Visual::Patrol)
            {
                if (talkStarted || simState == AdventurerState::Returned) pose = SpritePose::Idle;
                else if (view.sitting && !talking)                         pose = SpritePose::Rest;
                else if (view.standing && !talking)                        pose = SpritePose::Idle;
            }
            if (pose != view.pose)
            {
                view.pose = pose;
                view.poseTime = 0.0;   // 자세가 바뀌면 애니메이션을 처음부터
            }
            else
            {
                view.poseTime += dt;
            }

            if (view.pendingBubble && view.visual == Visual::Patrol)   // 자리에 도착한 순간
            {
                view.pendingBubble = false;
                view.bubbleUntil = appTime + kBubbleSec;
            }

            view.rect = SDL_FRect{ view.walker.centerX - kSpriteDrawSize * 0.5f,
                                   layout.fireBottomY - kSpriteDrawSize,
                                   kSpriteDrawSize, kSpriteDrawSize };
        }

        // ── 모닥불 대화: 둘 다 도착했으면 대사 시작 ──
        // (종료 검사는 위쪽, 모험가 반복문 "전에" 한다 → 떠나는 사람이 한 프레임도 멈춰 있지 않게)
        if (m_talk.active && !m_talk.started &&
            m_views[m_talk.a].walker.HasArrived() && m_views[m_talk.b].walker.HasArrived())
        {
            m_talk.started = true;
            m_talk.startTime = appTime;
        }

        // ── 모험가 그리는 순서 (상태 · 대화가 다 정해진 뒤에) ──
        UpdateDrawOrder(camp);

        // ── 장면 물체 (그리기 · 판정 · 내용 범위가 함께 쓴다) ──
        BuildObjects(camp, layout);

        // ── 캠프 내용의 범위 (세계 좌표): 모험가가 걷는 범위 + 모든 물체 ──
        float contentLeft = layout.fireCenterX - walkRange - kSpriteDrawSize;
        float contentRight = layout.fireCenterX + walkRange + kSpriteDrawSize;
        for (const SceneObject& object : m_objects)
        {
            // 32도트 칸 또는 실제 그림 크기 중 넓은 쪽 (넓은 건물이 끝에 와도 잘리지 않게)
            contentLeft = std::min({ contentLeft, object.centerX - kSpriteDrawSize * 0.5f, object.hitRect.x });
            contentRight = std::max({ contentRight, object.centerX + kSpriteDrawSize * 0.5f,
                                      object.hitRect.x + object.hitRect.w });
        }

        // ── 카메라: 내용이 화면보다 넓을 때만 움직인다 ──
        m_contentLeft = contentLeft;     // 배경 레이어가 땅 · 하늘을 이 폭에만 그린다
        m_contentRight = contentRight;
        const float minCamera = std::min(0.0f, contentLeft - kEdgeMargin);                   // 왼쪽 끝까지
        const float maxCamera = std::max(0.0f, contentRight + kEdgeMargin - layout.width);   // 오른쪽 끝까지
        if (m_followAdventurer >= 0 && m_followAdventurer < static_cast<int>(m_views.size()))
        {
            const AdventurerView& view = m_views[m_followAdventurer];
            if (view.visual != Visual::Away)   // 따라가는 사람을 화면 가운데로 (원정 중이면 카메라는 그대로)
                m_cameraTarget = view.rect.x + view.rect.w * 0.5f - layout.width * 0.5f;
        }
        m_cameraTarget = std::clamp(m_cameraTarget, minCamera, maxCamera);
        m_cameraX += (m_cameraTarget - m_cameraX) * std::min(1.0f, static_cast<float>(dt) * kCameraFollow);
    }

    // Simulation 상태 → 화면 연출
    void StripScene::UpdateView(AdventurerView& view, AdventurerState simState,
        double dt, float offscreenX, float homeX)
    {
        switch (view.visual)
        {
        case Visual::Patrol:
            if (simState == AdventurerState::OnExpedition)
            {
                view.visual = Visual::Leaving;
                view.walker.WalkTo(offscreenX);
            }
            break;
        case Visual::Leaving:
            if (view.walker.HasArrived()) view.visual = Visual::Away;
            break;
        case Visual::Away:
            if (simState != AdventurerState::OnExpedition)
            {
                view.visual = Visual::Arriving;
                view.walker.centerX = offscreenX;
                view.walker.WalkTo(homeX);
            }
            break;
        case Visual::Arriving:
            if (view.walker.HasArrived()) view.visual = Visual::Patrol;
            break;
        }

        if (view.visual != Visual::Away)
        {
            view.walker.Update(dt);
        }
    }

    // ───────── 들어 올리기 ─────────

    bool StripScene::BeginCarry(int index, SDL_FPoint point)
    {
        if (index < 0 || index >= static_cast<int>(m_views.size())) return false;
        AdventurerView& view = m_views[index];
        if (view.visual != Visual::Patrol) return false;   // 원정을 오가는 중엔 안 된다

        // 하던 일은 그만둔다 (대화는 상대도 같이 끝난다)
        if (IsInTalk(index)) m_talk = Talk{};
        view.sitting = false;
        view.seat = -1;
        view.standing = false;
        view.hasLookAt = false;
        view.monologueWalking = false;
        view.walker.hasTarget = false;

        const SDL_FPoint local = WindowToView(point);
        m_carryPoint = local;
        m_grabOffset = SDL_FPoint{ local.x + m_cameraX - view.walker.centerX,
                                   local.y - (m_layout.fireBottomY - view.liftY) };
        m_carried = index;
        return true;
    }

    void StripScene::MoveCarry(SDL_FPoint point)
    {
        m_carryPoint = WindowToView(point);
    }

    std::vector<StripScene::DropTarget> StripScene::EndCarry(int& outIndex)
    {
        outIndex = m_carried;
        std::vector<DropTarget> targets;
        if (m_carried < 0) return targets;
        const int index = m_carried;
        m_carried = -1;

        m_hasHighlight = false;
        AdventurerView& view = m_views[index];
        view.walker.centerX = std::clamp(view.walker.centerX, m_contentLeft, m_contentRight);   // 캠프 밖에 떨어지지 않게
        return FindDropTargets(index, view.walker.centerX);
    }

    std::vector<StripScene::DropTarget> StripScene::GetCarryTargets() const
    {
        if (m_carried < 0) return {};
        const float x = std::clamp(m_views[m_carried].walker.centerX, m_contentLeft, m_contentRight);
        return FindDropTargets(m_carried, x);
    }

    void StripScene::SetDropHighlight(const DropTarget* target)
    {
        m_hasHighlight = (target != nullptr);
        if (target) m_highlight = *target;
    }

    bool StripScene::IsHighlighted(DropTarget::Kind kind, int index) const
    {
        return m_hasHighlight && m_highlight.kind == kind && m_highlight.index == index;
    }

    bool StripScene::ObjectHighlighted(const SceneObject& object) const
    {
        if (object.kind == SceneObject::Kind::Building) return IsHighlighted(DropTarget::Kind::Building, object.facilityIndex);
        if (object.kind == SceneObject::Kind::Campfire) return IsHighlighted(DropTarget::Kind::Campfire, -1);
        return false;
    }

    std::vector<StripScene::DropTarget> StripScene::FindDropTargets(int index, float x) const
    {
        std::vector<DropTarget> targets;
        const AdventurerView& view = m_views[index];
        using Kind = DropTarget::Kind;

        // 다른 모험가: 그림 반 칸 안쪽이면 겹친 것으로
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            if (i == index || m_views[i].visual != Visual::Patrol || m_views[i].liftY > 0.0f) continue;
            const float d = std::abs(m_views[i].walker.centerX - x);
            if (d < kSpriteDrawSize * 0.5f) targets.push_back({ Kind::Adventurer, i, d });
        }

        // 모닥불 곁 빈자리: 자리 가운데에서 반 칸(자리 사이의 절반) 안쪽
        for (int seat = 0; seat < kSeatCount; ++seat)
        {
            const bool taken = std::any_of(m_views.begin(), m_views.end(),
                [&](const AdventurerView& v) { return &v != &view && v.seat == seat; });
            if (taken) continue;
            const float d = std::abs(m_layout.fireCenterX + kSeatOffsets[seat] - x);
            if (d < kSeatSnap) targets.push_back({ Kind::Seat, seat, d });
        }

        // 건물 · 모닥불: 그림이 차지하는 폭 안에 놓았으면
        for (const SceneObject& object : m_objects)
        {
            const bool building = object.kind == SceneObject::Kind::Building;
            const bool campfire = object.kind == SceneObject::Kind::Campfire;
            if (!building && !campfire) continue;
            if (x < object.hitRect.x || x > object.hitRect.x + object.hitRect.w) continue;
            targets.push_back({ building ? Kind::Building : Kind::Campfire, building ? object.facilityIndex : -1,
                                std::abs(object.centerX - x) });
        }

        std::stable_sort(targets.begin(), targets.end(),
            [](const DropTarget& a, const DropTarget& b) { return a.distance < b.distance; });
        return targets;
    }

    namespace
    {
        // 그림 첫 칸의 윗부분 가운데 16x16 = 얼굴
        bool FaceFromSheet(const SpriteSheet* sheet, SDL_Texture*& outTexture, SDL_FRect& outSrc)
        {
            if (!sheet || !sheet->GetTexture()) return false;
            constexpr float kFace = 16.0f;
            const float frameW = static_cast<float>(sheet->GetFrameWidth());
            const float frameH = static_cast<float>(sheet->GetFrameHeight());
            const float top = std::min(static_cast<float>(sheet->GetTopRow()), std::max(0.0f, frameH - kFace));
            outTexture = sheet->GetTexture();
            outSrc = { std::max(0.0f, (frameW - kFace) * 0.5f), top, std::min(kFace, frameW), std::min(kFace, frameH) };
            return true;
        }
    }

    bool StripScene::GetPortrait(int adventurerIndex, SDL_Texture*& outTexture, SDL_FRect& outSrc, SDL_Color& outTint) const
    {
        if (adventurerIndex < 0 || adventurerIndex >= static_cast<int>(m_views.size())) return false;
        const AdventurerView& view = m_views[adventurerIndex];
        outTint = view.tint;   // 대체 그림이면 직업 색
        return FaceFromSheet(view.sprites[static_cast<int>(SpritePose::Idle)].sheet, outTexture, outSrc);
    }

    bool StripScene::GetBuildingArt(int facilityIndex, int level, SDL_Texture*& outTexture, SDL_FRect& outSrc) const
    {
        if (facilityIndex < 0 || facilityIndex >= static_cast<int>(m_buildingSheets.size())) return false;
        const auto& levels = m_buildingSheets[facilityIndex];
        for (int l = std::min(level, static_cast<int>(levels.size())); l >= 1; --l)   // 그 단계 → 아래 단계
        {
            const SpriteSheet& sheet = *levels[l - 1];
            if (!sheet.IsLoaded()) continue;
            outTexture = sheet.GetTexture();
            outSrc = SDL_FRect{ 0.0f, 0.0f, static_cast<float>(sheet.GetFrameWidth()), static_cast<float>(sheet.GetFrameHeight()) };
            return true;
        }
        return false;
    }

    bool StripScene::GetJobPortrait(int job,
        SDL_Texture*& outTexture, SDL_FRect& outSrc, SDL_Color& outTint) const
    {
        // 모험가 그림과 같은 기준: 그 직업의 서 있기 → 걷기 그림, 없으면 대체 그림 + 직업 색
        const SpriteSheet* sheet = nullptr;
        if (job >= 0 && job < static_cast<int>(m_jobSheets.size()))
        {
            const JobSheets& own = *m_jobSheets[job];
            const SpriteSheet& idle = own[static_cast<int>(SpritePose::Idle)];
            const SpriteSheet& walk = own[static_cast<int>(SpritePose::Walk)];
            if (walk.IsLoaded()) sheet = idle.IsLoaded() ? &idle : &walk;
        }
        outTint = SDL_Color{ 255, 255, 255, 255 };
        if (!sheet && m_fallbackSheet.IsLoaded())
        {
            sheet = &m_fallbackSheet;
            outTint = JobTint(m_art, job);
        }
        return FaceFromSheet(sheet, outTexture, outSrc);
    }

    bool StripScene::SitOnSeat(int index, int seat)
    {
        if (index < 0 || index >= static_cast<int>(m_views.size()) || seat < 0 || seat >= kSeatCount) return false;
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            if (i != index && m_views[i].seat == seat) return false;
        }
        AdventurerView& view = m_views[index];
        if (IsInTalk(index)) m_talk = Talk{};
        view.standing = false;
        view.sitting = false;
        view.monologueWalking = false;
        view.hasLookAt = false;
        view.seat = seat;   // 착지하면 이 자리로 걸어가 앉는다 (도착 → 앉기는 평소 쉬기 흐름 그대로)
        view.walker.WalkTo(m_layout.fireCenterX + kSeatOffsets[seat], view.walker.speed);
        return true;
    }

    void StripScene::UpdateCarried(AdventurerView& view, bool carried, double dt, double appTime)
    {
        constexpr float kGravity = 2400.0f;   // 떨어지는 가속 (px/s²)
        const float size = kSpriteDrawSize;
        if (carried)
        {
            view.walker.centerX = m_carryPoint.x + m_cameraX - m_grabOffset.x;
            const float feetY = m_carryPoint.y - m_grabOffset.y;
            view.liftY = std::clamp(m_layout.fireBottomY - feetY, 0.0f, m_layout.fireBottomY - size);   // 땅 아래 · 창 위로는 안 나간다
            view.fallSpeed = 0.0f;
        }
        else
        {
            view.fallSpeed += kGravity * static_cast<float>(dt);
            view.liftY -= view.fallSpeed * static_cast<float>(dt);
            if (view.liftY <= 0.0f)   // 착지
            {
                view.liftY = 0.0f;
                view.fallSpeed = 0.0f;
                // 내려놓으며 시킨 일(자리 · 혼잣말 · 대화)이 없으면 잠깐 서 있다가 다시 하던 대로
                const bool hasTask = view.seat >= 0 || view.monologueWalking || view.walker.hasTarget;
                if (!hasTask)
                {
                    view.standing = true;
                    view.activityUntil = appTime + 1.0;
                }
            }
        }

        // 들린 동안은 서 있는 자세 (애니메이션은 이어서)
        if (view.pose != SpritePose::Idle)
        {
            view.pose = SpritePose::Idle;
            view.poseTime = 0.0;
        }
        else
        {
            view.poseTime += dt;
        }

        view.rect = SDL_FRect{ view.walker.centerX - size * 0.5f, m_layout.fireBottomY - size - view.liftY, size, size };
    }

    // 대화
    std::vector<int> StripScene::GetIdleAdventurers(const vc::sim::Camp& camp, double appTime) const
    {
        std::vector<int> idle;
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual != Visual::Patrol || view.pendingBubble || IsInTalk(i) || view.monologueWalking) continue;
            if (i == m_carried || view.liftY > 0.0f) continue;   // 들려 있거나 떨어지는 중
            if (view.bubbleUntil > appTime) continue;   // "다녀왔어요!"가 떠 있으면 대화 말풍선과 겹치므로 제외
            if (camp.GetAdventurer(i).state != AdventurerState::Resting) continue;   // 가방 든 사람은 제외
            idle.push_back(i);
        }
        return idle;
    }
    bool StripScene::CanWalkForMonologue(int index) const
    {
        if (index < 0 || index >= static_cast<int>(m_views.size())) return false;
        const AdventurerView& view = m_views[index];
        return !view.sitting && view.seat < 0;   // 앉아 있거나 자리로 가는 중이면 일으켜 세우지 않는다
    }

    void StripScene::StartMonologue(int index, std::string text, int placeFacility, bool atCampfire, double showSec, double appTime)
    {
        if (index < 0 || index >= static_cast<int>(m_views.size())) return;
        AdventurerView& view = m_views[index];

        // 갈 곳 (세계 좌표). 못 찾으면 그 자리에서 바로 말한다
        bool walk = false;
        float targetX = 0.0f;
        float lookX = 0.0f;
        if (placeFacility >= 0)
        {
            for (const SceneObject& object : m_objects)
            {
                if (object.kind != SceneObject::Kind::Building || object.facilityIndex != placeFacility) continue;
                targetX = object.centerX + static_cast<float>(RandomRange(-30.0, 30.0));   // 건물 앞 아무 데나
                lookX = object.centerX;
                walk = true;
                break;
            }
        }
        else if (atCampfire)
        {
            const float side = (view.walker.centerX >= m_layout.fireCenterX) ? 1.0f : -1.0f;   // 가까운 쪽
            targetX = m_layout.fireCenterX + side * static_cast<float>(RandomRange(kHomeFireGap, kHomeFireGap + 40.0));
            lookX = m_layout.fireCenterX;
            walk = true;
        }

        if (!walk)   // 아무 데서나: 하던 일(걷기 · 앉기 · 서 있기)을 그대로 하면서 말한다
        {
            view.bubbleText = std::move(text);
            view.bubbleUntil = appTime + showSec;
            return;
        }

        view.standing = false;
        view.monologueWalking = true;
        view.monologueText = std::move(text);
        view.monologueSec = showSec;
        view.hasLookAt = true;
        view.lookAtX = lookX;
        view.walker.WalkTo(targetX, view.walker.speed);
    }

    void StripScene::StartTalk(int a, int b, std::vector<vc::sim::TalkLine> lines, double lineSec)
    {
        m_talk = Talk{};
        m_talk.active = true;
        m_talk.a = a;
        m_talk.b = b;
        m_talk.lines = std::move(lines);
        m_talk.lineSec = lineSec;

        // 두 사람의 가운데쯤에서 마주 서도록 걸어간다
        Walker& walkerA = m_views[a].walker;
        Walker& walkerB = m_views[b].walker;

        // 가운데에서 ±kTalkHalfGap (사이 80px: 그림 칸은 살짝 겹치지만 실제 그림은 붙지 않을 정도)
        // 가까운 사람이 모닥불에서 kTalkFireGap 이상 떨어지도록 가운데를 정한다
        const float fireX = m_layout.fireCenterX;
        const float minFromFire = kTalkFireGap + kTalkHalfGap;

        float middle = (walkerA.centerX + walkerB.centerX) * 0.5f;
        if (std::abs(middle - fireX) < minFromFire)
        {
            // 두 사람이 있던 쪽(왼쪽/오른쪽)으로 비켜서 모닥불을 피한다
            middle = (middle >= fireX) ? fireX + minFromFire : fireX - minFromFire;
        }

        const bool aOnLeft = walkerA.centerX <= walkerB.centerX;
        walkerA.WalkTo(middle + (aOnLeft ? -kTalkHalfGap : kTalkHalfGap), walkerA.speed * kTalkWalkMultiplier);
        walkerB.WalkTo(middle + (aOnLeft ? kTalkHalfGap : -kTalkHalfGap), walkerB.speed * kTalkWalkMultiplier);

        m_views[a].sitting = false;
        m_views[b].sitting = false;
        m_views[a].seat = -1;   // 대화하러 일어나면 자리를 비운다
        m_views[b].seat = -1;
    }

    int StripScene::FindFreeSeat(float fromOffset) const
    {
        int best = -1;
        for (int seat = 0; seat < kSeatCount; ++seat)
        {
            const bool taken = std::any_of(m_views.begin(), m_views.end(),
                [seat](const AdventurerView& v) { return v.seat == seat; });
            if (taken) continue;
            if (best < 0 || std::abs(kSeatOffsets[seat] - fromOffset) < std::abs(kSeatOffsets[best] - fromOffset))
            {
                best = seat;   // 지금 위치에서 가장 가까운 빈자리
            }
        }
        return best;
    }

    // ───────── 건물 · 장식 그림 ─────────

    void StripScene::LoadObjectArt(SDL_Renderer* renderer, const vc::sim::GameData& data)
    {
        static_assert(std::size(kDecorFiles) == kDecorArtCount, "kDecorFiles와 DecorArt의 순서 · 개수를 맞출 것");

        // 파일이 있으면 불러온다. required인데 없으면 로그 (그 물체는 "그림 없음" 표시로 그려진다)
        // frameW: 한 프레임의 폭 (도트). 높이는 이미지 높이 그대로
        auto tryLoad = [&](SpriteSheet& sheet, const std::string& relative, int frameW, bool required)
            {
                const std::string path = vc::core::AssetPath(relative);
                if (!std::filesystem::exists(vc::core::PathFromUtf8(path)))
                {
                    if (required) SDL_Log("[장면] 그림 없음: %s", path.c_str());
                    return;
                }
                sheet.Load(renderer, path.c_str(), frameW, 0);
            };

        m_buildingSheets.clear();
        for (size_t i = 0; i < data.facilities.size(); ++i)
        {
            const vc::sim::FacilityDef& def = data.facilities[i];
            const int artWidth = i < m_art.facilities.size() ? m_art.facilities[i].artWidth : kSpriteSize;
            // 단계별 그림: 1단계 = {id}.png, n단계 = {id}_lvn.png. 폭은 모든 단계가 artWidth (배치가 바뀌지 않게)
            auto& levels = m_buildingSheets.emplace_back();
            const int maxLevel = 1 + static_cast<int>(def.upgrades.size());
            for (int level = 1; level <= maxLevel; ++level)
            {
                const std::string file = level == 1 ? def.id + ".png" : def.id + "_lv" + std::to_string(level) + ".png";
                levels.push_back(std::make_unique<SpriteSheet>());
                tryLoad(*levels.back(), "sprites/buildings/" + file, artWidth, level == 1);   // 건물마다 폭이 다르다. 단계 그림은 없어도 된다 (아래 단계 그림)
            }
        }
        for (int i = 0; i < kDecorArtCount; ++i)
        {
            tryLoad(m_decorSheets[i], std::string("sprites/decor/") + kDecorFiles[i], kSpriteSize, true);   // 장식은 32도트
        }

        // 장비 · 전리품 그림: 16 · 32도트 등 크기가 섞여 있어도 같은 크기로 보이게, 투명하지 않은 부분만 잘라 쓴다
        // [0, 장비 수) = 장비 (sprites/equips), 그 뒤 = 전리품 (sprites/items)
        DestroyEquipmentIcons();
        const size_t equipCount = data.equipment.size();
        m_equipmentIcons.resize(equipCount + data.lootItems.size());
        for (size_t i = 0; i < m_equipmentIcons.size(); ++i)
        {
            const std::vector<std::string>& names = i < equipCount ? m_art.equipmentIcons : m_art.lootIcons;
            const size_t n = i < equipCount ? i : i - equipCount;
            if (n >= names.size()) continue;
            const std::string path = vc::core::AssetPath(i < equipCount
                ? "sprites/equips/" + names[n] + ".png"
                : "sprites/items/" + names[n] + ".png");
            if (!std::filesystem::exists(vc::core::PathFromUtf8(path))) continue;
            SDL_Surface* loaded = IMG_Load(path.c_str());
            if (!loaded) continue;
            SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
            SDL_DestroySurface(loaded);
            if (!rgba) continue;

            int minX = rgba->w, minY = rgba->h, maxX = -1, maxY = -1;
            if (SDL_LockSurface(rgba))
            {
                for (int y = 0; y < rgba->h; ++y)
                {
                    const Uint8* row = static_cast<const Uint8*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch;
                    for (int x = 0; x < rgba->w; ++x)
                    {
                        if (row[x * 4 + 3] == 0) continue;
                        minX = std::min(minX, x); maxX = std::max(maxX, x);
                        minY = std::min(minY, y); maxY = std::max(maxY, y);
                    }
                }
                SDL_UnlockSurface(rgba);
            }
            if (maxX < 0) { minX = 0; minY = 0; maxX = rgba->w - 1; maxY = rgba->h - 1; }   // 다 투명하면 통째로

            ItemIcon& icon = m_equipmentIcons[i];
            icon.texture = SDL_CreateTextureFromSurface(renderer, rgba);
            SDL_DestroySurface(rgba);
            if (!icon.texture) continue;
            SDL_SetTextureScaleMode(icon.texture, SDL_SCALEMODE_NEAREST);
            icon.src = SDL_FRect{ static_cast<float>(minX), static_cast<float>(minY),
                                  static_cast<float>(maxX - minX + 1), static_cast<float>(maxY - minY + 1) };
        }
    }

    void StripScene::DestroyEquipmentIcons()
    {
        for (ItemIcon& icon : m_equipmentIcons)
        {
            if (icon.texture) SDL_DestroyTexture(icon.texture);
        }
        m_equipmentIcons.clear();
    }

    bool StripScene::GetEquipmentIcon(int equipmentIndex, SDL_Texture*& outTexture, SDL_FRect& outSrc) const
    {
        if (equipmentIndex < 0 || equipmentIndex >= static_cast<int>(m_equipmentIcons.size())) return false;
        const ItemIcon& icon = m_equipmentIcons[equipmentIndex];
        if (!icon.texture) return false;
        outTexture = icon.texture;
        outSrc = icon.src;
        return true;
    }

    const SpriteSheet* StripScene::ArtFor(const SceneObject& object) const
    {
        // 변형(성문 · 깃발) 그림이 없으면 기본 그림으로
        auto decor = [&](DecorArt preferred, DecorArt fallback) -> const SpriteSheet*
            {
                const SpriteSheet& sheet = m_decorSheets[static_cast<int>(preferred)];
                return sheet.IsLoaded() ? &sheet : &m_decorSheets[static_cast<int>(fallback)];
            };

        const SpriteSheet* sheet = nullptr;
        switch (object.kind)
        {
        case SceneObject::Kind::Building:
            if (object.facilityIndex >= 0 && object.facilityIndex < static_cast<int>(m_buildingSheets.size()))
            {
                // 지금 단계부터 아래로 내려가며 처음 있는 그림 (단계 그림이 없으면 1단계 그림)
                const auto& levels = m_buildingSheets[object.facilityIndex];
                for (int i = std::min(object.level, static_cast<int>(levels.size())) - 1; i >= 0; --i)
                {
                    if (levels[i]->IsLoaded()) return levels[i].get();
                }
                return nullptr;
            }
            break;
        case SceneObject::Kind::Campfire:   sheet = decor(DecorArt::Campfire, DecorArt::Campfire); break;
        case SceneObject::Kind::Tent:       sheet = decor(DecorArt::Tent, DecorArt::Tent); break;
        case SceneObject::Kind::Fence:      sheet = decor(DecorArt::Fence, DecorArt::Fence); break;
        case SceneObject::Kind::Wall:
            sheet = object.variant ? decor(DecorArt::WallGate, DecorArt::Wall) : decor(DecorArt::Wall, DecorArt::Wall);
            break;
        case SceneObject::Kind::Tower:
            sheet = object.variant ? decor(DecorArt::TowerFlag, DecorArt::Tower) : decor(DecorArt::Tower, DecorArt::Tower);
            break;
        case SceneObject::Kind::RelicShelf: sheet = decor(DecorArt::RelicShelf, DecorArt::RelicShelf); break;
        case SceneObject::Kind::NoticeBoard:   // 게시판 그림이 없으면 표지판 그림으로
            sheet = object.variant ? decor(DecorArt::NoticeBoard, DecorArt::Sign) : decor(DecorArt::Sign, DecorArt::Sign);
            break;
        case SceneObject::Kind::Torch:      sheet = decor(DecorArt::Torch, DecorArt::Torch); break;
        }
        return (sheet && sheet->IsLoaded()) ? sheet : nullptr;
    }

    void StripScene::DrawArt(SDL_Renderer* r, const SpriteSheet& sheet, const SceneObject& object,
        double appTime, const Lighting& light, float fireX, bool outline) const
    {
        const float s = static_cast<float>(kPixelScale);
        const float screenX = ToScreenX(object.centerX);
        const float x = screenX - static_cast<float>(sheet.GetFrameWidth()) * s * 0.5f;
        const float y = m_layout.fireBottomY - static_cast<float>(sheet.GetFrameHeight()) * s;   // 바닥 맞춤

        // 모닥불 · 횃불은 스스로 빛나니 조명을 받지 않는다. 나머지는 시간대 + 모닥불 · 횃불 빛
        const bool selfLit = object.kind == SceneObject::Kind::Campfire || object.kind == SceneObject::Kind::Torch;
        const SDL_Color lit = selfLit
            ? SDL_Color{ 255, 255, 255, 255 }
            : LitColor({ 255, 255, 255, 255 }, light, screenX, fireX);
        sheet.SetTint(lit.r, lit.g, lit.b);

        int frame = static_cast<int>(appTime * kArtFps);   // 1프레임 그림이면 Draw가 항상 0번으로
        if (object.kind == SceneObject::Kind::Torch)
        {
            frame += static_cast<int>(std::abs(object.centerX) / 7.0f);   // 횃불마다 박자를 어긋나게 (한꺼번에 깜빡이지 않게)
        }
        if (outline) sheet.DrawOutline(r, frame, x, y, s, object.flip, kHighlightColor);   // 내려놓으면 여기서 인터랙션
        sheet.Draw(r, frame, x, y, s, object.flip);   // 좌우반전 (성벽 창고 등)
    }

    void StripScene::DrawSeatMarker(SDL_Renderer* r, float screenX, double appTime) const
    {
        // 빈자리 표시: 땅 위 흰 줄 + 그 위에서 까딱이는 아래 화살표
        const float s = static_cast<float>(kPixelScale);
        const float ground = m_layout.fireBottomY - 2.0f * s;
        SDL_SetRenderDrawColor(r, kHighlightColor.r, kHighlightColor.g, kHighlightColor.b, kHighlightColor.a);
        const SDL_FRect line{ screenX - 6.0f * s, ground, 12.0f * s, s };
        SDL_RenderFillRect(r, &line);

        const float bob = (std::fmod(appTime, 0.8) < 0.4) ? 0.0f : s;
        const float top = ground - 14.0f * s + bob;
        for (int row = 0; row < 3; ++row)   // ▼ (5 → 3 → 1 도트)
        {
            const float half = static_cast<float>(2 - row);
            const SDL_FRect bar{ screenX - (half + 0.5f) * s, top + row * s, (half * 2.0f + 1.0f) * s, s };
            SDL_RenderFillRect(r, &bar);
        }
    }

    // ───────── 장면 물체 ─────────

    void StripScene::BuildObjects(const vc::sim::Camp& camp, const StripLayout& layout)
    {
        using Kind = SceneObject::Kind;
        m_objects.clear();   // clear는 메모리를 유지 → 매 프레임 다시 할당하지 않는다

        const float fire = layout.fireCenterX;
        const float bottom = layout.fireBottomY;

        // 모닥불 (활성: 클릭하면 패널)
        m_objects.push_back({ Kind::Campfire, Interaction::Click, fire, layout.campfireRect });

        // 유물 진열대 (장식): 유물을 하나라도 찾았으면. 도감은 전설이라 새 회차에도 남아 있다
        if (camp.GetRelicsFound() > 0)
        {
            const float x = fire + kRelicShelfOffset;
            m_objects.push_back({ Kind::RelicShelf, Interaction::Click, x, ArtRect(x, bottom, 5, 12, 28) });   // 누르면 유물 도감 쪽지
        }

        // 지은 시설: 왼쪽 것은 모닥불 왼쪽으로, 각자의 폭(artWidth)만큼 밀어 가며 (interactive면 활성, 아니면 장식)
        // 그림이 아직 없어도 데이터의 폭으로 자리를 잡는다 → 그림을 넣어도 배치가 바뀌지 않는다
        const std::vector<FacilityArt>& facilities = m_art.facilities;   // [시설 번호] (GameData::facilities와 같은 순서)
        const float scale = static_cast<float>(kPixelScale);
        auto addBuilding = [&](int i, float centerX)
            {
                const FacilityArt& def = facilities[i];
                const Interaction interaction = def.interactive ? Interaction::Click : Interaction::Scroll;
                SceneObject object{ Kind::Building, interaction, centerX, ArtRect(centerX, bottom, 4, 7, 28), i };
                object.flip = def.flip;
                object.level = camp.GetFacilityLevel(i);
                m_objects.push_back(object);
            };

        float edge = fire - kFirstBuildingOffset + 16.0f * scale;   // 다음 건물의 오른쪽 끝 (32도트 건물이면 중심이 -310)
        std::vector<int> rightBuildings;
        std::vector<float> leftBoundaries;   // 왼쪽 건물 사이의 경계 (세계 x). 작은 마을 단계의 횃불 자리
        for (int i = 0; i < static_cast<int>(facilities.size()); ++i)
        {
            if (!camp.IsBuilt(i)) continue;
            if (facilities[i].rightSide) { rightBuildings.push_back(i); continue; }   // 오른쪽은 아래에서

            const float width = static_cast<float>(facilities[i].artWidth) * scale;
            addBuilding(i, edge - width * 0.5f);
            const float leftEnd = edge - width;                       // 방금 놓은 건물의 왼쪽 끝
            edge -= width - kBuildingOverlap + LeftBuildingGap(i);   // 그림 양옆 여백만큼 겹친 뒤, 2~5px 띄운다
            leftBoundaries.push_back((leftEnd + edge) * 0.5f);       // 이 건물과 다음 건물 사이 (틈의 가운데)
        }
        if (!leftBoundaries.empty()) leftBoundaries.pop_back();      // 마지막은 바깥 끝 → 목책 쪽 횃불이 맡는다

        // 캠프 단계 장식: 모닥불 오른쪽 (모두 장식)
        namespace Stage = vc::sim::CampStage;
        const int stage = camp.GetCampStage();
        if (stage >= Stage::Camp)   // 캠프: 표지판 (작은 마을부터 게시판) + 천막
        {
            const float boardX = fire + kNoticeBoardOffset;
            const bool board = stage >= Stage::Village;
            SceneObject notice{ Kind::NoticeBoard, Interaction::Click, boardX,
                                board ? ArtRect(boardX, bottom, 5, 7, 27) : ArtRect(boardX, bottom, 9, 11, 24) };
            notice.variant = board;
            m_objects.push_back(notice);   // 누르면 동료 모집 쪽지

            for (float offset : kTentOffsets)
            {
                m_objects.push_back({ Kind::Tent, Interaction::Scroll, fire + offset,
                                      ArtRect(fire + offset, bottom, 5, 12, 27) });
            }
        }
        if (stage >= Stage::Village)   // 작은 마을: 목책 (오른쪽 + 왼쪽 끝)
        {
            for (int k = 0; k < kFenceCount; ++k)
            {
                const float x = fire + kFenceStart + kFenceSpacing * k;
                // 목책: 휠은 스크롤, 클릭은 뒤의 창으로 넘긴다 (Interaction::Wheel)
                m_objects.push_back({ Kind::Fence, Interaction::Wheel, x, ArtRect(x, bottom, 4, 20, 28) });
            }

            // 왼쪽 끝: 마지막 왼쪽 건물(edge) 바깥에서 왼쪽으로. 오른쪽 목책의 거울 모양
            // 가까운 것부터 넣어서 먼 조각이 위에 덮인다 (오른쪽과 대칭)
            const float leftFirst = edge - kLeftFenceGap - 16.0f * scale;   // 첫 목책 중심 (32도트 = 폭 96의 절반)
            for (int k = 0; k < kLeftFenceCount; ++k)
            {
                const float x = leftFirst - kFenceSpacing * k;
                SceneObject fence{ Kind::Fence, Interaction::Wheel, x, ArtRect(x, bottom, 4, 20, 28) };   // 클릭 투과 · 휠 스크롤
                fence.flip = true;
                m_objects.push_back(fence);
            }

            // 횃불: 목책 다음에 넣어서 목책 앞에 그려진다. 클릭 · 휠 투과
            auto addTorch = [&](float x)
                {
                    m_objects.push_back({ Kind::Torch, Interaction::None, x, ArtRect(x, bottom, 14, 2, 18) });
                };
            for (float offset : kTorchOffsets) addTorch(fire + offset);
            addTorch(leftFirst);                                                   // 왼쪽 목책 안쪽 끝
            addTorch(leftFirst - kFenceSpacing * static_cast<float>(kLeftFenceCount - 1));   // 왼쪽 목책 바깥 끝

            // 왼쪽 건물 사이: 건물 3개마다 하나 (1-2번 사이, 4-5번 사이, ...). 건물보다 나중에 넣어서 건물 앞에 그려진다
            for (size_t k = 0; k < leftBoundaries.size(); k += kTorchEveryBuildings) addTorch(leftBoundaries[k]);
        }
        // 오른쪽 시설: 목책 끝 → 성벽 앞, 왼쪽에서 오른쪽으로.
        // 데이터 순서를 "거꾸로" 놓는다 → 데이터에서 앞선 시설(성벽 창고)이 성벽에 가장 가깝다
        float rightEdge = fire + kRightBuildingStart;   // 다음 건물의 왼쪽 끝
        for (auto it = rightBuildings.rbegin(); it != rightBuildings.rend(); ++it)
        {
            const float width = static_cast<float>(facilities[*it].artWidth) * scale;
            addBuilding(*it, rightEdge + width * 0.5f);
            rightEdge += width - kBuildingOverlap;
        }

        if (stage >= Stage::OuterCastle)   // 변두리 성: 성벽 + 망루, 거대한 성: 가운데 성벽이 성문 + 깃발
        {
            // 오른쪽 시설이 있으면 그 뒤로 밀린다 (성벽 그림 폭 96의 절반만큼 띄워서)
            const float wallStart = rightBuildings.empty()
                ? fire + kWallStart
                : std::max(fire + kWallStart, rightEdge + 48.0f);

            const bool great = stage >= Stage::GreatCastle;
            for (int k = 0; k < kWallCount; ++k)
            {
                const float x = wallStart + kWallSpacing * k;
                const bool gate = great && k == kWallCount / 2;
                m_objects.push_back({ Kind::Wall, Interaction::Scroll, x, ArtRect(x, bottom, 1, 10, 31), -1, gate });
            }
            const float towerX = wallStart + kWallSpacing * kWallCount;   // 성벽 끝에 망루
            m_objects.push_back({ Kind::Tower, Interaction::Scroll, towerX,
                                  ArtRect(towerX, bottom, 8, great ? 0 : 4, 24), -1, great });
        }

        // 그림 파일이 있는 물체는 그림 크기로 판정 (48도트 건물은 머리 공간까지)
        for (SceneObject& object : m_objects)
        {
            if (object.kind == SceneObject::Kind::Campfire) continue;   // 모닥불은 layout 기준 그대로
            if (const SpriteSheet* sheet = ArtFor(object)) object.hitRect = SpriteRect(*sheet, object.centerX, bottom);
        }
    }

    // ───────── 그리는 순서 ─────────

    void StripScene::UpdateDrawOrder(const vc::sim::Camp& camp)
    {
        // 층: 0 보통 → 1 대화 중 → 2 가방을 든 사람(클릭 대상) → 3 들려 있거나 떨어지는 중. 높을수록 위에 그려진다
        auto layerOf = [&](int i)
            {
                const AdventurerView& view = m_views[i];
                if (i == m_carried || view.liftY > 0.0f) return 3;
                if (view.visual == Visual::Patrol && camp.GetAdventurer(i).state == AdventurerState::Returned) return 2;
                if (m_talk.active && (i == m_talk.a || i == m_talk.b)) return 1;
                return 0;
            };

        m_drawOrder.resize(m_views.size());
        std::iota(m_drawOrder.begin(), m_drawOrder.end(), 0);   // 0, 1, 2, 3
        std::stable_sort(m_drawOrder.begin(), m_drawOrder.end(),
            [&](int a, int b) { return layerOf(a) < layerOf(b); });   // stable: 같은 층이면 번호 순 그대로
    }

    // ───────── 히트 판정 ─────────

    StripHit StripScene::HitTest(SDL_FPoint point) const
    {
        const SDL_FPoint local = WindowToView(point);
        const SDL_FPoint world{ local.x + m_cameraX, local.y };   // 창 → 세계 좌표
        StripHit hit;

        // 1) 모험가: 그리는 순서의 "반대"로 → 화면에서 위에 보이는 사람이 먼저 눌린다
        for (auto it = m_drawOrder.rbegin(); it != m_drawOrder.rend(); ++it)
        {
            const int i = *it;
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away || !view.sprites[0].sheet) continue;   // 그릴 그림이 없음
            if (!SDL_PointInRectFloat(&world, &view.rect)) continue;

            hit.kind = StripHit::Kind::Adventurer;
            hit.interaction = Interaction::Click;
            hit.adventurerIndex = i;
            hit.canInteract = (view.visual == Visual::Patrol);
            return hit;
        }

        // 2) 장면 물체: 활성(Click) 먼저, 그다음 장식(Scroll)
        for (const Interaction pass : { Interaction::Click, Interaction::Scroll, Interaction::Wheel })
        {
            for (const SceneObject& object : m_objects)
            {
                if (object.interaction != pass || !SDL_PointInRectFloat(&world, &object.hitRect)) continue;

                switch (object.kind)
                {
                case SceneObject::Kind::Campfire:   hit.kind = StripHit::Kind::Campfire; break;
                case SceneObject::Kind::Building:   hit.kind = StripHit::Kind::Building; break;
                case SceneObject::Kind::RelicShelf: hit.kind = StripHit::Kind::RelicShelf; break;
                case SceneObject::Kind::NoticeBoard: hit.kind = StripHit::Kind::NoticeBoard; break;
                default:                           hit.kind = StripHit::Kind::Decoration; break;
                }
                hit.interaction = object.interaction;
                hit.facilityIndex = object.facilityIndex;
                return hit;
            }
        }
        return hit;   // 아무것도 없음 = None (바탕화면)
    }

    bool StripScene::GetRelicShelfScreenX(float& outX) const
    {
        for (const SceneObject& object : m_objects)
        {
            if (object.kind == SceneObject::Kind::RelicShelf)
            {
                outX = ToWindowX(ToScreenX(object.centerX));
                return true;
            }
        }
        return false;
    }

    bool StripScene::GetNoticeBoardScreenX(float& outX) const
    {
        for (const SceneObject& object : m_objects)
        {
            if (object.kind == SceneObject::Kind::NoticeBoard)
            {
                outX = ToWindowX(ToScreenX(object.centerX));
                return true;
            }
        }
        return false;
    }

    bool StripScene::GetBuildingScreenX(int facilityIndex, float& outX) const
    {
        for (const SceneObject& object : m_objects)
        {
            if (object.kind == SceneObject::Kind::Building && object.facilityIndex == facilityIndex)
            {
                outX = ToWindowX(ToScreenX(object.centerX));
                return true;
            }
        }
        return false;
    }

    bool StripScene::GetAdventurerScreenX(int adventurerIndex, float& outX) const
    {
        if (adventurerIndex < 0 || adventurerIndex >= static_cast<int>(m_views.size())) return false;
        const AdventurerView& view = m_views[adventurerIndex];
        if (view.visual == Visual::Away) return false;
        outX = ToWindowX(ToScreenX(view.rect.x + view.rect.w * 0.5f));   // rect는 세계 좌표
        return true;
    }

    // ───────── 그리기 ─────────

    void StripScene::Draw(SDL_Renderer* r, const vc::sim::Camp& camp, double appTime, vc::sim::TimeSec nowSec,
        const Lighting& baseLight) const
    {
        const StripLayout& l = m_layout;
        const float fireX = ToScreenX(l.fireCenterX);   // 카메라가 적용된 모닥불 위치

        // 시간대 조명 + 이번 프레임의 횃불 위치 (화면 x). 아래는 모두 이 light로 칠한다
        Lighting light = baseLight;
        for (const SceneObject& object : m_objects)
        {
            if (object.kind != SceneObject::Kind::Torch || light.lampCount >= Lighting::kMaxLamps) continue;
            light.lampX[light.lampCount++] = ToScreenX(object.centerX);
        }

        // 모닥불 (귀환 직후엔 크게 타오름)
        const float flare = (m_flareUntil > appTime) ? static_cast<float>((m_flareUntil - appTime) / kFlareSec) : 0.0f;

        // 진열대의 유물 칸 (진열대 그림 위에 얹는다)
        auto relicFound = [&]
            {
                std::vector<bool> found(camp.GetData().relics.size());
                for (int i = 0; i < static_cast<int>(found.size()); ++i) found[i] = camp.GetRelicCount(i) > 0;
                return found;
            };

        // 장면 물체: 목록 순서대로 (모닥불 → 건물 → 장식), 모험가보다 먼저 = 뒤에
        for (const SceneObject& object : m_objects)
        {
            const float x = ToScreenX(object.centerX);

            // 그림 파일이 있으면 그림으로
            if (const SpriteSheet* sheet = ArtFor(object))
            {
                if (object.kind == SceneObject::Kind::Campfire) DrawCampfireGlow(r, x, l.fireBottomY, flare);
                if (object.kind == SceneObject::Kind::Torch) DrawTorchGlow(r, x, l.fireBottomY, light.glow);   // 빛 번짐은 그림 뒤에
                DrawArt(r, *sheet, object, appTime, light, fireX, ObjectHighlighted(object));
                if (object.kind == SceneObject::Kind::RelicShelf)
                {
                    DrawRelicGems(r, x, l.fireBottomY, relicFound(), appTime, light, fireX);
                }
                continue;
            }

            // 그림 파일이 없으면 차지하는 칸에 "그림 없음" 표시 (불러올 때 로그도 남긴다)
            const SDL_FRect box{ ToScreenX(object.hitRect.x), object.hitRect.y, object.hitRect.w, object.hitRect.h };
            DrawMissingArt(r, box);
            if (ObjectHighlighted(object))
            {
                const float s = static_cast<float>(kPixelScale);
                const SDL_FRect border{ box.x - s, box.y - s, box.w + 2.0f * s, box.h + 2.0f * s };
                SDL_SetRenderDrawColor(r, kHighlightColor.r, kHighlightColor.g, kHighlightColor.b, kHighlightColor.a);
                SDL_RenderRect(r, &border);
            }
        }

        // 모집 목록이 바뀌었는데 아직 안 봤으면 표지판 · 게시판 위에 느낌표
        if (camp.HasRecruitNews())
        {
            for (const SceneObject& object : m_objects)
            {
                if (object.kind != SceneObject::Kind::NoticeBoard) continue;
                DrawAlertMark(r, ToScreenX(object.centerX), object.hitRect.y - static_cast<float>(kPixelScale), appTime);
            }
        }

        // 내려놓으면 앉을 빈자리
        if (m_hasHighlight && m_highlight.kind == DropTarget::Kind::Seat &&
            m_highlight.index >= 0 && m_highlight.index < kSeatCount)
        {
            DrawSeatMarker(r, ToScreenX(l.fireCenterX + kSeatOffsets[m_highlight.index]), appTime);
        }

        // 모험가 + 전리품 가방 (m_drawOrder 순서: 뒤에 있을수록 위에)
        for (int i : m_drawOrder)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away) continue;
            const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);
            const float drawX = ToScreenX(view.rect.x);

            const PoseSprite& sprite = view.sprites[static_cast<int>(view.pose)];
            if (sprite.sheet)
            {
                // 직업 색(대체 그림일 때만) × 시간대 조명 × 모닥불 빛
                const SDL_Color base = view.tint;
                const SDL_Color lit = LitColor(base, light, drawX + view.rect.w * 0.5f, fireX);
                sprite.sheet->SetTint(lit.r, lit.g, lit.b);

                int frame = 0;   // 자세 그림이 없어서 걷기 그림을 쓰면 첫 칸에 멈춰 있는다
                if (view.pose == SpritePose::Walk)
                {
                    frame = view.walker.GetCurrentFrame(sprite.sheet->GetFrameCount());
                }
                else if (sprite.animate)
                {
                    const double fps = (view.pose == SpritePose::Rest) ? kRestFps : kIdleFps;
                    frame = static_cast<int>(view.poseTime * fps) % sprite.sheet->GetFrameCount();
                }

                if (IsHighlighted(DropTarget::Kind::Adventurer, i))   // 내려놓으면 이 사람과 대화
                {
                    sprite.sheet->DrawOutline(r, frame, drawX, view.rect.y, static_cast<float>(kPixelScale),
                        view.walker.IsFacingLeft(), kHighlightColor);
                }
                sprite.sheet->Draw(r, frame, drawX, view.rect.y, static_cast<float>(kPixelScale),
                    view.walker.IsFacingLeft());
            }

            // 돌아와서 정리 대기 중이면 발밑에 전리품 주머니 (조명을 받는다, 눈에 띄게 살짝 들썩인다)
            if (view.visual == Visual::Patrol && adventurer.state == AdventurerState::Returned)
            {
                DrawLootPouch(r, drawX + view.rect.w - 8.0f * kPixelScale, l.fireBottomY, appTime, light, fireX);
                DrawAlertMark(r, drawX + view.rect.w * 0.5f, view.rect.y + kPixelScale, appTime);
            }

            // 용병: 머리 위에 작은 금화 (계약하면 초록 테두리)
            if (view.mercenary && view.visual == Visual::Patrol)
            {
                const float s = static_cast<float>(kPixelScale);
                const float cx = drawX + view.rect.w * 0.5f;
                const float top = view.rect.y + 2.0f * s;
                const SDL_FRect coin{ cx - 2.0f * s, top, 4.0f * s, 4.0f * s };
                if (view.contracted)
                {
                    const SDL_FRect ring{ coin.x - s, coin.y - s, coin.w + 2.0f * s, coin.h + 2.0f * s };
                    SDL_SetRenderDrawColor(r, 70, 170, 80, 255);
                    SDL_RenderFillRect(r, &ring);
                }
                SDL_SetRenderDrawColor(r, 240, 190, 60, 255);
                SDL_RenderFillRect(r, &coin);
                const SDL_FRect shine{ coin.x + s, coin.y + s, s, s };
                SDL_SetRenderDrawColor(r, 255, 240, 170, 255);
                SDL_RenderFillRect(r, &shine);
            }
        }

        // 캠프를 떠나는 사람 (오른쪽 밖으로 걸어 나간다)
        for (const Departing& leaving : m_departing)
        {
            const float drawX = ToScreenX(leaving.walker.centerX - kSpriteDrawSize * 0.5f);
            const SDL_Color lit = LitColor(leaving.tint, light, drawX + kSpriteDrawSize * 0.5f, fireX);
            leaving.sheet->SetTint(lit.r, lit.g, lit.b);
            leaving.sheet->Draw(r, leaving.walker.GetCurrentFrame(leaving.sheet->GetFrameCount()), drawX,
                l.fireBottomY - kSpriteDrawSize,   // 모험가와 같은 바닥 (Update의 view.rect.y와 같은 식)
                static_cast<float>(kPixelScale), leaving.walker.IsFacingLeft());
        }

        // (원정 진행 · 보유 재화는 오른쪽 위 원정 탭 · 재화 탭이 보여 준다 → Game)
    }

    // ───────── 마우스 말풍선 ─────────

    void StripScene::UpdateHover(const vc::sim::Camp& camp, SDL_FPoint mouse, bool enabled, double appTime)
    {
        std::string text;
        if (enabled)
        {
            const StripHit hit = HitTest(mouse);   // 모험가가 앞에 있으면 모험가가 잡힌다 → 건물 말풍선 없음
            if (hit.kind == StripHit::Kind::Building && hit.facilityIndex >= 0)
            {
                const vc::sim::FacilityDef& def = camp.GetData().facilities[hit.facilityIndex];
                text = def.name + " — " + def.description;
            }
            else if (hit.kind == StripHit::Kind::RelicShelf)
            {
                text = "유물 진열대 — " + std::to_string(camp.GetRelicsFound()) + " / " +
                    std::to_string(camp.GetData().relics.size());
            }
            else if (hit.kind == StripHit::Kind::NoticeBoard)
            {
                const bool board = camp.GetCampStage() >= vc::sim::CampStage::Village;
                text = std::string(board ? "게시판" : "표지판") + " — 동료 모집 (" +
                    std::to_string(camp.GetMemberCount()) + " / " + std::to_string(camp.GetAdventurerCapacity()) + "명)";
            }
        }

        if (text != m_hoverText)   // 대상이 바뀌었으면 기다리기를 처음부터
        {
            m_hoverText = std::move(text);
            m_hoverSince = appTime;
        }
        m_hoverX = mouse.x;
        m_hoverHud = false;
    }

    void StripScene::UpdateHudHover(std::string text, float anchorRight, float centerY, double appTime)
    {
        if (text != m_hoverText)
        {
            m_hoverText = std::move(text);
            m_hoverSince = appTime;
        }
        m_hoverX = anchorRight;
        m_hoverY = centerY;
        m_hoverHud = true;
    }

    bool StripScene::IsHoverVisible(double appTime) const
    {
        return !m_hoverText.empty() && appTime - m_hoverSince >= kHoverDelaySec;
    }

    bool StripScene::HasOverlay(double appTime) const
    {
        if (IsHoverVisible(appTime)) return true;
        if (m_talk.active && m_talk.started) return true;

        for (const AdventurerView& view : m_views)
        {
            if (view.bubbleUntil > appTime && view.visual != Visual::Away) return true;
        }
        return false;
    }

    void StripScene::DrawOverlay(ImDrawList* drawList, double appTime) const
    {
        // 말풍선은 늘리지 않고 창 좌표로 (글자 크기는 그대로). 머리 공간이 넉넉하면 그 안으로 올린다
        const float windowWidth = ToWindowX(m_layout.width);
        const float stripTop = ToWindowY(m_layout.stripTop);
        const float headroom = stripTop - ToWindowY(m_layout.skyTop);
        const float bubbleY = (headroom >= 28.0f) ? stripTop - 26.0f : stripTop + 2.0f;

        for (const AdventurerView& view : m_views)
        {
            if (view.bubbleUntil <= appTime || view.visual == Visual::Away) continue;

            const double remaining = view.bubbleUntil - appTime;
            const float alpha = static_cast<float>(remaining < 1.0 ? remaining : 1.0);   // 마지막 1초 흐려짐
            const float screenX = ToWindowX(ToScreenX(view.rect.x));
            const float textWidth = ImGui::CalcTextSize(view.bubbleText.c_str()).x + 12.0f;   // 긴 혼잣말도 화면 안에
            const float bubbleX = SDL_max(4.0f, SDL_min(screenX + ToWindowX(view.rect.w * 0.6f), windowWidth - textWidth - 4.0f));
            DrawSpeechBubble(drawList, bubbleX, bubbleY, view.bubbleText.c_str(), alpha);
        }

        // 모닥불 대화: 지금 줄의 말하는 사람 머리 옆에
        if (m_talk.active && m_talk.started && !m_talk.lines.empty())
        {
            const double elapsed = appTime - m_talk.startTime;
            const int lineIndex = static_cast<int>(elapsed / m_talk.lineSec);
            if (lineIndex >= 0 && lineIndex < static_cast<int>(m_talk.lines.size()))
            {
                const vc::sim::TalkLine& line = m_talk.lines[lineIndex];
                const AdventurerView& speaker = m_views[line.speaker];
                const float screenX = ToWindowX(ToScreenX(speaker.rect.x));
                const float bubbleX = SDL_max(4.0f, SDL_min(screenX + ToWindowX(speaker.rect.w * 0.6f), windowWidth - 300.0f));
                DrawSpeechBubble(drawList, bubbleX, bubbleY, line.text.c_str(), 1.0f);
            }
        }

        // 마우스를 올린 물체의 말풍선 (마지막에 그려서 맨 위에)
        if (IsHoverVisible(appTime))
        {
            const ImVec2 textSize = ImGui::CalcTextSize(m_hoverText.c_str());
            const float width = textSize.x + 12.0f;   // 말풍선 좌우 여백 포함
            if (m_hoverHud)
            {
                // 탭 바로 왼쪽, 그 줄 높이에 (꼬리 없이)
                const float x = SDL_max(4.0f, m_hoverX - width - 6.0f);
                const float y = m_hoverY - (textSize.y + 6.0f) * 0.5f;
                DrawSpeechBubble(drawList, x, y, m_hoverText.c_str(), 1.0f, false);
            }
            else
            {
                const float x = SDL_clamp(m_hoverX + 10.0f, 4.0f, windowWidth - width - 4.0f);
                DrawSpeechBubble(drawList, x, bubbleY, m_hoverText.c_str(), 1.0f);
            }
        }
    }




}