// A model a mod added to the game, as catalogGet (catalog.cpp) lists it.
#pragma once
#include <cstdint>
#include <string>

struct AddonModel {
    uint64_t key = 0;  // name64 of the name
    std::string name;  // the model's name, as the mod's files give it; empty when it isn't known
};
