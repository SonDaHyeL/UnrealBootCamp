#pragma once
// 내 음악 폴더: 사용자가 설정에서 고른 폴더에서 틀 수 있는 곡 파일을 찾는다 (SDL 없이 순수 C++).
// 경로는 모두 UTF-8 문자열 (한글 폴더 · 파일 이름도 안전하게).

#include <string>
#include <vector>

namespace vc::app
{
    // 틀 수 있는 확장자 (SDL_mixer가 읽을 수 있는 것: vcpkg.json의 sdl3-mixer 기능과 맞춘다)
    inline constexpr const char* kMusicExtensionsText = "mp3 · ogg · wav";

    // 폴더와 그 하위 폴더에서 곡 파일을 찾는다 (경로 순으로 정렬, 많아도 limit개까지).
    // 폴더가 없거나 읽을 수 없으면 빈 목록
    std::vector<std::string> FindMusicFiles(const std::string& folderUtf8, size_t limit = 5000);

    // 폴더 경로의 마지막 이름 ("D:/음악/잔잔한 피아노" → "잔잔한 피아노"). 별명의 처음 값
    std::string FolderDisplayName(const std::string& folderUtf8);
}
