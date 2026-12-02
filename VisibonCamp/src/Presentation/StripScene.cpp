#include "StripScene.h"

#include <filesystem>
#include <string>
#include <algorithm>

#include <imgui.h>

#include "Core/Paths.h"
#include "Presentation/PlaceholderArt.h"
#include "Presentation/RenderConstants.h"

namespace vc::presentation
{
    namespace
    {
        using vc::sim::AdventurerState;

        constexpr float kWalkRange = 200.0f;   // 모닥불 중심에서 좌우로 걸어갈 거리(px)
        constexpr double kFlareSec = 2.5;      // 귀환 시 모닥불이 타오르는 시간
        constexpr double kBubbleSec = 6.0;     // 말풍선 표시 시간 (마지막 1초는 흐려짐)


        constexpr float kCameraFollow = 8.0f;     // 카메라가 목표를 따라가는 빠르기
        constexpr float kEdgeMargin = 40.0f;      // 캠프 양 끝 여백

        // 시설 · 장식 배치 (Update와 Draw가 같은 값을 쓰도록 한 곳에)
        constexpr float kFirstBuildingOffset = 300.0f;   // 모닥불 → 첫 건물 (왼쪽)
        constexpr float kBuildingSpacing = 90.0f;
        constexpr float kTentOffsets[] = { 280.0f, 380.0f };   // 캠프 단계: 천막 (오른쪽)
        constexpr float kFenceStart = 480.0f;                  // 작은 마을: 목책
        constexpr float kFenceSpacing = 70.0f;
        constexpr int kFenceCount = 6;

        // 직업별 임시 색 (직업 그림이 없어서 대체 그림을 쓸 때만)
        SDL_Color JobTint(vc::sim::Job job)
        {
            switch (job)
            {
            case vc::sim::Job::Warrior: return { 255, 160, 150, 255 };
            case vc::sim::Job::Ranger:  return { 255, 255, 255, 255 };
            case vc::sim::Job::Mage:    return { 160, 180, 255, 255 };
            case vc::sim::Job::Cleric:  return { 255, 235, 150, 255 };
            }
            return { 255, 255, 255, 255 };
        }
    }

    // ───────── StripLayout ─────────

    StripLayout StripLayout::Make(int windowWidth, int panelHeight, int stripHeight)
    {
        StripLayout layout;
        layout.width = static_cast<float>(windowWidth);
        layout.stripTop = static_cast<float>(panelHeight);
        layout.fireCenterX = layout.width * 0.5f;
        layout.fireBottomY = layout.stripTop + static_cast<float>(stripHeight);
        layout.campfireRect = SDL_FRect{
            layout.fireCenterX - 16.0f * kPixelScale,
            layout.fireBottomY - 32.0f * kPixelScale,
            32.0f * kPixelScale,
            32.0f * kPixelScale };
        return layout;
    }

    // ───────── 준비 & 정리 ─────────

    StripScene::~StripScene()
    {
        Destroy();
    }

    void StripScene::Init(SDL_Renderer* renderer, const vc::sim::Camp& camp, float stripWidth)
    {
        // 그림 불러오기
        m_fallbackSheet.Load(renderer, vc::core::AssetPath("sprites/travel.png").c_str(), kSpriteSize, kSpriteSize);
        for (const vc::sim::JobDef& def : camp.GetData().jobs)
        {
            if (def.sprite.empty()) continue;
            const std::string path = vc::core::AssetPath(def.sprite);
            if (!std::filesystem::exists(vc::core::PathFromUtf8(path)))
            {
                SDL_Log("Job sprite not found (using fallback): %s", def.sprite.c_str());
                continue;
            }
            m_jobSheets[static_cast<int>(def.job)].Load(renderer, path.c_str(), kSpriteSize, kSpriteSize);
        }

        // 모험가 배치 + 그림 정하기 (직업은 바뀌지 않으니 여기서 한 번만)
        m_views.assign(camp.GetAdventurerCount(), AdventurerView{});
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            AdventurerView& view = m_views[i];
            const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);

            view.walker.centerX = stripWidth * 0.5f - 150.0f + 100.0f * i;   // 모닥불 주변에 흩어 놓기
            view.walker.speed = 24.0f + 4.0f * i;                           // 속도를 조금씩 달리해 겹치지 않게
            view.walker.dir = (i % 2 == 0) ? 1 : -1;
            if (adventurer.state == AdventurerState::OnExpedition)
            {
                view.visual = Visual::Away;   // 원정 중에 껐다 켰으면 화면 밖에서 시작
            }

            const SpriteSheet& ownSheet = m_jobSheets[static_cast<int>(adventurer.job)];
            if (ownSheet.IsLoaded())
            {
                view.sheet = &ownSheet;
            }
            else if (m_fallbackSheet.IsLoaded())
            {
                view.sheet = &m_fallbackSheet;
                view.tinted = true;
            }
        }
    }

    void StripScene::Destroy()
    {
        for (SpriteSheet& sheet : m_jobSheets)
        {
            sheet.Destroy();
        }
        m_fallbackSheet.Destroy();
        for (AdventurerView& view : m_views)
        {
            view.sheet = nullptr;   // 지운 그림을 가리키지 않게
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
            }
        }
    }

    void StripScene::ScrollBy(float dx)
    {
        m_cameraTarget += dx;   // 범위 제한은 Update에서 (캠프 크기를 그때 알 수 있으니까)
    }

    void StripScene::FocusCampfire()
    {
        m_cameraTarget = 0.0f;
    }

    void StripScene::Update(const vc::sim::Camp& camp, const StripLayout& layout, double dt, double appTime)
    {
        m_layout = layout;
        const float offscreenX = layout.width + kSpriteDrawSize;   // 오른쪽 화면 밖

        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            AdventurerView& view = m_views[i];
            view.walker.minX = layout.fireCenterX - kWalkRange;
            view.walker.maxX = layout.fireCenterX + kWalkRange;

            const float homeX = layout.fireCenterX + 60.0f + 30.0f * i;   // 돌아와 설 자리
            UpdateView(view, camp.GetAdventurer(i).state, dt, offscreenX, homeX);

            if (view.pendingBubble && view.visual == Visual::Patrol)   // 자리에 도착한 순간
            {
                view.pendingBubble = false;
                view.bubbleUntil = appTime + kBubbleSec;
            }

            view.rect = SDL_FRect{ view.walker.centerX - kSpriteDrawSize * 0.5f,
                                   layout.fireBottomY - kSpriteDrawSize,
                                   kSpriteDrawSize, kSpriteDrawSize };
        }

        // ── 지은 시설 자리 (세계 좌표) ──
        m_buildings.clear();   // clear는 메모리를 유지하므로 매 프레임 다시 할당하지 않는다
        for (int i = 0; i < static_cast<int>(camp.GetData().facilities.size()); ++i)
        {
            if (!camp.IsBuilt(i)) continue;
            BuildingSlot slot;
            slot.facilityIndex = i;
            slot.centerX = layout.fireCenterX - kFirstBuildingOffset
                - kBuildingSpacing * static_cast<float>(m_buildings.size());
            slot.rect = SDL_FRect{ slot.centerX - kSpriteDrawSize * 0.5f, layout.fireBottomY - kSpriteDrawSize,
                                   kSpriteDrawSize, kSpriteDrawSize };
            m_buildings.push_back(slot);
        }

        // ── 캠프 내용의 범위 (세계 좌표) ──
        float contentLeft = layout.fireCenterX - kWalkRange - kSpriteDrawSize;    // 모험가가 걷는 범위
        float contentRight = layout.fireCenterX + kWalkRange + kSpriteDrawSize;
        if (!m_buildings.empty())
        {
            contentLeft = std::min(contentLeft, m_buildings.back().rect.x - kEdgeMargin);   // 가장 왼쪽 건물
        }
        const int stage = camp.GetCampStage();
        if (stage >= 1) contentRight = std::max(contentRight, layout.fireCenterX + kTentOffsets[1] + kSpriteDrawSize);
        if (stage >= 2)
        {
            const float fenceEnd = kFenceStart + kFenceSpacing * (kFenceCount - 1);
            contentRight = std::max(contentRight, layout.fireCenterX + fenceEnd + kSpriteDrawSize);
        }

        // ── 카메라: 내용이 화면보다 넓을 때만 움직인다 ──
        const float minCamera = std::min(0.0f, contentLeft - kEdgeMargin);                   // 왼쪽 끝까지
        const float maxCamera = std::max(0.0f, contentRight + kEdgeMargin - layout.width);   // 오른쪽 끝까지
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

    // ───────── 히트 판정 ─────────

    StripHit StripScene::HitTest(SDL_FPoint point) const
    {
        const SDL_FPoint world{ point.x + m_cameraX, point.y };   // 화면 > 세계 좌표로 변환

        StripHit hit;
        if (SDL_PointInRectFloat(&world, &m_layout.campfireRect))
        {
            hit.kind = StripHit::Kind::Campfire;
            return hit;
        }
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away || !view.sheet) continue;
            if (!SDL_PointInRectFloat(&world, &view.rect)) continue;

            hit.kind = StripHit::Kind::Adventurer;
            hit.adventurerIndex = i;
            hit.canInteract = (view.visual == Visual::Patrol);
            return hit;
        }
        for (const BuildingSlot& slot : m_buildings)   // 모험가가 건물 앞에 있으면 모험가가 먼저
        {
            if (SDL_PointInRectFloat(&world, &slot.rect))
            {
                hit.kind = StripHit::Kind::Building;
                hit.facilityIndex = slot.facilityIndex;
                return hit;
            }
        }
        return hit;
    }

    // ───────── 그리기 ─────────

    void StripScene::Draw(SDL_Renderer* r, const vc::sim::Camp& camp, double appTime, vc::sim::TimeSec nowSec) const
    {
        const StripLayout& l = m_layout;
        const float fireX = ToScreenX(l.fireCenterX);   // 카메라가 적용된 모닥불 위치

        // 모닥불 (귀환 직후엔 크게 타오름)
        const float flare = (m_flareUntil > appTime) ? static_cast<float>((m_flareUntil - appTime) / kFlareSec) : 0.0f;
        DrawPlaceholderCampfire(r, fireX, l.fireBottomY, appTime, flare);

        // 캠프 단계 장식: 모닥불 오른쪽
        const int stage = camp.GetCampStage();
        if (stage >= 1)
        {
            for (float offset : kTentOffsets) DrawPlaceholderTent(r, fireX + offset, l.fireBottomY);
        }
        if (stage >= 2)
        {
            for (int k = 0; k < kFenceCount; ++k)
            {
                DrawPlaceholderFence(r, fireX + kFenceStart + kFenceSpacing * k, l.fireBottomY);
            }
        }

        // 지은 시설 (Update에서 계산한 자리)
        for (const BuildingSlot& slot : m_buildings)
        {
            DrawPlaceholderBuilding(r, ToScreenX(slot.centerX), l.fireBottomY, slot.facilityIndex);
        }

        // 모험가 + 전리품 가방
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away) continue;
            const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);
            const float drawX = ToScreenX(view.rect.x);

            if (view.sheet)
            {
                if (view.tinted)
                {
                    const SDL_Color tint = JobTint(adventurer.job);
                    view.sheet->SetTint(tint.r, tint.g, tint.b);
                }
                view.sheet->Draw(r, view.walker.GetCurrentFrame(view.sheet->GetFrameCount()),
                    drawX, view.rect.y, static_cast<float>(kPixelScale),
                    view.walker.IsFacingLeft());
            }

            if (view.visual == Visual::Patrol && adventurer.state == AdventurerState::Returned)
            {
                const SDL_FRect bag{ drawX + view.rect.w - 6.0f * kPixelScale,
                                     l.fireBottomY - 7.0f * kPixelScale,
                                     6.0f * kPixelScale, 6.0f * kPixelScale };
                SDL_SetRenderDrawColor(r, 196, 150, 60, 255);
                SDL_RenderFillRect(r, &bag);
            }
        }

        // 원정 진행 바: 원정 수만큼 모닥불 위에 나란히 (귀환이 빠른 순)
        const std::vector<vc::sim::Expedition>& expeditions = camp.GetExpeditions();
        if (!expeditions.empty())
        {
            const float barW = 32.0f * kPixelScale;
            const float gap = 6.0f;
            const float count = static_cast<float>(expeditions.size());
            const float totalW = count * barW + (count - 1.0f) * gap;

            for (size_t k = 0; k < expeditions.size(); ++k)
            {
                const float x = l.fireCenterX - totalW * 0.5f + static_cast<float>(k) * (barW + gap);
                const SDL_FRect back{ x, l.stripTop + 4.0f, barW, 6.0f };
                const SDL_FRect fill{ x, back.y, barW * expeditions[k].GetProgress(nowSec), back.h };
                SDL_SetRenderDrawColor(r, 40, 30, 20, 180);
                SDL_RenderFillRect(r, &back);
                SDL_SetRenderDrawColor(r, 240, 190, 80, 255);
                SDL_RenderFillRect(r, &fill);
            }
        }

        // 보유 금화 (SDL 내장 8x8 글꼴, ASCII만)
        char goldText[32];
        SDL_snprintf(goldText, sizeof(goldText), "Gold %d", camp.GetInventory()[vc::sim::Resource::Gold]);
        const float textW = static_cast<float>(SDL_strlen(goldText) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);
        const float textX = l.fireCenterX - textW * 0.5f;
        const float textY = l.stripTop + 14.0f;
        SDL_SetRenderDrawColor(r, 0, 0, 0, 200);
        SDL_RenderDebugText(r, textX + 1.0f, textY + 1.0f, goldText);
        SDL_SetRenderDrawColor(r, 255, 220, 120, 255);
        SDL_RenderDebugText(r, textX, textY, goldText);
    }

    bool StripScene::HasOverlay(double appTime) const
    {
        for (const AdventurerView& view : m_views)
        {
            if (view.bubbleUntil > appTime && view.visual != Visual::Away) return true;
        }
        return false;
    }

    void StripScene::DrawOverlay(ImDrawList* drawList, double appTime) const
    {
        for (const AdventurerView& view : m_views)
        {
            if (view.bubbleUntil <= appTime || view.visual == Visual::Away) continue;

            const double remaining = view.bubbleUntil - appTime;
            const float alpha = static_cast<float>(remaining < 1.0 ? remaining : 1.0);   // 마지막 1초 흐려짐
            const float screenX = ToScreenX(view.rect.x);
            const float bubbleX = SDL_min(screenX + view.rect.w * 0.6f, m_layout.width - 110.0f);
            DrawSpeechBubble(drawList, bubbleX, m_layout.stripTop + 2.0f, "다녀왔어요!", alpha);
        }
    }
}