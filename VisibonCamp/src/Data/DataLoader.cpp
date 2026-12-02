#include "DataLoader.h"

#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

#include "Core/SaveFile.h"   // ReadJson 재사용
#include "DataLoader.h"

namespace vc::data
{
    namespace
    {
        using json = nlohmann::json;
        using namespace vc::sim;

        // ── 문자열 → enum 변환표 ──
        const std::pair<const char*, Job> kJobTable[] = {
            { "warrior", Job::Warrior },{ "ranger", Job::Ranger },
            { "mage",    Job::Mage },{ "cleric", Job::Cleric },
        };
        const std::pair<const char*, StatType> kStatTable[] = {
            { "might",     StatType::Might },{ "cunning",  StatType::Cunning },
            { "intellect", StatType::Intellect },{ "vitality", StatType::Vitality },
        };
        const std::pair<const char*, Resource> kResourceTable[] = {
            { "gold", Resource::Gold },{ "wood", Resource::Wood },{ "ore", Resource::Ore },
            { "leather", Resource::Leather },{ "mana_shard", Resource::ManaShard },
        };

        // 어떤 표든 받는 템플릿: T = enum 타입, N = 표의 칸 수 (컴파일러가 알아서 채움)
        template <typename T, size_t N>
        T LookUp(const std::pair<const char*, T>(&table)[N], const std::string& key, const char* what)
        {
            for (const auto& [name, value] : table)   // 구조적 바인딩 (C++17)
            {
                if (key == name) return value;
            }
            throw std::runtime_error(std::string("알 수 없는 ") + what + ": " + key);
        }

        json ReadOrThrow(const std::filesystem::path& path)
        {
            auto j = vc::core::ReadJson(path);
            if (!j) throw std::runtime_error("파일이 없거나 JSON 문법 오류: " + path.filename().string());
            return *j;
        }
    }

    bool LoadGameData(const std::filesystem::path& dataDir, GameData& out, std::string& error)
    {
        GameData data;   // 다 읽을 때까지는 지역 변수에 (2-4와 같은 "전부 아니면 전무")
        try
        {
            // ── 직업 ──
            const json jobs = ReadOrThrow(dataDir / "jobs.json");
            for (const json& jj : jobs.at("jobs"))
            {
                JobDef def;
                def.id = jj.at("id").get<std::string>();
                def.job = LookUp(kJobTable, def.id, "직업");
                def.name = jj.at("name").get<std::string>();
                def.sprite = jj.value("sprite", std::string{});
                const json& s = jj.at("stats");
                def.baseStats = Stats{ s.at("might").get<int>(), s.at("cunning").get<int>(),
                                       s.at("intellect").get<int>(), s.at("vitality").get<int>() };
                data.jobs.push_back(def);
                
            }

            // ── 지역 ──
            const json regions = ReadOrThrow(dataDir / "regions.json");
            for (const json& rj : regions.at("regions"))
            {
                Region r;
                r.id = rj.at("id").get<std::string>();
                r.name = rj.at("name").get<std::string>();
                r.durationSec = rj.at("durationSec").get<TimeSec>();
                r.difficulty = rj.at("difficulty").get<int>();
                r.minEvents = rj.at("minEvents").get<int>();
                r.maxEvents = rj.at("maxEvents").get<int>();
                r.specialty = LookUp(kResourceTable, rj.at("specialty").get<std::string>(), "자원");
                r.baseGold = rj.value("baseGold", 0);

                if (r.minEvents < 1 || r.maxEvents < r.minEvents)
                {
                    throw std::runtime_error("사건 수 범위가 이상함: " + r.id);
                }
                data.regions.push_back(r);
            }

            // ── 사건 ──
            const json events = ReadOrThrow(dataDir / "events.json");
            for (const json& ej : events.at("events"))
            {
                EventDef def;
                def.id = ej.at("id").get<std::string>();
                def.stat = LookUp(kStatTable, ej.at("stat").get<std::string>(), "능력치");
                def.difficultyBonus = ej.value("difficultyBonus", 0);
                def.regions = ej.value("regions", std::vector<std::string>{});
                const json& text = ej.at("text");
                def.successText = text.at("success").get<std::string>();
                def.partialText = text.at("partial").get<std::string>();
                def.failText = text.at("fail").get<std::string>();

                // 오타 방지: 사건이 가리키는 지역 id가 실제로 있는지 확인
                for (const std::string& regionId : def.regions)
                {
                    if (data.FindRegionIndex(regionId) < 0)
                    {
                        throw std::runtime_error("사건 " + def.id + "의 지역 id가 없음: " + regionId);
                    }
                }
                data.events.push_back(def);
            }

            if (data.regions.empty()) throw std::runtime_error("지역이 하나도 없음");
            if (data.events.empty()) throw std::runtime_error("사건이 하나도 없음");
        }
        catch (const std::exception& e)   // json::exception도 std::exception을 상속하므로 함께 잡힌다
        {
            error = e.what();
            return false;
        }

        out = std::move(data);
        return true;
    }
}