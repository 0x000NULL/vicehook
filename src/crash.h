// crash.cpp: ViceHook-crash.txt when the game dies of an exception nothing handled.
#pragma once
#include <string>

// Writes the report to PATH on a crash; EXTRA (may be null) adds lines: the plugins and the last natives.
void crashReportStart(const std::wstring& path, std::string (*extra)());
