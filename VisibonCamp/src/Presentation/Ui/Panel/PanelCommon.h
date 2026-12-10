#pragma once
// 큰 책 · 쪽지 · 창 파일들(Ui/Panel/*.cpp)이 함께 쓰는 내부 도우미.
// 바깥(Game · Hud)은 CampPanel.h만 include한다. 한 파일에서만 쓰는 도우미는 그 파일의 익명 이름공간에 둔다

#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <vector>

#include <imgui.h>

#include "Presentation/Ui/Panel/CampPanel.h"

namespace vc::presentation::panel
{
    using namespace vc::sim;

    const ImVec4 kGold(0.60f, 0.38f, 0.04f, 1.0f);    // 금박 잉크
    const ImVec4 kGreen(0.20f, 0.45f, 0.20f, 1.0f);   // 초록 잉크
    const ImVec4 kRed(0.62f, 0.16f, 0.12f, 1.0f);     // 빨간 잉크

    // 칸마다 InvisibleButton을 놓고 그 위에 직접 그린다. 끌기 = ImGui 드래그 앤 드롭 (짐 = 출발 칸 주소)
    // 놓으면 action에 "어디서 → 어디로"만 적는다. 실제 이동은 Game이 Camp::MoveItem으로
    constexpr float kSlotSize = 40.0f;
    constexpr float kSlotGap = 4.0f;
    constexpr int kGridColumns = 6;                      // 6 × 44 = 쪽지 폭에 맞는다
    constexpr int kLootFilter = kEquipSlotCount;   // 창고 고르기에서 "전리품" (장비 칸 번호 다음)

    // 칸에 든 아이템의 겉모습: 장비든 전리품이든 이름 · 색 등급 · 종류
    struct ItemLook
    {
        std::string id;
        std::string name;
        int tier = 1;            // 색 (전리품은 흔함 1 · 드묾 2 · 귀함 3을 등급 색으로)
        bool loot = false;
        int slot = -1;           // 장비 칸 (전리품은 -1)
    };

    // 칸에서 이번 프레임에 일어난 일
    struct SlotEvents
    {
        bool hovered = false;         // 아이템이 든 칸에 마우스가 올라가 있다
        bool doubleClicked = false;   // 아이템이 든 칸을 두 번 눌렀다
        bool rightClicked = false;    // 아이템이 든 칸을 오른쪽 클릭했다
        bool ctrlClicked = false;     // 아이템이 든 칸을 Ctrl을 누른 채 눌렀다 (다중 선택)
    };

    // 격자에서 이번 프레임에 일어난 일 (칸 번호, -1 = 없음)
    struct GridEvents
    {
        int hovered = -1;
        int doubleClicked = -1;
        int rightClicked = -1;
        int ctrlClicked = -1;
    };

    constexpr float kCoverBand = 8.0f;      // 위쪽 가죽 표지 띠 두께
    constexpr ImU32 kPaperColor = IM_COL32(233, 217, 180, 255);
    constexpr ImU32 kLeatherColor = IM_COL32(107, 74, 43, 255);

    // 바탕은 내용 높이를 안 뒤에 그린다 (draw list 채널 0 = 바탕, 1 = 내용)
    struct Card
    {
        ImVec2 start;
        float width = 0.0f;
        float innerWidth = 0.0f;
        float Right() const { return start.x + width - 6.0f; }   // 안쪽 오른쪽 끝 (화면 x)
    };

    using PersonCard = Card;

    constexpr float kCardPad = 6.0f;
    constexpr float kCardFace = 32.0f;

    struct ChipStyle
    {
        ImU32 text;
        ImU32 fill;
        ImU32 border;
    };

    // 꼬리표를 한 줄로 늘어놓는다. right = 넘으면 줄을 바꿀 화면 x
    class ChipFlow
    {
    public:
        explicit ChipFlow(float right) : m_right(right) {}

        // 꼬리표 하나. 마우스가 올라가 있으면 true (툴팁은 부른 쪽이)
        bool Add(const std::string& text, const ChipStyle& style)
        {
            constexpr float kGap = 4.0f;
            const ImVec2 pad(5.0f, 1.0f);
            const ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
            const ImVec2 size(textSize.x + pad.x * 2.0f, textSize.y + pad.y * 2.0f);
            if (m_count > 0 && m_lastRight + kGap + size.x <= m_right) ImGui::SameLine(0.0f, kGap);

            const ImVec2 min = ImGui::GetCursorScreenPos();
            const ImVec2 max(min.x + size.x, min.y + size.y);
            ImGui::Dummy(size);   // 자리 + 마우스 판정
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(min, max, style.fill, 3.0f);
            dl->AddRect(min, max, style.border, 3.0f);
            dl->AddText(ImVec2(min.x + pad.x, min.y + pad.y), style.text, text.c_str());

            m_lastRight = max.x;
            ++m_count;
            return ImGui::IsItemHovered();
        }

        bool Empty() const { return m_count == 0; }

    private:
        float m_right = 0.0f;
        float m_lastRight = 0.0f;
        int m_count = 0;
    };

    // ── PanelWidgets.cpp — 글 만들기 · 양피지 · 아이템 칸 · 카드 · 꼬리표 · 얼굴 등 공용 도우미 ──

    // 42 > 42초, 900 > 15분, 3725 > 1시간 2분
    std::string FormatDuration(TimeSec sec);

    const char* SlotName(EquipSlot slot);

    const char* TierName(int tier);

    // Stats{3, 2, 1, 4} → "힘 3 · 요령 2 · 지능 1 · 활력 4"
    std::string StatsText(const Stats& stats);

    // Stats{0, 2, 0, 1} → "요령+2 · 활력+1" (0은 빼고)
    std::string BonusText(const Stats& bonus);

    std::string RegionFocusText(const Region& region);

    // 잠긴 지역의 여는 조건 ("늑대 언덕 완주 1 / 2 · 캠프 [작은 마을] 단계")
    std::string RegionLockText(const Camp& camp, int regionIndex);

    // 모험가 상태 짧게 ("쉼", "원정 12분", "부상 3분", "가방 정리 대기")
    std::string ShortStatus(const Camp& camp, int index, TimeSec now);

    // 동료 모집 쪽지의 이름: 캠프 단계엔 표지판, 작은 마을부터 게시판 (띠의 그림과 같은 기준)
    std::string NoticeBoardName(const Camp& camp);

    // 흐린 글씨 + 폭에 맞춰 줄바꿈 (쪽지처럼 좁은 곳에서도 넘치지 않게)
    void TextDisabledWrapped(const char* fmt, ...);

    float SmallButtonWidth(const char* label);

    // 같은 줄의 오른쪽 끝으로 (뒤에 올 것의 폭 = width)
    void SameLineRight(float width);

    // 고른 모험가가 캠프에 있게 (떠났거나 아직 안 골랐으면 첫 사람으로)
    void ClampSelectedAdventurer(const Camp& camp, CampPanelState& state);

    // 고른 모험가의 지금 목록 번호 (ClampSelectedAdventurer 뒤에는 0 이상)
    int SelectedIndex(const Camp& camp, const CampPanelState& state);

    // 파티 칸의 id들 → 지금 목록 번호들, 칸 순서대로 (떠난 사람은 빠진다)
    std::vector<int> PartyIndices(const Camp& camp, const CampPanelState& state);

    // 원정 고르기 상태 정리: 잠긴 지역 · 없는 모험가 · 더 이상 쉬는 중이 아닌 파티원
    void SanitizeExpeditionState(const Camp& camp, CampPanelState& state);

    ImU32 TierColor(int tier);

    // UTF-8 글의 첫 글자 ("철검" → "철")
    std::string FirstGlyph(const std::string& text);

    // 아이템 그림: 그림이 있으면 옅은 바탕 + 등급 색 테두리 위에 도트 그대로 (정수 배로 키워 가운데),
    // 없으면 등급 색 네모 + 가운데 첫 글자
    void DrawItemIcon(const PanelArt& art, ImDrawList* dl, const ItemLook& look, ImVec2 p0, ImVec2 p1);

    void DrawItemIcon(const PanelArt& art, ImDrawList* dl, const EquipmentDef& def, ImVec2 p0, ImVec2 p1);

    // 지금 끌고 있는 아이템의 출발 칸 (없으면 nullptr)
    const SlotRef* DraggedSlot();

    // 칸 하나. emptyLabel: 빈 칸에 흐리게 쓸 글 (장착 칸의 "무기" 등)
    // filterSlot >= 0: 그 장비 칸(EquipSlot)이 아닌 아이템은 흐리게 (창고 고르기)
    // compareWith >= 0: 설명에 그 모험가가 지금 낀 것과의 비교를 넣는다
    // selected: 다중 선택된 칸 (금색 굵은 테두리)
    SlotEvents ItemSlot(const Camp& camp, const PanelArt& art, const SlotRef& ref, PanelAction& action, const char* emptyLabel = nullptr,
        int filterSlot = -1, int compareWith = -1, bool selected = false);

    // 남은 폭에 칸이 몇 개 들어가나 (최소 1)
    int FitColumns();

    // 가방 칸 오른쪽 클릭 = 그 칸 짐을 창고로 (원정 중이면 잠겨 있다)
    void StashOnRightClick(const Camp& camp, int adventurer, const GridEvents& bag, PanelAction& action);

    // 두 번 눌러 바로 장착: 창고 → Camp::Equip (끼던 것은 창고로), 가방 → 장착 칸으로 1개 옮김 (끼던 것과 바꿈)
    void QuickEquip(const Camp& camp, const SlotRef& from, int adventurer, PanelAction& action);

    // 이름 위에 놓으면 그 사람 가방의 알맞은 칸으로 (같은 종류 덜 찬 칸 → 빈 칸)
    void DropOnAdventurer(const Camp& camp, int adventurer, PanelAction& action);

    // 팔기 자리 (창고 아래, 폭 가득 height 높이): 창고 · 가방의 장비 · 전리품을 끌어 놓으면 금화로. Shift를 누르고 놓으면 1개만
    // 팔 수 있는 것을 끄는 중이면 초록 테두리 + 받을 금화를 미리 보여 준다 (낀 장비는 먼저 벗어야)
    void DrawSellZone(const Camp& camp, PanelAction& action, float height);

    // 특성 꼬리표: [용감한] [책벌레]. 마우스를 올리면 설명 + 효과
    void DrawTraitTags(const GameData& data, const Adventurer& adventurer);

    // 모집: 인원 · 다음 후보까지 남은 시간 · [새 후보 찾기], 그 아래 후보 카드 (이름 · 직업 · 능력치 · 특성 · [고용])
    // 용병 계약 버튼: [계약 (금화 N)] 또는 [정식 영입 (금화 M)] + 안내 한 줄. 쪽지와 모집 쪽이 같이 쓴다
    void DrawMercenaryControls(const Camp& camp, int adventurerIndex, PanelAction& action);

    // color를 toward 쪽으로 t만큼 섞는다 (안 고른 책갈피 = 살짝 바랜 색)
    ImU32 FadeToward(ImU32 color, ImU32 toward, float t);

    // 종이 얼룩 · 바랜 가장자리 · 가죽 띠. 창의 다른 무엇보다 먼저 그려서 맨 뒤에 깔린다
    void DrawParchmentBackground();

    // 쪽 고르기:  소지품 · 관계   (고른 쪽 = 진한 잉크 + 밑줄). 책의 묶인 책갈피와 쪽지가 함께 쓴다
    void PageSelector(int& page, std::initializer_list<const char*> names);

    // 얼굴 그림 (없으면 이름 첫 글자 칸). dim = 흐리게 (지금 데려갈 수 없는 사람)
    void DrawFace(ImDrawList* dl, const Portrait* portrait, ImVec2 p0, float size, bool dim, const std::string& name);

    // 한 줄 글. 폭(width)에 다 들어가면 그대로, 넘치면 전광판처럼 왼쪽으로 흐른다
    // (처음에 잠깐 멈춰 있다가 흐르고, 끝나면 간격을 두고 같은 글이 뒤따라 들어온다)
    void MarqueeText(ImDrawList* dl, ImVec2 pos, float width, ImU32 color, const std::string& text);

    // 마우스를 올린 사람의 자세한 정보 (능력치 · 피로 · 전리품)
    void AdventurerTooltip(const Camp& camp, int i, TimeSec now);

    // width > 0: 그 폭 (두 줄로 늘어놓을 때). 아니면 남은 폭 전부
    Card BeginCard(float width = 0.0f);

    // 오른쪽 위 버튼: 카드 내용을 다 넣은 뒤, EndCard 바로 앞에 (커서를 되돌리지 않는다 →
    // 되돌린 자리에 아무것도 안 넣으면 ImGui가 "SetCursorPos로 영역을 늘렸다"고 멈춘다). 누르면 true
    // rightOffset: 오른쪽 끝에서 비울 폭 (버튼 두 개를 나란히 둘 때)
    // row: 몇 번째 줄 (버튼을 세로로 쌓을 때). width > 0이면 그 폭의 버튼 (세로로 쌓은 버튼끼리 폭을 맞춘다)
    bool CardButton(const Card& card, const char* label, bool enabled, const char* tip, float rightOffset = 0.0f,
        int row = 0, float width = 0.0f);

    // 바탕 · 테두리를 그리고 카드 아래로. 돌려주는 값 = 카드의 오른쪽 아래 (마우스 판정용)
    // minHeight: 카드의 최소 높이 (나란히 놓은 카드끼리 높이를 맞출 때)
    ImVec2 EndCard(const Card& card, ImU32 border, ImU32 fill = IM_COL32(222, 204, 164, 255), float minHeight = 0.0f);

    // 사람 카드: 얼굴 | 이름 (직업) / 능력치 / 특성.
    // BeginPersonCard ~ EndPersonCard 사이에 줄을 더 넣을 수 있다 (용병 계약 버튼 등)
    // rightWidth = 오른쪽 위에 둘 버튼 자리 (이름 줄이 그 앞에서 흐르게)
    // nameTag = 이름 줄 오른쪽 끝에 붙는 짧은 글 (흐르지 않는다. 용병의 "3분 뒤 떠남" 등)
    PersonCard BeginPersonCard(const GameData& data, const Adventurer& person, const Portrait* portrait,
        const std::string& subtitle, float rightWidth, const std::string& nameTag = {});

    bool PersonCardButton(const PersonCard& card, const char* label, bool enabled, const char* tip);

    void EndPersonCard(const PersonCard& card, ImU32 border);

    // 작은 제목 + 오른쪽 끝에 회색 글
    void SectionTitle(const char* title, const std::string& right = {});

    ChipStyle PlainChip();

    ChipStyle DimChip();

    // 잉크 색 꼬리표 (초록 = 좋아짐, 빨강 = 모자람 · 나빠짐, 금 = 장착 중)
    ChipStyle InkChip(const ImVec4& ink);

    // 능력치 보너스 꼬리표: [힘+2] [활력-1]. 0은 빼고, 다 0이면 [효과 없음]
    void BonusChips(ChipFlow& flow, const Stats& bonus);

    // 비용 꼬리표: [금화 30] [광석 5]. 모자란 자원은 빨간 잉크, 마우스를 올리면 가진 양
    void CostChips(ChipFlow& flow, const ResourceBag& cost, const ResourceBag& have);

    // 지난 프레임에 마우스가 올라가 있던 장비를 끼면 능력치가 얼마나 바뀌나 (끼고 있는 것과 같으면 전부 0)
    std::array<int, kStatCount> EquipPreviewDelta(const Camp& camp, int adventurer, int equipment);

    // 능력치 꼬리표: [힘 5] [요령 3 +1] … (delta = 미리보기로 바뀔 값, 0이면 그냥)
    void DrawStatChips(const Camp& camp, int index, const std::array<int, kStatCount>& delta = {});

    // ── BookPages.cpp — 큰 책: 제작 · 건설 · 창고 쪽 ──

    // 제작 탭: 만들기만 한다 (장착은 [창고] 탭에서). 모험가 없이 장비 카드를 두 줄로
    void DrawEquipmentPage(const Camp& camp, const PanelArt& art, CampPanelState& state, PanelAction& action);

    void DrawBuildPage(const Camp& camp, CampPanelState& state, PanelAction& action, const std::vector<Portrait>& buildingArt);

    // 장비 탭처럼 둘로 나눈다 (양쪽이 따로 스크롤)
    // 왼쪽: 얼굴 한 줄 (가로 스크롤, 눌러서 고르기 · 위에 놓으면 그 사람 가방으로)
    //       → 이름 (직업) · 상태 / 능력치 → 장착 칸 3개 (세로) → 가방 n / 6칸
    // 오른쪽: 자원 타일 → 캠프 창고 n / m칸 [정리] → [전체][무기][방어구][장신구] (나머지를 흐리게) → 창고 칸
    void DrawInventoryPage(const Camp& camp, const PanelArt& art, CampPanelState& state, TimeSec now, PanelAction& action,
        const std::vector<Portrait>& portraits);

    // ── PanelNotes.cpp — 쪽지: 건물 · 모험가 · 게시판(모집) · 진열대(도감) ──

    // 가방: 가방 n / 6칸 ........ [창고로 (n)] → 칸 (모험가 쪽지 · 큰 책 창고 탭이 같이 쓴다)
    // Ctrl+클릭 = 여러 칸 고르기 → [창고로]는 고른 칸만, 오른쪽 클릭 = 그 칸 바로 창고로, 두 번 클릭 = 장착
    // columns · filterSlot은 ItemGrid 그대로. 이번 프레임의 칸 사건을 돌려준다 (미리보기용)
    GridEvents DrawBagSection(const Camp& camp, const PanelArt& art, CampPanelState& state, int index, PanelAction& action,
        int columns = 0, int filterSlot = -1);

    // 칸 count개를 columns칸씩 줄지어 (columns <= 0이면 kGridColumns). refAt(i) = i번째 칸 주소
    // selectedMask: 다중 선택된 칸 (비트 i = i번 칸)
    template <typename RefAt>
    GridEvents ItemGrid(const Camp& camp, const PanelArt& art, int count, RefAt refAt, PanelAction& action, int columns = 0,
        int filterSlot = -1, int compareWith = -1, unsigned selectedMask = 0)
    {
        GridEvents events;
        if (columns <= 0) columns = kGridColumns;
        for (int i = 0; i < count; ++i)
        {
            if (i % columns != 0) ImGui::SameLine(0.0f, kSlotGap);
            const bool selected = i < 32 && (selectedMask & (1u << i)) != 0;
            const SlotEvents slot = ItemSlot(camp, art, refAt(i), action, nullptr, filterSlot, compareWith, selected);
            if (slot.hovered) events.hovered = i;
            if (slot.doubleClicked) events.doubleClicked = i;
            if (slot.rightClicked) events.rightClicked = i;
            if (slot.ctrlClicked) events.ctrlClicked = i;
        }
        return events;
    }
}
