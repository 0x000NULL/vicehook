// B64, mod data in story saves: ViceHook's own file for one save (savedata.cpp). Needs no game: tests/selftest.cpp runs it.
#pragma once
#include "savelog.h"

// The file's bytes: "VHSD", version, the save's whole key, its slot, the names with their data, a checksum over all of it.
std::string saveDataEncode(const SaveKey& key, const std::string& slot, const SaveSession::Set& set);
// "" and the set in OUT, or the reason, with OUT empty: cut short, damaged, from a newer ViceHook, or another save's file.
std::string saveDataDecode(const std::string& bytes, const SaveKey& key, SaveSession::Set* out);
// DIR\<the tag's first 32 hex digits>.vhsave
std::wstring saveDataPath(const std::wstring& dir, const SaveKey& key);
// Makes DIR when it isn't there. The bytes go in a .tmp first, which then takes the file's place: a failure ("" is none)
// leaves what was there. Nothing deletes old files yet.
std::string saveDataWrite(const std::wstring& dir, const SaveKey& key, const std::string& slot, const SaveSession::Set& set);
// As saveDataDecode. No file is no error: that save has no data.
std::string saveDataRead(const std::wstring& dir, const SaveKey& key, SaveSession::Set* out);
