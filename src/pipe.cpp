// The control pipe (docs/CONSOLE.md "Control pipe"): off unless ViceHook.ini has [pipe] on = 1. Then
// \\.\pipe\ViceHook takes console lines, one per line, from programs of the same Windows user on this PC (an editor, a
// macro pad, a script), runs each in the console's script as if typed into ViceHook's console, so natives work, the
// console open or not ("pad" and "key" at once, on the pipe's thread, as they only set input), and answers each with one
// line of JSON: {"ok":true,"lines":["..."]}. ok is false when a line it printed was an error.
// [pipe] name = gives it another name, for a second game on the same PC.
#include <windows.h>

#include <sddl.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core.h"

namespace {
struct Request {
    std::string line, reply;
    bool done = false;
};
std::mutex g_lock;
std::condition_variable g_doneCv;
std::deque<Request*> g_queue;
std::atomic<bool> g_stop{false};

std::string json(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += static_cast<char>(c);
        else if (c < 0x20) {
            char b[8];
            snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else o += static_cast<char>(c);
    }
    return o + "\"";
}

// One client after another; each line it sends waits for the tick to run it. The thread owns its pipe's name.
DWORD WINAPI serve(void* arg) {
    const std::unique_ptr<std::wstring> name(static_cast<std::wstring*>(arg));
    // Only this Windows user: the pipe's owner (OW), no one else, and never from another PC.
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;OW)", SDDL_REVISION_1, &sd, nullptr) || !sd) {
        vhLog("pipe: %ls could not be secured (%lu)", name->c_str(), GetLastError());
        return 0;
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), sd, FALSE};
    for (bool said = false; !g_stop;) {
        HANDLE pipe = CreateNamedPipeW(name->c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                       PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                       64 * 1024, 64 * 1024, 0, &sa);
        if (pipe == INVALID_HANDLE_VALUE) {
            const DWORD e = GetLastError();
            vhLog("pipe: %ls could not be made (%lu)%s", name->c_str(), e,
                  e == ERROR_PIPE_BUSY || e == ERROR_ACCESS_DENIED
                      ? ": another program has that name, a second game most likely. Give this one its own: [pipe] name = in ViceHook.ini"
                      : "");
            break;
        }
        if (!said) vhLog("pipe: listening on %ls ([pipe] on = 1 in ViceHook.ini)", name->c_str()), said = true;
        // ERROR_NO_DATA: the program sent its lines and closed before this call. They are still in the pipe.
        if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED || GetLastError() == ERROR_NO_DATA) {
            std::string buf;
            bool tooLong = false;
            char chunk[4096];
            DWORD n;
            while (!g_stop && ReadFile(pipe, chunk, sizeof(chunk), &n, nullptr) && n) {
                buf.append(chunk, n);
                for (size_t nl; (nl = buf.find('\n')) != std::string::npos;) {
                    if (tooLong) {
                        buf.erase(0, nl + 1);
                        tooLong = false;
                        const std::string reply = "{\"ok\":false,\"lines\":[\"a line is at most 4096 bytes\"]}\n";
                        DWORD w;
                        WriteFile(pipe, reply.data(), static_cast<DWORD>(reply.size()), &w, nullptr);
                        continue;
                    }
                    Request r;
                    r.line = buf.substr(0, nl);
                    if (!r.line.empty() && r.line.back() == '\r') r.line.pop_back();
                    buf.erase(0, nl + 1);
                    std::string text;
                    bool ok = false;
                    bool stopped = false;
                    if (r.line.size() > 4096) r.reply = "{\"ok\":false,\"lines\":[\"a line is at most 4096 bytes\"]}";
                    else if (consolePress(r.line, &text, &ok)) {  // input state only: answered here, scripts held or not
                        vhLog("pipe: %s: %s", r.line.c_str(), text.c_str());
                        r.reply = std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"lines\":[" + json(text) + "]}";
                    } else {
                        std::unique_lock<std::mutex> lock(g_lock);
                        g_queue.push_back(&r);
                        // The pause menu holds the scripts: a line no script took within 10 s is taken back unrun, so
                        // one native sent then doesn't block the pipe for the "pad" press that would close the menu
                        g_doneCv.wait_for(lock, std::chrono::seconds(10), [&] { return r.done || g_stop.load(); });
                        if (!r.done) {
                            auto it = std::find(g_queue.begin(), g_queue.end(), &r);
                            if (it != g_queue.end()) {
                                g_queue.erase(it);
                                if (g_stop.load()) {
                                    stopped = true;
                                } else {
                                    r.reply = "{\"ok\":false,\"lines\":[\"not run: no script ran it within 10 s (the pause menu holds them)\"]}";
                                    vhLog("pipe: %s: not run, no script tick within 10 s", r.line.c_str());
                                }
                            } else g_doneCv.wait(lock, [&] { return r.done; });  // running now: wait until pipeRun finishes with r
                        }
                    }
                    if (stopped) break;  // the loop above ends on g_stop
                    r.reply += "\n";
                    DWORD w;
                    // It may fail: a program can send its lines and close without reading. The ones already here still run.
                    WriteFile(pipe, r.reply.data(), static_cast<DWORD>(r.reply.size()), &w, nullptr);
                }
                // Keep memory bounded while discarding the rest of an oversized line until its newline,
                // so its tail is never executed as a new command.
                if (tooLong) buf.clear();
                else if (buf.size() > 4097) tooLong = true, buf.clear();
            }
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
    LocalFree(sd);
    return 0;
}
}  // namespace

std::wstring pipeNameSetting(const std::wstring& ini) {
    wchar_t w[128] = L"";
    GetPrivateProfileStringW(L"pipe", L"name", L"ViceHook", w, 128, ini.c_str());
    std::wstring name = w;
    // only dots would be read as a folder (\\.\pipe\..)
    const bool good = name.find_first_not_of(L'.') != std::wstring::npos && name.size() <= 64 && std::all_of(name.begin(), name.end(), [](wchar_t c) {
        return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_' || c == L'.';
    });
    if (!good) {
        char shown[3 * 128];  // UTF-8: %ls stops the line at the first character the C locale doesn't have
        WideCharToMultiByte(CP_UTF8, 0, w, -1, shown, sizeof(shown), nullptr, nullptr);
        vhLog("ViceHook.ini: [pipe] name = %s is not a pipe name (1 to 64 letters, digits, - _ .): ViceHook is used", shown);
        name = L"ViceHook";
    }
    return L"\\\\.\\pipe\\" + name;
}

void pipeStart(const std::wstring& name) {
    g_stop = false;
    auto own = std::make_unique<std::wstring>(name);
    if (HANDLE t = CreateThread(nullptr, 0, serve, own.get(), 0, nullptr)) own.release(), CloseHandle(t);
}

// Each waiting line runs as a console line; its printed lines go back. Called from the console's script (console.cpp,
// consoleMain), a script fiber: the frame tick ran them before 0.15.0, where every native was refused.
void pipeRun() {
    std::deque<Request*> q;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        q.swap(g_queue);
    }
    for (Request* r : q) {
        bool ok = true;
        const std::vector<std::pair<std::string, bool>> out = consoleRunCaptured(r->line);
        std::string lines;
        for (auto& l : out) {
            if (!lines.empty()) lines += ",";
            lines += json(l.first);
            ok = ok && !l.second;
        }
        std::lock_guard<std::mutex> lock(g_lock);
        r->reply = std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"lines\":[" + lines + "]}";
        r->done = true;
    }
    if (!q.empty()) g_doneCv.notify_all();
}
