// B64, mod data in story saves: the parts that need no game, so tests/selftest.cpp can run them (savelog.cpp).
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

// What tells one save from another: the last 32 bytes of blob 0 (the game's tag over all before them), blob 0's length
// and the time in its header. A copy of a save has the same key, a new save another one.
struct SaveKey {
    uint8_t tag[32];
    uint64_t time;
    uint32_t length;
    bool operator==(const SaveKey& o) const;
};
constexpr uint32_t kSaveBlobMin = 0x171, kSaveBlobMax = 64u << 20;  // blob 0: a header of 0x170 bytes, then the data
bool saveKeyOf(const uint8_t* blob, size_t length, SaveKey* out);   // false: not a size blob 0 can have
std::string saveKeyText(const SaveKey& k);                          // the tag's first 16 hex digits, the length and the time

// Which data belongs to the running story. Plain code: no lock, no file, one thread at a time.
// What isn't clearly a load of a known save or a New Game gives no data, never another save's. A New Game has none, the rest is unreadable().
class SaveSession {
public:
    using Set = std::map<std::string, std::string>;  // name -> bytes
    enum class Start { Load, NewGame, Unseen };       // UNSEEN: a save was loaded, but none waited here, so unreadable()
    enum class Picture { Autosave, Pause };
    static constexpr size_t kValueMax = 16u << 10, kNamesMax = 128, kTotalMax = 256u << 10;  // the total counts the names too
    // A name no mod can use. In a save's set: more than this can be missing. Its story was loaded with data that couldn't be
    // read, or it wasn't known which data the story had.
    static constexpr const char* kLost = "";

    // Empty bytes remove it. 1, or saveDataSet's reason (-2, -3, -4, -6), with the old value kept.
    int set(const std::string& name, const std::string& bytes);
    const Set& current() const { return current_; }
    bool inStory() const { return inStory_ && !pending_; }  // a story runs and its data is known
    // It, or a save it goes back to, had data that can't be read, or nobody saw which save it goes back to.
    bool unreadable() const { return inStory() && bad_; }

    // The game took its own picture of the story: the autosave was asked for, or the pause menu's save screen opened.
    void picture(Picture which);
    // The writer was called for a story save: the set that goes with it is put aside. It is the picture of its kind
    // (SARC0015 is the autosave), used up by this, or the set as it is now when there is none (NOPICTURE true). The save
    // has no key yet, the writer makes it. False: no story's data is known, so this save gets only KLOST.
    bool write(const std::string& slot, bool* noPicture = nullptr);
    // The system's answer to that write, or OK false when it was never handed over. True: it went through, and OUT is the
    // set to keep under its key. After a failure the set is gone, and nothing was kept yet. The set has KLOST in it
    // when the story was unreadable() or its data not known, also when no mod set anything, so the save says so too.
    bool written(bool ok, Set* out);
    // The game took a story save (OK) or refused it. The running story keeps its data, and only the last read before the
    // start counts, so a refused one leaves no save waiting. Gives the read's number, for data(). 0: refused.
    uint32_t loaded(bool ok);
    // The data kept for that read, once its file was read. Left out when the read doesn't count any more. BAD: there is a
    // file, but it can't be read. The story then says so until another one starts, as it does with KLOST in the set.
    void data(uint32_t read, const Set& set, bool bad = false);
    // A story starts. SAVELOADED is the game's own word for it (the session's byte in state 4). True takes the save that
    // waits. False is a New Game: no data, and a save that waits was refused later on, so it goes too.
    // UNSEEN has no data either, and is unreadable().
    Start start(bool saveLoaded);
    // The story ended, or a retry was asked for: no data until the next start or until a memory save is put back.
    void left();

    // The two saves in memory (_QUEUE_SAVEGAME_OPERATION 0 and 1): started, finished, put back.
    // A finished one goes with the set as it was when that slot STARTED. Seen in the game: (0,0), (1,0), (0,1), (1,1),
    // then the retry put slot 1 back. So the data is the one from (1,0): not slot 0's, and nothing set after it.
    void memoryStart(uint32_t slot);
    void memoryDone(uint32_t slot);
    // The slot is back (OK), or it wasn't, which ends the story here. True: its set is back too. A slot that was never
    // seen to finish gives an empty one, and the story is unreadable().
    bool memoryRestore(uint32_t slot, bool ok);

private:
    struct Copy { bool has = false; Set set; bool bad = false; };  // BAD: only for a memory save
    void goesOn();  // the story plays on, so the save that was read isn't being loaded
    Set current_;
    bool inStory_ = false, writing_ = false, waitingHere_ = false, waitingBad_ = false, bad_ = false;
    uint32_t reads_ = 0;
    uint32_t waiting_ = 0;  // the read that waits for a start, WAITINGHERE once its data is in WAITINGSET
    uint32_t pending_ = 0;  // the running story's read, while its data isn't here
    Set waitingSet_, writingSet_;
    Copy picture_[2], started_[2], done_[2];
};

// The folders to look for a save in. OWN: the ones this run's variables name, and then there are no others. Only a run with
// none of them set gets the layers' folders in this process's LOCALAPPDATA.
struct SaveHome {
    std::wstring dir, from;
    bool own;
};
std::vector<SaveHome> saveHomes();
// The version folder under ROOT (...\7952987A\saves\<user>\<title>\<name>~<16 hex>\v<N>) whose blob 0 has KEY, with
// links resolved, or empty. Reads only, and keeps out of the layer's way: it opens blob 0 of finished versions, never of a
// v<N>.new, and stops with CUT true while the game writes a save.
std::wstring saveFolderFind(const std::wstring& root, const std::string& name, const SaveKey& key, bool* cut = nullptr);
bool saveWriting();  // a save was given to the writer and the system hasn't answered yet
bool pathInside(const std::wstring& path, const std::wstring& dir);  // PATH is in DIR (both full paths; any case)
// Where a save is: the first folder that has it. OWN: that is inside one of the run's own, links resolved.
struct SavePlace {
    bool own = false;
    bool cut = false;  // the search was cut short, the rest is empty: look again later
    std::wstring folder;
};
SavePlace savePlaceOf(const std::vector<SaveHome>& homes, const std::string& name, const SaveKey& key);

// The hooks.
enum SaveHook { kSaveWrite, kSaveWritten, kSaveRead, kSavePause, kSaveMemoryFlag, kSaveMemoryRestore, kSaveHooks };
using SaveFn = uint64_t(__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t);
// Looks for every function: OUT gets kSaveHooks addresses. The reason when one isn't there exactly once at its place.
std::string saveLogFind(void** out);
std::string saveLogInstall();  // all hooks or none: "" or the reason
int saveLogHooked();           // how many are in

// What tells a load from a New Game. Each part is checked alone, and what doesn't match is left out: null or false.
enum SaveSignal { kSignalTick, kSignalNewGame, kSaveSignals };
struct SaveSignals {
    void* at[kSaveSignals]{};
    const uint32_t* front = nullptr;  // the front-end's state
    bool loadByte = false;            // the session's +0x1AC
};
std::vector<std::string> saveSignalFind(SaveSignals* out);  // a reason for each part that is left out
std::vector<std::string> saveSignalInstall();               // the same, with the hooks in
std::string saveNotReadLine(const std::string& why);        // the log's line for each of those
std::string saveNativesLine(int on);                        // and for how many of the 4 natives are watched
SaveFn saveLogOriginalForTest(SaveHook which, SaveFn original);  // set before any thread calls the hook; gives the old one
uint64_t saveLogCallForTest(SaveHook which, uint64_t a, uint64_t b, uint64_t c, uint64_t d);
void saveLogOnForTest(bool on);  // as if the hooks were in, for the native watches
// the signals' own functions and what is read, as saveSignalInstall leaves them
void saveSignalSetForTest(SaveFn tick, SaveFn newGame, const uint32_t* front, bool loadByte);
uint64_t saveSignalCallForTest(SaveSignal which, uint64_t a, uint64_t b, uint64_t c, uint64_t d);
// The lines the log thread would write. With HOMES also the folder of each save, looked for once, after BEFORELOOK.
std::vector<std::string> saveLogDrainForTest(const std::vector<SaveHome>* homes = nullptr, const std::function<void()>& beforeLook = {});
// As if [saves] mod_data=1 had found everything, with the files in DIR. "" turns it off. Both start with no story.
void saveDataOnForTest(const std::wstring& dir);
// What the file thread would do with what waits: its log lines, and "event: " with each story_started. BUS: that goes to
// the event bus, as in the game. Else it counts as delivered at once.
std::vector<std::string> saveDataRunForTest(bool bus = false);
void saveNativesForTest(int on);  // as if so many were watched. -1: not looked yet
