#include "KoreanText.h"

#include <cstdint>

namespace vc::sim
{
    namespace
    {
        // UTF-8 문자열의 마지막 글자를 유니코드 코드포인트로 읽는다. 실패하면 0
        // UTF-8: 한글 한 글자 = 3바이트 (1110xxxx 10xxxxxx 10xxxxxx)
        std::uint32_t LastCodePoint(const std::string& s)
        {
            if (s.empty()) return 0;

            // 뒤에서부터 "이어지는 바이트(10xxxxxx)"를 건너뛰어 마지막 글자의 첫 바이트를 찾는다
            size_t i = s.size() - 1;
            while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;

            const unsigned char c0 = static_cast<unsigned char>(s[i]);
            const size_t len = s.size() - i;
            if (len == 1) return c0;
            if (len == 2) return ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            if (len == 3) return ((c0 & 0x0Fu) << 12)
                | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6)
                | (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
            return 0;
        }

        void ReplaceAll(std::string& s, const std::string& from, const std::string& to)
        {
            size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::string::npos)
            {
                s.replace(pos, from.size(), to);
                pos += to.size();   // 바꾼 글자 뒤부터 다시 찾기 (무한 반복 방지)
            }
        }
    }

    bool HasFinalConsonant(const std::string& utf8)
    {
        const std::uint32_t cp = LastCodePoint(utf8);
        if (cp < 0xAC00 || cp > 0xD7A3) return false;   // 한글 음절('가'~'힣') 범위 밖
        // 한글 음절 = 0xAC00 + (초성*21 + 중성)*28 + 종성. 종성 0 = 받침 없음
        return (cp - 0xAC00) % 28 != 0;
    }

    std::string FillToken(const std::string& tmpl, const std::string& key, const std::string& value)
    {
        struct Josa { const char* token; const char* withFinal; const char* withoutFinal; };
        static const Josa kJosa[] = {
            { "이", "이", "가" },
            { "은", "은", "는" },
            { "을", "을", "를" },
            { "과", "과", "와" },
        };

        const bool hasFinal = HasFinalConsonant(value);
        std::string s = tmpl;
        for (const Josa& j : kJosa)
        {
            ReplaceAll(s, "{" + key + j.token + "}", value + (hasFinal ? j.withFinal : j.withoutFinal));
        }
        ReplaceAll(s, "{" + key + "}", value);   // 조사 없는 토큰
        return s;
    }
}