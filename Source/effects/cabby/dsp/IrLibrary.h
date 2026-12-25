#pragma once
#ifndef UFX_IRLIBRARY_H      // also guarded by name: several effects carry a copy of this file
#define UFX_IRLIBRARY_H
// JUCE-free helpers for The Sculptor's IR browser: recognises left / right mono files that belong together
// ("Cab_L.wav" + "Cab_R.wav", "Hall Left.wav" + "Hall Right.wav", ...) and collates a folder's files into entries.
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace cabbyirlib
{
inline std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

// Splits a path into folder, file stem (no extension) and extension.
struct PathParts { std::string folder, stem, ext; };
inline PathParts splitPath (const std::string& path)
{
    const auto slash = path.find_last_of ("/\\");
    PathParts p;
    p.folder = slash == std::string::npos ? std::string() : path.substr (0, slash);
    std::string name = slash == std::string::npos ? path : path.substr (slash + 1);
    const auto dot = name.find_last_of ('.');
    p.stem = dot == std::string::npos ? name : name.substr (0, dot);
    p.ext  = dot == std::string::npos ? std::string() : name.substr (dot);
    return p;
}

// Which side a file stem names: 0 = left, 1 = right, -1 = neither. 'base' receives the stem without the side marker.
inline int sideOf (const std::string& stem, std::string& base)
{
    const std::string s = lower (stem);
    static const char* const marks[2][14] = {
        { "_left", "-left", " left", ".left", "(left)", "[left]", "(l)", "[l]", "_l", "-l", " l", ".l", nullptr, nullptr },
        { "_right", "-right", " right", ".right", "(right)", "[right]", "(r)", "[r]", "_r", "-r", " r", ".r", nullptr, nullptr } };
    for (int side = 0; side < 2; ++side)
        for (int i = 0; marks[side][i] != nullptr; ++i)
        {
            const std::string m = marks[side][i];
            if (s.size() > m.size() && s.compare (s.size() - m.size(), m.size(), m) == 0)
            {
                base = stem.substr (0, stem.size() - m.size());
                while (! base.empty() && (base.back() == ' ' || base.back() == '_' || base.back() == '-')) base.pop_back();
                if (base.empty()) continue;
                return side;
            }
        }
    base = stem;
    return -1;
}

// One item in the IR list: a single file (mono or stereo), or a left / right pair.
struct Entry
{
    std::string name;          // shown in the list: "Cab (L+R)", "Hall"
    std::string folder;        // where it lives (for grouping by sub-folder)
    std::string left, right;   // right is empty for a single file
    bool isPair() const { return ! right.empty(); }
};

// Collates files: pairs whose stems differ only in a left / right marker (same folder) become one entry; a left or right file
// without its partner stays on its own. The result is sorted by folder, then name.
inline std::vector<Entry> collate (const std::vector<std::string>& paths)
{
    std::map<std::string, std::string> lefts, rights;          // key: lower(folder) + '|' + lower(base)
    std::map<std::string, std::string> baseNames;
    std::vector<Entry> out;
    for (const auto& p : paths)
    {
        const auto parts = splitPath (p);
        std::string base;
        const int side = sideOf (parts.stem, base);
        if (side < 0) { out.push_back ({ parts.stem, parts.folder, p, {} }); continue; }
        const auto key = lower (parts.folder) + "|" + lower (base);
        (side == 0 ? lefts : rights)[key] = p;
        baseNames[key] = base;
    }
    for (const auto& [key, l] : lefts)
    {
        const auto r = rights.find (key);
        const auto folder = splitPath (l).folder;
        if (r != rights.end()) { out.push_back ({ baseNames[key] + " (L+R)", folder, l, r->second }); rights.erase (r); }
        else out.push_back ({ splitPath (l).stem, folder, l, {} });
    }
    for (const auto& [key, r] : rights) out.push_back ({ splitPath (r).stem, splitPath (r).folder, r, {} });

    std::sort (out.begin(), out.end(), [] (const Entry& a, const Entry& b)
    {
        const auto fa = lower (a.folder), fb = lower (b.folder);
        return fa != fb ? fa < fb : lower (a.name) < lower (b.name);
    });
    return out;
}

// The partner of a left or right file among 'siblings' (same folder), or empty.
inline std::string partnerOf (const std::string& path, const std::vector<std::string>& siblings)
{
    const auto me = splitPath (path);
    std::string base;
    const int side = sideOf (me.stem, base);
    if (side < 0) return {};
    for (const auto& s : siblings)
    {
        const auto o = splitPath (s);
        std::string b;
        if (lower (o.folder) == lower (me.folder) && sideOf (o.stem, b) == 1 - side && lower (b) == lower (base)) return s;
    }
    return {};
}
}
#endif
