#include "App/SaveLoad.h"

#include <ctime>
#include <string>
#include <system_error>

#include "Core/SaveFile.h"

namespace vc::app
{
    namespace
    {
        std::string PathToUtf8(const std::filesystem::path& path)
        {
            const std::u8string s = path.u8string();
            return std::string(s.begin(), s.end());
        }

        std::filesystem::path WithSuffix(const std::filesystem::path& path, const std::string& suffix)
        {
            std::filesystem::path out = path;
            out += suffix;
            return out;
        }

        sim::SaveLoadResult TryLoadCamp(sim::Camp& camp, const std::filesystem::path& path)
        {
            const auto loaded = core::ReadJson(path);
            if (!loaded) return sim::SaveLoadResult::Failed;
            return camp.LoadFromJson(*loaded);   // Loaded가 아니면 camp는 그대로 (새 게임 상태)
        }

        // 옛 형식 세이브: 옮겨 읽지 않고 지운다 (.bak도 같은 시절 것이라 함께). 새 게임이 그 자리에 저장된다
        void DiscardOutdatedSaves(const std::filesystem::path& savePath, const std::filesystem::path& backupPath,
            SDL_Window* window)
        {
            std::error_code ec;
            std::filesystem::remove(savePath, ec);
            std::filesystem::remove(backupPath, ec);
            SDL_Log("[세이브] 옛 형식 세이브 → 지우고 새로 시작");
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Visibon Camp",
                "이전 버전의 세이브 파일이라 지우고 새 캠프로 시작합니다.", window);
        }
    }

    // 세이브 불러오기
    //  성공 → save.json.bak에 복사해 둔다 (마지막으로 잘 읽힌 세이브)
    //  옛 형식 → 지우고 새 게임 (DiscardOutdatedSaves)
    //  실패 → 깨진 파일을 save.json.broken-<시각>으로 보관 (덮어쓰지 않음) → .bak으로 다시 시도
    //         → 그래도 안 되면 새 게임. 어느 쪽이든 알림 창으로 알린다 (조용히 새로 시작하지 않게)
    void LoadCampOrBackup(sim::Camp& camp, const std::filesystem::path& savePath, SDL_Window* window)
    {
        const std::filesystem::path backupPath = WithSuffix(savePath, ".bak");
        std::error_code ec;
        const bool hasSave = std::filesystem::exists(savePath, ec);
        const bool hasBackup = std::filesystem::exists(backupPath, ec);
        if (!hasSave && !hasBackup) return;   // 처음 하는 게임

        const sim::SaveLoadResult result = hasSave ? TryLoadCamp(camp, savePath) : sim::SaveLoadResult::Failed;
        if (result == sim::SaveLoadResult::Outdated)
        {
            DiscardOutdatedSaves(savePath, backupPath, window);
            return;
        }
        if (result == sim::SaveLoadResult::Loaded)
        {
            std::filesystem::copy_file(savePath, backupPath, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) SDL_Log("[세이브] 백업 실패: %s", ec.message().c_str());
            const long long awaySec = static_cast<long long>(sim::NowSec() - camp.GetLastSeenTime());
            SDL_Log("[세이브] 불러옴 (자리 비운 시간 %lld초)", awaySec);
            return;
        }

        // 읽지 못한 세이브는 지우지 않고 시각을 붙여 따로 둔다 (다음 실패가 덮어쓰지 않게)
        std::string keptNote;
        if (hasSave)
        {
            char stamp[32] = "unknown";
            const std::time_t t = std::time(nullptr);
            std::tm local{};
            if (localtime_s(&local, &t) == 0) std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
            const std::filesystem::path broken = WithSuffix(savePath, std::string(".broken-") + stamp);
            std::filesystem::copy_file(savePath, broken, std::filesystem::copy_options::overwrite_existing, ec);
            keptNote = ec ? std::string("\n\n(원래 파일을 따로 보관하지 못했습니다)")
                          : "\n\n원래 파일은 지우지 않고 보관해 두었습니다:\n" + PathToUtf8(broken);
        }

        const sim::SaveLoadResult backupResult = hasBackup ? TryLoadCamp(camp, backupPath) : sim::SaveLoadResult::Failed;
        if (backupResult == sim::SaveLoadResult::Outdated)
        {
            DiscardOutdatedSaves(savePath, backupPath, window);   // 깨진 save.json은 위에서 .broken으로 보관했다
            return;
        }
        if (backupResult == sim::SaveLoadResult::Loaded)
        {
            SDL_Log("[세이브] save.json을 읽지 못해 save.json.bak으로 불러옴");
            const std::string message = "세이브 파일을 읽지 못해, 마지막으로 정상이던 백업에서 불러왔습니다.\n"
                "그 뒤에 한 진행은 빠져 있을 수 있습니다." + keptNote;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Visibon Camp", message.c_str(), window);
            return;
        }

        SDL_Log("[세이브] 불러오기 실패 → 새로 시작");
        const std::string message = "세이브 파일을 읽지 못해 새 캠프로 시작합니다.\n"
            "더 새로운 버전에서 저장했거나 파일이 손상되었을 수 있습니다." + keptNote;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Visibon Camp", message.c_str(), window);
    }
}
