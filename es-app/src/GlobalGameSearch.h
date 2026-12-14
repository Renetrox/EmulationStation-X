#pragma once
#include <string>
#include <sstream>

// No filesystem or network access. Keep UTF-8 bytes intact; ASCII case folding
// works for typical ROM titles without invoking locale-dependent signed-char UB.
namespace GlobalGameSearch
{
inline std::string fold(std::string value)
{
    for (char& c : value)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

// Lower score is better. Negative means no match. Prefer displayed titles.
inline int score(const std::string& title, const std::string& filename,
                 const std::string& query)
{
    const auto q = fold(query);
    if (q.empty()) return -1;
    const auto name = fold(title);
    const auto file = fold(filename);
    if (name == q) return 0;
    if (name.compare(0, q.size(), q) == 0) return 1;
    if (name.find(q) != std::string::npos) return 2;
    std::istringstream words(q);
    std::string word;
    bool allInTitle = true;
    while (words >> word)
    {
        if (name.find(word) == std::string::npos)
        {
            allInTitle = false;
            if (file.find(word) == std::string::npos) return -1;
        }
    }
    return allInTitle ? 3 : 4;
}
}
