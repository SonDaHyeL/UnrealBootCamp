
#include <random>
#include <algorithm>
#include <map>
#include <cmath>
#include <iterator>

#include "Camp.h"
#include "KoreanText.h"

namespace vc::sim
{
    namespace {
        constexpr size_t kMaxJournalLines = 200;   // 메모리에 남길 일지 줄 수
        constexpr size_t kJournalTrimChunk = 50;   // 넘치면 한 번에 50줄씩 지운다 
        constexpr int kMaxExpeditionSlots = 5; //최대 동시 원정 가능 수 (건물 업그레이드까지 다 하면)
        constexpr int kMaxAdventurers = 20;    //캠프 인원(정식 동료) 최대 (캠프 단계 + 숙소 업그레이드까지 다 하면)

        //각각의 원정마다 새 시드를 지정함. random_device = OS가 주는 랜덤값.(미리 결정할 필요 없는 지점)
        std::uint64_t MakeSeed() {
            std::random_device rd;
            return (static_cast<std::uint64_t>(rd()) << 32) ^ rd();
        }
      
        Stats WithPenalty(Stats s, int penalty)   // 모든 능력치 -penalty (0 아래로는 안 내려감)
        {
            s.might = std::max(0, s.might - penalty);
            s.cunning = std::max(0, s.cunning - penalty);
            s.intellect = std::max(0, s.intellect - penalty);
            s.vitality = std::max(0, s.vitality - penalty);
            return s;
        }
    }
    
    // 완전히 새 게임 (전설까지 비운다)
    void Camp::Init(const GameData& data)
    {
        m_data = data;
        m_legacy = LegacyState{};                             // 완전히 새 게임일 때만 전설도 비운다
        m_legacy.perkLevels.assign(m_data.perks.size(), 0);
        m_legacy.relicCounts.assign(m_data.relics.size(), 0);
        ResetRun();
    }

    void Camp::ResetRun()
    {
        m_adventurers.clear();
        m_built.assign(m_data.facilities.size(), false); //처음엔 아무것도 지어있지 않음.
        m_upgrades.assign(m_data.facilities.size(), 0);
        m_storage.assign(kStorageSlotCount, ItemStack{}); //창고 텅 빔
        m_dialogueSeen.assign(m_data.dialogues.size(), 0);
        m_monologueSeen.assign(m_data.monologues.size(), 0);
        m_regionClears.assign(m_data.regions.size(), 0);
        m_candidates.clear();
        m_candidatesRefreshAt = 0;   // 첫 Update에서 뽑는다
        m_rerollCount = 0;
        m_recruitNews = false;
        m_wanderers.clear();
        m_nextMercenaryAt = 0;       // 첫 Update에서 정한다
        m_departures.clear();
        m_expeditions.clear();
        m_journal.clear();
        m_inventory.Clear();
        m_lastSeenTime = 0;

        m_stage = 0;
        m_bossDefeated = false;
        m_endingPending = false;
        m_expeditionCount = 0;
        m_bossSlayers.clear();

        m_inventory[Resource::Gold] += GetStartGold();   // 특전: 불씨 주머니

        AddStarter();       // 새 회차는 한 명으로 시작한다 (일지를 비운 뒤에: 첫 줄이 남게)
        ResizeAffinity();
        m_dirty = true;
    }

    void Camp::AddJournal(std::string line)
    {
        m_journal.push_back(std::move(line));
        ++m_journalTotal;
        // 매번 맨 앞을 지우면 vector가 매번 전체를 당겨야 한다 → 넘치면 한 번에 묶어서 지운다
        if (m_journal.size() > kMaxJournalLines + kJournalTrimChunk)
        {
            m_journal.erase(m_journal.begin(), m_journal.begin() + kJournalTrimChunk);
        }
        m_dirty = true;   // 일지가 바뀌었으니 저장 대상
    }

    // ---- 원정 관리 ----
    void Camp::SortExpeditions()
    {
        std::sort(m_expeditions.begin(), m_expeditions.end(),
            [](const Expedition& a, const Expedition& b) { return a.returnAt < b.returnAt; });
    }
    bool Camp::StartExpedition(const std::vector<int>& party, int regionIndex, TimeSec now)
    {
        if (static_cast<int>(m_expeditions.size()) >= GetMaxExpeditions()) return false;   // 슬롯이 꽉 참
        if (!IsValidRegion(regionIndex)) return false;
        if (!IsRegionUnlocked(regionIndex)) return false;   // 아직 잠긴 지역
        if (static_cast<int>(party.size()) < m_data.regions[regionIndex].minPartySize) return false;   // 인원 부족

        if (party.empty() || static_cast<int>(party.size()) > kMaxPartySize) return false;

        bool hasMember = false;   // 용병만으로는 못 떠난다 (고용주가 있어야)
        for (size_t a = 0; a < party.size(); ++a)
        {
            if (!IsValidAdventurer(party[a])) return false;
            const Adventurer& adventurer = m_adventurers[party[a]];
            if (adventurer.state != AdventurerState::Resting) return false;
            if (adventurer.mercenary && !adventurer.contracted) return false;   // 계약하지 않은 용병
            if (!adventurer.mercenary) hasMember = true;
            for (size_t b = 0; b < a; ++b)
            {
                if (party[a] == party[b]) return false;   // 같은 사람이 두 번
            }
        }
        if (!hasMember) return false;

        const Region& region = m_data.regions[regionIndex];

        // 출발 시점 스냅샷: 원정 중에 시설·장비가 바뀌어도 이 원정의 결과는 그대로
        Expedition expedition{ party, regionIndex, now, now + GetExpeditionDuration(regionIndex), MakeSeed() };
        const int partyBonus = GetPartyBonus(party);
        expedition.rollBonus = GetFacilityBonus(FacilityEffect::RollBonus) + partyBonus;   // 시설 + 관계
        expedition.goldBonusPercent = GetFacilityBonus(FacilityEffect::GoldBonusPercent);
        for (int index : party)
        {
            // 피로가 높으면 능력치가 깎인 채 출발한다 (스냅샷)
            expedition.memberStats.push_back(WithPenalty(GetEffectiveStats(index), GetFatiguePenalty(index)));
            m_adventurers[index].state = AdventurerState::OnExpedition;
        }

        // 후퇴할지 미리 안다: 시드 + 스냅샷이라 결과가 정해져 있다 → 후퇴하면 그만큼 일찍 돌아온다
        const std::vector<EventResult> preview = ResolveExpedition(
            expedition.memberStats, region, m_data.events, expedition.rollBonus, expedition.seed);
        const RetreatInfo retreat = CheckRetreat(preview, expedition.memberStats, m_data.rules.staminaPerVitality,
            m_data.rules.staminaFailCost, m_data.rules.staminaPartialCost);
        if (retreat.retreated && !preview.empty())
        {
            const TimeSec full = expedition.returnAt - expedition.departAt;
            expedition.returnAt = now + std::max<TimeSec>(1, full * retreat.eventsDone / static_cast<TimeSec>(preview.size()));
        }

        m_expeditions.push_back(expedition);   //다 채운 뒤에!
        SortExpeditions();
        ++m_expeditionCount;                   // 회상용

        AddJournal(FillToken(FillToken("{이름이} {지역을} 향해 떠났다.", "이름", JoinNames(party)),
            "지역", region.name));
        if (partyBonus > 0)
        {
            AddJournal("  (서로 믿는 사이라 판정 +" + std::to_string(partyBonus) + ")");
        }
        return true;
    }
    std::string Camp::JoinNames(const std::vector<int>& members) const
    {
        std::string names;
        for (int index : members)
        {
            if (!names.empty()) names += ", ";
            names += m_adventurers[index].name;
        }
        return names;   // FillToken은 "마지막 글자"의 받침을 보니까 "다인, 브람이"처럼 조사가 맞게 붙는다
    }
    std::vector<int> Camp::Update(TimeSec now)
    {
        std::vector<int> returned;
        if (now < m_lastSeenTime) return returned;   // 시간 조작 방지

        const TimeSec elapsed = (m_lastSeenTime > 0) ? now - m_lastSeenTime : 0;   // 지난번 이후 흐른 시간 (오프라인 포함)
        m_lastSeenTime = now;
        if (elapsed > 0) RecoverOverTime(now, elapsed);
        if (now >= m_candidatesRefreshAt)                           // 모집 후보 교체 (처음 · 시간이 됐을 때)
        {
            if (m_candidatesRefreshAt != 0) m_recruitNews = true;   // 처음 뽑을 때는 소식이 아니다
            RefreshCandidates(now);
            m_rerollCount = 0;                                      // 다시 찾기 비용도 처음 값으로
        }
        CheckDepartures(now);                                       // 시간이 다 된 용병 · 따라온 사람은 떠난다
        if (m_nextMercenaryAt == 0) ScheduleNextMercenary(now);
        else if (now >= m_nextMercenaryAt)                          // 용병이 찾아올 때
        {
            const int before = GetAdventurerCount();
            SpawnMercenary(now);
            if (GetAdventurerCount() > before) m_recruitNews = true;
            ScheduleNextMercenary(now);
        }

        while (!m_expeditions.empty() && m_expeditions.front().IsFinished(now))
        {
            const Expedition finished = m_expeditions.front();   // 복사! 아래 erase 뒤엔 front()가 사라진다
            m_expeditions.erase(m_expeditions.begin());
            FinishExpedition(finished);
            returned.insert(returned.end(), finished.members.begin(), finished.members.end());   // 파티원 전원 (연출용)
        }
        return returned;
    }
    void Camp::FinishExpedition(const Expedition& expedition)
    {
        const Region& region = m_data.regions[expedition.regionIndex];
        const GameRules& rules = m_data.rules;

        // 출발 때와 같은 시드 · 스냅샷 → 출발 때 미리 본 것과 똑같은 결과
        std::vector<EventResult> results = ResolveExpedition(
            expedition.memberStats, region, m_data.events, expedition.rollBonus, expedition.seed);
        const RetreatInfo retreat = CheckRetreat(results, expedition.memberStats,
            rules.staminaPerVitality, rules.staminaFailCost, rules.staminaPartialCost);
        results.resize(retreat.eventsDone);   // 후퇴했다면 그 뒤 사건은 일어나지 않았다
        // 완주(후퇴 없이)했으면 기록 → 다음 지역이 열릴 수 있다
        if (!retreat.retreated)
        {
            const std::vector<bool> before = UnlockSnapshot();
            ++m_regionClears[expedition.regionIndex];
            AnnounceNewUnlocks(before);
        }

        const std::string names = JoinNames(expedition.members);
        AddJournal(FillToken(FillToken(retreat.retreated ? "{이름이} {지역}에서 후퇴해 돌아왔다…"
            : "{이름이} {지역}에서 돌아왔다!",
            "이름", names), "지역", region.name));

        int counts[3] = {};
        for (const EventResult& r : results)
        {
            const std::string& actorName = m_adventurers[expedition.members[r.actor]].name;
            AddJournal("  - " + DescribeEvent(r, actorName, region, m_data.events));
            ++counts[static_cast<int>(r.outcome)];
        }
        AddJournal("  결과: 성공 " + std::to_string(counts[0]) +
            " / 부분 성공 " + std::to_string(counts[1]) +
            " / 실패 " + std::to_string(counts[2]));

        // 최종 보스: 후퇴 없이 마지막 사건(최종 결전)에서 성공하면 승리
        const bool bossVictory = region.isBoss && !retreat.retreated && !results.empty() &&
            results.back().outcome == Outcome::Success;
        if (bossVictory)
        {
            const bool first = !m_bossDefeated;
            m_bossDefeated = true;
            AddJournal("★★★ " + FillToken("{이름이} 마침내 용을 쓰러뜨렸다! ★★★", "이름", names));
            if (first)
            {
                AddJournal("  캠프에 전설이 시작된다. 이 이야기는 오래도록 전해질 것이다.");
                m_endingPending = true;   // 엔딩은 처음 쓰러뜨렸을 때 한 번만
                m_bossSlayers = names;
            }
        }
        else if (region.isBoss && !retreat.retreated)
        {
            AddJournal("  용은 아직 쓰러지지 않았다. 더 강해져서 다시 도전하자.");
        }

        // 피로: 모두에게 (지역 피로 + 실패 수 × perFail), 특성에 따라 +/-%
        const int fatigueGain = region.fatigue + counts[2] * rules.fatiguePerFail;
        for (int m : expedition.members)
        {
            const int percent = std::max(0, 100 + GetTraitFatiguePercent(m));
            m_adventurers[m].fatigue = std::min(100.0, m_adventurers[m].fatigue + fatigueGain * percent / 100.0);
        }

        // 부상: 후퇴했다면 쓰러진 사람
        int injured = -1;
        if (retreat.retreated)
        {
            injured = expedition.members[retreat.brokenActor];
            Adventurer& a = m_adventurers[injured];
            a.state = AdventurerState::Injured;
            a.injuredUntil = expedition.returnAt + rules.injuryDurationSec;   // 절대 시각 → 꺼 둬도 낫는다
            // 1분 미만이면 초로 (Debug 45배속에서는 40초 → "0분"으로 찍히던 문제)
            const TimeSec sec = rules.injuryDurationSec;
            const std::string duration = (sec >= 60) ? std::to_string(sec / 60) + "분" : std::to_string(sec) + "초";
            AddJournal("  " + FillToken("{이름이} 쓰러져 부상을 입었다. (회복까지 ", "이름", a.name) + duration + ")");
        }

        // 전리품: 다치지 않은 첫 파티원이 주머니를 들고, 나머지는 쉰다
        ResourceBag loot = RollLoot(results, region, m_data.events, expedition.seed);
        if (expedition.goldBonusPercent > 0)
        {
            loot[Resource::Gold] += loot[Resource::Gold] * expedition.goldBonusPercent / 100;
        }
        int carrier = -1;
        for (int m : expedition.members)
        {
            if (m == injured) continue;
            if (carrier < 0 && !m_adventurers[m].mercenary)   // 용병은 곧 떠나니 주머니를 맡기지 않는다
            {
                carrier = m;
                m_adventurers[m].pendingLoot = loot;
                m_adventurers[m].state = AdventurerState::Returned;
            }
            else
            {
                m_adventurers[m].state = AdventurerState::Resting;
            }
        }
        if (carrier >= 0)
        {
            AddJournal("  전리품 주머니(" + m_adventurers[carrier].name + "): " + loot.Describe());
        }
        else   // 혼자 가서 다쳤다 → 캠프 사람들이 대신 정리
        {
            m_inventory.Add(loot);
            AddJournal("  전리품은 캠프 사람들이 대신 정리했다: " + loot.Describe());
        }
        // 전리품 아이템: 성공한 사건마다 운이 좋으면 하나씩 (주머니를 든 사람의 가방 → 넘치면 창고)
        FindLootItems(expedition, results, carrier);

        // 유물: 희귀 사건에서 드물게. 도감은 전설에 들어 있어 회차가 바뀌어도 남는다
        for (int relic : RollRelics(results, m_data.relics, expedition.seed))
        {
            const RelicDef& def = m_data.relics[relic];
            const int count = ++m_legacy.relicCounts[relic];
            if (count == 1)
            {
                AddJournal("  ★ " + FillToken("유물 발견! {유물을} 손에 넣었다. (도감 등록)", "유물", def.name));
            }
            else
            {
                AddJournal("  ★ " + FillToken("{유물을} 또 찾았다.", "유물", def.name) +
                    " (" + std::to_string(count) + "개째)");
            }
        }
        AddJournal("  피로 +" + std::to_string(fatigueGain));

        // 함께 다녀온 두 사람마다 친밀도 + (다정한 · 수다쟁이 특성이면 더)
        for (size_t a = 0; a < expedition.members.size(); ++a)
        {
            for (size_t b = a + 1; b < expedition.members.size(); ++b)
            {
                const int x = expedition.members[a];
                const int y = expedition.members[b];
                const int gain = m_data.affinityPerExpedition + GetTraitAffinityBonus(x) + GetTraitAffinityBonus(y);
                if (gain > 0) AddAffinity(x, y, gain);
            }
        }

        // 용병: 계약 1회가 끝났다 → 잠깐 더 머물다 떠난다 (그 사이 다시 계약 · 정식 영입 가능)
        for (int m : expedition.members)
        {
            Adventurer& a = m_adventurers[m];
            if (!a.mercenary) continue;
            a.contracted = false;
            a.leaveAt = expedition.returnAt + m_data.mercenary.lingerSec;
            AddJournal("  용병 " + a.name + "의 계약이 끝났다." +   // '의'는 받침과 상관없다
                (IsBonded(m) ? " 함께 지내며 정이 든 것 같다. (정식 영입 가능)" : ""));
        }

        // 우연한 만남: 완주한 원정에서 가끔 누군가 캠프까지 따라온다
        if (!retreat.retreated && !region.isBoss)
        {
            std::mt19937_64 rng(expedition.seed ^ 0x9E3779B97F4A7C15ull);   // 원정마다 정해진 운
            if (std::uniform_int_distribution<int>(1, 100)(rng) <= m_data.recruit.encounterChancePercent)
            {
                Wanderer wanderer{ MakeCandidate(rng(), UsedNames()),
                    expedition.returnAt + m_data.recruit.encounterWaitSec, region.name };
                wanderer.seed = rng();
                wanderer.asked = std::uniform_int_distribution<int>(1, 100)(rng) <= m_data.recruit.encounterAskPercent;

                // 리더(첫 번째)의 성격이 영입 확률을 바꾼다 (다정한 · 수다쟁이 +, 까칠한 -)
                if (!expedition.members.empty())
                {
                    const Adventurer& leader = m_adventurers[expedition.members.front()];
                    wanderer.leaderName = leader.name;
                    for (int t : leader.traits) wanderer.leaderBonus += m_data.traits[t].recruitBonus;
                }
                wanderer.chancePercent = wanderer.asked ? 100
                    : std::clamp(m_data.recruit.encounterInvitePercent + wanderer.leaderBonus, 5, 95);

                const JobDef* job = m_data.FindJob(wanderer.person.job);
                const char* line = wanderer.asked ? "{지역}에서 만난 {이름이} 함께 가고 싶어 한다."
                                                  : "{지역}에서 {이름과} 마주쳤다.";
                AddJournal("  ☆ " + FillToken(FillToken(line, "지역", region.name), "이름", wanderer.person.name) +
                    " (" + (job ? job->name : std::string("?")) + ")");
                m_wanderers.push_back(std::move(wanderer));
            }
        }
    }


    void Camp::FindLootItems(const Expedition& expedition, const std::vector<EventResult>& results, int carrier)
    {
        if (expedition.regionIndex < 0 || expedition.regionIndex >= static_cast<int>(m_data.regionDrops.size())) return;
        const std::vector<LootDrop>& drops = m_data.regionDrops[expedition.regionIndex];
        if (drops.empty()) return;
        int totalWeight = 0;
        for (const LootDrop& d : drops) totalWeight += d.weight;

        // 원정마다 정해진 운 (출발 때 시드 그대로 → 불러와도 같은 결과)
        std::mt19937_64 rng(expedition.seed ^ 0xC2B2AE3D27D4EB4Full);
        std::uniform_int_distribution<int> percent(1, 100);
        const int chance = m_data.lootRules.findChancePercent;
        std::vector<int> found;   // 전리품 번호
        for (const EventResult& r : results)
        {
            if (static_cast<int>(found.size()) >= m_data.lootRules.maxPerExpedition) break;
            int roll = 0;
            if (r.outcome == Outcome::Success) roll = chance;
            else if (r.outcome == Outcome::Partial) roll = chance / 2;
            if (roll <= 0 || percent(rng) > roll) continue;
            int pick = std::uniform_int_distribution<int>(1, totalWeight)(rng);
            for (const LootDrop& d : drops)
            {
                pick -= d.weight;
                if (pick <= 0) { found.push_back(d.item); break; }
            }
        }
        if (found.empty()) return;

        // 넣기: 든 사람 가방 (같은 종류 → 빈 칸) → 창고 → 그래도 없으면 두고 온다
        std::vector<std::string> names;
        int lost = 0;
        for (int loot : found)
        {
            const int item = kLootItemBase + loot;
            bool placed = false;
            if (carrier >= 0)
            {
                std::array<ItemStack, kBagSlotCount>& bag = m_adventurers[carrier].bag;
                for (ItemStack& s : bag)
                {
                    if (!s.IsEmpty() && s.item == item && s.count < kMaxStack) { ++s.count; placed = true; break; }
                }
                if (!placed)
                {
                    for (ItemStack& s : bag)
                    {
                        if (s.IsEmpty()) { s = ItemStack{ item, 1 }; placed = true; break; }
                    }
                }
            }
            if (!placed)
            {
                if (const int slot = FindStorageSlotFor(item); slot >= 0)
                {
                    ItemStack& s = m_storage[slot];
                    if (s.IsEmpty()) s = ItemStack{ item, 0 };
                    ++s.count;
                    placed = true;
                }
            }
            if (placed) names.push_back(m_data.lootItems[loot].name);
            else ++lost;
        }
        m_dirty = true;

        if (!names.empty())
        {
            std::string list;
            for (size_t i = 0; i < names.size(); ++i) list += (i ? ", " : "") + names[i];
            const std::string who = carrier >= 0 ? m_adventurers[carrier].name : std::string("파티");
            AddJournal("  " + FillToken("{이름이} 주워 왔다: ", "이름", who) + list);
        }
        if (lost > 0) AddJournal("  가방과 창고가 가득 차서 " + std::to_string(lost) + "개는 두고 왔다.");
    }

    bool Camp::Collect(int adventurerIndex)
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Returned) return false;

        // 모험가 주머니를 열어 캠프 인벤토리에 더한다
        m_inventory.Add(adventurer.pendingLoot);
        AddJournal(FillToken("{이름은} 전리품을 정리했다. (", "이름", adventurer.name) +
            adventurer.pendingLoot.Describe(true) + ")");
        AddJournal("  보유: " + m_inventory.Describe());
        adventurer.pendingLoot.Clear();

        adventurer.state = AdventurerState::Resting;
        return true;
    }

    void Camp::AddStarter()
    {
        // 시작 직업 (jobs.json에 "starter"가 있는 직업) 중 하나를 무작위로 → 회차마다 시작이 달라진다
        std::vector<int> starters;
        for (int job = 0; job < static_cast<int>(m_data.jobs.size()); ++job)
        {
            if (!m_data.jobs[job].starterName.empty()) starters.push_back(job);
        }
        if (starters.empty()) return;   // DataLoader가 막지만 혹시 몰라

        std::mt19937_64 rng(MakeSeed());
        const int job = starters[std::uniform_int_distribution<size_t>(0, starters.size() - 1)(rng)];
        const JobDef& def = m_data.jobs[job];

        Adventurer adventurer;
        adventurer.name = def.starterName;
        adventurer.job = job;
        adventurer.stats = def.baseStats;
        adventurer.traits = RollTraits(rng());   // 회차마다 성격이 새로 정해진다
        m_adventurers.push_back(adventurer);
        AddJournal(FillToken("{이름이} 모닥불을 피웠다. 여기서부터 시작이다.", "이름", adventurer.name));
    }

    std::vector<std::string> Camp::UsedNames() const
    {
        std::vector<std::string> used;
        for (const Adventurer& a : m_adventurers) used.push_back(a.name);
        for (const Adventurer& c : m_candidates) used.push_back(c.name);
        for (const Wanderer& w : m_wanderers) used.push_back(w.person.name);
        return used;
    }

    // ========= 특성 =========
    bool Camp::HasTrait(int adventurerIndex, int traitIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        const std::vector<int>& traits = m_adventurers[adventurerIndex].traits;
        return std::find(traits.begin(), traits.end(), traitIndex) != traits.end();
    }

    std::vector<int> Camp::RollTraits(std::uint64_t seed) const
    {
        std::vector<int> result;
        const int traitCount = static_cast<int>(m_data.traits.size());
        if (traitCount == 0) return result;

        std::mt19937_64 rng(seed);
        // 개수: 1 ~ maxTraits (고르게)
        const int want = std::uniform_int_distribution<int>(1, std::max(1, m_data.maxTraits))(rng);

        // 후보를 섞어서 앞에서부터 고르되, 이미 고른 것과 충돌하면 건너뛴다
        std::vector<int> pool(traitCount);
        for (int i = 0; i < traitCount; ++i) pool[i] = i;
        std::shuffle(pool.begin(), pool.end(), rng);

        auto conflicts = [&](int x, int y)   // 한쪽만 적어 둬도 충돌로 본다
            {
                const auto& cx = m_data.traits[x].conflicts;
                const auto& cy = m_data.traits[y].conflicts;
                return std::find(cx.begin(), cx.end(), m_data.traits[y].id) != cx.end() ||
                    std::find(cy.begin(), cy.end(), m_data.traits[x].id) != cy.end();
            };
        for (int candidate : pool)
        {
            if (static_cast<int>(result.size()) >= want) break;
            const bool clash = std::any_of(result.begin(), result.end(), [&](int chosen) { return conflicts(candidate, chosen); });
            if (!clash) result.push_back(candidate);
        }
        std::sort(result.begin(), result.end());   // 데이터 순서로 (보기 좋게)
        return result;
    }

    // ========= 모집 =========
    Adventurer Camp::MakeCandidate(std::uint64_t seed, const std::vector<std::string>& usedNames) const
    {
        std::mt19937_64 rng(seed);
        const RecruitRules& rules = m_data.recruit;
        Adventurer candidate;

        // 이름: 아직 아무도 안 쓰는 이름 중에서 (다 쓰였으면 아무거나). 시작 직업의 이름들(브람 · 다인 …)도 섞여 있다
        std::vector<std::string> all = rules.names;
        for (const JobDef& job : m_data.jobs)
        {
            if (!job.starterName.empty()) all.push_back(job.starterName);
        }
        std::vector<std::string> free;
        for (const std::string& name : all)
        {
            if (std::find(usedNames.begin(), usedNames.end(), name) == usedNames.end()) free.push_back(name);
        }
        const std::vector<std::string>& pool = free.empty() ? all : free;
        candidate.name = pool[std::uniform_int_distribution<size_t>(0, pool.size() - 1)(rng)];

        // 직업: 모집 가능한 직업 중 하나, 능력치는 기본값 ± statVariance (1 아래로는 안 내려감)
        std::vector<int> jobs;
        for (int j = 0; j < static_cast<int>(m_data.jobs.size()); ++j)
        {
            if (m_data.jobs[j].recruitable) jobs.push_back(j);
        }
        if (jobs.empty()) jobs.push_back(0);   // 다 막혀 있으면 첫 직업
        candidate.job = jobs[std::uniform_int_distribution<size_t>(0, jobs.size() - 1)(rng)];
        candidate.stats = m_data.jobs[candidate.job].baseStats;
        std::uniform_int_distribution<int> wobble(-rules.statVariance, rules.statVariance);
        candidate.stats.might = std::max(1, candidate.stats.might + wobble(rng));
        candidate.stats.cunning = std::max(1, candidate.stats.cunning + wobble(rng));
        candidate.stats.intellect = std::max(1, candidate.stats.intellect + wobble(rng));
        candidate.stats.vitality = std::max(1, candidate.stats.vitality + wobble(rng));

        candidate.traits = RollTraits(rng());
        return candidate;
    }

    void Camp::RefreshCandidates(TimeSec now)
    {
        m_candidates.clear();
        std::vector<std::string> used = UsedNames();
        for (int i = 0; i < m_data.recruit.candidateCount; ++i)
        {
            Adventurer candidate = MakeCandidate(MakeSeed(), used);
            used.push_back(candidate.name);   // 후보끼리도 이름이 겹치지 않게
            m_candidates.push_back(std::move(candidate));
        }
        m_candidatesRefreshAt = now + m_data.recruit.refreshSec;
        m_dirty = true;
    }

    int Camp::GetAdventurerCapacity() const
    {
        if (m_data.campStages.empty()) return GetAdventurerCount();
        // 캠프 단계 한도 + 숙소 같은 건물 효과. 다 합쳐도 kMaxAdventurers까지
        const int capacity = m_data.campStages[m_stage].maxAdventurers + GetFacilityBonus(FacilityEffect::AdventurerSlots);
        return std::clamp(capacity, 1, kMaxAdventurers);
    }

    int Camp::GetMemberCount() const
    {
        return static_cast<int>(std::count_if(m_adventurers.begin(), m_adventurers.end(),
            [](const Adventurer& a) { return !a.mercenary; }));
    }

    int Camp::GetHireCost() const
    {
        const int extra = std::max(0, GetMemberCount() - 1);   // 시작한 한 명보다 많은 만큼 비싸진다
        return m_data.recruit.hireGold + m_data.recruit.hireGoldPerExtra * extra;
    }

    std::string Camp::DescribePerson(const Adventurer& a) const
    {
        const JobDef* job = m_data.FindJob(a.job);
        std::string text = job ? job->name : std::string("?");
        for (size_t i = 0; i < a.traits.size(); ++i)
        {
            text += (i == 0 ? " · " : ", ") + m_data.traits[a.traits[i]].name;
        }
        return text;   // "전사 · 용감한, 책벌레"
    }

    void Camp::AddMember(Adventurer adventurer)
    {
        adventurer.state = AdventurerState::Resting;
        adventurer.mercenary = false;
        adventurer.contracted = false;
        adventurer.leaveAt = 0;
        m_adventurers.push_back(adventurer);
        GrowAffinity();   // 새 사람은 모두와 낯선 사이
        AddJournal(FillToken("{이름이} 캠프에 합류했다! (", "이름", adventurer.name) + DescribePerson(adventurer) + ")");
    }

    bool Camp::CanHire(int candidateIndex) const
    {
        if (candidateIndex < 0 || candidateIndex >= static_cast<int>(m_candidates.size())) return false;
        if (!HasRoom()) return false;
        return m_inventory[Resource::Gold] >= GetHireCost();
    }

    bool Camp::Hire(int candidateIndex)
    {
        if (!CanHire(candidateIndex)) return false;
        m_inventory[Resource::Gold] -= GetHireCost();   // 비용은 늘기 "전" 인원으로
        Adventurer adventurer = m_candidates[candidateIndex];
        m_candidates.erase(m_candidates.begin() + candidateIndex);
        AddMember(std::move(adventurer));
        return true;
    }

    bool Camp::CanAcceptWanderer(int wandererIndex) const
    {
        return wandererIndex >= 0 && wandererIndex < static_cast<int>(m_wanderers.size()) && HasRoom();
    }

    InviteResult Camp::AcceptWanderer(int wandererIndex)
    {
        if (!CanAcceptWanderer(wandererIndex)) return InviteResult::Failed;
        const Wanderer w = m_wanderers[wandererIndex];
        m_wanderers.erase(m_wanderers.begin() + wandererIndex);

        std::mt19937_64 rng(w.seed);   // 만날 때 정해진 운 (다시 불러와도 같은 결과)
        const bool joined = w.asked || std::uniform_int_distribution<int>(1, 100)(rng) <= w.chancePercent;
        if (!joined)
        {
            AddJournal(FillToken("{이름이} 고개를 젓고 제 갈 길을 갔다.", "이름", w.person.name));
            return InviteResult::Refused;
        }
        AddMember(w.person);
        return InviteResult::Joined;
    }

    bool Camp::DismissWanderer(int wandererIndex)
    {
        if (wandererIndex < 0 || wandererIndex >= static_cast<int>(m_wanderers.size())) return false;
        AddJournal(FillToken("{이름과} 인사를 나누고 헤어졌다.", "이름", m_wanderers[wandererIndex].person.name));
        m_wanderers.erase(m_wanderers.begin() + wandererIndex);
        return true;
    }

    // ========= 용병 =========
    int Camp::GetMercenaryFee() const
    {
        return m_data.mercenary.feeGold + m_data.mercenary.feePerStage * m_stage;
    }

    void Camp::ScheduleNextMercenary(TimeSec now)
    {
        std::mt19937_64 rng(MakeSeed());
        m_nextMercenaryAt = now + std::uniform_int_distribution<TimeSec>(
            m_data.mercenary.intervalMinSec, m_data.mercenary.intervalMaxSec)(rng);
        m_dirty = true;
    }

    void Camp::SpawnMercenary(TimeSec now)
    {
        const int atCamp = GetAdventurerCount() - GetMemberCount();
        if (atCamp >= m_data.mercenary.maxAtCamp) return;   // 이미 와 있다

        Adventurer mercenary = MakeCandidate(MakeSeed(), UsedNames());
        const int bonus = m_data.mercenary.statBonus;     // 떠돌이 실력자
        mercenary.stats += Stats{ bonus, bonus, bonus, bonus };
        mercenary.mercenary = true;
        mercenary.leaveAt = now + m_data.mercenary.staySec;
        m_adventurers.push_back(mercenary);
        GrowAffinity();
        AddJournal(FillToken("용병 {이름이} 모닥불 곁에 자리를 잡았다. (", "이름", mercenary.name) +
            DescribePerson(mercenary) + " · 계약금 금화 " + std::to_string(GetMercenaryFee()) + ")");
    }

    bool Camp::CanContract(int adventurerIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        const Adventurer& a = m_adventurers[adventurerIndex];
        return a.mercenary && !a.contracted && a.state == AdventurerState::Resting &&
            m_inventory[Resource::Gold] >= GetMercenaryFee();
    }

    bool Camp::Contract(int adventurerIndex)
    {
        if (!CanContract(adventurerIndex)) return false;
        m_inventory[Resource::Gold] -= GetMercenaryFee();
        Adventurer& a = m_adventurers[adventurerIndex];
        a.contracted = true;   // 다음 원정까지 떠나지 않고 기다린다
        AddJournal(FillToken("용병 {이름과} 원정 1회 계약을 맺었다. (금화 ", "이름", a.name) +
            std::to_string(GetMercenaryFee()) + ")");
        return true;
    }

    bool Camp::IsBonded(int adventurerIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        for (int other = 0; other < GetAdventurerCount(); ++other)
        {
            if (other == adventurerIndex || m_adventurers[other].mercenary) continue;
            if (GetRelationLevel(adventurerIndex, other) >= m_data.mercenary.bondLevel) return true;
        }
        return false;
    }

    bool Camp::CanEnlist(int adventurerIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        const Adventurer& a = m_adventurers[adventurerIndex];
        return a.mercenary && a.state != AdventurerState::OnExpedition && IsBonded(adventurerIndex) &&
            HasRoom() && m_inventory[Resource::Gold] >= GetHireCost();
    }

    bool Camp::Enlist(int adventurerIndex)
    {
        if (!CanEnlist(adventurerIndex)) return false;
        m_inventory[Resource::Gold] -= GetHireCost();
        Adventurer& a = m_adventurers[adventurerIndex];
        a.mercenary = false;   // 이제 정식 동료 (가방 · 장비 · 인원 한도에 들어간다)
        a.contracted = false;
        a.leaveAt = 0;
        AddJournal(FillToken("용병이던 {이름이} 정식 동료가 되었다!", "이름", a.name));
        return true;
    }

    void Camp::CheckDepartures(TimeSec now)
    {
        // 용병: 계약 중이 아니고, 캠프에 있고(쉼 · 부상), 시간이 다 됐으면 떠난다. 뒤에서부터 (번호가 당겨지니까)
        for (int i = GetAdventurerCount() - 1; i >= 0; --i)
        {
            const Adventurer& a = m_adventurers[i];
            const bool atCamp = a.state == AdventurerState::Resting || a.state == AdventurerState::Injured;
            if (!a.mercenary || a.contracted || !atCamp || now < a.leaveAt) continue;
            AddJournal(FillToken("용병 {이름이} 짐을 챙겨 캠프를 떠났다.", "이름", a.name));
            RemoveAdventurer(i);
            m_recruitNews = true;
        }
        // 따라온 사람: 기다리다 지쳐 떠난다
        for (size_t w = m_wanderers.size(); w-- > 0;)
        {
            if (now < m_wanderers[w].leaveAt) continue;
            AddJournal(FillToken("기다리던 {이름이} 다시 길을 떠났다.", "이름", m_wanderers[w].person.name));
            m_wanderers.erase(m_wanderers.begin() + static_cast<std::ptrdiff_t>(w));
        }
    }

    namespace
    {
        // 창고에 count개를 넣는다 (같은 종류의 덜 찬 칸 → 빈 칸 순). 다 못 넣으면 false (storage는 그만큼 바뀐 채)
        bool PutIntoStorage(std::vector<ItemStack>& storage, int item, int count)
        {
            for (ItemStack& stack : storage)
            {
                if (count <= 0) break;
                if (stack.IsEmpty() || stack.item != item || stack.count >= kMaxStack) continue;
                const int moved = std::min(count, kMaxStack - stack.count);
                stack.count += moved;
                count -= moved;
            }
            for (ItemStack& stack : storage)
            {
                if (count <= 0) break;
                if (!stack.IsEmpty()) continue;
                const int moved = std::min(count, kMaxStack);
                stack = ItemStack{ item, moved };
                count -= moved;
            }
            return count <= 0;
        }

        // 그 사람의 장비 · 가방을 다 넣은 창고 (다 안 들어가면 false)
        bool StorageWithBelongings(std::vector<ItemStack> storage, const Adventurer& a, std::vector<ItemStack>& out)
        {
            for (int item : a.equipment)
            {
                if (item >= 0 && !PutIntoStorage(storage, item, 1)) return false;
            }
            for (const ItemStack& stack : a.bag)
            {
                if (!stack.IsEmpty() && !PutIntoStorage(storage, stack.item, stack.count)) return false;
            }
            out = std::move(storage);
            return true;
        }
    }

    FarewellBlock Camp::GetFarewellBlock(int adventurerIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return FarewellBlock::Away;
        const Adventurer& a = m_adventurers[adventurerIndex];
        if (a.state == AdventurerState::OnExpedition) return FarewellBlock::Away;
        if (a.state == AdventurerState::Returned) return FarewellBlock::UnsortedLoot;   // 전리품부터 정리
        if (a.mercenary) return a.contracted ? FarewellBlock::Contracted : FarewellBlock::None;
        if (GetMemberCount() <= 1) return FarewellBlock::LastMember;                   // 캠프를 비울 순 없다
        std::vector<ItemStack> unused;
        if (!StorageWithBelongings(m_storage, a, unused)) return FarewellBlock::StorageFull;
        return FarewellBlock::None;
    }

    bool Camp::Farewell(int adventurerIndex)
    {
        if (GetFarewellBlock(adventurerIndex) != FarewellBlock::None) return false;
        const Adventurer& a = m_adventurers[adventurerIndex];
        if (a.mercenary)
        {
            AddJournal(FillToken("용병 {이름과} 작별했다. 다시 길에서 만날지도 모른다.", "이름", a.name));
        }
        else
        {
            bool hadItems = false;
            for (int item : a.equipment) hadItems = hadItems || item >= 0;
            for (const ItemStack& stack : a.bag) hadItems = hadItems || !stack.IsEmpty();
            std::vector<ItemStack> storage;
            StorageWithBelongings(m_storage, a, storage);   // GetFarewellBlock에서 들어가는 걸 확인했다
            m_storage = std::move(storage);
            AddJournal(FillToken("{이름이} 캠프를 떠났다. 그동안 고마웠어!", "이름", a.name) +
                (hadItems ? " (짐은 창고에 두고 갔다)" : ""));
        }
        RemoveAdventurer(adventurerIndex);
        return true;
    }

    void Camp::RemoveAdventurer(int index)
    {
        if (!IsValidAdventurer(index)) return;
        const int n = GetAdventurerCount();

        // 관계 표: index 행 · 열을 빼고 (n-1)×(n-1)로
        std::vector<int> shrunk(static_cast<size_t>(n - 1) * (n - 1), 0);
        for (int a = 0, na = 0; a < n; ++a)
        {
            if (a == index) continue;
            for (int b = 0, nb = 0; b < n; ++b)
            {
                if (b == index) continue;
                shrunk[na * (n - 1) + nb] = m_affinity[a * n + b];
                ++nb;
            }
            ++na;
        }
        m_affinity = std::move(shrunk);

        // 진행 중인 원정의 파티원 번호 당기기 (떠나는 사람은 캠프에 있으니 원정엔 없다)
        for (Expedition& e : m_expeditions)
        {
            for (int& m : e.members)
            {
                if (m > index) --m;
            }
        }

        m_adventurers.erase(m_adventurers.begin() + index);
        m_departures.push_back(index);
        m_dirty = true;
    }

    std::vector<int> Camp::ConsumeDepartures()
    {
        std::vector<int> out;
        out.swap(m_departures);
        return out;
    }

    int Camp::GetRerollCost() const
    {
        // 누를 때마다 1.5배 (새 얼굴이 제때 오면 처음 값으로)
        double cost = static_cast<double>(m_data.recruit.rerollGold);
        for (int i = 0; i < m_rerollCount; ++i) cost *= 1.5;
        return static_cast<int>(std::lround(std::min(cost, 1.0e9)));
    }

    bool Camp::CanRerollCandidates() const
    {
        return m_inventory[Resource::Gold] >= GetRerollCost();
    }

    bool Camp::RerollCandidates(TimeSec now)
    {
        if (!CanRerollCandidates()) return false;
        m_inventory[Resource::Gold] -= GetRerollCost();
        const TimeSec refreshAt = m_candidatesRefreshAt;   // 다시 찾아도 다음 새 얼굴 시각은 그대로
        RefreshCandidates(now);
        m_candidatesRefreshAt = refreshAt;
        ++m_rerollCount;
        return true;
    }

    int Camp::GetTraitFatiguePercent(int adventurerIndex) const
    {
        int sum = 0;
        for (int t : m_adventurers[adventurerIndex].traits) sum += m_data.traits[t].fatiguePercent;
        return sum;
    }

    int Camp::GetTraitAffinityBonus(int adventurerIndex) const
    {
        int sum = 0;
        for (int t : m_adventurers[adventurerIndex].traits) sum += m_data.traits[t].affinityBonus;
        return sum;
    }

    // ========= 건물 관리 =========
    bool Camp::IsBuilt(int facilityIndex) const
    {
        return IsValidFacility(facilityIndex) && m_built[facilityIndex];
    }
    bool Camp::CanBuild(int facilityIndex) const
    {

        return IsFacilityUnlocked(facilityIndex) && !IsBuilt(facilityIndex) &&
            m_inventory.Covers(m_data.facilities[facilityIndex].cost);
    }
    bool Camp::Build(int facilityIndex)
    {
        if (!CanBuild(facilityIndex)) return false;

        const FacilityDef& def = m_data.facilities[facilityIndex];
        m_inventory.Subtract(def.cost);
        m_built[facilityIndex] = true;

        AddJournal(FillToken("캠프에 {시설을} 지었다!", "시설", def.name));
        AddJournal("  사용: " + def.cost.Describe() + " / 효과: " + def.description);
        FitStorageSize();
        return true;
    }

    int Camp::GetFacilityLevel(int facilityIndex) const
    {
        return IsBuilt(facilityIndex) ? 1 + m_upgrades[facilityIndex] : 0;
    }

    int Camp::GetFacilityMaxLevel(int facilityIndex) const
    {
        return IsValidFacility(facilityIndex) ? 1 + static_cast<int>(m_data.facilities[facilityIndex].upgrades.size()) : 0;
    }

    int Camp::GetFacilityValue(int facilityIndex) const
    {
        if (!IsValidFacility(facilityIndex)) return 0;
        const FacilityDef& def = m_data.facilities[facilityIndex];
        const int upgrades = m_upgrades[facilityIndex];
        return upgrades > 0 ? def.upgrades[upgrades - 1].value : def.value;
    }

    const std::string& Camp::GetFacilityLevelText(int facilityIndex, int level) const
    {
        const FacilityDef& def = m_data.facilities[facilityIndex];
        if (level >= 2 && level - 2 < static_cast<int>(def.upgrades.size()) && !def.upgrades[level - 2].description.empty())
        {
            return def.upgrades[level - 2].description;
        }
        return def.description;
    }

    const FacilityLevelDef* Camp::GetNextFacilityLevel(int facilityIndex) const
    {
        if (!IsBuilt(facilityIndex)) return nullptr;
        const FacilityDef& def = m_data.facilities[facilityIndex];
        const int upgrades = m_upgrades[facilityIndex];
        return upgrades < static_cast<int>(def.upgrades.size()) ? &def.upgrades[upgrades] : nullptr;
    }

    bool Camp::CanUpgradeFacility(int facilityIndex) const
    {
        const FacilityLevelDef* next = GetNextFacilityLevel(facilityIndex);
        return next && m_stage >= next->requiredStage && m_inventory.Covers(next->cost);
    }

    bool Camp::UpgradeFacility(int facilityIndex)
    {
        if (!CanUpgradeFacility(facilityIndex)) return false;
        const FacilityLevelDef& next = *GetNextFacilityLevel(facilityIndex);
        m_inventory.Subtract(next.cost);
        m_upgrades[facilityIndex] += 1;

        const FacilityDef& def = m_data.facilities[facilityIndex];
        const int level = GetFacilityLevel(facilityIndex);
        AddJournal(FillToken("{시설을} " + std::to_string(level) + "단계로 올렸다!", "시설", def.name));
        AddJournal("  사용: " + next.cost.Describe() + " / 효과: " + GetFacilityLevelText(facilityIndex, level));
        FitStorageSize();   // 창고 확장 단계면 칸이 늘어난다
        return true;
    }

    // 창고 쪽 수 (FitStorageSize가 칸 수를 쪽 단위로 맞춰 둔다)
    int Camp::GetStoragePageCount() const
    {
        return std::max(1, static_cast<int>(m_storage.size()) / kStorageSlotCount);
    }

    // 칸을 시설 단계에 맞게 늘린다: 기본 한 쪽 + 지은 시설들이 지금 단계에서 더해 주는 쪽
    // 줄이지는 않는다 (저장에서 더 많이 읽어 왔으면 든 것을 잃지 않게 그대로)
    void Camp::FitStorageSize()
    {
        int pages = 1;
        for (int i = 0; i < static_cast<int>(m_data.facilities.size()); ++i)
        {
            if (!IsBuilt(i)) continue;
            const FacilityDef& def = m_data.facilities[i];
            const int upgrades = m_upgrades[i];
            pages += upgrades > 0 ? def.upgrades[upgrades - 1].storagePages : def.storagePages;
        }
        const size_t want = static_cast<size_t>(pages) * kStorageSlotCount;
        if (m_storage.size() < want) m_storage.resize(want);
        else if (m_storage.size() % kStorageSlotCount != 0)   // 쪽 단위로 맞춘다
            m_storage.resize((m_storage.size() / kStorageSlotCount + 1) * kStorageSlotCount);
    }
    int Camp::GetFacilityBonus(FacilityEffect effect) const
    {
        int total = 0;
        for (int i = 0; i < static_cast<int>(m_data.facilities.size()); ++i)
        {
            if (IsBuilt(i) && m_data.facilities[i].effect == effect)
            {
                total += GetFacilityValue(i);   // 업그레이드한 단계의 값
            }
        }
        // 전설 특전도 같은 효과로 더해진다 (건설 탭의 "현재 효과"에도 함께 보인다)
        for (int i = 0; i < static_cast<int>(m_data.perks.size()); ++i)
        {
            const LegacyPerkDef& perk = m_data.perks[i];
            if (!perk.startGold && perk.effect == effect) total += perk.valuePerLevel * m_legacy.perkLevels[i];
        }
        return total;
    }

    // 캠프 자체 업그레이드 관리
    bool Camp::IsFacilityUnlocked(int facilityIndex) const
    {
        return IsValidFacility(facilityIndex) && m_data.facilities[facilityIndex].requiredStage <= m_stage;
    }
    bool Camp::CanUpgradeCamp() const
    {
        const int next = m_stage + 1;
        if (next >= static_cast<int>(m_data.campStages.size())) return false;   // 이미 최고 단계
        return m_inventory.Covers(m_data.campStages[next].upgradeCost);
    }
    bool Camp::UpgradeCamp()
    {
        if (!CanUpgradeCamp()) return false;

        const CampStageDef& next = m_data.campStages[m_stage + 1];
        const std::vector<bool> before = UnlockSnapshot();
        ++m_stage;

        AddJournal("캠프가 성장했다! 이제 [" + next.name + "] — " + next.description);
        AddJournal("  사용: " + next.upgradeCost.Describe());
        AnnounceNewUnlocks(before);
        return true;
    }

    // ========= 원정 관리 =========
    TimeSec Camp::GetExpeditionDuration(int regionIndex) const
    {
        const TimeSec base = m_data.regions[regionIndex].durationSec;
        const int reduction = std::min(GetFacilityBonus(FacilityEffect::DurationReductionPercent), 90);   // 최대 90%
        return std::max<TimeSec>(1, base * (100 - reduction) / 100);
    }
    const Expedition* Camp::GetExpeditionFor(int adventurerIndex) const
    {
        for (const Expedition& e : m_expeditions)
        {
            if (std::find(e.members.begin(), e.members.end(), adventurerIndex) != e.members.end()) return &e;
        }
        return nullptr;
    }

    int Camp::GetMaxExpeditions() const
    {
        return std::clamp(1 + GetFacilityBonus(FacilityEffect::ExpeditionSlots), 1, kMaxExpeditionSlots);
    }

    // ========= 피로 · 부상 =========
    int Camp::GetFatiguePenalty(int adventurerIndex) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return 0;
        int penalty = 0;
        for (const auto& [from, statPenalty] : m_data.rules.fatiguePenalties)
        {
            if (m_adventurers[adventurerIndex].fatigue >= from) penalty = std::max(penalty, statPenalty);
        }
        return penalty;
    }

    void Camp::RecoverOverTime(TimeSec now, TimeSec elapsed)
    {
        const double recovered = static_cast<double>(elapsed) / m_data.rules.fatigueRecoverSecPerPoint;
        for (Adventurer& a : m_adventurers)
        {
            if (a.state == AdventurerState::Resting)   // 모닥불 옆에서 쉬는 동안 피로가 풀린다
            {
                a.fatigue = std::max(0.0, a.fatigue - recovered);
            }
            else if (a.state == AdventurerState::Injured && now >= a.injuredUntil)
            {
                a.state = AdventurerState::Resting;
                AddJournal(FillToken("{이름이} 부상에서 회복했다.", "이름", a.name));
            }
        }
    }

    // ========= 장비 관리 =========
    Stats Camp::GetEffectiveStats(int adventurerIndex) const
    {
        const Adventurer& adventurer = m_adventurers[adventurerIndex];
        Stats total = adventurer.stats;
        for (int index : adventurer.equipment)
        {
            if (IsValidEquipment(index))
            {
                total += m_data.equipment[index].bonus;   // operator+= 덕분에 한 줄
            }
        }
        for (int t : adventurer.traits)
        {
            total += m_data.traits[t].bonus;   // 특성 (음수일 수도 있다)
        }
        return WithPenalty(total, 0);   // 0 아래로는 안 내려가게만
    }
    int Camp::GetEquipmentStock(int equipmentIndex) const
    {
        int total = 0;
        for (const ItemStack& stack : m_storage)
        {
            if (stack.item == equipmentIndex && !stack.IsEmpty()) total += stack.count;
        }
        return total;
    }

    bool Camp::HasCraftItems(int equipmentIndex) const
    {
        if (!IsValidEquipment(equipmentIndex)) return false;
        for (const auto& [loot, count] : m_data.equipment[equipmentIndex].itemCost)
        {
            if (GetEquipmentStock(kLootItemBase + loot) < count) return false;   // 창고에 있는 것만
        }
        return true;
    }

    bool Camp::CanCraft(int equipmentIndex) const
    {
        return IsValidEquipment(equipmentIndex)
            && m_inventory.Covers(m_data.equipment[equipmentIndex].cost)
            && HasCraftItems(equipmentIndex)
            && FindStorageSlotFor(equipmentIndex) >= 0;   // 창고가 꽉 차면 못 만든다
    }
    bool Camp::Craft(int equipmentIndex)
    {
        if (!CanCraft(equipmentIndex)) return false;

        const EquipmentDef& def = m_data.equipment[equipmentIndex];
        m_inventory.Subtract(def.cost);
        std::string used = def.cost.Describe();
        for (const auto& [loot, count] : def.itemCost)   // 전리품 재료: 덜 찬 칸부터 꺼낸다
        {
            RemoveFromStorage(kLootItemBase + loot, count);
            used += ", " + m_data.lootItems[loot].name + " " + std::to_string(count);
        }
        ItemStack& slot = m_storage[FindStorageSlotFor(equipmentIndex)];
        slot.item = equipmentIndex;
        ++slot.count;
        m_dirty = true;

        AddJournal(FillToken("캠프에서 {장비를} 만들었다.", "장비", def.name));
        AddJournal("  사용: " + used);
        return true;
    }

    void Camp::RemoveFromStorage(int item, int count)
    {
        while (count > 0)
        {
            int pick = -1;   // 가장 적게 든 칸부터 (칸을 빨리 비운다)
            for (int i = 0; i < static_cast<int>(m_storage.size()); ++i)
            {
                const ItemStack& s = m_storage[i];
                if (s.IsEmpty() || s.item != item) continue;
                if (pick < 0 || s.count < m_storage[pick].count) pick = i;
            }
            if (pick < 0) return;
            const int n = std::min(count, m_storage[pick].count);
            m_storage[pick].count -= n;
            if (m_storage[pick].count <= 0) m_storage[pick] = ItemStack{};
            count -= n;
        }
    }

    bool Camp::SellItem(const SlotRef& from, int count)
    {
        if (from.area == SlotArea::Equip) return false;
        if (from.area == SlotArea::Bag)
        {
            if (!IsValidAdventurer(from.owner) || m_adventurers[from.owner].state == AdventurerState::OnExpedition) return false;
        }
        ItemStack stack = GetSlot(from);   // 장비 · 전리품 모두 (장착 칸에 낀 것은 위에서 막았다)
        if (stack.IsEmpty() || !(m_data.IsLootItem(stack.item) || m_data.IsEquipmentItem(stack.item))) return false;
        const int n = (count <= 0) ? stack.count : std::min(count, stack.count);
        const std::string name = m_data.IsLootItem(stack.item) ? m_data.GetLootItem(stack.item).name
                                                                : m_data.equipment[stack.item].name;
        const int gold = m_data.ItemPrice(stack.item) * n;
        m_inventory[Resource::Gold] += gold;
        stack.count -= n;
        SetSlot(from, stack.count > 0 ? stack : ItemStack{});
        m_dirty = true;
        AddJournal(FillToken("{아이템을} ", "아이템", name) + std::to_string(n) + "개 팔았다. (금화 +" +
            std::to_string(gold) + ")");
        return true;
    }

    bool Camp::Equip(int adventurerIndex, int equipmentIndex)
    {
        if (!IsValidAdventurer(adventurerIndex) || !IsValidEquipment(equipmentIndex)) return false;

        // 그 장비가 있는 창고 칸 (가장 적게 든 칸부터 → 한 개짜리면 바로 맞바꿀 수 있다)
        int from = -1;
        for (int i = 0; i < static_cast<int>(m_storage.size()); ++i)
        {
            const ItemStack& stack = m_storage[i];
            if (stack.item != equipmentIndex || stack.IsEmpty()) continue;
            if (from < 0 || stack.count < m_storage[from].count) from = i;
        }
        if (from < 0) return false;

        const int slot = static_cast<int>(m_data.equipment[equipmentIndex].slot);
        const SlotRef equipRef = SlotRef::Equip(adventurerIndex, slot);
        // 끼고 있던 것이 있고 맞바꿀 수 없으면(창고 칸에 여러 개) 먼저 벗어서 창고로
        if (!GetSlot(equipRef).IsEmpty() && m_storage[from].count > 1)
        {
            if (!Unequip(adventurerIndex, slot)) return false;
        }
        return MoveItem(SlotRef::Storage(from), equipRef, 1);
    }
    bool Camp::Unequip(int adventurerIndex, int slotIndex)
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        if (slotIndex < 0 || slotIndex >= kEquipSlotCount) return false;

        const int item = m_adventurers[adventurerIndex].equipment[slotIndex];
        if (item < 0) return false;   // 이미 비어 있음
        const int to = FindStorageSlotFor(item);
        if (to < 0) return false;     // 창고가 꽉 참
        return MoveItem(SlotRef::Equip(adventurerIndex, slotIndex), SlotRef::Storage(to));
    }

    // ========= 아이템 칸 =========

    bool Camp::IsValidSlot(const SlotRef& ref) const
    {
        switch (ref.area)
        {
        case SlotArea::Storage: return ref.index >= 0 && ref.index < static_cast<int>(m_storage.size());
        case SlotArea::Bag:     return IsValidAdventurer(ref.owner) && ref.index >= 0 && ref.index < kBagSlotCount;
        case SlotArea::Equip:   return IsValidAdventurer(ref.owner) && ref.index >= 0 && ref.index < kEquipSlotCount;
        }
        return false;
    }

    bool Camp::IsSlotLocked(const SlotRef& ref) const
    {
        if (ref.area == SlotArea::Storage) return false;
        const Adventurer& a = m_adventurers[ref.owner];
        // 원정 중엔 가방 · 장비를 못 만진다. 용병은 자기 짐만 들고 다닌다 (떠날 때 캠프 물건을 가져가지 않게)
        return a.state == AdventurerState::OnExpedition || a.mercenary;
    }

    ItemStack Camp::GetSlot(const SlotRef& ref) const
    {
        if (!IsValidSlot(ref)) return {};
        switch (ref.area)
        {
        case SlotArea::Storage: return m_storage[ref.index];
        case SlotArea::Bag:     return m_adventurers[ref.owner].bag[ref.index];
        case SlotArea::Equip:
        {
            const int item = m_adventurers[ref.owner].equipment[ref.index];
            return item >= 0 ? ItemStack{ item, 1 } : ItemStack{};
        }
        }
        return {};
    }

    bool Camp::FitsSlot(const SlotRef& ref, const ItemStack& stack) const
    {
        if (stack.IsEmpty()) return true;
        if (m_data.IsLootItem(stack.item)) return ref.area != SlotArea::Equip && stack.count <= kMaxStack;   // 전리품: 창고 · 가방만
        if (!IsValidEquipment(stack.item)) return false;
        if (ref.area != SlotArea::Equip) return stack.count <= kMaxStack;
        // 장착 칸: 1개, 부위가 맞아야
        return stack.count == 1 && static_cast<int>(m_data.equipment[stack.item].slot) == ref.index;
    }

    void Camp::SetSlot(const SlotRef& ref, const ItemStack& stack)
    {
        const ItemStack value = stack.IsEmpty() ? ItemStack{} : stack;   // 빈 칸은 항상 {-1, 0}
        switch (ref.area)
        {
        case SlotArea::Storage: m_storage[ref.index] = value; break;
        case SlotArea::Bag:     m_adventurers[ref.owner].bag[ref.index] = value; break;
        case SlotArea::Equip:   m_adventurers[ref.owner].equipment[ref.index] = value.item; break;
        }
    }

    bool Camp::PlanMove(const SlotRef& from, const SlotRef& to, int count, ItemStack& outFrom, ItemStack& outTo) const
    {
        if (!IsValidSlot(from) || !IsValidSlot(to) || from == to) return false;
        if (IsSlotLocked(from) || IsSlotLocked(to)) return false;

        const ItemStack a = GetSlot(from);
        const ItemStack b = GetSlot(to);
        if (a.IsEmpty()) return false;

        int n = (count <= 0 || count > a.count) ? a.count : count;
        if (to.area == SlotArea::Equip) n = 1;   // 장착 칸에는 한 개만
        const int capacity = (to.area == SlotArea::Equip) ? 1 : kMaxStack;

        outFrom = a;
        outTo = b;
        if (b.IsEmpty())                      // 빈 칸 → 옮긴다
        {
            outFrom.count -= n;
            outTo = { a.item, n };
        }
        else if (b.item == a.item)            // 같은 종류 → 들어가는 만큼 합친다
        {
            const int moved = std::min(n, capacity - b.count);
            if (moved <= 0) return false;
            outFrom.count -= moved;
            outTo.count += moved;
        }
        else                                  // 다른 종류 → 통째로 옮길 때만 서로 바꾼다
        {
            if (n != a.count) return false;
            outFrom = b;
            outTo = a;
        }
        return FitsSlot(from, outFrom) && FitsSlot(to, outTo);
    }

    bool Camp::CanMoveItem(const SlotRef& from, const SlotRef& to, int count) const
    {
        ItemStack newFrom, newTo;
        return PlanMove(from, to, count, newFrom, newTo);
    }

    void Camp::SortStorage()
    {
        // 장비별 총 개수 (합치기만 하니 칸 수는 늘지 않는다 → 넘칠 일이 없다)
        // 아이템 번호 → 총 개수 (장비 · 전리품 모두)
        std::map<int, int> totals;
        for (const ItemStack& stack : m_storage)
        {
            if (!stack.IsEmpty() && (m_data.IsEquipmentItem(stack.item) || m_data.IsLootItem(stack.item)))
                totals[stack.item] += stack.count;
        }

        // 장비 (무기 → 방어구 → 장신구, 좋은 등급부터) 다음에 전리품 (귀한 것부터)
        std::vector<int> order;
        for (const auto& [item, total] : totals) order.push_back(item);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b)
            {
                const bool la = m_data.IsLootItem(a);
                const bool lb = m_data.IsLootItem(b);
                if (la != lb) return lb;   // 장비가 앞
                if (la) return m_data.GetLootItem(a).rarity > m_data.GetLootItem(b).rarity;
                const EquipmentDef& x = m_data.equipment[a];
                const EquipmentDef& y = m_data.equipment[b];
                if (x.slot != y.slot) return static_cast<int>(x.slot) < static_cast<int>(y.slot);
                return x.tier > y.tier;
            });

        std::vector<ItemStack> sorted(m_storage.size());
        std::size_t slot = 0;
        for (int item : order)
        {
            for (int left = totals[item]; left > 0 && slot < sorted.size(); ++slot)
            {
                const int n = std::min(left, kMaxStack);
                sorted[slot] = ItemStack{ item, n };
                left -= n;
            }
        }
        const bool changed = !std::equal(sorted.begin(), sorted.end(), m_storage.begin(), m_storage.end(),
            [](const ItemStack& a, const ItemStack& b)
            { return a.IsEmpty() ? b.IsEmpty() : (a.item == b.item && a.count == b.count); });
        if (changed)
        {
            m_storage = std::move(sorted);
            m_dirty = true;
        }
    }

    bool Camp::MoveItem(const SlotRef& from, const SlotRef& to, int count)
    {
        ItemStack newFrom, newTo;
        if (!PlanMove(from, to, count, newFrom, newTo)) return false;

        const ItemStack oldFrom = GetSlot(from);
        const ItemStack oldTo = GetSlot(to);
        SetSlot(from, newFrom);
        SetSlot(to, newTo);
        m_dirty = true;

        // 장비를 끼거나 벗었으면 일지에 (가방 · 창고끼리의 정리는 안 적는다)
        auto logEquip = [&](int adventurer, int item, const char* pattern)
            {
                AddJournal(FillToken(FillToken(pattern, "이름", m_adventurers[adventurer].name),
                    "장비", m_data.equipment[item].name));
            };
        if (to.area == SlotArea::Equip && newTo.item != oldTo.item)
        {
            logEquip(to.owner, newTo.item, "{이름이} {장비를} 장착했다.");
        }
        if (from.area == SlotArea::Equip && newFrom.item != oldFrom.item)
        {
            if (newFrom.IsEmpty()) logEquip(from.owner, oldFrom.item, "{이름이} {장비를} 벗었다.");
            else                   logEquip(from.owner, newFrom.item, "{이름이} {장비를} 장착했다.");
        }
        return true;
    }

    int Camp::StashBagSlot(int adventurerIndex, int bagSlot)
    {
        if (!IsValidAdventurer(adventurerIndex) || bagSlot < 0 || bagSlot >= kBagSlotCount) return 0;
        Adventurer& a = m_adventurers[adventurerIndex];
        if (a.mercenary || a.state == AdventurerState::OnExpedition) return 0;

        int moved = 0;
        {
            const SlotRef bag = SlotRef::Bag(adventurerIndex, bagSlot);
            ItemStack stack = GetSlot(bag);
            // 같은 종류의 덜 찬 칸부터 채우고, 남으면 빈 칸으로 (창고가 차면 남은 만큼 가방에 그대로)
            while (!stack.IsEmpty())
            {
                const int slot = FindStorageSlotFor(stack.item);
                if (slot < 0) break;
                ItemStack& dst = m_storage[slot];
                if (dst.IsEmpty()) dst = ItemStack{ stack.item, 0 };
                const int n = std::min(stack.count, kMaxStack - dst.count);
                dst.count += n;
                stack.count -= n;
                moved += n;
            }
            SetSlot(bag, stack.count > 0 ? stack : ItemStack{});
        }
        if (moved > 0) m_dirty = true;
        return moved;
    }

    int Camp::FindStorageSlotFor(int item) const
    {
        int empty = -1;
        for (int i = 0; i < static_cast<int>(m_storage.size()); ++i)
        {
            const ItemStack& stack = m_storage[i];
            if (stack.IsEmpty())
            {
                if (empty < 0) empty = i;
            }
            else if (stack.item == item && stack.count < kMaxStack)
            {
                return i;   // 같은 종류의 덜 찬 칸이 먼저
            }
        }
        return empty;
    }


    // ========= 관계 =========
    void Camp::ResizeAffinity()
    {
        const size_t n = m_adventurers.size();
        m_affinity.assign(n * n, 0);   // ※ 기존 값을 지운다 — Init · Load에서만 부를 것
    }

    void Camp::GrowAffinity()
    {
        const int n = GetAdventurerCount();
        const int old = static_cast<int>(std::lround(std::sqrt(static_cast<double>(m_affinity.size()))));
        if (old >= n) return;
        std::vector<int> grown(static_cast<size_t>(n) * n, 0);
        for (int a = 0; a < old; ++a)
        {
            for (int b = 0; b < old; ++b) grown[a * n + b] = m_affinity[a * old + b];   // 칸 번호가 n 기준으로 바뀐다
        }
        m_affinity = std::move(grown);
    }

    int Camp::GetAffinity(int a, int b) const
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return 0;
        return m_affinity[a * GetAdventurerCount() + b];
    }

    void Camp::SetAffinity(int a, int b, int value)
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return;
        const int n = GetAdventurerCount();
        m_affinity[a * n + b] = value;   // 양쪽 칸을 같이 → 어느 순서로 읽어도 같은 값
        m_affinity[b * n + a] = value;
    }

    void Camp::AddAffinity(int a, int b, int amount)
    {
        const int before = GetRelationLevel(a, b);
        SetAffinity(a, b, GetAffinity(a, b) + amount);
        const int after = GetRelationLevel(a, b);

        if (after > before)
        {
            const std::string text = FillToken(FillToken("{A과} {B은} 이제 [" + m_data.relationLevels[after].name + "] 사이가 되었다.",
                "A", m_adventurers[a].name),
                "B", m_adventurers[b].name);
            AddJournal(text);
        }
    }

    int Camp::GetRelationLevel(int a, int b) const
    {
        const int value = GetAffinity(a, b);
        int level = 0;
        for (int i = 0; i < static_cast<int>(m_data.relationLevels.size()); ++i)
        {
            if (value >= m_data.relationLevels[i].minAffinity) level = i;   // 오름차순이므로 마지막으로 통과한 단계
        }
        return level;
    }

    int Camp::GetPartyBonus(const std::vector<int>& party) const
    {
        if (m_data.relationLevels.empty()) return 0;
        int best = 0;
        for (size_t a = 0; a < party.size(); ++a)
        {
            for (size_t b = a + 1; b < party.size(); ++b)
            {
                const int level = GetRelationLevel(party[a], party[b]);
                best = std::max(best, m_data.relationLevels[level].partyBonus);
            }
        }
        return best;
    }


    // ========= 모닥불 대화 =========
    std::string Camp::JobIdOf(int adventurerIndex) const
    {
        const JobDef* def = m_data.FindJob(m_adventurers[adventurerIndex].job);
        return def ? def->id : std::string{};
    }

    bool Camp::IsDialogueEligible(int dialogueIndex, int a, int b) const
    {
        const DialogueDef& def = m_data.dialogues[dialogueIndex];
        const int level = GetRelationLevel(a, b);
        if (level < def.minLevel) return false;
        if (def.maxLevel >= 0 && level > def.maxLevel) return false;
        if (!OrderForDialogue(def, a, b)) return false;   // 특성 조건 (a, b는 복사본이라 바꿔도 괜찮다)
        if (!def.jobs.empty())
        {
            const std::string jobA = JobIdOf(a);
            const std::string jobB = JobIdOf(b);
            const bool match = (jobA == def.jobs[0] && jobB == def.jobs[1]) ||
                (jobA == def.jobs[1] && jobB == def.jobs[0]);   // 순서는 상관없이
            if (!match) return false;
        }
        return true;
    }

    bool Camp::OrderForDialogue(const DialogueDef& def, int& a, int& b) const
    {
        if (def.traits.empty()) return true;
        // A는 traits[0]을, B는 traits[1]을 (있으면) 가져야 한다
        auto fits = [&](int x, int y)
            {
                if (!HasTrait(x, m_data.FindTraitIndex(def.traits[0]))) return false;
                return def.traits.size() < 2 || HasTrait(y, m_data.FindTraitIndex(def.traits[1]));
            };
        if (fits(a, b)) return true;
        if (fits(b, a)) { std::swap(a, b); return true; }
        return false;
    }

    int Camp::PickDialogue(int a, int b, std::uint32_t random) const
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return -1;

        // 할 수 있는 대화 중 "가장 덜 본" 것들만 후보로
        int minSeen = std::numeric_limits<int>::max();
        std::vector<int> candidates;
        for (int i = 0; i < static_cast<int>(m_data.dialogues.size()); ++i)
        {
            if (!IsDialogueEligible(i, a, b)) continue;
            if (m_dialogueSeen[i] < minSeen)
            {
                minSeen = m_dialogueSeen[i];
                candidates.clear();
            }
            if (m_dialogueSeen[i] == minSeen) candidates.push_back(i);
        }
        if (candidates.empty()) return -1;
        return candidates[random % candidates.size()];
    }

    int Camp::ResolveSpeaker(const std::string& who, int a, int b) const
    {
        if (who == "A") return a;
        if (who == "B") return b;
        return (JobIdOf(a) == who) ? a : b;   // 직업 id로 지정한 경우
    }

    std::string Camp::FillDialogueTokens(const DialogueDef& def, const std::string& text, int a, int b) const
    {
        std::string out = FillToken(FillToken(text, "A", m_adventurers[a].name), "B", m_adventurers[b].name);
        for (const std::string& jobId : def.jobs)
        {
            out = FillToken(out, jobId, m_adventurers[ResolveSpeaker(jobId, a, b)].name);   // {warrior} → 브람
        }
        return out;
    }

    std::vector<TalkLine> Camp::BuildDialogue(int dialogueIndex, int a, int b) const
    {
        std::vector<TalkLine> lines;
        const DialogueDef& def = m_data.dialogues[dialogueIndex];
        OrderForDialogue(def, a, b);   // 특성 대화: {A}가 그 특성을 가진 사람이 되게
        for (const DialogueLine& line : def.lines)
        {
            lines.push_back(TalkLine{ ResolveSpeaker(line.who, a, b), FillDialogueTokens(def, line.text, a, b) });
        }
        return lines;
    }

    void Camp::RecordDialogue(int dialogueIndex, int a, int b)
    {
        ++m_dialogueSeen[dialogueIndex];
        AddJournal(FillToken(FillToken("모닥불 가에서 {A과} {B이} 이야기를 나눴다.", "A", m_adventurers[a].name),
            "B", m_adventurers[b].name));
        for (const TalkLine& line : BuildDialogue(dialogueIndex, a, b))
        {
            AddJournal("  " + m_adventurers[line.speaker].name + ": \"" + line.text + "\"");
        }
    }

    // ========= 혼잣말 =========
    int Camp::PickMonologue(int adventurerIndex, bool canWalk, std::uint32_t random) const
    {
        return PickMonologueWhere(adventurerIndex, random,
            [&](const MonologueDef& def) { return def.place.empty() || canWalk; });
    }

    int Camp::PickMonologueAt(int adventurerIndex, int facility, std::uint32_t random) const
    {
        return PickMonologueWhere(adventurerIndex, random, [&](const MonologueDef& def)
            {
                return facility >= 0 ? def.placeFacility == facility : def.place == "campfire";
            });
    }

    int Camp::PickMonologueWhere(int adventurerIndex, std::uint32_t random,
        const std::function<bool(const MonologueDef&)>& allowed) const
    {
        if (!IsValidAdventurer(adventurerIndex)) return -1;
        const std::string jobId = JobIdOf(adventurerIndex);

        int minSeen = std::numeric_limits<int>::max();
        std::vector<int> candidates;
        for (int i = 0; i < static_cast<int>(m_data.monologues.size()); ++i)
        {
            const MonologueDef& def = m_data.monologues[i];
            if (!allowed(def)) continue;
            if (def.placeFacility >= 0 && !IsBuilt(def.placeFacility)) continue;   // 아직 안 지은 건물
            if (!def.jobs.empty() && std::find(def.jobs.begin(), def.jobs.end(), jobId) == def.jobs.end()) continue;
            if (!def.traits.empty())
            {
                const bool any = std::any_of(def.traits.begin(), def.traits.end(),
                    [&](const std::string& t) { return HasTrait(adventurerIndex, m_data.FindTraitIndex(t)); });
                if (!any) continue;
            }
            const int seen = (i < static_cast<int>(m_monologueSeen.size())) ? m_monologueSeen[i] : 0;
            if (seen < minSeen)
            {
                minSeen = seen;
                candidates.clear();
            }
            if (seen == minSeen) candidates.push_back(i);
        }
        if (candidates.empty()) return -1;
        return candidates[random % candidates.size()];
    }

    std::string Camp::BuildMonologue(int monologueIndex, int adventurerIndex) const
    {
        return FillToken(m_data.monologues[monologueIndex].text, "name", m_adventurers[adventurerIndex].name);
    }

    void Camp::RecordMonologue(int monologueIndex)
    {
        if (monologueIndex >= 0 && monologueIndex < static_cast<int>(m_monologueSeen.size())) ++m_monologueSeen[monologueIndex];
    }

    // ========= 지역 해금 =========
    bool Camp::IsRegionUnlocked(int regionIndex) const
    {
        if (!IsValidRegion(regionIndex)) return false;
        const Region& region = m_data.regions[regionIndex];
        if (m_stage < region.unlockStage) return false;
        if (region.unlockAfter.empty()) return true;   // 처음부터 열린 지역

        const int previous = m_data.FindRegionIndex(region.unlockAfter);
        return previous >= 0 && m_regionClears[previous] >= region.unlockClears;
    }

    int Camp::GetRegionClears(int regionIndex) const
    {
        return IsValidRegion(regionIndex) ? m_regionClears[regionIndex] : 0;
    }

    std::vector<bool> Camp::UnlockSnapshot() const
    {
        std::vector<bool> unlocked(m_data.regions.size());
        for (int i = 0; i < static_cast<int>(unlocked.size()); ++i) unlocked[i] = IsRegionUnlocked(i);
        return unlocked;
    }

    void Camp::AnnounceNewUnlocks(const std::vector<bool>& before)
    {
        for (int i = 0; i < static_cast<int>(before.size()); ++i)
        {
            if (!before[i] && IsRegionUnlocked(i))
            {
                AddJournal("새 원정지가 열렸다: [" + m_data.regions[i].name + "]");
            }
        }
    }

    // ========= 엔딩 · 전설 =========
    void Camp::ContinueAfterEnding()
    {
        if (!m_endingPending) return;
        m_endingPending = false;
        AddJournal("모닥불은 꺼지지 않았다. 이야기는 계속된다.");   // AddJournal이 dirty 표시
    }

    int Camp::GetLegendEmbers() const
    {
        const LegacyRules& rules = m_data.legacy;
        int clears = 0;
        for (int c : m_regionClears) clears += c;
        return rules.baseEmbers + m_stage * rules.embersPerCampStage + clears / rules.clearsPerEmber;
    }

    std::vector<std::string> Camp::BuildReminiscence() const
    {
        std::vector<std::string> lines;
        lines.push_back("그런 옛날 이야기가 있단다.");
        lines.push_back("작은 모닥불 하나에서 시작한 캠프가 있었지.");
        lines.push_back("캠프는 [" + m_data.campStages[m_stage].name + "]까지 자랐고,");
        lines.push_back("모험가들은 " + std::to_string(m_expeditionCount) + "번이나 원정을 떠났단다.");

        // 가장 자주 다녀온 곳
        const auto most = std::max_element(m_regionClears.begin(), m_regionClears.end());
        if (most != m_regionClears.end() && *most > 0)
        {
            const Region& region = m_data.regions[static_cast<size_t>(most - m_regionClears.begin())];
            lines.push_back("가장 자주 다녀온 곳은 [" + region.name + "], 모두 " + std::to_string(*most) + "번.");
        }

        // 가장 친한 두 사람
        int bestA = -1;
        int bestB = -1;
        int bestValue = 0;
        for (int a = 0; a < GetAdventurerCount(); ++a)
        {
            for (int b = a + 1; b < GetAdventurerCount(); ++b)
            {
                if (GetAffinity(a, b) > bestValue) { bestValue = GetAffinity(a, b); bestA = a; bestB = b; }
            }
        }
        if (bestA >= 0)
        {
            const std::string& level = m_data.relationLevels[GetRelationLevel(bestA, bestB)].name;
            lines.push_back(FillToken(FillToken("그중에서도 {A과} {B은} [" + level + "] 사이였지.",
                "A", m_adventurers[bestA].name), "B", m_adventurers[bestB].name));
        }

        const std::string slayers = m_bossSlayers.empty() ? "모험가들" : m_bossSlayers;
        lines.push_back(FillToken("그리고 마침내, {이름이} 용을 쓰러뜨렸단다.", "이름", slayers));
        lines.push_back("그 뒤로 어떻게 되었냐고? 그건 말이야…");
        return lines;
    }

    bool Camp::BecomeLegend()
    {
        if (!m_bossDefeated) return false;

        // 초기화 "전에" 이번 회차를 기록해 둔다
        const int embers = GetLegendEmbers();
        const std::string slayers = m_bossSlayers.empty() ? "모험가들" : m_bossSlayers;
        const std::string tale = "제" + std::to_string(m_legacy.legends + 1) + "회 전설 — " +
            FillToken("{이름이} 용을 쓰러뜨리다", "이름", slayers) +
            " (캠프 [" + m_data.campStages[m_stage].name + "] · 원정 " + std::to_string(m_expeditionCount) + "회)";

        m_legacy.embers += embers;
        ++m_legacy.legends;
        m_legacy.tales.push_back(tale);

        ResetRun();   // m_legacy는 그대로 남는다 (시작 금화 특전도 여기서 적용)

        AddJournal("그런 옛날 이야기가 있단다…");
        AddJournal("  " + tale);
        AddJournal("  전설의 불씨 +" + std::to_string(embers) + " (보유 " + std::to_string(m_legacy.embers) + ")");
        AddJournal("작은 모닥불 하나에서, 새 이야기가 시작된다.");
        if (GetStartGold() > 0) AddJournal("  불씨 주머니: 금화 " + std::to_string(GetStartGold()) + "으로 시작");
        return true;
    }

    int Camp::GetPerkLevel(int perkIndex) const
    {
        return IsValidPerk(perkIndex) ? m_legacy.perkLevels[perkIndex] : 0;
    }

    int Camp::GetPerkCost(int perkIndex) const
    {
        if (!IsValidPerk(perkIndex)) return 0;
        const LegacyPerkDef& perk = m_data.perks[perkIndex];
        const int level = m_legacy.perkLevels[perkIndex];
        return level >= perk.maxLevel ? 0 : perk.costPerLevel * (level + 1);   // 단계가 오를수록 비싸다
    }

    bool Camp::CanBuyPerk(int perkIndex) const
    {
        return IsValidPerk(perkIndex) &&
            m_legacy.perkLevels[perkIndex] < m_data.perks[perkIndex].maxLevel &&
            m_legacy.embers >= GetPerkCost(perkIndex);
    }

    bool Camp::BuyPerk(int perkIndex)
    {
        if (!CanBuyPerk(perkIndex)) return false;

        const LegacyPerkDef& perk = m_data.perks[perkIndex];
        m_legacy.embers -= GetPerkCost(perkIndex);   // ※ 단계를 올리기 "전에" 비용 계산
        ++m_legacy.perkLevels[perkIndex];

        AddJournal("전설의 불씨로 [" + perk.name + "] 특전을 얻었다. (" +
            std::to_string(m_legacy.perkLevels[perkIndex]) + " / " + std::to_string(perk.maxLevel) + ")");
        return true;
    }

    int Camp::GetStartGold() const
    {
        int gold = 0;
        for (int i = 0; i < static_cast<int>(m_data.perks.size()); ++i)
        {
            if (m_data.perks[i].startGold) gold += m_data.perks[i].valuePerLevel * m_legacy.perkLevels[i];
        }
        return gold;
    }


    // ========= 유물 도감 =========
    int Camp::GetRelicCount(int relicIndex) const
    {
        const bool valid = relicIndex >= 0 && relicIndex < static_cast<int>(m_legacy.relicCounts.size());
        return valid ? m_legacy.relicCounts[relicIndex] : 0;
    }

    int Camp::GetRelicsFound() const
    {
        return static_cast<int>(std::count_if(m_legacy.relicCounts.begin(), m_legacy.relicCounts.end(),
            [](int c) { return c > 0; }));
    }
}