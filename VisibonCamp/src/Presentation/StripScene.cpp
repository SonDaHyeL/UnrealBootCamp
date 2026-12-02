#include "StripScene.h"

#include <filesystem>
#include <string>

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

    void StripScene::OnReturned(const std::vector<int>& adventurers, double appTime)
    {
        for (int index : adventurers)
        {
            m_flareUntil = appTime + kFlareSec;   // 모닥불이 크게 타오른다
            if (index >= 0 && index < static_cast<int>(m_views.size()))
            {
                m_views[index].pendingBubble = true;   // 걸어 들어와 자리에 서면 말풍선
            }
        }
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
        StripHit hit;
        if (SDL_PointInRectFloat(&point, &m_layout.campfireRect))
        {
            hit.kind = StripHit::Kind::Campfire;
            return hit;
        }
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away || !view.sheet) continue;   // 화면에 없거나 그릴 그림이 없음
            if (!SDL_PointInRectFloat(&point, &view.rect)) continue;

            hit.kind = StripHit::Kind::Adventurer;
            hit.adventurerIndex = i;
            hit.canInteract = (view.visual == Visual::Patrol);
            return hit;   // 겹쳐 있으면 맨 앞 한 명만
        }
        return hit;
    }

    // ───────── 그리기 ─────────

    void StripScene::Draw(SDL_Renderer* r, const vc::sim::Camp& camp, double appTime, vc::sim::TimeSec nowSec) const
    {
        const StripLayout& l = m_layout;

        // 모닥불 (귀환 직후엔 크게 타오름)
        const float flare = (m_flareUntil > appTime) ? static_cast<float>((m_flareUntil - appTime) / kFlareSec) : 0.0f;
        DrawPlaceholderCampfire(r, l.fireCenterX, l.fireBottomY, appTime, flare);

        // 캠프 단계 장식 : 모닥불 오른쪽(시설은 왼쪽으로 늘어선다)
            const int stage = camp.GetCampStage();
        if (stage >= 1)   // 캠프: 천막 두 채
        {
            DrawPlaceholderTent(r, l.fireCenterX + 280.0f, l.fireBottomY);
            DrawPlaceholderTent(r, l.fireCenterX + 380.0f, l.fireBottomY);
        }
        if (stage >= 2)   // 작은 마을: 목책
        {
            for (int k = 0; k < 6; ++k)
            {
                DrawPlaceholderFence(r, l.fireCenterX + 480.0f + 70.0f * k, l.fireBottomY);
            }
        }

        // 지은 시설: 모닥불 왼쪽으로 늘어선다
        int builtSlot = 0;
        for (int i = 0; i < static_cast<int>(camp.GetData().facilities.size()); ++i)
        {
            if (!camp.IsBuilt(i)) continue;
            DrawPlaceholderBuilding(r, l.fireCenterX - 300.0f - 110.0f * builtSlot, l.fireBottomY, i);
            ++builtSlot;
        }

        // 모험가 + 전리품 가방
        for (int i = 0; i < static_cast<int>(m_views.size()); ++i)
        {
            const AdventurerView& view = m_views[i];
            if (view.visual == Visual::Away) continue;
            const vc::sim::Adventurer& adventurer = camp.GetAdventurer(i);

            if (view.sheet)
            {
                if (view.tinted)   // 대체 그림은 여러 직업이 같이 쓰니 그릴 때마다 색을 바꾼다
                {
                    const SDL_Color tint = JobTint(adventurer.job);
                    view.sheet->SetTint(tint.r, tint.g, tint.b);
                }
                view.sheet->Draw(r, view.walker.GetCurrentFrame(view.sheet->GetFrameCount()),
                    view.rect.x, view.rect.y, static_cast<float>(kPixelScale),
                    view.walker.IsFacingLeft());
            }

            if (view.visual == Visual::Patrol && adventurer.state == AdventurerState::Returned)
            {
                const SDL_FRect bag{ view.rect.x + view.rect.w - 6.0f * kPixelScale,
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
            const float bubbleX = SDL_min(view.rect.x + view.rect.w * 0.6f, m_layout.width - 110.0f);
            DrawSpeechBubble(drawList, bubbleX, m_layout.stripTop + 2.0f, "다녀왔어요!", alpha);
        }
    }
}