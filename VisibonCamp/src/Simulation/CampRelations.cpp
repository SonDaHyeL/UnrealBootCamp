
// Camp의 관계(친밀도) · 모닥불 대화 기능을 정의함.
// 멤버 함수지만 CampSave.cpp처럼 파일을 분리해 Camp.cpp가 너무 길어지지 않게 했다.
//
// 모든 관계 변화는 "좋을 확률" 판정 한 번으로 통일한다:
//   확률 = base + 궁합(두 사람의 특성) + 상황(원정 결과 등) + 지금 단계의 관성 → [minChance, maxChance]로 제한
//   성공 → +1, 실패 → -1 (가끔 ±2).
// 확률을 제한하기 때문에 상극이라도 가끔은 가까워지고, 찰떡궁합이라도 가끔은 틀어진다.
// 성격은 결과를 정하지 않고 "기울기"만 정한다.

#include <algorithm>
#include <limits>
#include <cmath>

#include "Camp.h"
#include "KoreanText.h"

namespace vc::sim
{
    namespace
    {
        // 정수 하나를 고르게 섞는다 (SplitMix64). 같은 입력 → 같은 출력이라 오프라인 진행도 결과가 같다
        std::uint64_t Mix(std::uint64_t x)
        {
            x += 0x9E3779B97F4A7C15ull;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
            return x ^ (x >> 31);
        }

        // 시드 + 두 사람 + 몇 번째 판정 → 그 판정만의 난수
        std::uint64_t PairSeed(std::uint64_t seed, int a, int b, int salt)
        {
            return Mix(seed ^ Mix((static_cast<std::uint64_t>(a) << 40) ^ (static_cast<std::uint64_t>(b) << 20) ^
                static_cast<std::uint64_t>(salt)));
        }

        bool Contains(const std::vector<std::string>& list, const std::string& id)
        {
            return std::find(list.begin(), list.end(), id) != list.end();
        }

        constexpr int kMaxCatchUpTicks = 48;   // 오래 꺼 뒀다 켜도 일상 판정은 최대 이만큼만 (일지가 넘치지 않게)
    }

    // ========= 관계 표 =========
    void Camp::ResizeAffinity()
    {
        const size_t n = m_adventurers.size();
        m_affinity.assign(n * n, PairRelation{});   // ※ 기존 값을 지운다 — Init · Load에서만 부를 것
    }

    void Camp::GrowAffinity()
    {
        const int n = GetAdventurerCount();
        const int old = static_cast<int>(std::lround(std::sqrt(static_cast<double>(m_affinity.size()))));
        if (old >= n) return;
        std::vector<PairRelation> grown(static_cast<size_t>(n) * n);
        for (int a = 0; a < old; ++a)
        {
            for (int b = 0; b < old; ++b) grown[a * n + b] = m_affinity[a * old + b];   // 칸 번호가 n 기준으로 바뀐다
        }
        m_affinity = std::move(grown);
    }

    void Camp::RemoveAffinityOf(int index)
    {
        const int n = GetAdventurerCount();
        if (index < 0 || index >= n) return;
        std::vector<PairRelation> shrunk(static_cast<size_t>(n - 1) * (n - 1));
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
    }

    int Camp::GetAffinity(int a, int b) const
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return 0;
        return m_affinity[a * GetAdventurerCount() + b].value;
    }

    void Camp::SetRelation(int a, int b, PairRelation relation)
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return;
        const int n = GetAdventurerCount();
        m_affinity[a * n + b] = relation;   // 양쪽 칸을 같이 → 어느 순서로 읽어도 같은 값
        m_affinity[b * n + a] = relation;
    }

    void Camp::AddAffinity(int a, int b, int amount, TimeSec now)
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b || amount == 0) return;
        const RelationRules& rules = m_data.relationRules;
        const int before = GetRelationLevel(a, b);
        SetRelation(a, b, { std::clamp(GetAffinity(a, b) + amount, rules.minAffinity, rules.maxAffinity), now });
        m_dirty = true;

        const int after = GetRelationLevel(a, b);
        if (after == before) return;

        // 단계가 바뀌었을 때만 일지에. 오르내림 · 좋은 쪽/나쁜 쪽에 따라 말이 다르다
        const int neutral = m_data.neutralRelationLevel;
        const std::string tag = "[" + m_data.relationLevels[after].name + "]";
        std::string text;
        if (after > before) text = (after > neutral) ? "{A과} {B은} 이제 " + tag + " 사이가 되었다."
                                                     : "{A과} {B} 사이의 앙금이 조금 풀렸다. " + tag;
        else                text = (after >= neutral) ? "{A과} {B} 사이가 조금 멀어졌다. " + tag
                                                      : "{A과} {B} 사이가 틀어졌다. " + tag;
        AddJournal(FillToken(FillToken(text, "A", m_adventurers[a].name), "B", m_adventurers[b].name));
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

    PartyMood Camp::GetPartyMood(const std::vector<int>& party) const
    {
        PartyMood mood;
        if (m_data.relationLevels.empty()) return mood;
        int best = 0;
        int worst = 0;
        int worstValue = std::numeric_limits<int>::max();
        for (size_t i = 0; i < party.size(); ++i)
        {
            for (size_t j = i + 1; j < party.size(); ++j)
            {
                const RelationLevelDef& def = m_data.relationLevels[GetRelationLevel(party[i], party[j])];
                best = std::max(best, def.partyBonus);
                worst = std::min(worst, def.partyBonus);
                mood.fatiguePercent = std::max(mood.fatiguePercent, def.fatiguePercent);

                const bool bad = def.partyBonus < 0 || def.fatiguePercent > 0;
                const int value = GetAffinity(party[i], party[j]);
                if (bad && value < worstValue)
                {
                    worstValue = value;
                    mood.worstA = party[i];
                    mood.worstB = party[j];
                }
            }
        }
        mood.rollBonus = best + worst;   // 전우와 앙숙이 같이 가면 서로 상쇄된다
        return mood;
    }

    // ========= 궁합 · 판정 =========
    int Camp::GetCompatibility(int a, int b) const
    {
        if (!IsValidAdventurer(a) || !IsValidAdventurer(b) || a == b) return 0;
        const RelationRules& r = m_data.relationRules;
        const Adventurer& x = m_adventurers[a];
        const Adventurer& y = m_adventurers[b];

        int score = 0;
        for (int t : x.traits) score += m_data.traits[t].affinityBonus * r.socialPerPoint;   // 사교성: 상대와 상관없이
        for (int u : y.traits) score += m_data.traits[u].affinityBonus * r.socialPerPoint;

        for (int t : x.traits)
        {
            const TraitDef& mine = m_data.traits[t];
            for (int u : y.traits)
            {
                const TraitDef& theirs = m_data.traits[u];
                if (t == u) score += r.sameTrait;
                // 좋아함 · 싫어함은 방향이 있다 (양쪽 각각 센다)
                if (Contains(mine.likes, theirs.id)) score += r.like;
                if (Contains(theirs.likes, mine.id)) score += r.like;
                if (Contains(mine.dislikes, theirs.id)) score -= r.dislike;
                if (Contains(theirs.dislikes, mine.id)) score -= r.dislike;
                // 반대 성격 (용감한 ↔ 겁 많은): 한쪽에만 적혀 있어도 한 번
                if (Contains(mine.conflicts, theirs.id) || Contains(theirs.conflicts, mine.id)) score -= r.conflict;
            }
        }
        return score;
    }

    int Camp::GetGoodChance(int a, int b, int situation) const
    {
        const RelationRules& r = m_data.relationRules;
        const int shift = m_data.relationLevels.empty() ? 0 : m_data.relationLevels[GetRelationLevel(a, b)].chanceShift;
        return std::clamp(r.baseChance + GetCompatibility(a, b) + situation + shift, r.minChance, r.maxChance);
    }

    int Camp::RollAffinityChange(int a, int b, int situation, int bigPercent, std::uint64_t random) const
    {
        const bool good = static_cast<int>(random % 100) < GetGoodChance(a, b, situation);
        const bool big = static_cast<int>((random >> 20) % 100) < bigPercent;
        const int size = big ? 2 : 1;
        return good ? size : -size;
    }

    // ========= 관계가 변하는 곳 1: 원정 =========
    void Camp::ApplyExpeditionRelations(const Expedition& expedition, bool retreated, int fails)
    {
        const RelationRules& r = m_data.relationRules;
        const int situation = (retreated ? r.retreatShift : r.clearShift) + fails * r.failShift;
        const bool crisis = retreated || fails >= 2;   // 같이 위기를 겪으면 크게 가까워지거나 크게 틀어진다
        const int bigPercent = crisis ? r.crisisBigPercent : r.bigPercent;

        for (size_t i = 0; i < expedition.members.size(); ++i)
        {
            for (size_t j = i + 1; j < expedition.members.size(); ++j)
            {
                const int x = expedition.members[i];
                const int y = expedition.members[j];
                int delta = 0;
                for (int roll = 0; roll < r.expeditionRolls; ++roll)
                {
                    delta += RollAffinityChange(x, y, situation, bigPercent, PairSeed(expedition.seed, x, y, roll + 1));
                }
                if (delta == 0) continue;

                // 크게 움직였을 때만 한 줄 (단계가 바뀌면 AddAffinity가 따로 적는다)
                const char* line = nullptr;
                if (delta >= 3) line = crisis ? "  위기를 함께 넘기며 {A과} {B은} 서로를 다시 보게 되었다."
                                              : "  {A과} {B은} 서로 등을 맡기며 한층 가까워졌다.";
                else if (delta <= -3) line = crisis ? "  {A과} {B은} 서로 탓을 하며 크게 다퉜다."
                                                    : "  {A과} {B은} 원정 내내 티격태격했다.";
                if (line) AddJournal(FillToken(FillToken(line, "A", m_adventurers[x].name), "B", m_adventurers[y].name));

                AddAffinity(x, y, delta, expedition.returnAt);
            }
        }
    }

    // ========= 관계가 변하는 곳 2: 캠프의 일상 (시간 경과) =========
    void Camp::UpdateRelations(TimeSec now)
    {
        const TimeSec interval = m_data.relationRules.dailyIntervalSec;
        if (m_nextRelationTickAt == 0)
        {
            m_nextRelationTickAt = now + interval;
            return;
        }
        int ticks = 0;
        while (now >= m_nextRelationTickAt && ticks < kMaxCatchUpTicks)
        {
            DailyRelationTick(m_nextRelationTickAt);   // 그때 시각으로 (오프라인에서도 같은 결과)
            m_nextRelationTickAt += interval;
            ++ticks;
        }
        if (now >= m_nextRelationTickAt) m_nextRelationTickAt = now + interval;   // 너무 오래 비웠으면 나머지는 건너뛴다
        if (ticks > 0) m_dirty = true;
    }

    void Camp::DailyRelationTick(TimeSec at)
    {
        const RelationRules& r = m_data.relationRules;
        const int n = GetAdventurerCount();
        for (int a = 0; a < n; ++a)
        {
            for (int b = a + 1; b < n; ++b)
            {
                const PairRelation rel = m_affinity[a * n + b];

                // 멀어짐: 오래 아무 일이 없으면 0 쪽으로 한 칸 (찰떡궁합도 따로 지내면 식고, 앙금도 시간이 지나면 풀린다)
                if (rel.value != 0 && at - rel.lastAt >= r.driftAfterSec)
                {
                    AddAffinity(a, b, rel.value > 0 ? -1 : 1, at);
                    continue;
                }

                // 둘 다 캠프에 있을 때만 (원정 중인 사람은 빠진다)
                if (m_adventurers[a].state == AdventurerState::OnExpedition ||
                    m_adventurers[b].state == AdventurerState::OnExpedition) continue;

                const std::uint64_t random = PairSeed(static_cast<std::uint64_t>(at), a, b, 0);
                if (static_cast<int>(random % 100) >= r.dailyChancePercent) continue;
                AddAffinity(a, b, RollAffinityChange(a, b, 0, r.bigPercent, Mix(random)), at);
            }
        }
    }

    // ========= 관계가 변하는 곳 3: 모닥불 대화 =========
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

        // 분위기 정하기: 좋을 확률로 판정 → 좋은 대화 / 다투는 대화
        const bool wantBad = static_cast<int>(random % 100) >= GetGoodChance(a, b);

        // 그 분위기에서 할 수 있는 대화 중 "가장 덜 본" 것들만 후보로
        auto pickTone = [&](bool bad)
            {
                int minSeen = std::numeric_limits<int>::max();
                std::vector<int> candidates;
                for (int i = 0; i < static_cast<int>(m_data.dialogues.size()); ++i)
                {
                    if (m_data.dialogues[i].bad != bad || !IsDialogueEligible(i, a, b)) continue;
                    if (m_dialogueSeen[i] < minSeen)
                    {
                        minSeen = m_dialogueSeen[i];
                        candidates.clear();
                    }
                    if (m_dialogueSeen[i] == minSeen) candidates.push_back(i);
                }
                return candidates.empty() ? -1 : candidates[(random / 100) % candidates.size()];
            };
        const int pick = pickTone(wantBad);
        return pick >= 0 ? pick : pickTone(!wantBad);   // 그 분위기의 대화가 없으면 다른 쪽으로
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

    void Camp::RecordDialogue(int dialogueIndex, int a, int b, std::uint32_t random)
    {
        const DialogueDef& def = m_data.dialogues[dialogueIndex];
        ++m_dialogueSeen[dialogueIndex];
        AddJournal(FillToken(FillToken(def.bad ? "모닥불 가에서 {A과} {B이} 말다툼을 했다."
                                               : "모닥불 가에서 {A과} {B이} 이야기를 나눴다.",
            "A", m_adventurers[a].name), "B", m_adventurers[b].name));
        for (const TalkLine& line : BuildDialogue(dialogueIndex, a, b))
        {
            AddJournal("  " + m_adventurers[line.speaker].name + ": \"" + line.text + "\"");
        }

        // 모든 대화가 관계를 바꾸지는 않는다 (가끔만: 대화는 원정보다 훨씬 자주 일어나니까)
        if (static_cast<int>(random % 100) < m_data.relationRules.talkChangePercent)
        {
            AddAffinity(a, b, def.bad ? -1 : 1, m_lastSeenTime);
        }
    }
}
