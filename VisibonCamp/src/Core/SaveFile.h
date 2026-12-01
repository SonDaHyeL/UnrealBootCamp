#pragma once
// JSON 파일 읽기/쓰기. 쓰기는 "임시 파일 -> 전체 저장 후 교체" 방식으로 세이브 손상을 막는다.

#include <filesystem>
#include <optional>

#include <nlohmann/json.hpp>


namespace vc::core {
    // path.tmp 에 다 쓴 뒤 path로 교체. 실패하면 false (기존 파일은 그대로)
    bool WriteJsonAtomic(const std::filesystem::path& path, const nlohmann::json& j);

    // 파일이 없거나 JSON이 깨졌으면 nullopt
    std::optional<nlohmann::json> ReadJson(const std::filesystem::path& path);
}