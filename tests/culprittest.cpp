// The culprit search (src/culprit.h) over made-up mod sets: every mod in turn at fault, none at fault, a pair that only
// fails together, a pair that each fail alone, a problem that never comes back, and answers that came from a crash alone.
// build/Release/culprittest.exe
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../src/culprit.h"

int g_failed;
void expect(bool ok, const std::string& what) {
    if (!ok) g_failed++;
    if (!ok || what[0] != ' ') printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
}
using Mods = std::vector<std::string>;
bool has(const Mods& m, const std::string& s) { return std::find(m.begin(), m.end(), s) != m.end(); }

struct Run { Culprit c; int launches = 0; bool fits = true; size_t lastOn = 0; };
// Plays a search to its end. FAILS says whether the problem shows with the mods that are on, CRASH that it is a crash,
// which answers by itself. The state goes through the text of its file between launches, as in the game.
Run play(const Mods& mods, const std::function<bool(const Mods&)>& fails, bool crash = false) {
    Run r{culpritBegin(mods)};
    const int most = culpritLeft(r.c);
    while (r.c.end == CulpritEnd::searching && r.launches < 50) {
        r.c = culpritRead(culpritText(r.c));
        Mods on;
        for (const std::string& m : mods)
            if (!culpritHolds(r.c, m)) on.push_back(m);
        for (const std::string& m : r.c.cleared) r.fits &= has(on, m);
        r.launches++;
        r.lastOn = on.size();
        culpritAnswer(r.c, fails(on), crash);
    }
    r.fits &= r.launches <= most && r.c.end != CulpritEnd::searching;
    return r;
}

int main() {
    int longest = 0;
    bool each = true, none = true, never = true, pair = true, either = true, real = true, chance = true;
    int eitherWrong = 0, eitherAll = 0;
    for (int n = 1; n <= 33; n++) {
        Mods mods;
        for (int i = 0; i < n; i++) mods.push_back(i % 2 ? "scripts\\mod " + std::to_string(i) : "Mod" + std::to_string(i) + ".asi");
        for (const std::string& bad : mods) {
            const Run r = play(mods, [&](const Mods& on) { return has(on, bad); });
            each &= r.fits && r.c.end == CulpritEnd::found && r.c.suspects == Mods{bad};
            longest = (std::max)(longest, r.launches);
            const Run crashes = play(mods, [&](const Mods& on) { return has(on, bad); }, true);
            real &= crashes.fits && crashes.c.end == CulpritEnd::found && crashes.c.suspects == Mods{bad};
        }
        for (int at = 1; at <= 8 && n > 1; at++) {  // nothing is wrong, but start AT crashes once
            int now = 0;
            const Run one = play(mods, [&](const Mods&) { return ++now == at; }, true);
            chance &= one.fits && one.c.end != CulpritEnd::found && one.c.end != CulpritEnd::noMod;
        }
        Run r = play(mods, [](const Mods&) { return true; });
        none &= r.fits && r.c.end == CulpritEnd::noMod && r.lastOn == 0;
        r = play(mods, [](const Mods&) { return false; });
        never &= r.fits && r.c.end == (n == 1 ? CulpritEnd::found : CulpritEnd::notAgain);
        for (int a = 0; a < n; a++)
            for (int b = a + 1; b < n; b++) {
                r = play(mods, [&](const Mods& on) { return has(on, mods[a]) && has(on, mods[b]); });
                pair &= r.fits && r.c.end == CulpritEnd::found && (r.c.suspects[0] == mods[a] || r.c.suspects[0] == mods[b]);
                r = play(mods, [&](const Mods& on) { return has(on, mods[a]) || has(on, mods[b]); });
                const bool ok = r.fits && r.c.end == CulpritEnd::found && (r.c.suspects[0] == mods[a] || r.c.suspects[0] == mods[b]);
                either &= ok;
                if (n == 8) eitherAll++, eitherWrong += !ok;
            }
    }
    printf("  1 to 33 mods: at most %d launches\n", longest);
    expect(each, "whichever mod is at fault, the search names it");
    expect(none, "a problem that is there with every mod off is pinned on no mod");
    expect(never, "a problem that never comes back is pinned on no mod");
    expect(pair, "of two mods that only fail together, one of the two is named");
    printf("  8 mods, two that each fail alone: %d of %d pairs end wrong\n", eitherWrong, eitherAll);
    expect(either, "of two mods that each fail alone, one of the two is named");
    expect(real, "a mod that crashes the game every time it is on is named");
    expect(chance, "one crash by chance, at any start, names no mod");
    expect(longest <= 7, "33 mods take at most 7 launches");

    Culprit c = culpritBegin({"A.asi", "B.asi", "C.asi", "D.asi"});
    expect(!culpritHolds(c, "a.ASI") && culpritHolds(c, "c.asi") && !culpritHolds(c, "New.asi"),
           "half are held back, whatever the case of the name, and a mod added since stays on");
    c = culpritRead(culpritText(c) + "crashed|1\n");
    expect(c.crashed == 1 && c.round == 1 && c.suspects.size() == 4, "the line the crash filter adds is read back");
    expect(!culpritRead("").round && !culpritRead("round|x\nsuspect|A.asi").round && !culpritRead("round|2\n").round &&
               !culpritBegin({}).round,
           "an empty or broken file, or no mods, is no search");
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
