// The add-on peds the game has registered (B73, addonpeds.cpp).
#pragma once
#include <vector>

#include "addonmodel.h"

// Every add-on ped the game knows now, by name, those without a known name last. Empty while the game starts, and on a build
// where its ped code isn't found (ViceHook.log says so). Reads the game's memory only, with checked reads. Any thread.
std::vector<AddonModel> addonPeds();
// At the start, after MinHook: a ped pack the game has no room for is left out whole instead of stopping the game. True when
// the hook is on. False: ViceHook.log says why it isn't.
bool addonPedsStart();
// Each frame on the game's thread: says on screen that a pack was left out.
void addonPedsTick();
