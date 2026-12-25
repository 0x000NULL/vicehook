// Reads of the game's own memory that give false instead of crashing when the memory isn't there.
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstring>

inline bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(const uint8_t* at, T* out) { return rd(static_cast<const void*>(at), out, sizeof(T)); }
