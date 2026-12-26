// Whose ViceHook.dll is running: this project's, or another project's file with the same name and other functions.
#pragma once
#include <windows.h>

#include <cstdint>
#include <string_view>

// TRUE when HOST, a loaded ViceHook.dll that gives VERSION (0xMMmmpp), is this project's. Its version info names the
// publisher since 0.10.0 (src/versioninfo.rch). Most older ones have no version info, so without it VERSION says.
inline bool ourHook(HMODULE host, uint32_t version) {
    const HRSRC info = FindResourceW(host, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));  // 16: RT_VERSION
    const HGLOBAL held = info ? LoadResource(host, info) : nullptr;
    const auto* text = static_cast<const wchar_t*>(held ? LockResource(held) : nullptr);
    if (!text) return version < 0x000A00;
    const std::wstring_view all(text, SizeofResource(host, info) / sizeof(wchar_t));
    return all.find(L"the ViceHook contributors") != all.npos;
}
