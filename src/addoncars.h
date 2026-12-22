// The add-on cars the game has registered (B73, addoncars.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct AddonCar {
    uint64_t key = 0;  // name64 of the name
    std::string name;  // the model's name, as the mod's files give it
};
// Every add-on car the game knows now, by name. Empty while the game starts, and on a build where its car list isn't found
// (ViceHook.log says so). Reads the game's memory only, with checked reads. Any thread.
std::vector<AddonCar> addonCars();
// At the start, after MinHook: a car the game has no place for is left out instead of stopping the game. True when both hooks
// are on. False: neither is, and ViceHook.log says why.
bool addonCarsStart();
// Each frame on the game's thread: says on screen how many cars were left out, when there are new ones.
void addonCarsTick();
