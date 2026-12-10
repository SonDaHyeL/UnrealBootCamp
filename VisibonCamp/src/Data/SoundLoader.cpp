#include "Data/SoundLoader.h"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

#include "Core/SaveFile.h"   // ReadJson

namespace vc::data
{
    namespace
    {
        using json = nlohmann::json;
        using namespace vc::presentation;

        SoundAnchor ParseAnchor(const std::string& s)
        {
            if (s == "campfire")   return SoundAnchor::Campfire;
            if (s == "left_edge")  return SoundAnchor::LeftEdge;
            if (s == "right_edge") return SoundAnchor::RightEdge;
            if (s == "birds")      return SoundAnchor::Birds;
            if (s == "dragon")     return SoundAnchor::Dragon;
            return SoundAnchor::Global;
        }

        SoundTime ParseSoundTime(const std::string& s)
        {
            if (s == "day")   return SoundTime::Day;
            if (s == "night") return SoundTime::Night;
            return SoundTime::Always;
        }

        // "gapSec": [최소, 최대] 또는 숫자 하나 → lo, hi (없으면 그대로)
        void ReadRange(const json& j, const char* key, float& lo, float& hi)
        {
            const auto it = j.find(key);
            if (it == j.end()) return;
            if (it->is_array() && it->size() == 2)
            {
                lo = std::max(0.0f, (*it)[0].get<float>());
                hi = std::max(0.0f, (*it)[1].get<float>());
            }
            else
            {
                lo = hi = std::max(0.0f, it->get<float>());
            }
        }

        // 배경음악 목록 ("music")
        MusicDef ReadMusic(const json& root)
        {
            MusicDef def;
            const auto it = root.find("music");
            if (it == root.end() || !it->is_object()) return def;
            const json& m = *it;

            ReadRange(m, "gapSec", def.gapMinSec, def.gapMaxSec);
            def.firstDelaySec = std::max(0.0f, m.value("firstDelaySec", def.firstDelaySec));
            def.fadeSec = std::max(0.1f, m.value("fadeSec", def.fadeSec));
            for (const json& t : m.value("tracks", json::array()))
            {
                MusicTrackDef track;
                track.file = t.at("file").get<std::string>();
                track.time = ParseSoundTime(t.value("time", std::string("always")));
                track.volume = std::clamp(t.value("volume", track.volume), 0.0f, 1.0f);
                track.title = t.value("title", std::string{});   // 없으면 MusicPlayer가 파일 이름으로
                def.tracks.push_back(std::move(track));
            }
            return def;
        }
    }

    bool LoadSoundDefs(const std::filesystem::path& file, SoundDefs& out, std::vector<std::string>& warnings)
    {
        out = SoundDefs{};
        const auto root = core::ReadJson(file);
        if (!root) return false;   // 파일이 없거나 JSON 문법이 깨졌다 (쉼표 하나만 빠져도 소리가 전부 안 난다)

        // 항목마다 따로 읽는다: 한 항목이 틀려도 (그 소리만 빠지고) 뒤 항목들은 그대로 읽히게
        for (const json& s : root->value("sfx", json::array()))
        {
            try
            {
                SfxDef def;
                def.id = s.at("id").get<std::string>();
                def.file = s.at("file").get<std::string>();
                def.volume = s.value("volume", def.volume);
                def.minGapSec = s.value("minGapSec", def.minGapSec);
                def.then = s.value("then", std::string{});          // 끝나면 이어서 낼 소리
                def.thenDelaySec = s.value("thenDelaySec", def.thenDelaySec);
                out.sfx.push_back(std::move(def));
            }
            catch (const json::exception& e)
            {
                warnings.push_back(std::string("sfx entry skipped: ") + e.what());
            }
        }

        for (const json& a : root->value("ambient", json::array()))
        {
            try
            {
                AmbientDef def;
                def.id = a.value("id", std::string{});
                // "file": 하나 / "files": 여럿 (한 번씩 골라서 튼다). "file"에 목록을 써도 받아 준다
                const json& files = a.contains("files") ? a.at("files") : a.at("file");
                if (files.is_array()) def.files = files.get<std::vector<std::string>>();
                else                  def.files.push_back(files.get<std::string>());
                ReadRange(a, "gapSec", def.gapMinSec, def.gapMaxSec);   // 한 번 튼 뒤 다음까지 쉬는 시간
                def.volume = std::clamp(a.value("volume", def.volume), 0.0f, 1.0f);
                def.anchor = ParseAnchor(a.value("anchor", std::string("global")));
                def.offset = a.value("offset", def.offset);
                def.radius = std::max(1.0f, a.value("radius", def.radius));
                def.time = ParseSoundTime(a.value("time", std::string("always")));
                def.flareBoost = std::max(0.0f, a.value("flareBoost", def.flareBoost));
                out.ambient.push_back(std::move(def));
            }
            catch (const json::exception& e)
            {
                warnings.push_back("ambient entry '" + a.value("id", std::string("?")) + "' skipped: " + e.what());
            }
        }

        try
        {
            out.music = ReadMusic(*root);
        }
        catch (const json::exception& e)
        {
            out.music = MusicDef{};
            warnings.push_back(std::string("music error: ") + e.what());
        }
        return true;
    }
}
