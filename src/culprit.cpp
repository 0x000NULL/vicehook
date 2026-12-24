// The culprit search's rules (src/culprit.h).
#include "culprit.h"

#include <cstdlib>
#include <cstring>

namespace {
bool in(const std::vector<std::string>& list, const std::string& mod) {
    for (const std::string& s : list)
        if (_stricmp(s.c_str(), mod.c_str()) == 0) return true;
    return false;
}

// One suspect is left. The last bad launch is what points at it, and any crash counts as one, so a crash alone has to
// come back with that suspect on.
void found(Culprit& c) {
    if (c.chance) c.again = true;
    else c.end = CulpritEnd::found;
}
}  // namespace

Culprit culpritBegin(const std::vector<std::string>& mods) {
    Culprit c;
    c.suspects = mods;
    c.round = mods.empty() ? 0 : 1;
    return c;
}

// One suspect left is not proof yet. If no launch ever went well, the last one runs without it: the fault may not be a
// mod's at all. If none ever went badly, the last one runs with it: the problem may simply not have come back.
std::vector<std::string> culpritOn(const Culprit& c) {
    if (c.end != CulpritEnd::searching) return {};
    if (c.suspects.size() == 1) return c.good ? c.suspects : std::vector<std::string>{};
    return {c.suspects.begin(), c.suspects.begin() + static_cast<std::ptrdiff_t>(c.suspects.size() / 2)};
}

bool culpritHolds(const Culprit& c, const std::string& mod) {
    if (!c.round || c.end != CulpritEnd::searching) return false;
    return in(c.dropped, mod) || (in(c.suspects, mod) && !in(culpritOn(c), mod));
}

void culpritAnswer(Culprit& c, bool happened, bool crash) {
    if (!c.round || c.end != CulpritEnd::searching || c.suspects.empty()) return;
    c.round++;
    if (c.again) {
        c.end = happened ? CulpritEnd::found : CulpritEnd::once;
        return;
    }
    if (happened) c.chance = crash;
    if (c.suspects.size() == 1) {  // the last check, with or without it
        const bool with = c.good;
        (happened ? c.bad : c.good) = true;
        if (with == happened) found(c);
        else c.end = with ? CulpritEnd::notAgain : CulpritEnd::noMod;
        return;
    }
    const std::ptrdiff_t half = static_cast<std::ptrdiff_t>(c.suspects.size() / 2);
    if (happened) {
        c.dropped.insert(c.dropped.end(), c.suspects.begin() + half, c.suspects.end());
        c.suspects.erase(c.suspects.begin() + half, c.suspects.end());
    } else {
        c.cleared.insert(c.cleared.end(), c.suspects.begin(), c.suspects.begin() + half);
        c.suspects.erase(c.suspects.begin(), c.suspects.begin() + half);
    }
    (happened ? c.bad : c.good) = true;
    if (c.suspects.size() == 1 && c.good && c.bad) found(c);
}

int culpritLeft(const Culprit& c) {
    if (!c.round || c.end != CulpritEnd::searching) return 0;
    int n = c.good && c.bad ? 0 : 1;
    for (size_t left = c.suspects.size(); left > 1; left -= left / 2) n++;
    const bool sure = c.suspects.size() == 1 && !c.good && !c.chance;  // this one ends it, whatever it does
    return sure ? n : n + 1;  // else a crash may have to be checked once more
}

// One "word|value" a line. The crash filter only ever adds a "crashed|ROUND" line at the end, so the last one counts.
std::string culpritText(const Culprit& c) {
    std::string s = "round|" + std::to_string(c.round) + "\nran|" + std::to_string(c.ran) + "\ncrashed|" +
                    std::to_string(c.crashed) + "\ngood|" + (c.good ? "1" : "0") + "\nbad|" + (c.bad ? "1" : "0") +
                    "\nchance|" + (c.chance ? "1" : "0") + "\nagain|" + (c.again ? "1" : "0") + "\n";
    for (const std::string& m : c.suspects) s += "suspect|" + m + "\n";
    for (const std::string& m : c.cleared) s += "cleared|" + m + "\n";
    for (const std::string& m : c.dropped) s += "dropped|" + m + "\n";
    return s;
}

Culprit culpritRead(const std::string& text) {
    Culprit c;
    for (size_t a = 0; a < text.size();) {
        size_t end = text.find('\n', a);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(a, end - a);
        a = end + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t bar = line.find('|');
        if (bar == std::string::npos || bar + 1 == line.size()) continue;
        const std::string k = line.substr(0, bar), v = line.substr(bar + 1);
        if (k == "round") c.round = atoi(v.c_str());
        else if (k == "ran") c.ran = atoi(v.c_str());
        else if (k == "crashed") c.crashed = atoi(v.c_str());
        else if (k == "good") c.good = v == "1";
        else if (k == "bad") c.bad = v == "1";
        else if (k == "chance") c.chance = v == "1";
        else if (k == "again") c.again = v == "1";
        else if (k == "suspect") c.suspects.push_back(v);
        else if (k == "cleared") c.cleared.push_back(v);
        else if (k == "dropped") c.dropped.push_back(v);
    }
    if (c.round < 1 || c.suspects.empty()) return {};
    return c;
}
