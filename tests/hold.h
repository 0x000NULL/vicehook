// Holds a thread at one place until the test lets it go, for tests/moduletest.cpp and tests/testmodule.cpp. No fixed times, so
// a busy PC changes nothing. It gives up after a minute: a swap that waits for the thread without a limit fails, not hangs.
#pragma once
#include <windows.h>

struct Hold {
    HANDLE in = CreateEventW(nullptr, TRUE, FALSE, nullptr), out = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    Hold() = default;
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
    ~Hold() { CloseHandle(in), CloseHandle(out); }
    void stay() {  // the held thread
        SetEvent(in);
        WaitForSingleObject(out, 60000);
    }
    bool entered() { return WaitForSingleObject(in, 60000) == WAIT_OBJECT_0; }  // the test: it is there
    void letGo() { SetEvent(out); }
};
