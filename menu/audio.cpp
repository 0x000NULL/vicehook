// vh.audio's sound in the game (menu/audio.h)
#include "audio.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#pragma comment(lib, "mfuuid.lib")  // GUIDs only: a static library, no DLL

namespace audio {
namespace {

constexpr size_t kMaxPcm = 128u << 20;  // decoded: about 12 minutes of 44.1 kHz 16-bit stereo

struct Sound {
    std::vector<BYTE> pcm;
    std::vector<BYTE> format;           // a WAVEFORMATEX and what follows it
    IXAudio2SourceVoice* voice = nullptr;
    float vol = 1;
    bool loop = false;
    std::atomic<bool> cancelled{false};
    bool decoding = true;
    std::string error;
    std::wstring path;
};

std::mutex g_mu;
std::map<int, std::shared_ptr<Sound>> g_sounds;
int g_next = 1;
IXAudio2* g_xa = nullptr;
IXAudio2MasteringVoice* g_master = nullptr;
bool g_tried = false;
std::string g_why;

using MFStartupFn = HRESULT(WINAPI*)(ULONG, DWORD);
using MFCreateSourceReaderFromURLFn = HRESULT(WINAPI*)(LPCWSTR, IMFAttributes*, IMFSourceReader**);
using MFCreateMediaTypeFn = HRESULT(WINAPI*)(IMFMediaType**);
using MFCreateWaveFormatExFn = HRESULT(WINAPI*)(IMFMediaType*, WAVEFORMATEX**, UINT32*, UINT32);
MFCreateSourceReaderFromURLFn g_reader;
MFCreateMediaTypeFn g_mediaType;
MFCreateWaveFormatExFn g_waveFormat;

// The engine and the decoder, the first time a sound plays. False with g_why when Windows hasn't them.
bool ready() {
    if (g_tried) return g_xa != nullptr;
    g_tried = true;
    HMODULE xa = LoadLibraryW(L"xaudio2_9.dll");
    auto create = xa ? reinterpret_cast<HRESULT(WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR)>(GetProcAddress(xa, "XAudio2Create")) : nullptr;
    HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    auto startup = plat ? reinterpret_cast<MFStartupFn>(GetProcAddress(plat, "MFStartup")) : nullptr;
    g_mediaType = plat ? reinterpret_cast<MFCreateMediaTypeFn>(GetProcAddress(plat, "MFCreateMediaType")) : nullptr;
    g_waveFormat = plat ? reinterpret_cast<MFCreateWaveFormatExFn>(GetProcAddress(plat, "MFCreateWaveFormatExFromMFMediaType")) : nullptr;
    g_reader = rw ? reinterpret_cast<MFCreateSourceReaderFromURLFn>(GetProcAddress(rw, "MFCreateSourceReaderFromURL")) : nullptr;
    if (!create) return g_why = "no XAudio2 2.9 in this Windows", false;
    if (!startup || !g_mediaType || !g_waveFormat || !g_reader)
        return g_why = "no Media Foundation in this Windows (an N edition needs the Media Feature Pack)", false;
    if (FAILED(startup(MF_VERSION, MFSTARTUP_LITE))) return g_why = "Media Foundation would not start", false;
    if (FAILED(create(&g_xa, 0, XAUDIO2_DEFAULT_PROCESSOR))) return g_xa = nullptr, g_why = "XAudio2 would not start", false;
    if (FAILED(g_xa->CreateMasteringVoice(&g_master))) {
        g_xa->Release();
        g_xa = nullptr;
        return g_why = "no sound device", false;
    }
    return true;
}

// The whole file as 16-bit PCM, in FORMAT. False with WHY.
bool decode(const std::wstring& path, std::vector<BYTE>* pcm, std::vector<BYTE>* format, const std::atomic<bool>& cancelled,
            std::string* why) {
    IMFSourceReader* r = nullptr;
    if (FAILED(g_reader(path.c_str(), nullptr, &r))) return *why = "not a sound file Windows can read", false;
    bool ok = false;
    IMFMediaType* want = nullptr;
    IMFMediaType* got = nullptr;
    const DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    if (SUCCEEDED(g_mediaType(&want)) && SUCCEEDED(want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) &&
        SUCCEEDED(want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) && SUCCEEDED(want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16)) &&
        SUCCEEDED(r->SetCurrentMediaType(stream, nullptr, want)) && SUCCEEDED(r->GetCurrentMediaType(stream, &got))) {
        WAVEFORMATEX* wf = nullptr;
        UINT32 size = 0;
        if (SUCCEEDED(g_waveFormat(got, &wf, &size, 0))) {
            format->assign(reinterpret_cast<BYTE*>(wf), reinterpret_cast<BYTE*>(wf) + size);
            CoTaskMemFree(wf);
            ok = true;
        }
    }
    if (!ok) *why = "no audio in it";
    while (ok && !cancelled) {
        DWORD flags = 0;
        IMFSample* s = nullptr;
        if (FAILED(r->ReadSample(stream, 0, nullptr, &flags, nullptr, &s))) { ok = false, *why = "it could not be decoded"; break; }
        if (s) {
            IMFMediaBuffer* b = nullptr;
            if (SUCCEEDED(s->ConvertToContiguousBuffer(&b))) {
                BYTE* p = nullptr;
                DWORD n = 0;
                if (SUCCEEDED(b->Lock(&p, nullptr, &n))) {
                    if (pcm->size() + n > kMaxPcm) ok = false, *why = "longer than about 12 minutes";
                    else pcm->insert(pcm->end(), p, p + n);
                    b->Unlock();
                }
                b->Release();
            }
            s->Release();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (ok && pcm->empty()) ok = false, *why = "no audio in it";
    if (got) got->Release();
    if (want) want->Release();
    r->Release();
    return ok;
}

// Under g_mu: the decoded sound, playing
void startVoice(Sound& s) {
    XAUDIO2_BUFFER b = {};
    b.Flags = XAUDIO2_END_OF_STREAM;
    b.AudioBytes = static_cast<UINT32>(s.pcm.size());
    b.pAudioData = s.pcm.data();
    b.LoopCount = s.loop ? XAUDIO2_LOOP_INFINITE : 0;
    if (FAILED(g_xa->CreateSourceVoice(&s.voice, reinterpret_cast<const WAVEFORMATEX*>(s.format.data())))) {
        s.voice = nullptr, s.error = "XAudio2 would not play this format";
        return;
    }
    s.voice->SetVolume(s.vol);
    if (FAILED(s.voice->SubmitSourceBuffer(&b)) || FAILED(s.voice->Start(0))) s.error = "XAudio2 would not play it";
}

// The decoding thread. It holds a reference to ViceMenu.asi, so a reload of ViceMenu can't unmap this code under it.
DWORD WINAPI decodeThread(void* arg) {
    auto* keep = static_cast<std::shared_ptr<Sound>*>(arg);
    std::shared_ptr<Sound> s = *keep;
    delete keep;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::vector<BYTE> pcm, format;
    std::string why;
    const bool ok = decode(s->path, &pcm, &format, s->cancelled, &why);
    CoUninitialize();
    {
        std::lock_guard<std::mutex> lock(g_mu);
        s->decoding = false;
        if (!s->cancelled) {
            if (!ok) s->error = why;
            else {
                s->pcm.swap(pcm), s->format.swap(format);
                startVoice(*s);
            }
        }
    }
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&decodeThread), &me);
    FreeLibraryAndExitThread(me, 0);
}

std::shared_ptr<Sound> find(int id) {
    auto it = g_sounds.find(id);
    return it == g_sounds.end() ? nullptr : it->second;
}

// At unload: the engine stops first, so it reads none of the sounds' memory as it goes
struct Shutdown {
    ~Shutdown() {
        if (!g_xa) return;
        g_xa->StopEngine();
        for (auto& [id, s] : g_sounds)
            if (s->voice) s->voice->DestroyVoice();
        g_xa->Release();
    }
} g_shutdown;

}  // namespace

int play(const std::wstring& path, float volume, bool loop, std::string* why) {
    if (!ready()) return *why = g_why, 0;
    auto s = std::make_shared<Sound>();
    s->path = path, s->vol = volume, s->loop = loop;
    HMODULE me = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&decodeThread), &me))
        return *why = "no thread for it", 0;
    std::lock_guard<std::mutex> lock(g_mu);
    const int id = g_next++;
    g_sounds[id] = s;
    HANDLE t = CreateThread(nullptr, 0, decodeThread, new std::shared_ptr<Sound>(s), 0, nullptr);
    if (!t) {
        FreeLibrary(me);
        g_sounds.erase(id);
        return *why = "no thread for it", 0;
    }
    CloseHandle(t);
    return id;
}

bool stop(int id) {
    std::shared_ptr<Sound> s;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (!(s = find(id))) return false;
        g_sounds.erase(id);
        s->cancelled = true;
    }
    if (s->voice) s->voice->DestroyVoice();  // waits for the engine to let go of it; then its memory can go
    return true;
}

bool volume(int id, float v) {
    std::lock_guard<std::mutex> lock(g_mu);
    auto s = find(id);
    if (!s) return false;
    s->vol = v;
    if (s->voice) s->voice->SetVolume(v);
    return true;
}

int playing(int id) {
    std::lock_guard<std::mutex> lock(g_mu);
    auto s = find(id);
    if (!s) return -1;
    if (s->decoding) return 1;
    if (!s->voice) return 0;
    XAUDIO2_VOICE_STATE st;
    s->voice->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return st.BuffersQueued > 0 ? 1 : 0;
}

bool state(int id, uint64_t* samplesPlayed, float* vol, std::string* error) {
    std::lock_guard<std::mutex> lock(g_mu);
    auto s = find(id);
    if (!s) return false;
    *samplesPlayed = 0, *vol = s->vol, *error = s->error;
    if (s->voice) {
        XAUDIO2_VOICE_STATE st;
        s->voice->GetState(&st, 0);
        *samplesPlayed = st.SamplesPlayed;
        s->voice->GetVolume(vol);
    }
    return true;
}

}  // namespace audio
