// vh.audio's sound in the game (A11): XAudio2 plays, Media Foundation decodes (WAV, MP3, and what else Windows reads:
// AAC, FLAC, WMA). Both are loaded when the first sound plays, so ViceMenu still loads on a Windows without them
// (the N editions lack Media Foundation). Script thread, except the decoding, which runs on a thread per sound.
#pragma once
#include <cstdint>
#include <string>

namespace audio {

// Starts decoding PATH and plays it when that is done, at VOLUME 0..1, LOOP or once. An id > 0, or 0 with WHY.
int play(const std::wstring& path, float volume, bool loop, std::string* why);
bool stop(int id);
bool volume(int id, float v);
int playing(int id);  // 1 playing or still decoding, 0 done (or failed), -1 no such sound
// For the self-test: how far the sound has played, its volume, and why it failed ("" when it didn't).
bool state(int id, uint64_t* samplesPlayed, float* vol, std::string* error);

}  // namespace audio
