#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace vaelith::editor::code {

// Higher is a better match. Zero means the candidate should not be offered for this query.
inline int identifierScore(std::string_view query, std::string_view candidate) {
    if (candidate.empty())
        return 0;
    if (query.empty())
        return 1;
    if (query == candidate)
        return 10000;

    auto fold = [](std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (unsigned char c : text)
            if (c != '_')
                out.push_back(char(std::tolower(c)));
        return out;
    };
    auto acronym = [](std::string_view text) {
        std::string out;
        bool boundary = true;
        for (unsigned char c : text) {
            if (c == '_') {
                boundary = true;
                continue;
            }
            if (boundary || std::isupper(c))
                out.push_back(char(std::tolower(c)));
            boundary = false;
        }
        return out;
    };
    const auto foldedQuery = fold(query);
    const auto foldedCandidate = fold(candidate);
    if (foldedQuery.empty())
        return 1;
    if (foldedQuery == foldedCandidate)
        return 9000 - int(candidate.size());
    if (candidate.starts_with(query))
        return 8000 - int(candidate.size() - query.size());
    if (foldedCandidate.starts_with(foldedQuery))
        return 7000 - int(foldedCandidate.size() - foldedQuery.size());

    const auto initials = acronym(candidate);
    if (foldedQuery.size() >= 2 && initials.starts_with(foldedQuery))
        return 6000 - int(initials.size() - foldedQuery.size());

    int index = 0, gaps = 0, streak = 0, best = 0;
    for (char ch : foldedCandidate) {
        if (index < int(foldedQuery.size()) && ch == foldedQuery[index]) {
            ++index;
            best = std::max(best, ++streak);
        } else if (index)
            streak = 0, ++gaps;
    }
    if (index != int(foldedQuery.size()))
        return 0;
    return std::max(1, 2000 + best * 40 - gaps * 8 - int(foldedCandidate.size() - foldedQuery.size()));
}

} // namespace vaelith::editor::code
