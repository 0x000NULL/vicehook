// For ViceHook's loaders (xinput1_4.cpp, proxy.cpp), included before anything else, outside any namespace.
#ifdef VH_NO_CRT
// The compiler turns a copy loop into a call to memcpy, and a clear into memset. With no runtime they are these two,
// which the optimizer must leave alone or each would call itself.
extern "C" {
#pragma function(memcpy, memset)
#pragma optimize("", off)
void* __cdecl memcpy(void* to, const void* from, size_t n) {
    unsigned char* a = static_cast<unsigned char*>(to);
    const unsigned char* b = static_cast<const unsigned char*>(from);
    while (n--) *a++ = *b++;
    return to;
}
void* __cdecl memset(void* to, int value, size_t n) {
    unsigned char* a = static_cast<unsigned char*>(to);
    while (n--) *a++ = static_cast<unsigned char>(value);
    return to;
}
#pragma optimize("", on)
}
#endif
