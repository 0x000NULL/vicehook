// The culprit search (B67): which mod causes a problem, found by halving. Each launch runs the mods already cleared
// plus half of the suspects, and "it happened" or "it didn't" picks the half that is left. The other half stays off after
// "it happened": it may hold a second mod with the same fault. Only the rules and the text of ViceHook-culprit.txt are
// here, with no Windows in them: src/modguard.cpp reads the file and holds the mods back.
#pragma once
#include <string>
#include <vector>

enum class CulpritEnd {
    searching,
    found,     // suspects[0] is at fault
    noMod,     // it happens with every suspect off as well
    notAgain,  // it never happened, with every mod on in the last launch
    once,      // it rests on one crash or hang that didn't come back: that may be the game's or a driver's, so no mod is named
};

struct Culprit {
    std::vector<std::string> suspects;  // "Foo.asi", or "scripts\foo" for a Lua mod
    std::vector<std::string> cleared;   // shown to be fine: on in every launch from then on
    std::vector<std::string> dropped;   // off in every launch until the search ends
    int round = 0;                      // 1 for the first launch; 0: no search
    int ran = 0;                        // the last round a launch has run: a round can't be answered before that
    int crashed = 0;                    // the round the game crashed in: it counts as "it happened"
    bool good = false, bad = false;     // whether any launch so far went well, or badly
    bool chance = false;                // the last bad launch only crashed, hung or closed: nobody saw the problem itself
    bool again = false;                 // this launch checks the last suspect once more because of that
    CulpritEnd end = CulpritEnd::searching;
};

Culprit culpritBegin(const std::vector<std::string>& mods);
std::vector<std::string> culpritOn(const Culprit& c);         // the suspects this round runs
bool culpritHolds(const Culprit& c, const std::string& mod);  // whether MOD is off this round (a mod it doesn't know is on)
// Moves on to the next round, or to an end. CRASH: the launch crashed, hung or closed, which can be chance.
void culpritAnswer(Culprit& c, bool happened, bool crash = false);
int culpritLeft(const Culprit& c);                            // at most this many launches to go, this one included

std::string culpritText(const Culprit& c);
Culprit culpritRead(const std::string& text);  // round 0 when TEXT is no search
