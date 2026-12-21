// ViceMenu's runtime lookup for the generated preview keys.
#pragma once
#include "settings.h"
#include "nativepictures.h"
#include <map>

namespace vm {
namespace native {
template <size_t N> inline uint64_t lookup(const Binding (&rows)[N], uint64_t id) {
    const auto* it = std::lower_bound(rows, rows + N, id, [](const Binding& b, uint64_t k) { return b.row < k; });
    return it != rows + N && it->row == id ? it->texture : 0;
}

inline uint64_t picture(const Preview& p) {
    switch (p.kind) {
    case Preview::Vehicle: return lookup(vehicles, p.key);
    case Preview::Animal: return lookup(animals, p.key);
    case Preview::Prop: return lookup(props, p.key);
    case Preview::Weapon: return lookup(inventory, p.key);
    case Preview::Rim: return lookup(rims, p.key);
    default: return 0;
    }
}

// Only known animal keys get a row preview. Never request pictures for human peds.
inline Preview animal(uint64_t key, const char* name = nullptr) {
    return lookup(animals, key) ? Preview{Preview::Animal, key, name} : Preview{};
}

// See createTexture in sdk/inc/main.h. Retry -2 on the next frame.
// Cache misses, but allow a later request if the game folder was not ready yet.
class Requests {
    std::map<uint64_t, ULONGLONG> missing;
public:
    template<class Load> int get(const Preview& p, Load load) {
        const auto key = picture(p);
        if (!key) return -1;
        if (auto it = missing.find(key); it != missing.end()) {
            if (GetTickCount64() < it->second) return -1;
            missing.erase(it);
        }
        char name[48];
        snprintf(name, sizeof name, "game-preview:%c/%016llx", (p.kind == Preview::Vehicle || p.kind == Preview::Animal) ? 'v' : 'i',
                 (unsigned long long)key);
        const int id = load(name);
        if (id == -1) missing[key] = GetTickCount64() + 30000;
        return id;
    }
};
}  // namespace native
}  // namespace vm
