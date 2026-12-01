#pragma once
// 한국어 문장 템플릿 도우미: 받침에 따라 조사(이/가, 은/는, 을/를, 과/와)를 고른다.

#include <string>

namespace vc::sim
{
    // UTF-8 문자열의 마지막 글자에 받침이 있는가 (한글이 아니면 false)
    bool HasFinalConsonant(const std::string& utf8);

    // 템플릿의 토큰을 value로 바꾼다. key가 "이름"이면:
    //   {이름} → 리나     {이름이} → 리나가     {이름은} → 리나는
    //   {이름을} → 리나를  {이름과} → 리나와
    std::string FillToken(const std::string& tmpl, const std::string& key, const std::string& value);
}