#pragma once
// 띠 장면: 모닥불 , 시설, 모험가 연출, 히트 판정, 그리기.
// Simulation(Camp)을 "읽기만" 하고, 게임 상태는 바꾸지 않는다.

#include <array>
#include <memory>
#include <string>
#include <vector>
#include <random>

#include <SDL3/SDL.h>

#include "Presentation/ArtDefs.h"
#include "Presentation/Scene/Lighting.h"
#include "Presentation/RenderConstants.h"   // StripLayout
#include "Presentation/Scene/SpriteSheet.h"
#include "Presentation/Scene/Walker.h"
#include "Simulation/Camp.h"

struct ImDrawList;

namespace vc::presentation
{
    // 마우스에 어떻게 반응하나 (배경 / 장식 / 활성)
    enum class Interaction
    {
        None,     // 배경: 클릭 · 휠 모두 바탕화면으로
        Wheel,    // 목책: 휠은 스크롤, 클릭은 받자마자 뒤의 창으로 넘긴다 (StripWindow::PassClickBehind)
        Scroll,   // 장식: 클릭은 막되 아무 일 없음, 휠은 스크롤
        Click,    // 활성: 클릭하면 동작
    };

    // 마우스 아래에 무엇이 있나
    struct StripHit
    {
        enum class Kind { None, Campfire, Building, Decoration, Adventurer, RelicShelf, NoticeBoard };
        Kind kind = Kind::None;
        Interaction interaction = Interaction::None;
        int adventurerIndex = -1;
        int facilityIndex = -1;     // Building일 때
        bool canInteract = false;   // 모험가가 자리에 서 있는가 (걸어 나가거나 들어오는 중엔 false)
    };

    class StripScene
    {
    public:
        StripScene() = default;
        ~StripScene();
        StripScene(const StripScene&) = delete;
        StripScene& operator=(const StripScene&) = delete;

        // 카메라 (세계 좌표 - m_cameraX = 화면 좌표)
        void ScrollBy(float dx);    // 마우스 휠 (양수 = 오른쪽으로)
        void FocusCampfire();       // 모닥불 쪽으로 돌아가기
        // 이 모험가를 화면 가운데에 두고 따라간다 (휠 · 모닥불 · StopFollowing으로 풀림). 원정 중이면 그냥 둔다
        void FollowAdventurer(int index) { m_followAdventurer = index; }
        void StopFollowing() { m_followAdventurer = -1; }
        int GetFollowedAdventurer() const { return m_followAdventurer; }

        // 스프라이트 불러오기 + 모험가 배치. camp는 세이브 불러오기까지 끝난 상태여야 한다. art는 복사해 둔다
        void Init(SDL_Renderer* renderer, const vc::sim::Camp& camp, const ArtDefs& art, float stripWidth);
        void Destroy();   // 렌더러보다 먼저

        // 모험가 그림 목록을 Camp 목록과 맞춘다 (모험가 id로). Camp가 바뀐 직후 · 장면 함수에 번호를 넘기기 전에 부른다
        //  - 새 id: 오른쪽 화면 밖에서 걸어 들어온다 (고용 · 합류 · 용병)
        //  - 사라진 id: 오른쪽 화면 밖으로 걸어 나간다 (용병이 떠남 · 작별)
        //  - 남은 사람: 그림 · 자세 그대로 Camp의 새 번호로. 따라가기 · 들기 · 대화 번호도 함께 옮긴다
        // 바뀐 게 없으면 바로 돌아온다 (Update도 맨 앞에서 부른다)
        void SyncAdventurers(const vc::sim::Camp& camp);
        void OnReturned(const std::vector<int>& adventurers, double appTime);   // 귀환 연출 시작 (SyncAdventurers 뒤의 번호)
        void Update(const vc::sim::Camp& camp, const StripLayout& layout, double dt, double appTime);

        StripHit HitTest(SDL_FPoint point) const;   // 마지막 Update 기준. point = 창 좌표
        // 게임 크기: 장면 화면 → 창 (x · 배율, y · 배율 + offsetY). 창 좌표를 받는 HitTest · 말풍선 · Get*ScreenX가 쓴다
        void SetViewTransform(float scale, float offsetY) { m_viewScale = scale; m_viewOffsetY = offsetY; }
        void Draw(SDL_Renderer* r, const vc::sim::Camp& camp, double appTime, vc::sim::TimeSec nowSec,
            const Lighting& light) const; //조명 추가

        // 배경 레이어용: 카메라 위치와 캠프가 차지하는 범위 (세계 좌표, 마지막 Update 기준)
        float GetCameraX() const { return m_cameraX; }
        float GetContentLeft() const { return m_contentLeft; }
        float GetContentRight() const { return m_contentRight; }
        bool IsFlaring(double appTime) const { return appTime < m_flareUntil; }   // 귀환으로 모닥불이 크게 타오르는 중


        bool HasOverlay(double appTime) const;                      // 말풍선이 떠 있나 (= ImGui 프레임이 필요한가)
        void DrawOverlay(ImDrawList* drawList, double appTime) const; // ImGui 프레임 안에서 호출

        // 모닥불 대화
        // 자리에 서서 쉬는 중이고, 대화 중도 아니고, 말풍선도 떠 있지 않은 사람
        std::vector<int> GetIdleAdventurers(const vc::sim::Camp& camp, double appTime) const;
        void StartTalk(int a, int b, std::vector<vc::sim::TalkLine> lines, double lineSec);
        bool IsTalking() const { return m_talk.active; }

        // 혼잣말. 장소가 정해진 혼잣말은 앉아 있지 않은 사람만 (자리에서 일으켜 세우지 않게)
        bool CanWalkForMonologue(int index) const;
        // placeFacility >= 0: 그 건물 앞으로 / atCampfire: 모닥불 곁으로 걸어가서 말한다. 둘 다 아니면 그 자리에서 바로
        void StartMonologue(int index, std::string text, int placeFacility, bool atCampfire, double showSec, double appTime);

        // ── 모험가 들어 올리기 (끌기). point = 창 좌표 ──
        // 캠프에 있는 사람만 (원정 중 · 오가는 중은 안 됨). 대화 · 앉기 · 혼잣말은 그만두고 들린 동안 서 있는 자세
        bool BeginCarry(int index, SDL_FPoint point);
        void MoveCarry(SDL_FPoint point);
        // 내려놓으면 할 수 있는 인터랙션 (놓은 자리에서 가까운 순). 실제로 할지 · 무슨 말을 할지는 Game이 정한다
        struct DropTarget
        {
            enum class Kind
            {
                Adventurer,   // 다른 모험가와 겹침 → 둘이 대화
                Building,     // 건물 앞 → 그 건물을 보고 혼잣말
                Campfire,     // 모닥불 → 불을 보고 혼잣말
                Seat,         // 모닥불 곁 빈자리 → 앉아 쉬기
            };
            Kind kind = Kind::Adventurer;
            int index = -1;          // 모험가 번호 / 시설 번호 / 자리 번호 (모닥불은 -1)
            float distance = 0.0f;   // 놓은 곳에서 대상 가운데까지 (세계 px)
        };
        // 내려놓는다 (그 자리에서 떨어진다). 놓은 사람 번호를 outIndex로, 할 수 있는 인터랙션을 가까운 순으로
        std::vector<DropTarget> EndCarry(int& outIndex);
        int GetCarried() const { return m_carried; }
        // 지금 놓으면 할 수 있는 인터랙션 (들고 있는 동안 매 프레임. 대상이 움직여도 그때그때 다시 찾는다)
        std::vector<DropTarget> GetCarryTargets() const;
        // 이번에 놓으면 할 인터랙션의 대상에 흰 테두리 (nullptr = 없음)
        void SetDropHighlight(const DropTarget* target);
        // 빈자리에 앉힌다 (떨어진 뒤 그 자리로 걸어가 앉는다). 자리가 차 있으면 false
        bool SitOnSeat(int index, int seat);

        // 마우스를 올린 물체의 말풍선 (건물 · 유물 진열대). enabled = false면 끈다 (패널 위 등)
        void UpdateHover(const vc::sim::Camp& camp, SDL_FPoint mouse, bool enabled, double appTime);
        // 오른쪽 위 탭(재화 등) 말풍선: UpdateHover 대신 부른다. anchorRight 왼쪽, centerY에 세로 가운데로 띄운다
        void UpdateHudHover(std::string text, float anchorRight, float centerY, double appTime);

        // 지은 시설의 지금 창 x (그림 가운데, 카메라 · 게임 크기 적용). 안 지어졌으면 false. 마지막 Update 기준
        bool GetBuildingScreenX(int facilityIndex, float& outX) const;
        bool GetRelicShelfScreenX(float& outX) const;   // 진열대가 없으면 (유물을 아직 못 찾음) false
        bool GetNoticeBoardScreenX(float& outX) const;  // 표지판 · 게시판이 없으면 (캠프 단계 전) false
        // 모험가의 지금 화면 x (그림 가운데). 원정을 떠나 화면 밖(Away)이면 false
        bool GetAdventurerScreenX(int adventurerIndex, float& outX) const;
        // 패널에 쓸 얼굴 그림: 서 있기(대기) 그림 첫 칸의 위쪽 가운데 16x16 (머리 꼭대기부터). 그림이 없으면 false
        bool GetPortrait(int adventurerIndex, SDL_Texture*& outTexture, SDL_FRect& outSrc, SDL_Color& outTint) const;
        // 직업의 얼굴 (아직 캠프에 없는 모집 후보용)
        bool GetJobPortrait(int job, SDL_Texture*& outTexture, SDL_FRect& outSrc, SDL_Color& outTint) const;
        // 패널에 쓸 건물 그림: 그 단계 그림의 첫 칸 (그 단계 그림이 없으면 아래 단계). 그림이 없으면 false
        bool GetBuildingArt(int facilityIndex, int level, SDL_Texture*& outTexture, SDL_FRect& outSrc) const;
        // 패널에 쓸 장비 그림 (sprites/equips/{icon}.png). src = 그림이 있는 부분만 (투명한 둘레는 잘라 낸다). 없으면 false
        bool GetEquipmentIcon(int equipmentIndex, SDL_Texture*& outTexture, SDL_FRect& outSrc) const;

    private:
        enum class Visual { Patrol, Leaving, Away, Arriving };

        // 자세 하나의 그림: 그 자세 그림이 없으면 걷기 그림의 첫 칸으로 가만히 (animate = false)
        struct PoseSprite
        {
            const SpriteSheet* sheet = nullptr;
            bool animate = true;
        };

        struct AdventurerView
        {
            vc::sim::AdventurerId id = vc::sim::kNoAdventurer;   // 어느 모험가의 그림인가 (SyncAdventurers가 맞춘다)
            Walker walker;
            Visual visual = Visual::Patrol;
            SDL_FRect rect{};                                                  // 마지막 Update의 화면 영역
            std::array<PoseSprite, kSpritePoseCount> sprites;          // 시작할 때 한 번 정함
            bool tinted = false;                                               // 대체 그림이라 직업 색을 입혀야 하나
            SDL_Color tint{ 255, 255, 255, 255 };                              // 입힐 색 (tinted가 아니면 흰색)
            bool mercenary = false;                                            // 용병 표시 (머리 위 금화). 매 Update에 Camp에서 갱신
            bool contracted = false;

            SpritePose pose = SpritePose::Walk;              // 지금 자세
            double poseTime = 0.0;                                             // 이 자세가 된 뒤 흐른 시간 (쉬기 · 서 있기 애니메이션)
            bool sitting = false;                                              // 쉬는 중 앉아 있나 (돌아다니기 ↔ 앉아 쉬기)
            int seat = -1;                                                     // 앉으려고 잡은 자리 (-1 = 없음). 걸어가는 중에도 잡혀 있어 다른 사람이 못 앉는다
            bool standing = false;                                             // 쉬는 중 걷다가 잠깐 멈춰 서 있나
            double activityUntil = 0.0;                                       // 다음에 돌아다니기/앉기를 바꿀 시각

            bool pendingBubble = false;
            double bubbleUntil = 0.0;
            std::string bubbleText = "다녀왔어요!";   // 말풍선 글 (귀환 / 새로 합류 / 혼잣말)

            // 혼잣말: 장소가 정해진 것은 거기까지 걸어간 뒤 멈춰 서서 말한다
            bool monologueWalking = false;   // 혼잣말 장소로 걸어가는 중
            std::string monologueText;       // 도착하면 띄울 말
            double monologueSec = 0.0;
            bool hasLookAt = false;          // 서 있을 때 모닥불 대신 이쪽(lookAtX)을 바라본다 (건물 앞 혼잣말)
            float lookAtX = 0.0f;

            // 들어 올리기: 땅에서 발까지의 높이 (들려 있는 동안 마우스를 따르고, 놓으면 떨어진다)
            float liftY = 0.0f;
            float fallSpeed = 0.0f;
        };

        // 장면 물체 (Update에서 만든다 → 그리기 · 판정 · 내용 범위가 함께 쓴다)
        struct SceneObject
        {
            enum class Kind { Campfire, Building, Tent, Fence, Wall, Tower, RelicShelf, Torch, NoticeBoard };
            Kind kind = Kind::Campfire;
            Interaction interaction = Interaction::Scroll;
            float centerX = 0.0f;       // 세계 좌표 (그리기용)
            SDL_FRect hitRect{};        // 세계 좌표, 그림이 있는 부분만 (판정용)
            int facilityIndex = -1;     // Building일 때
            bool variant = false;       // Wall: 성문 / Tower: 깃발 / NoticeBoard: 게시판 (false = 표지판)
            bool flip = false;          // 그림 좌우반전 (Building일 때 FacilityArt::flip)
            int level = 1;              // Building일 때 업그레이드 단계 (단계별 그림이 있으면 그것으로)
        };
        std::vector<SceneObject> m_objects;

        void BuildObjects(const vc::sim::Camp& camp, const StripLayout& layout);

        // ── 건물 · 장식 그림 (파일이 없으면 "그림 없음" 표시) ──
        enum class DecorArt { Campfire, Tent, Fence, Wall, WallGate, Tower, TowerFlag, RelicShelf, Torch, Sign, NoticeBoard, Count };
        static constexpr int kDecorArtCount = static_cast<int>(DecorArt::Count);

        std::array<SpriteSheet, kDecorArtCount> m_decorSheets;
        // [시설][단계 - 1]. 1단계 = {id}.png, 2단계부터 = {id}_lv2.png … (없는 단계는 그 아래 단계 그림)
        // SpriteSheet는 복사 · 이동이 안 돼서 포인터로
        std::vector<std::vector<std::unique_ptr<SpriteSheet>>> m_buildingSheets;
        // [장비 번호] 그림 (없으면 texture = nullptr). 텍스처는 Destroy에서 직접 지운다
        struct ItemIcon { SDL_Texture* texture = nullptr; SDL_FRect src{}; };
        std::vector<ItemIcon> m_equipmentIcons;
        void DestroyEquipmentIcons();

        void LoadObjectArt(SDL_Renderer* renderer, const vc::sim::GameData& data);
        const SpriteSheet* ArtFor(const SceneObject& object) const;   // 이 물체의 그림 (없으면 nullptr)
        void DrawArt(SDL_Renderer* r, const SpriteSheet& sheet, const SceneObject& object,
            double appTime, const Lighting& light, float fireX, bool outline = false) const;

        float m_cameraX = 0.0f;         // 지금 카메라 위치
        float m_cameraTarget = 0.0f;    // 가고 싶은 위치 (휠 · 자동 복귀가 바꾼다)
        int m_followAdventurer = -1;    // 카메라가 따라가는 모험가 (-1 = 없음)

        float m_contentLeft = 0.0f;
        float m_contentRight = 0.0f;

        float ToScreenX(float worldX) const { return worldX - m_cameraX; }

        // 게임 크기: 장면은 (창 / 배율)짜리 화면에 그려 늘린다. "화면" = 그 늘리기 전 화면, "창" = 실제 창
        float m_viewScale = 1.0f;
        float m_viewOffsetY = 0.0f;     // 늘린 장면의 윗변이 창의 어디에 오나 (아래에 맞추느라 음수일 수 있다)
        float ToWindowX(float screenX) const { return screenX * m_viewScale; }
        float ToWindowY(float screenY) const { return screenY * m_viewScale + m_viewOffsetY; }
        SDL_FPoint WindowToView(SDL_FPoint p) const { return { p.x / m_viewScale, (p.y - m_viewOffsetY) / m_viewScale }; }


        // 모험가 그림 하나 추가 (m_views 끝에). walkIn = 화면 밖에서 걸어 들어오기 (새로 고용된 사람)
        void AddView(const vc::sim::GameData& data, const vc::sim::Adventurer& adventurer, float startX, bool walkIn);
        // 캠프를 떠난 사람의 그림: 화면에 보이던 사람이면 오른쪽 밖으로 걸어 나가는 그림(m_departing)을 남긴다
        void LeaveScene(const AdventurerView& view);

        static void UpdateView(AdventurerView& view, vc::sim::AdventurerState simState,
            double dt, float offscreenX, float homeX);

        int FindFreeSeat(float fromOffset) const;   // 비어 있는 가장 가까운 자리 (모닥불 기준 거리로 비교, 없으면 -1)

        ArtDefs m_art;                                                // 그림 파일 · 색 · 건물 폭 (Init에서 받은 사본)
        SpriteSheet m_fallbackSheet;                                  // 직업 그림이 없을 때 (색을 입혀 사용)
        // 직업별 자세 그림 (GameData::jobs 순서). 직업 수가 데이터로 정해지니 vector, SpriteSheet는 옮길 수 없어서 포인터로
        using JobSheets = std::array<SpriteSheet, kSpritePoseCount>;
        std::vector<std::unique_ptr<JobSheets>> m_jobSheets;
        std::vector<AdventurerView> m_views;                          // 모험가마다 하나 (Camp와 같은 순서)

        // 캠프를 떠나 화면 밖으로 걸어 나가는 중인 그림 (Camp에는 이미 없다 → 클릭 · 판정 없음)
        struct Departing
        {
            Walker walker;
            const SpriteSheet* sheet = nullptr;   // 걷기 그림
            SDL_Color tint{ 255, 255, 255, 255 };
        };
        std::vector<Departing> m_departing;
        StripLayout m_layout;
        double m_flareUntil = 0.0;                                    // 모닥불 타오름이 끝나는 시각

        std::mt19937 m_rng{ std::random_device{}() };   // 연출용 난수 (언제 앉고 일어날지)
        double RandomRange(double lo, double hi) { return std::uniform_real_distribution<double>(lo, hi)(m_rng); }

        struct Talk
        {
            bool active = false;
            bool started = false;        // 둘 다 자리에 도착해서 대사가 시작됐나
            int a = -1;
            int b = -1;
            std::vector<vc::sim::TalkLine> lines;
            double startTime = 0.0;
            double lineSec = 3.5;
        };
        Talk m_talk;

        void UpdateDrawOrder(const vc::sim::Camp& camp);   // 모험가를 그릴 순서 (뒤 → 앞)
        std::vector<int> m_drawOrder;                     // 모험가 번호. 뒤쪽일수록 위에 그려진다

        std::string m_hoverText;      // 띄울 글 (비어 있으면 없음)
        float m_hoverX = 0.0f;        // 마우스의 화면 x
        bool m_hoverHud = false;      // 탭 말풍선이면 m_hoverX = 탭 왼쪽 끝, m_hoverY = 세로 가운데 (꼬리 없음)
        float m_hoverY = 0.0f;
        double m_hoverSince = 0.0;    // 지금 대상 위에 올라온 시각 (잠깐 머물러야 뜬다)
        bool IsHoverVisible(double appTime) const;

        bool IsInTalk(int index) const { return m_talk.active && (index == m_talk.a || index == m_talk.b); }

        // ── 들어 올리기 ──
        int m_carried = -1;              // 들고 있는 모험가 (-1 = 없음)
        SDL_FPoint m_grabOffset{};       // 잡은 곳 - (그림 가운데 x, 발 y). 잡은 자리 그대로 따라오게
        SDL_FPoint m_carryPoint{};       // 지금 마우스 (장면 화면 좌표)
        void UpdateCarried(AdventurerView& view, bool carried, double dt, double appTime);
        std::vector<DropTarget> FindDropTargets(int index, float x) const;   // index 사람을 x에 놓을 때
        bool m_hasHighlight = false;
        DropTarget m_highlight;
        bool IsHighlighted(DropTarget::Kind kind, int index) const;
        bool ObjectHighlighted(const SceneObject& object) const;   // 건물 · 모닥불
        void DrawSeatMarker(SDL_Renderer* r, float screenX, double appTime) const;
    };
}