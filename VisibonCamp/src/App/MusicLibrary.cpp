#include "App/MusicLibrary.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "Core/Paths.h"

namespace vc::app
{
    namespace
    {
        bool IsMusicFile(const std::filesystem::path& path)
        {
            std::string ext = core::PathToUtf8(path.extension());
            std::transform(ext.begin(), ext.end(), ext.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".mp3" || ext == ".ogg" || ext == ".wav";
        }
    }

    std::vector<std::string> FindMusicFiles(const std::string& folderUtf8, size_t limit)
    {
        std::vector<std::string> files;
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path root = core::PathFromUtf8(folderUtf8);
        if (!fs::is_directory(root, ec)) return files;

        // 읽을 수 없는 하위 폴더(권한)는 건너뛰고, 오류가 나도 찾은 데까지는 쓴다
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        const fs::recursive_directory_iterator end;
        while (!ec && it != end && files.size() < limit)
        {
            std::error_code fileEc;
            if (it->is_regular_file(fileEc) && !fileEc && IsMusicFile(it->path()))
            {
                files.push_back(core::PathToUtf8(it->path()));
            }
            it.increment(ec);
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    std::string FolderDisplayName(const std::string& folderUtf8)
    {
        std::filesystem::path path = core::PathFromUtf8(folderUtf8);
        if (!path.has_filename()) path = path.parent_path();   // "D:/음악/" → "D:/음악"
        std::string name = core::PathToUtf8(path.filename());
        if (name.empty()) name = folderUtf8;                   // "D:/" 같은 드라이브 자체
        return name;
    }
}
