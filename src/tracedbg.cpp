// W14 research only, never for main: the native tracer from a part (trace find / trace count / stop), with what it
// wrote to ViceTrace.log since the start handed back.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace {
long long g_from = 0;
long long sizeOfLog() {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW((vhDir() + L"\\ViceTrace.log").c_str(), GetFileExInfoStandard, &a)) return 0;
    return (static_cast<long long>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}
}  // namespace

VH_API int traceDbg(const char* cmd, char* out, int cap) {
    std::string c = cmd ? cmd : "", r;
    if (!c.compare(0, 5, "find ")) {
        g_from = sizeOfLog();
        std::istringstream in(c.substr(5));
        std::vector<std::string> v;
        for (std::string w; in >> w;) v.push_back(w);
        r = traceFindStart(v);
    } else if (!c.compare(0, 3, "on ")) {
        g_from = sizeOfLog();
        std::istringstream in(c.substr(3));
        for (std::string w; in >> w;) r += traceNatives(w) + "; ";
    } else if (c == "count") {
        g_from = sizeOfLog();
        r = traceCountStart(300);
    } else if (c == "stop") {
        r = traceStop() + "\n";
        FILE* f = _wfsopen((vhDir() + L"\\ViceTrace.log").c_str(), L"rb", _SH_DENYNO);
        if (f) {
            _fseeki64(f, g_from, SEEK_SET);
            char b[4096];
            size_t n;
            while ((n = fread(b, 1, sizeof(b), f)) > 0 && r.size() < 60000) r.append(b, n);
            fclose(f);
        }
    }
    if (out && cap > 0) snprintf(out, cap, "%s", r.c_str());
    return static_cast<int>(r.size());
}
