#include "App/SettingsFile.h"

#include <algorithm>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "Core/SaveFile.h"

namespace vc::app
{
    namespace
    {
        constexpr int kSettingsVersion = 1;   // 형식이 바뀌면 올리고 Load에서 변환
    }

    presentation::DisplaySettings LoadSettings(const std::filesystem::path& path)
    {
        presentation::DisplaySettings s;   // 기본값
        const auto loaded = core::ReadJson(path);
        if (!loaded || !loaded->is_object()) return s;

        const nlohmann::json& j = *loaded;
        try
        {
            // 배경
            // (예전 파일의 ground · skyBodies · birds · stars는 이제 설정이 아니라 늘 켜짐 → 읽지 않는다)
            s.lighting    = j.value("lighting", s.lighting);
            s.sky         = j.value("sky", s.sky);
            s.farView     = j.value("farView", s.farView);
            s.headroom    = j.value("headroom", s.headroom);
            s.useRealTime = j.value("useRealTime", s.useRealTime);
            s.previewHour = j.value("previewHour", s.previewHour);
            // 창
            s.alwaysOnTop        = j.value("alwaysOnTop", s.alwaysOnTop);
            s.clickThrough       = j.value("clickThrough", s.clickThrough);
            s.opacity            = j.value("opacity", s.opacity);
            s.autoHideFullscreen = j.value("autoHideFullscreen", s.autoHideFullscreen);
            s.gameScale          = j.value("gameScale", s.gameScale);
            // 소리
            s.muted        = j.value("muted", s.muted);
            s.masterVolume = j.value("masterVolume", s.masterVolume);
            s.sfxVolume    = j.value("sfxVolume", s.sfxVolume);
            s.ambientVolume = j.value("ambientVolume", s.ambientVolume);
            s.musicVolume  = j.value("musicVolume", s.musicVolume);
            s.musicRepeat  = j.value("musicRepeat", s.musicRepeat);
            // 내 음악 폴더 (경로가 빈 것은 버린다)
            if (const auto it = j.find("musicFolders"); it != j.end() && it->is_array())
            {
                for (const nlohmann::json& f : *it)
                {
                    if (!f.is_object()) continue;
                    presentation::MusicFolder folder;
                    folder.path = f.value("path", std::string{});
                    folder.name = f.value("name", std::string{});
                    if (folder.path.empty()) continue;
                    if (folder.name.empty()) folder.name = folder.path;
                    s.musicFolders.push_back(std::move(folder));
                }
            }
            s.musicFolder  = j.value("musicFolder", s.musicFolder);
        }
        catch (const nlohmann::json::exception& e)   // 값의 타입이 틀림 (손으로 고친 파일 등)
        {
            SDL_Log("[settings] invalid value, using defaults: %s", e.what());
            return presentation::DisplaySettings{};
        }

        // 범위 밖 값은 잘라 낸다
        s.opacity = std::clamp(s.opacity, presentation::kMinOpacity, 1.0f);
        s.previewHour = std::clamp(s.previewHour, 0.0f, 24.0f);
        s.gameScale = presentation::SnapGameScale(s.gameScale);
        s.masterVolume = std::clamp(s.masterVolume, 0.0f, 1.0f);
        s.sfxVolume = std::clamp(s.sfxVolume, 0.0f, 1.0f);
        s.ambientVolume = std::clamp(s.ambientVolume, 0.0f, 1.0f);
        s.musicVolume = std::clamp(s.musicVolume, 0.0f, 1.0f);
        if (s.musicFolder < -1 || s.musicFolder >= static_cast<int>(s.musicFolders.size())) s.musicFolder = -1;
        return s;
    }

    bool SaveSettings(const std::filesystem::path& path, const presentation::DisplaySettings& s)
    {
        nlohmann::json j;
        j["version"] = kSettingsVersion;

        j["lighting"] = s.lighting;
        j["sky"] = s.sky;
        j["farView"] = s.farView;
        j["headroom"] = s.headroom;
        j["useRealTime"] = s.useRealTime;
        j["previewHour"] = s.previewHour;

        j["alwaysOnTop"] = s.alwaysOnTop;
        j["clickThrough"] = s.clickThrough;
        j["opacity"] = s.opacity;
        j["autoHideFullscreen"] = s.autoHideFullscreen;
        j["gameScale"] = s.gameScale;

        j["muted"] = s.muted;
        j["masterVolume"] = s.masterVolume;
        j["sfxVolume"] = s.sfxVolume;
        j["ambientVolume"] = s.ambientVolume;
        j["musicVolume"] = s.musicVolume;
        j["musicRepeat"] = s.musicRepeat;
        nlohmann::json folders = nlohmann::json::array();
        for (const presentation::MusicFolder& f : s.musicFolders)
        {
            folders.push_back({ { "name", f.name }, { "path", f.path } });
        }
        j["musicFolders"] = std::move(folders);
        j["musicFolder"] = s.musicFolder;

        return core::WriteJsonAtomic(path, j);
    }
}
