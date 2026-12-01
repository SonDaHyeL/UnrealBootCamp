#include "SaveFile.h"

#include <fstream>

namespace vc::core
{
    bool WriteJsonAtomic(const std::filesystem::path& path, const nlohmann::json& j)
    {
        std::filesystem::path tmp = path;
        tmp += ".tmp";   // save.json -> save.json.tmp

        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << j.dump(2);   // 들여쓰기 2칸 -> 메모장으로 열어 보기 쉽게
            out.flush();
            if (!out) return false;   // 디스크 가득 참 등
        }   //블록을 나가면 ofstream 소멸자가 파일을 닫는다 (RAII). 반드시 닫힌 뒤에 교체해야 함

        std::error_code ec;   // 예외 대신 에러 코드로 받는 버전
        std::filesystem::rename(tmp, path, ec);   // 기존 save.json이 있으면 교체된다
        return !ec;
    }

    std::optional<nlohmann::json> ReadJson(const std::filesystem::path& path)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) return std::nullopt;

        // 세 번째 인자 false = 문법 오류여도 예외를 던지지 말고 discarded 값을 돌려준다.
        nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
        if (j.is_discarded()) return std::nullopt;
        return j;
    }
}