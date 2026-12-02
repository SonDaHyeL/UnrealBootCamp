
// Camp의 세이브/로드 기능을 정의함. 
// 멤버 함수지만 파일을 분리해 Camp.cpp를 게임 규칙에만 집중하기 위해 분리됨.

// v1 : 세이브 형식이 바뀌면 올리고, 로드에서 변환(마이그레이션)

#include <nlohmann/json.hpp>

#include "Camp.h"


namespace vc::sim
{
    namespace
    {
        using json = nlohmann::json;

        constexpr int kSaveVersion = 2;   // [CHANGED] v2: 원정지를 번호 대신 id로 저장
        constexpr size_t kMaxSavedJournal = 100;     // 일지는 최근 100줄만 저장

        // ResourceBag ↔ [금화, 나무, 광석, 가죽, 마나 조각] 배열
        json BagToJson(const ResourceBag& bag)
        {
            return json(bag.amounts);   // std::array는 json 배열로 자동 변환
        }

        ResourceBag BagFromJson(const json& j)
        {
            ResourceBag bag;
            for (int i = 0; i < kResourceCount && i < static_cast<int>(j.size()); ++i)
            {
                bag.amounts[i] = j.at(i).get<int>();
            }
            return bag;
        }
    }

    json Camp::ToJson() const
    {
        json j;
        j["version"] = kSaveVersion;
        j["savedAt"] = m_lastSeenTime;

        // 모험가 (enum은 정수로 저장 → ※ enum 순서를 바꾸면 옛 세이브가 엉뚱하게 읽힌다. 뒤에만 추가할 것)
        json adventurers = json::array();
        for (const Adventurer& a : m_adventurers)
        {
            json aj;
            aj["name"] = a.name;
            aj["job"] = static_cast<int>(a.job);
            aj["state"] = static_cast<int>(a.state);
            aj["stats"] = { a.stats.might, a.stats.cunning, a.stats.intellect, a.stats.vitality };
            adventurers.push_back(aj);
        }
        j["adventurers"] = adventurers;

        // 진행 중인 원정 (없으면 null)
        if (m_expedition)
        {
            const Expedition& e = *m_expedition;
            json ej;
            ej["adventurer"] = e.adventurerIndex;
            ej["regionId"] = m_data.regions[e.regionIndex].id;   // [CHANGED] 번호 대신 id
            ej["departAt"] = e.departAt;
            ej["returnAt"] = e.returnAt;
            ej["seed"] = e.seed;          // 시드만 있으면 결과를 그대로 재현할 수 있다
            ej["rollBonus"] = e.rollBonus;
            ej["goldBonusPercent"] = e.goldBonusPercent;
            j["expedition"] = ej;
        }
        else
        {
            j["expedition"] = nullptr;
        }

        j["inventory"] = BagToJson(m_inventory);
        j["pendingLoot"] = BagToJson(m_pendingLoot);

        // 일지: 최근 kMaxSavedJournal줄만
        const size_t start = m_journal.size() > kMaxSavedJournal ? m_journal.size() - kMaxSavedJournal : 0;
        j["journal"] = std::vector<std::string>(m_journal.begin() + static_cast<std::ptrdiff_t>(start),
            m_journal.end());

        // 지은 시설은 id 목록으로 저장
        json built = json::array();
        for (int i = 0; i < static_cast<int>(m_built.size()); ++i)
        {
            if (m_built[i]) built.push_back(m_data.facilities[i].id);
        }
        j["facilities"] = built;
        return j;
    }

    bool Camp::LoadFromJson(const json& j)
    {
        try
        {
            const int version = j.value("version", 0);   // 없으면 0
            if (version < 1 || version > kSaveVersion) return false;   // 더 새 버전의 세이브는 읽지 않음

            // ── 1) 전부 지역 변수로 읽는다 ──
            std::vector<Adventurer> adventurers;
            for (const json& aj : j.at("adventurers"))
            {
                Adventurer a;
                a.name = aj.at("name").get<std::string>();
                a.job = static_cast<Job>(aj.at("job").get<int>());
                a.state = static_cast<AdventurerState>(aj.at("state").get<int>());
                const json& s = aj.at("stats");
                a.stats = Stats{ s.at(0).get<int>(), s.at(1).get<int>(), s.at(2).get<int>(), s.at(3).get<int>() };
                adventurers.push_back(a);
            }
            if (adventurers.empty()) return false;

            std::optional<Expedition> expedition;
            if (j.contains("expedition") && !j.at("expedition").is_null())
            {
                const json& ej = j.at("expedition");
                Expedition e;
                e.adventurerIndex = ej.at("adventurer").get<int>();
                // 마이그레이션: 버전에 따라 저장 방식이 다르다
                if (version >= 2)
                {
                    e.regionIndex = m_data.FindRegionIndex(ej.at("regionId").get<std::string>());   // 없으면 -1
                }
                else
                {
                    e.regionIndex = ej.at("region").get<int>();   // v1: 번호 (그때는 안개 숲 0번 하나뿐)
                }
                e.departAt = ej.at("departAt").get<TimeSec>();
                e.returnAt = ej.at("returnAt").get<TimeSec>();
                e.seed = ej.at("seed").get<std::uint64_t>();

                e.rollBonus = ej.value("rollBonus", 0);               // 옛 세이브 호환용.(0으로 초기화)
                e.goldBonusPercent = ej.value("goldBonusPercent", 0);

                // 지역이 줄어드는 등 인덱스가 범위를 벗어나면 이 원정은 버린다
                const bool validAdventurer = e.adventurerIndex >= 0 && e.adventurerIndex < static_cast<int>(adventurers.size());
                const bool validRegion = e.regionIndex >= 0 && e.regionIndex < static_cast<int>(m_regions.size());
                if (validAdventurer && validRegion) expedition = e;
            }

            const ResourceBag inventory = BagFromJson(j.at("inventory"));
            const ResourceBag pendingLoot = BagFromJson(j.at("pendingLoot"));
            std::vector<std::string> journal = j.value("journal", std::vector<std::string>{});
            const TimeSec savedAt = j.value("savedAt", TimeSec{ 0 });

            std::vector<bool> built(m_data.facilities.size(), false);
            for (const std::string& id : j.value("facilities", std::vector<std::string>{}))
            {
                const int index = m_data.FindFacilityIndex(id);
                if (index >= 0) built[index] = true;   // 데이터에서 사라진 시설은 무시
            }


            // ── 2) 여기까지 예외 없이 왔을 때만 실제 상태에 반영 (전부 아니면 전무) ──
            m_adventurers = std::move(adventurers);
            m_expedition = expedition;
            m_inventory = inventory;
            m_pendingLoot = pendingLoot;
            m_journal = std::move(journal);
            m_lastResults.clear();
            m_lastSeenTime = savedAt;   // 이보다 이른 시각이 들어오면 Update가 멈춘다
            m_built = std::move(built);

            // 정합성: 원정이 버려졌는데 "원정 중"으로 남은 모험가는 쉬게 한다
            for (int i = 0; i < GetAdventurerCount(); ++i)
            {
                const bool onThisExpedition = m_expedition && m_expedition->adventurerIndex == i;
                if (m_adventurers[i].state == AdventurerState::OnExpedition && !onThisExpedition)
                {
                    m_adventurers[i].state = AdventurerState::Resting;
                }
            }
            AddMissingStarters();
            return true;
        }
        catch (const json::exception&)   // 필드가 없거나(at) 타입이 다르면(get) 여기로
        {
            return false;
        }
    }
}