// A native's Hash argument as its cell, for the script hosts (ViceLua, ViceJS). Most hashes have 32 bits and go in as the
// SDK pushes them, also one that a mod writes as a negative number. A model's key has 64 bits and goes in whole. A key
// with its top bit set is negative in Lua too, so what counts is the range and not the sign.
#pragma once
#include <cstdint>

namespace vm {

inline uint64_t hashCell(int64_t v) { return v >= INT32_MIN && v <= INT64_C(0xFFFFFFFF) ? static_cast<uint32_t>(v) : static_cast<uint64_t>(v); }

}  // namespace vm
