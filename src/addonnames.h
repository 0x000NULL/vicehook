// The names the installed vicerpf mods give the cars and peds they add (addonnames.cpp).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

struct PackModel {
    std::string name;   // the model's name
    std::string shown;  // the name to show in a list; empty when the mod gives none
};
using PackModels = std::unordered_map<uint64_t, PackModel>;  // by the name's name64

// The models in LIST ("cars" or "peds") of every installed mod's vicerpf-mod.json. Of two mods that name the same model, the
// one later in the load order wins. Empty when vicerpf has installed nothing. Never null. Any thread, no lock held while it
// reads or logs.
std::shared_ptr<const PackModels> packModels(const char* list);
