// Lua mods for ViceMenu (docs/lua-api.md): each scripts\<mod>\main.lua beside ViceMenu.asi runs in its own Lua 5.4
// state with a sandbox (no os.execute, io, package, debug; files only in the mod's own folder). A mod that fails is
// turned off alone, with its file and line in ViceHook.log.
//
// The host knows nothing of the game: the game side (ViceMenu, or the stand-in in tests/luatest.cpp) is a Game.
// Script thread only.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../sdk/inc/main.h"  // VhPad, and types.h

struct lua_State;

namespace lh {

// A click on a page of a script's own in ViceMenu (Game::menuPageAdd): the page, the item's index and a switch's new value
struct MenuClick { int page, item, value; };

// B12: which rows of a mod's own in the pause menu were picked. The game runs a row's function on its UI thread, so that function
// only puts {mod number, row id} here, never touching Lua or a Mod; the host takes them on its own tick. Bounded: a full queue drops
// the newest and says so once, and never waits.
class PauseFires {
public:
    static constexpr size_t kCap = 32;
    bool push(int mod, int row) {
        std::lock_guard<std::mutex> lock(m_);
        if (q_.size() >= kCap) return dropped_++, false;
        q_.push_back({mod, row});
        return true;
    }
    // Everything queued, oldest first, into OUT; the number of picks dropped (queue full) since the last call.
    int take(std::vector<std::pair<int, int>>* out) {
        std::lock_guard<std::mutex> lock(m_);
        out->insert(out->end(), q_.begin(), q_.end());
        q_.clear();
        const int d = dropped_;
        dropped_ = 0;
        return d;
    }
private:
    std::mutex m_;
    std::vector<std::pair<int, int>> q_;
    int dropped_ = 0;
};

enum ModelKind { VEHICLE, PED, OBJECT };
struct ListedModel { std::string name; uint64_t key; bool addon; std::string shown = {}; };  // SHOWN: empty for the same as NAME
using VehicleModel = ListedModel;

struct Game {
    virtual ~Game() = default;
    // Calls native ID with CELLS; the first 4 result cells go to RET. False, with WHY, when the game hasn't it.
    virtual bool native(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) = 0;
    // The path of the running ViceHook.dll when it's another project's, else "".
    virtual std::string otherHook() { return ""; }
    // Why a function can't work when the running ViceHook.dll doesn't have what it needs.
    const char* lacking() {
        if (lacking_.empty()) {
            const std::string other = otherHook();
            lacking_ = other.empty() ? "needs a newer ViceHook" : "another ViceHook is running (" + other + "), and it doesn't have this";
        }
        return lacking_.c_str();
    }
    virtual void notify(const std::string& text) = 0;
    virtual void log(const std::string& text) = 0;
    virtual bool spawn(ModelKind kind, uint64_t model, Vector3 at, float heading, Entity* out) = 0;
    virtual bool modelInfo(uint64_t key, std::string* name, ModelKind* kind) = 0;
    virtual bool findModel(const std::string& name, uint64_t* key, ModelKind* kind) = 0;
    virtual std::vector<VehicleModel> vehicles() { return {}; }  // the game's own cars, then the add-on cars (B73)
    virtual std::vector<ListedModel> peds() { return {}; }        // the same for the peds
    // The vehicle's part ids. FULL: every part it has, read from the game; else only those set through ViceMenu.
    virtual std::vector<uint32_t> parts(Entity vehicle, bool* full) = 0;
    virtual bool addPart(Entity vehicle, uint32_t id) = 0;
    virtual bool removePart(Entity vehicle, uint32_t id) = 0;
    // ViceMenu's Change model: the player becomes a new ped of ped model KEY, or their own character again. False when
    // it can't (on foot only, KEY not a ped of the spawn lists, the game refused); ViceMenu says why in a notification.
    virtual bool changeModel(uint64_t key) = 0;
    virtual bool backToOwn() = 0;
    virtual uint64_t session() = 0;  // the same for one run of the game, across mod reloads
    virtual uint64_t ticks() = 0;    // milliseconds
    virtual uint32_t version() = 0;  // ViceHook's, 0xMMmmpp
    // vh.draw: ViceHook's overlay calls (sdk/inc/main.h), 0..1 of the window, rgba 0xRRGGBBAA. FONT 0 to 5 as
    // drawTextFont. Script thread; what is drawn shows for one frame.
    virtual void drawRect(float x, float y, float w, float h, uint32_t rgba) = 0;
    virtual void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba) = 0;
    virtual void drawPoly(const float* xy, int n, uint32_t rgba) = 0;
    virtual void drawText(const std::string& text, float x, float y, float size, uint32_t rgba, int align, int font) = 0;
    virtual void drawImage(int texture, float x, float y, float w, float h, float opacity) = 0;
    virtual float textWidth(const std::string& text, float size) = 0;
    // B93: the same in a font of drawText's; and how high the text is drawn, in 0..1 of the window's height, -1 not in this ViceHook.
    virtual float textWidthFont(const std::string& text, float size, int) { return textWidth(text, size); }
    virtual float textHeight(const std::string&, float, int) { return -1; }
    // A picture file (PNG, JPEG, BMP, GIF) by its full path: a texture id for drawImage, or -1.
    virtual int texture(const std::wstring& path) = 0;
    // A picture of the game's UI store, "game-picture:<name>" or "game-picture:#<key>", as createTexture takes it: an id,
    // -2 while the store is opening (ask again on a later frame), -1 when there is none.
    virtual int gameTexture(const std::string&) { return -1; }
    // vh.pad, vh.mouse, vh.block_input. PAD: getPadState's layout; false without a pad. MOUSE: the cursor in 0..1 of
    // the game window (false when there is none), BUTTONS bit 0 left, 1 right, 2 middle. BLOCK: blockGameInput's
    // WHAT (VH_BLOCK_*), or with WHAT 0 the one key VK, for this frame.
    virtual bool pad(VhPad* out) = 0;
    virtual bool mouse(float* x, float* y, bool* inside, int* buttons) = 0;
    virtual void block(uint32_t what, int vk) = 0;
    // vh.block_pad: keeps the pad's parts in MASK (holdGamePad's) from the game for this frame, under the mod's name.
    // 1 held, 0 refused, -2 not in this ViceHook.
    virtual int blockPad(const std::string& /*owner*/, uint32_t /*mask*/) { return -2; }
    // vh.emit: onto ViceHook's event bus (eventEmit). 1 sent, 0 refused, -1 no bus in this ViceHook (the host then
    // hands the event to its own mods). What the bus delivers comes back through Host::event.
    virtual int emit(const std::string& name, const std::string& json) = 0;
    // The game features of A10, each as ViceHook's export of the same name does it (sdk/inc/main.h). The defaults say
    // "not here": a stand-in game overrides what it tests.
    virtual int markerAdd(Vector3, uint32_t) { return 0; }
    virtual int markerAddFor(Entity, uint32_t) { return 0; }
    virtual bool markerMove(int, Vector3) { return false; }
    virtual bool markerRemove(int) { return false; }
    virtual bool markerName(int, uint32_t) { return false; }
    virtual bool markerSprite(int, uint32_t) { return false; }
    virtual bool markerColour(int, uint32_t) { return false; }
    virtual bool markerScale(int, float) { return false; }
    virtual bool markerInfo(int, VhMarkerInfo*) { return false; }
    virtual int routeAdd(Vector3, uint32_t) { return 0; }
    virtual int routeAddFor(Entity, uint32_t) { return 0; }
    virtual int routeAddForMarker(int, uint32_t) { return 0; }
    virtual bool routeInfo(int, VhRouteInfo*) { return false; }
    virtual bool routeRemove(int) { return false; }
    virtual bool phoneAdd(uint32_t, uint64_t) { return false; }
    virtual bool phoneRemove(uint32_t) { return false; }
    virtual int phoneShown(uint32_t) { return -1; }
    virtual int phoneBadge(uint32_t, bool) { return -1; }  // -1: needs a newer ViceHook
    virtual bool flowState(VhFlow*) { return false; }
    virtual int flowActive(std::vector<uint32_t>*) { return -1; }
    virtual int flowRun(const std::string&, std::string* out) { return *out = "flow: not in this ViceHook", 0; }
    virtual uint32_t holdSaves(uint32_t) { return 0xFFFFFFFF; }
    virtual int autosaveRunning() { return -1; }
    virtual bool giveWeapon(Entity, uint32_t) { return false; }
    // W26: an item of the mod's own in the player's weapon wheel. 1 TRUE, 0 FALSE, -2 not in this ViceHook.
    virtual int wheelItemAdd(uint32_t) { return -2; }
    virtual int wheelItemRemove(uint32_t) { return -2; }
    virtual int wheelItemHas(uint32_t) { return -2; }
    // B38: what a ped wears, piece by piece. pedWorn gives the {item, category} pairs into OUT and how many (-1 ViceHook can't tell for
    // this ped or build, -2 not in this ViceHook). The removals: 1 the pieces are gone, 0 they are not (not worn, or the game kept
    // them), -2 not in this ViceHook.
    virtual int pedWorn(Entity, std::vector<std::pair<uint32_t, uint32_t>>*) { return -2; }
    virtual int pedWornRemove(Entity, uint32_t) { return -2; }
    virtual int pedWornRemoveCategories(Entity, const std::vector<uint32_t>&) { return -2; }
    // B38: what a ped wears with each piece's asset key: {item, category, key (12 bytes, empty when ViceHook found none)}; how many
    // pieces (-1 can't tell, -2 not in this ViceHook).
    struct WornKey { uint32_t item, category; std::string key; };
    virtual int pedWornKeys(Entity, std::vector<WornKey>*) { return -2; }
    // B38: pedWornEquip: 1 the ped wears the piece afterwards, 0 not (refused or not loaded), -2 not in this ViceHook. Waits for the game.
    virtual int pedWornEquip(Entity, const std::string& /*12-byte key*/) { return -2; }
    // B38: a ped's body controls. pedBody gives the {id, value} pairs into OUT and how many (-1 ViceHook can't tell for this ped or
    // build, -2 not in this ViceHook). pedBodySet: 1 the control reads back as set, 0 not (no such control, or the game kept another
    // value), -2 not in this ViceHook.
    virtual int pedBody(Entity, std::vector<std::pair<uint32_t, float>>*) { return -2; }
    virtual int pedBodySet(Entity, uint32_t, float) { return -2; }
    virtual bool memRead(uint64_t, void*, size_t) { return false; }
    virtual uint64_t gameBase() { return 0; }
    // vh.audio: ViceHook's audioPlay (AT null) or audioPlayAt (sdk/inc/main.h). An id > 0, or 0 with WHY. The
    // defaults say "no sound here". soundPlaying: 1 playing (or still loading), 0 done, -1 no such sound.
    virtual int soundPlay(const std::wstring&, float, bool, const Vector3*, float, std::string* why) {
        return *why = "no sound in this ViceHook", 0;
    }
    virtual bool soundStop(int) { return false; }
    virtual bool soundVolume(int, float) { return false; }
    virtual int soundPlaying(int) { return -1; }
    // vh.hud: ViceHook's hud* exports (sdk/inc/main.h). KIND: 0 objective (ID 0), 7 hint, 4 tip, 11 toast, 100
    // subtitle, 200 prompt. hudShow returns an id (objective 1), or 0 when the game took none.
    virtual int hudShow(int kind, const std::string& title, const std::string& text, float seconds) { return 0; }
    virtual void hudClear(int kind, int id) {}
    virtual bool hudPromptPressed(int) { return false; }
    virtual std::string hudObjectiveText() { return ""; }
    // hudPromptFor: a prompt on the button whose action hash is ACTION; its handle, or 0. Cleared as a prompt (200).
    virtual int promptFor(const std::string&, uint32_t) { return 0; }
    // L2 (work/lua-gap.md), each as ViceHook's export of the same name: audioMove, getPadKind (VH_PAD_*), createFont
    // (a font number from 64, or -1), createTextureFromPixels with TEXTURE -1 or else setTexturePixels (the texture,
    // or -1), the game window's size in pixels, beginMask (null: endMask), and the story's missions.
    virtual bool soundMove(int, Vector3) { return false; }
    virtual int padKind() { return 0; }
    virtual int font(const std::string&, int, bool) { return -1; }
    virtual int pixels(int, const uint32_t*, int, int) { return -1; }
    // L2c: a picture for the game's UI, as uiPictureLoad, uiPicturePixels, uiPictureRelease and uiPictureBind. The first two:
    // 1 with its key, 0 refused, -1 not in this ViceHook. pictureBind: PICTURE 0 gives the game's own back.
    virtual int pictureLoad(const std::wstring& /*path*/, const std::string& /*name*/, uint64_t* /*key*/) { return -1; }
    virtual int picturePixels(const std::string& /*name*/, int /*w*/, int /*h*/, const void* /*rgba*/, uint64_t* /*key*/) { return -1; }
    virtual bool pictureRelease(uint64_t) { return false; }
    virtual int pictureBind(uint64_t /*key*/, uint64_t /*picture*/) { return -1; }
    virtual bool screen(int*, int*) { return false; }
    virtual void mask(const uint8_t*, int, int) {}
    // W2: textLabelSet, textLabelClear and textLabelGet (the text the game would show now).
    virtual bool labelSet(uint32_t, const std::string&) { return false; }
    virtual void labelClear(uint32_t) {}
    virtual bool labelGet(uint32_t, std::string*) { return false; }
    // W6: timecycleVarGet (this frame's value), timecycleVarSet (held every frame) and timecycleVarClear.
    virtual bool timecycleVarGet(uint32_t, float*) { return false; }
    virtual bool timecycleVarSet(uint32_t, float) { return false; }
    virtual void timecycleVarClear(uint32_t) {}
    // B25: a game field by name. gameFieldGet and gameFieldSet are script fiber only; gameFieldInfo is 1 confirmed,
    // 0 unavailable, -1 no such field, with what it is or why in the text.
    virtual bool gameFieldGet(Entity, const char*, double*) { return false; }
    virtual bool gameFieldSet(Entity, const char*, double) { return false; }
    virtual int gameFieldInfo(const char*, std::string* text) { return *text = "no game field of that name", -1; }
    // B26: key claims (inputClaim as OWNER; 0 refused), what else has a claim's keys, and the list for the page.
    virtual int inputClaim(const std::string&, const std::vector<int>&, const std::string&) { return 0; }
    virtual void inputRelease(int) {}
    virtual int inputConflicts(int, std::string*) { return -1; }
    virtual std::string inputClaimsText() { return ""; }
    // W5: itemCount (-1 when it can't be read) and itemAwardGrant (its transaction id, 0 when refused). Script fiber only.
    virtual int itemCount(Entity, uint32_t) { return -1; }
    // B54: the keys in the player's wardrobe into OUT (1), refused or not readable yet (0), not in this ViceHook (-1).
    virtual int wardrobeItems(Entity /*ped*/, std::vector<uint32_t>*) { return -1; }
    // B54: itemInfoAdd (new key, key to copy), itemInfoRemove and itemInfoHas: 1 yes, 0 no, -2 for a ViceHook without them. Script fiber only.
    virtual int itemInfoAdd(uint32_t, uint32_t) { return -2; }
    virtual int itemInfoRemove(uint32_t) { return -2; }
    virtual int itemInfoHas(uint32_t) { return -2; }
    // B54: awardAdd (new key, item, like), awardRemove and awardHas: 1 yes, 0 no, -2 for a ViceHook without them. Script fiber only.
    virtual int awardAdd(uint32_t, uint32_t, uint32_t) { return -2; }
    virtual int awardRemove(uint32_t) { return -2; }
    virtual int awardHas(uint32_t) { return -2; }
    // B54: itemPriceAdd (item, like), itemPriceRemove and itemPriceHas: 1 yes, 0 no, -2 for a ViceHook without them. Script fiber only.
    virtual int itemPriceAdd(uint32_t, uint32_t) { return -2; }
    virtual int itemPriceRemove(uint32_t) { return -2; }
    virtual int itemPriceHas(uint32_t) { return -2; }
    virtual uint32_t itemAward(uint32_t) { return 0; }
    // W4: a shop's list of (item, category) pairs; -1 for no such shop. Script thread.
    virtual int shopItems(uint32_t, std::vector<uint32_t>*) { return -1; }
    virtual bool shopAdd(uint32_t, uint32_t, uint32_t) { return false; }
    virtual bool shopRemove(uint32_t, uint32_t, uint32_t) { return false; }
    // W15: the loose streamed files the mod loader registered, up to CAP into OUT; how many there are, -1 without it
    virtual int streamFiles(uint32_t, VhStreamFile*, int) { return -1; }
    // W13: the game's font glyphs and button icons as one picture (1 ready, 0 being made, -1 failed), their places, and
    // part of a picture drawn; imageSize is getImageInfo's width and height
    virtual int atlas(int*, int*, int*, float*) { return -1; }
    virtual std::string atlasError() { return ""; }
    virtual bool atlasFont(int, std::string*, float*, float*) { return false; }
    virtual bool atlasGlyph(const std::string&, uint32_t, VhAtlasPlace*) { return false; }
    virtual bool atlasIcon(const std::string&, VhAtlasPlace*) { return false; }
    virtual bool atlasIconName(int, std::string*) { return false; }
    virtual void drawImagePart(int, float, float, float, float, float, float, float, float, float) {}
    virtual bool imageSize(int, int*, int*) { return false; }
    // W16: gameAtlasAt (FONT "" every font and the icons, else that font alone, at EM px to the em) and its error,
    // glyph (the atlas named by its font and em, then the glyph's font and code) and icon places
    virtual int atlasAt(const std::string&, float, int*, int*, int*) { return -1; }
    virtual std::string atlasAtError(const std::string&, float) { return ""; }
    virtual bool atlasAtGlyph(const std::string&, float, const std::string&, uint32_t, VhAtlasPlace*) { return false; }
    virtual bool atlasAtIcon(float, const std::string&, VhAtlasPlace*) { return false; }
    // W17: gameAtlasSdf (FONT "" every font, else that font alone; its em and the distance field's reach come back),
    // its error, a glyph's place in it, and part of it drawn sharp in a colour
    virtual int atlasSdf(const std::string&, int*, int*, int*, float*, float*) { return -1; }
    virtual std::string atlasSdfError(const std::string&) { return ""; }
    virtual bool atlasSdfGlyph(const std::string&, const std::string&, uint32_t, VhAtlasPlace*) { return false; }
    virtual void drawImagePartSdf(int, float, float, float, float, float, float, float, float, uint32_t, float) {}
    // B28: textStyleCreate (-1 refused, -2 not in this ViceHook), drawTextStyled and drawGameText (FONT the game's)
    virtual int textStyle(const VhTextStyle&) { return -2; }
    virtual void drawTextStyled(const std::string&, float, float, float, float, int) {}
    virtual void drawGameText(const std::string&, const std::string&, float, float, float, float, int) {}
    // B32: entityOwnerSet (1 set, 0 refused, -2 not in this ViceHook), entityOwnerGet ("" for none) and entitiesOwnedBy
    virtual int entityOwnerSet(Entity, const std::string&) { return -2; }
    virtual std::string entityOwnerGet(Entity) { return ""; }
    virtual std::vector<Entity> entitiesOwnedBy(const std::string&) { return {}; }
    // B85: worldGetNear, or worldGetAll without a position: 0 with the entities, -1 it can't say now, -2 not in this
    // ViceHook, -3 this game build lacks it
    virtual int world(int /*kind*/, const Vector3* /*pos*/, float /*radius*/, std::vector<Entity>*) { return -2; }
    // B30: an input owner in the stack (inputOwnerPush as this host's plugin; -2 not in this ViceHook, 0 refused), taken
    // out, and whether it is on top
    virtual int inputOwnerPush(const std::string&, uint32_t) { return -2; }
    virtual bool inputOwnerPop(int) { return false; }
    virtual bool inputOwnerIsTop(int) { return true; }
    virtual int inputOwnerTop() { return -1; }     // the owner on top, 0 for none, -1 not in this ViceHook
    virtual bool cursorPinned() { return false; }  // a layer keeps the cursor in one place for its camera
    // B83: gameState, the VH_STATE_* bits that are on into ON and those that can be told into KNOWN (1), not in this
    // ViceHook (-1). Script thread.
    virtual int gameState(uint32_t*, uint32_t*) { return -1; }
    // B29: layerBegin (-1 refused, -2 not in this ViceHook), layerEnd, layerDraw, layerFree and drawBlur
    virtual int layerBegin(int) { return -2; }
    virtual void layerEnd() {}
    virtual void layerDraw(int, float, float) {}
    virtual void layerFree(int) {}
    virtual void drawBlur(float, float, float, float, float, uint32_t) {}
    // B36: drawGradient and clipBegin (false: not in this ViceHook, where vh.draw.clip falls back to a mask), clipEnd
    virtual bool drawGradient(float, float, float, float, uint32_t, uint32_t, int, float, float) { return false; }
    virtual bool clipBegin(float, float, float, float) { return false; }
    virtual void clipEnd() {}
    // W9: pedBoneRotationSet (X, Y, Z degrees on top of its animation, every frame): 1 set, 0 refused (no such ped
    // or bone), -1 not in this ViceHook. pedBoneRotationClear gives the bone back. Script thread.
    virtual int boneSet(Entity, int, float, float, float) { return -1; }
    virtual void boneClear(Entity, int) {}
    // B38: pedBoneTransformSet (a position offset in metres and a scale, on top of the animation, every frame): 1 set, 0 refused (no
    // such ped or bone, or a value out of range), -1 not in this ViceHook. pedBoneTransformClear gives the transform back.
    virtual int boneTransformSet(Entity, int, const float[3], const float[3]) { return -1; }
    virtual void boneTransformClear(Entity, int) {}
    // B91: pedBonesSet (N entries, one per bone; the call writes each entry's result): how many were done, -1 not in this ViceHook, -2 this
    // game build isn't known.
    // With N 0 nothing is done: 0 when it can, less than 0 when it can't.
    virtual int bonesSet(Entity, VhBonePose*, int) { return -1; }
    // B38: the on-foot camera's view mode. cameraViewMode: 0 third person, 2 first person, -1 can't tell yet, -2 refused (an unknown build or
    // another mod's change of the game's call), -3 not in this ViceHook. cameraViewModeSet(-1 gives it back): 1 done, 0 refused, -3 not in this ViceHook.
    virtual int cameraViewMode() { return -3; }
    virtual int cameraViewModeSet(int) { return -3; }
    // Whether this ViceHook has cameraViewModeSet. It asks the game nothing: cameraViewMode() starts the watch for the camera component.
    virtual bool cameraViewModeKnown() { return false; }
    // B86: raycast 1 hit, 0 miss, -1 could not run, -2 not in this ViceHook. worldToScreen 1 on the screen, 0 not, -2 not in this ViceHook.
    virtual int raycast(const Vector3&, const Vector3&, int, Entity, int, VhRayHit*) { return -2; }
    virtual int worldToScreen(const Vector3&, float*, float*) { return -2; }
    // B38: a weapon type's aim numbers by the weapon's hash and the stat's name. weaponStatGet: 1 read, 0 refused (no such weapon or stat, or a build ViceHook
    // doesn't know), -3 not in this ViceHook. weaponStatSet: 1 set and read back, 0 refused, -3 not in this ViceHook. weaponStatClear: 1 gave something back, 0 nothing.
    virtual int weaponStatGet(uint32_t, const char*, double*) { return -3; }
    virtual int weaponStatSet(uint32_t, const char*, double) { return -3; }
    virtual int weaponStatClear(uint32_t, const char*) { return 0; }
    // B38: a ped's ammo, one entry per weapon the game has an object for: {weapon, magazine size, rounds, total}. pedAmmo gives how many (-1 ViceHook can't tell for
    // this ped or build, -2 not in this ViceHook); pedAmmoSet: 1 both read back as set, 0 not, -2 not in this ViceHook.
    struct Ammo { uint32_t weapon; int magazineSize, rounds, total; };
    virtual int pedAmmo(Entity, std::vector<Ammo>*) { return -2; }
    virtual int pedAmmoSet(Entity, uint32_t, int, int) { return -2; }
    // B89: money by VH_MONEY_*. moneyGet: the balance, -1 can't be read, -2 not in this ViceHook. moneyAdd: 1 the game took it, 0 refused, -2 not in this ViceHook.
    virtual int64_t moneyGet(int) { return -2; }
    virtual int moneyAdd(int, int64_t) { return -2; }
    // B38: a short pedal input for a car: pedal 0 gas or 1 brake, value 0 to 1, milliseconds 1 to 200. 1 the game took it, 0 refused, -2 not in this ViceHook.
    virtual int vehiclePedal(Entity, int, float, int) { return -2; }
    // B38: a car's wheels: {radius m, rotation speed rad/s, load N, drive share, driven}. vehicleWheels gives how many (-1 ViceHook can't tell for this vehicle, -2 not in this ViceHook).
    struct Wheel { float radius, rotation, load, drive; bool driven; };
    virtual int vehicleWheels(Entity, std::vector<Wheel>*) { return -2; }
    // W23: vehiclePlateGet: 1 read (the 8 characters, the blanks kept), 0 no plate yet, -1 not in this ViceHook.
    // vehiclePlateSet: 1 set, 0 refused (the text isn't 1 to 8 of A-Z 0-9 space, no such vehicle, or the plate is
    // drawn already), -1 not in this ViceHook. Script thread.
    virtual int plateGet(Entity, std::string*) { return -1; }
    virtual int plateSet(Entity, const std::string&) { return -1; }
    // W28: paintNearest (APPLY false, a lookup) and vehiclePaintNearest (APPLY true, on VEHICLE) for SLOT 1 to 5 and RGB 0xRRGGBB: 1 found (and
    // put on the car), 0 refused (the part would not go on), -1 not in this ViceHook.
    struct PaintPick { uint32_t part = 0, colour = 0; float distance = 0; };
    virtual int paintNearest(bool, Entity, int, uint32_t, PaintPick*) { return -1; }
    // W19: thumbGet (KIND "vehicle" or "weapon", KEY as catalogGet gives it, SIZE 16 to 1024): a texture id for drawImage (0
    // is one), -2 while it is made, -1 failed (*WHY is thumbGetError's text), -3 not in this ViceHook. The range is the export's to check.
    virtual int thumb(const std::string&, const std::string&, int, std::string*) { return -3; }
    // B93: catalogGet's JSON for KIND: 1 done, -2 while the files are made (ask again on a later frame), -1 failed (*WHY is
    // catalogGetError's text), -3 not in this ViceHook.
    virtual int catalog(const std::string&, std::string*, std::string*) { return -3; }
    // B14: phoneScreenShow (a recorded layer is the in-game phone's screen, 0 gives the game's own back): 1 done, 0 refused (no
    // such layer, or the phone can't be drawn on here), -1 not in this ViceHook. phoneScreenOpen: 1 open, 0 not, -1 not in this ViceHook.
    virtual int phoneShow(int) { return -1; }
    virtual int phoneOpen() { return -1; }
    // hudTextCard, the game's card for a text message: its id, 0 when the game took none, -1 not in this ViceHook.
    virtual int textCard(const std::string& sender, const std::string& text, uint64_t picture, float seconds, int layer) { return -1; }
    virtual void textCardClear(int) {}
    // The ids of the game's tiles on the phone's home screen into IDS (1), none seen yet (0), not in this ViceHook (-1).
    virtual int phoneHome(std::vector<uint32_t>*) { return -1; }
    // The app that has focus on the phone's home screen into ID (1), none seen (0), not in this ViceHook (-1).
    virtual int phoneFocused(uint32_t*) { return -1; }
    // The game's tiles on the phone's home screen and their flags words (bit 0 is the badge), the same count and order, copied in one
    // pass: 1, none seen yet (0), not in this ViceHook (-1).
    virtual int phoneStatus(std::vector<uint32_t>*, std::vector<uint32_t>*) { return -1; }
    // A counter that changes when the home list is rebuilt or one of its tiles changes (0 and up, 0 when the build's phone isn't known) into GEN (1),
    // not in this ViceHook (-1).
    virtual int phoneGeneration(int*) { return -1; }
    // B41: the phone's message threads {thread, messages, newest, unread} into OUT (1; unread 0xFFFFFFFF when the read state can't be
    // read), none readable here (0: this game build's store isn't known, or the story hasn't loaded it), not in this ViceHook (-1).
    // phoneMessages: THREAD's message keys, oldest first (1), no such thread or none readable (0), not in this ViceHook (-1).
    // phoneMessageState: MESSAGE's flags word into FLAGS (1, sdk/inc/main.h says the bits), not a message or not readable (0), not in
    // this ViceHook (-1).
    virtual int phoneThreads(std::vector<std::array<uint32_t, 4>>*) { return -1; }
    virtual int phoneMessages(uint32_t, std::vector<uint32_t>*) { return -1; }
    virtual int phoneMessageState(uint32_t, uint32_t*) { return -1; }
    // B41: the phone's contacts {contact, how many SIMs, the first 4 SIMs} and SIMs {sim, lead, newest thread} into OUT (1), none
    // readable here (0), not in this ViceHook (-1). phoneSimThreads: SIM's threads, newest first (1), no such SIM or none readable
    // (0), not in this ViceHook (-1).
    virtual int phoneContacts(std::vector<std::array<uint32_t, 6>>*) { return -1; }
    virtual int phoneSims(std::vector<std::array<uint32_t, 3>>*) { return -1; }
    virtual int phoneSimThreads(uint32_t, std::vector<uint32_t>*) { return -1; }
    // The call on the phone, as phoneCall gives it (sdk/inc/main.h): 1, no call (0), it can't be read or not in this ViceHook (-1)
    virtual int phoneCall(VhPhoneCall*) { return -1; }
    // B41: the home screen's reminders card as last seen, {source, title label, action label, kind} each, into OUT (1), none readable
    // here (0: this game build's phone isn't known), not in this ViceHook (-1).
    virtual int phoneReminders(std::vector<std::array<uint32_t, 4>>*) { return -1; }
    // B12: a row of a mod's own in the pause menu. pauseRowAdd: the row's id, 0 refused (the engine says why in ViceHook.log: a length,
    // no room, a control character), -1 not in this ViceHook, -2 pause rows are off in this game. MOD is the mod's number (Mod::uid),
    // handed back with the id when the row is picked. pauseRowInfo: 1 into OUT (ready, in the list, has the focus, times picked, its page is
    // open), 0 no such row, -1 not in
    // this ViceHook. pauseRowFires gives the {mod number, row id} pairs picked since the last call, oldest first.
    virtual int pauseRowAdd(int /*mod*/, const char* /*label*/, const char* /*text*/) { return -1; }
    virtual bool pauseRowRemove(int) { return false; }
    virtual int pauseRowInfo(int, int* /*out*/) { return -1; }
    // pauseRowPass: 1 done (a pick of the row goes on to the game, or not), 0 no such row, -1 not in this ViceHook.
    virtual int pauseRowPass(int /*id*/, bool /*pass*/) { return -1; }
    virtual int pauseRowFires(std::vector<std::pair<int, int>>*) { return 0; }  // the picks dropped since the last call (queue full)
    // B12: a tab of a mod's own in the Settings screen. settingsSectionAdd: the tab's id, 0 refused (ViceHook.log says why), -1 not in this ViceHook.
    virtual int settingsSectionAdd(const char* /*label*/) { return -1; }
    virtual bool settingsSectionRemove(int) { return false; }
    // B12: a row on a mod's Settings tab. settingsRowAdd: the row's id, 0 refused (ViceHook.log says why), -1 not in this ViceHook.
    // settingsRowFires gives the {mod number, row id} pairs picked since the last call, oldest first, as pauseRowFires.
    virtual int settingsRowAdd(int /*mod*/, int /*tab*/, const char* /*label*/) { return -1; }
    virtual bool settingsRowRemove(int) { return false; }
    virtual int settingsRowFires(std::vector<std::pair<int, int>>*) { return 0; }  // the picks dropped since the last call (queue full)
    // L2: a page of a script's own in ViceMenu > Plugins, as the menuPage* exports. menuPageAdd: the page's id, 0 refused, -1 not in this
    // ViceHook. menuItemAdd: the item's index, -1 refused; TOGGLE makes it a switch, else it's a line to press. menuPageClear takes the
    // items out and keeps the page. menuClicks: what the player used since the last call, oldest first.
    virtual int menuPageAdd(const char* /*title*/) { return -1; }
    virtual bool menuPageRemove(int) { return false; }
    virtual bool menuPageClear(int) { return false; }
    virtual int menuItemAdd(int /*page*/, const char* /*label*/, bool /*toggle*/, bool /*value*/) { return -1; }
    virtual bool menuItemSet(int /*page*/, int /*item*/, bool) { return false; }
    virtual void menuClicks(std::vector<MenuClick>*) {}
    // W8: anim scenes, as the animScene* exports. -1 (state: -2) when this ViceHook doesn't have them.
    virtual int animSceneMake(uint32_t /*scene*/, const float* /*origin*/) { return -1; }
    virtual bool animSceneRelease(int) { return false; }
    virtual int animSceneBind(int, uint32_t /*entry*/, Entity) { return -1; }
    virtual int animSceneStart(int) { return -1; }
    virtual int animSceneEnter(int, Entity /*ped*/, uint32_t /*entry*/) { return -1; }
    virtual int animSceneState(int, uint32_t* /*state*/) { return -2; }
    virtual int animSceneSet(int, uint32_t /*var*/, int /*kind*/, double) { return -1; }
    virtual int animSceneGet(int, uint32_t /*var*/, int /*kind*/, double*) { return -1; }
    // B12: the game's alert pages. BUTTONS is one label per line. alertOpen: the page's id, 0 refused (ViceHook.log says why), -1 not in
    // this ViceHook, -2 alert pages are off in this game. alertUpdate: 1 done, 0 refused or no such page, -1 not in this ViceHook.
    // alertPoll: the slot of the last press (1 to 4), 0 none, -1 no such page, -2 not in this ViceHook. alertState: -1 no such
    // page, else bit 0 the game holds the page, bit 1 a press waits.
    virtual int alertOpen(const char* /*heading*/, const char* /*body*/, const char* /*buttons*/) { return -1; }
    virtual int alertUpdate(int, const char* /*heading*/, const char* /*body*/, const char* /*buttons*/) { return -1; }
    virtual int alertPoll(int) { return -2; }
    virtual int alertState(int) { return -2; }
    virtual bool alertClose(int) { return false; }
    // W12: a mod's own pictures where the game shows its own. pictureDictionaryLoad: 1 loaded, 0 loading, -1 no such
    // dictionary, -2 not in this ViceHook. mapSpriteAdd: a sprite id, 0 refused, -1 not in this ViceHook. The swaps:
    // 1 done, 0 refused, -1 not in this ViceHook. The restores take one sprite or key (never 0, which is everyone's).
    virtual int pictureDictionaryLoad(const std::string&) { return -2; }
    virtual int64_t mapSpriteAdd(const std::string&, const std::string&) { return -1; }
    virtual int mapSpriteSwap(uint32_t, const std::string&, const std::string&) { return -1; }
    virtual void mapSpriteRestore(uint32_t) {}
    virtual int uiPictureSwap(uint64_t, const std::string&, const std::string&) { return -1; }
    virtual void uiPictureRestore(uint64_t) {}
    // vh.radio, as the radioStation* exports. radioAdd: the station, 0 refused (ViceHook.log says why), -1 not in this ViceHook. FOLDER is a
    // full path. radioIcon and radioTune: 1 done, 0 refused, -1 not in this ViceHook. radioNow: the station, 0 none, -1 not in this ViceHook.
    virtual int64_t radioAdd(const std::string& /*id*/, const std::string& /*name*/, const std::wstring& /*folder*/) { return -1; }
    virtual int radioRemove(uint32_t) { return -1; }
    virtual int radioIcon(uint32_t, uint64_t /*key*/) { return -1; }
    virtual int radioTune(uint32_t /*0: the car's own*/) { return -1; }
    virtual int64_t radioNow() { return -1; }
    // B87: a mod's own config.ini and mod.log, by their full UTF-8 paths. configGet: 1 found, 0 no such key. configSet (VALUE
    // null takes the key out) and modLog: 1 done, 0 refused. -1 from each: not in this ViceHook.
    virtual int configGet(const std::string& /*path*/, const char* /*section*/, const char* /*key*/, std::string*) { return -1; }
    virtual int configSet(const std::string& /*path*/, const char* /*section*/, const char* /*key*/, const char* /*value*/) { return -1; }
    virtual int modLog(const std::string& /*path*/, const std::string& /*text*/) { return -1; }
    struct Mission { uint32_t node; std::string title, id, kind; int chapter, order; bool selfStart; };
    virtual std::vector<Mission> missions() { return {}; }

private:
    std::string lacking_;  // lacking()'s text
};

struct Item {
    enum Kind { ACTION, TOGGLE, CHOICE, LINK, INFO } kind = INFO;
    std::string label;
    int fn = -2;                  // a Lua function in the registry (LUA_NOREF: none)
    std::shared_ptr<bool> on;     // TOGGLE
    std::shared_ptr<int> value;   // CHOICE: 0-based here, 1-based in Lua
    std::vector<std::string> options;
    int page = -1;                // LINK: index into the mod's pages
};

struct Page {
    std::string title;
    std::vector<Item> items;
    int menu = -1;  // the menu's index for it: the menu keeps this
    bool settings = false;  // vh.page(title, "settings"): linked on the Lua mods page under the mod
};

// What a mod set in the game by name (a label, a stat, an item key), not by an id of its own. Two versions of a mod use the same names, so
// a reload takes the old version's off before the new main.lua runs. Each entry keeps the value too, so a failed edit can put them back.
struct NamedThings {
    std::vector<std::pair<uint32_t, uint64_t>> phoneApps;     // vh.phone_app_add: app, icon
    std::vector<uint32_t> phoneBadges;                        // vh.phone_app_badge: the apps with the dot on
    std::vector<uint32_t> wheelItems;                         // vh.wheel_item_add
    std::vector<std::pair<uint32_t, std::string>> labels;     // vh.text_label: label, text
    std::vector<std::pair<uint32_t, float>> timecycleVars;    // vh.timecycle_var_set
    struct ShopChange { uint32_t shop, item, category; bool added; };
    std::vector<ShopChange> shopChanges;    // vh.shop_item_add/remove: only pairs this mod changed
    struct Stat { uint32_t weapon; std::string name; double value; };
    std::vector<Stat> weaponStats;          // vh.weapon_stat_set: the numbers it changed
    std::vector<std::pair<uint32_t, uint32_t>> itemInfos;     // vh.item_info_add: the key it made, the item it copied
    struct Award { uint32_t key, item, like; };
    std::vector<Award> awards;              // vh.award_add
    std::vector<std::pair<uint32_t, uint32_t>> prices;        // vh.item_price_add: item, the one whose price it copied
    int cameraView = -1;                    // vh.camera_view_mode_set: the view it asked for, -1 none
    struct Bone { Entity ped; int tag; bool rot, xform; float r[3], t[3], s[3]; };
    std::vector<Bone> bones;                // vh.bone_rotation, vh.bone_transform and vh.bones: one per (ped, tag)
};

struct Mod : NamedThings {  // the named things are given back when the mod closes, reloads or is turned off
    std::string folder, name, version, author, minVersion;
    std::string repo;  // manifest.ini repo: owner/name on GitHub, whose latest release the Mods page compares
    bool switchedOff = false;  // switched off on the Mods page: listed, not run
    bool aside = false;        // left out by ViceHook (set aside, safe mode, the culprit search): switchedOff too
    bool needsUpdate = false;  // not run: it asks for a newer ViceHook or Lua API
    bool otherHook = false;    // with needsUpdate: the running ViceHook.dll is another project's
    int minApi = 0;  // manifest.ini min_api: the vh.api level the mod needs
    uint64_t stamp = 0;  // its .lua files' names, sizes and times when it loaded: a change reloads it
    std::vector<int> markers;               // vh.marker_add: removed when the mod closes, reloads or is turned off
    struct RouteTo { bool place = false; Vector3 pos{}; Entity entity{}; int marker = 0; uint32_t colour = 0; };
    int route = 0;                          // vh.route_add: the mod's route, taken off as its markers are
    int routeId = 0;                        // the id the mod has for it: another one after the route was put back
    RouteTo routeTo;                        // where it goes, to put it back
    bool routeTaken = false;                // the edited version that loads now took it off, so a load that fails puts it back
    Mod* before = nullptr;                  // while an edited main.lua loads: the version before it, whose route a new one replaces
    int uid = 0;                            // this load's number (not reused: a row picked before a reload finds no mod)
    struct PauseRow { int id; int fn; };  // fn: the Lua function (a registry ref), 0 for none
    std::vector<PauseRow> pauseRows;        // vh.pause.row_add: taken out when the mod closes, reloads or is turned off
    std::vector<int> alerts;                // vh.alert.open: the ids of its pages, closed the same way
    struct SettingsRow { int id; int fn; int tab; };  // fn as PauseRow's; tab: the id of the mod's tab it is on
    std::vector<SettingsRow> settingsRows;  // vh.settings_row_add: taken out with their tab, and the same way as the tabs
    std::vector<int> animScenes;            // vh.anim_scene.make: released when the mod closes, reloads or is turned off
    std::vector<int> settingsTabs;          // vh.settings_tab_add: its tabs in the game's Settings screen, taken out the same way
    std::vector<int> sounds;                // vh.audio: stopped when the mod closes, reloads or is turned off
    std::vector<int> prompts;               // vh.hud.prompt: deleted the same way
    std::vector<int> cards;                 // vh.phone.text: the last 16, cleared the same way
    std::vector<int> keyClaims;             // vh.input_claim: released the same way
    std::vector<uint32_t> unknownWeapons;   // vh.give_weapon: the names it has logged, by hash
    std::vector<int> layers;                // vh.layer_begin: freed the same way
    bool recording = false;                 // between vh.layer_begin and vh.layer_end
    int clips = 0;                          // vh.draw.clip boxes still open: closed when the function returns
    bool maskClips = false;                 // they are masks (a ViceHook without clipBegin)
    std::vector<int> inputOwners;           // vh.input_owner: popped when the mod closes
    struct RadioStation { uint32_t station; std::string id, name; std::wstring folder; uint64_t icon; };
    std::vector<RadioStation> radioStations;  // vh.radio.add: taken off when the mod closes, reloads or is turned off
    struct Swap { bool ui; uint64_t key; std::string dictionary, texture; };
    std::vector<Swap> swaps;                // vh.map_sprite*, vh.ui_picture_swap: one per (kind, key), given back the same way
    struct Choice { int id; std::vector<int> prompts; int hint; };  // vh.hud.choices: its prompts are in PROMPTS too
    std::vector<Choice> choices;
    int nextChoice = 1;
    NamedThings tried;                      // the names it set first while main.lua ran, also those it cleared again
    bool loading = false;                   // main.lua is running: other mods' lists stay as they are until it has loaded
    std::vector<std::pair<uint32_t, uint32_t>> keptItems;  // the old version's items, left in the game over a reload: adding one again costs no change
    bool trial = false;
    double frameMs = 0;                     // its Lua time in the frame being counted
    double avgMs = 0, maxMs = 0;            // per frame: an average over about a second, the most in the last 2 s
    uint64_t maxAt = 0;
    bool slowSaid = false;                  // the over-5-ms warning, once per load  // loading an edit while the last good version runs: a failure is not shown as "turned off"
    std::wstring dir;
    // Built into ViceMenu (addBuiltin): its manifest.ini and main.lua come from these; its folder holds only what it
    // saves (store.json), made on the first write.
    const char* builtinManifest = nullptr;
    const char* builtinMain = nullptr;
    bool builtin() const { return builtinMain != nullptr; }
    lua_State* L = nullptr;
    bool on = false;
    std::string error;  // why it is off
    std::vector<Page> pages;
    std::vector<int> frameFns;
    std::vector<std::pair<int, int>> keys;  // virtual-key code, function
    std::vector<int> keyFns;                // vh.on_key
    std::vector<int> unloadFns;             // vh.on_unload: run newest first before the mod closes for a reload
    int pixelTextures = 0;                  // made with vh.pixels (each a texture for good: at most 64)
    struct Timer { int id; uint64_t due, every; int fn; };  // vh.after (every 0), vh.every
    std::vector<Timer> timers;
    int nextTimer = 1;
    int frameTimer = 1;                     // nextTimer when the last frame ended: later ones wait for the next frame
    struct Wait { lua_State* co; int ref; uint64_t due; };   // a coroutine of the host in vh.wait
    std::vector<Wait> waits;
    std::vector<lua_State*> threads;        // the host's coroutines, running or waiting: vh.wait works in them
    struct EventSub { int id; std::string name; int fn; };  // vh.on ("*": every event)
    std::vector<EventSub> eventSubs;
    int store = -2;                         // vh.store: its table in the registry, read from store.json on first use
    bool storeBlocked = false;              // store.json is there but could not be read at the last try: log it once
    bool storeRetried = false;              // this load is the one made because store.json could be read again
    int storeWait = 0;                      // turned off at load by a store.json in use: how many more looks at it
    int modules = -2;                       // require: what each module returned, by name (a table in the registry)
    std::vector<std::pair<std::string, int>> exports;  // vh.exports.<name> = function
    size_t mem = 0;
    int64_t budget = 0;
    class Host* host = nullptr;
};

class Host {
public:
    explicit Host(Game& game) : game_(game) {}
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    // Loads every scripts\<mod>\main.lua under DIR, after closing the mods loaded before, and each mod built in with
    // addBuiltin unless DIR has a folder of its name (one of your own replaces it). Returns how many run.
    int loadAll(const std::wstring& dir);
    // A mod built into ViceMenu: FOLDER (its name under scripts\), its manifest.ini and main.lua texts (kept, not copied).
    void addBuiltin(const std::string& folder, const char* manifest, const char* main) { builtins_.push_back({folder, manifest, main}); }
    // The mods (folder names) the player switched off: loadAll lists them, reads their manifest, and runs none of them.
    void setOff(std::vector<std::string> folders) { off_ = std::move(folders); }
    // Why ViceHook leaves a mod out, by its folder ("" when it may run); asked at each load.
    void setAside(std::function<std::string(const std::string&)> why) { asideWhy_ = std::move(why); }
    // Every key going down or up (a virtual-key code, pad buttons too), as ViceMenu's keyboard handler gets it.
    // QUIET: the menu has the key (open, or typing), so vh.on_key is not told; key_down still sees it.
    void key(int vk, bool down, bool quiet);
    bool keyDown(int vk) const { return vk > 0 && vk < 256 && down_[vk]; }
    bool keyPressed(int vk) const { return vk > 0 && vk < 256 && pressed_[vk]; }
    // An event from the bus (or vh.emit without one), for vh.on handlers in the next frame.
    void event(const std::string& name, const std::string& json);
    // A running mod has a vh.on handler for NAME, or for "*".
    bool wantsEvent(const std::string& name) const;
    void frame();                         // events and keys since the last frame, timers, then every vh.on_frame
    // Reloads one mod from its files. While its last version runs, an edit that fails to load is dropped and that
    // version keeps running (false). Called by frame() when a mod's .lua files change (checked twice a second).
    bool reloadMod(size_t index, bool storeBack = false);  // STOREBACK: a mod store.json had turned off, not an edit
    // NAMES (labels, stats, views...) are M's now, the last mod to set them: they leave every other mod's lists, so what
    // that mod gives back or sets again later is not M's.
    void nowMine(const Mod& m, const NamedThings& names);
    std::map<std::string, std::map<std::string, std::string>>& kept() { return kept_; }  // vh.keep, per mod, as JSON
    bool bound(int vk) const;             // a mod has a hotkey on VK
    bool hotkey(int vk);                  // runs them; false when none
    // A menu item was used: ACTION ran, TOGGLE flipped, CHOICE moved. GEN is generation() when the menu was built.
    void select(uint32_t gen, size_t mod, size_t page, size_t item);
    bool noMenu = false;                  // nothing shows pages (ViceLua): vh.ask_text says so
    void answer(const std::string& text); // the reply to vh.ask_text
    void cancelAsk();
    // The name page of vh.ask_text closed with no answer. An ask made since then stays.
    void askClosed() { if (!askNew_) cancelAsk(); }
    // Whether an answer still has a mod to go to: not when it was reloaded or switched off since it asked.
    bool askWaiting() const { return askMod_ >= 0 && askMod_ < static_cast<long>(mods_.size()) && mods_[askMod_]->on; }
    // The menu, before each frame(): whether the name page of vh.ask_text is on the screen. asking() is true while it
    // is and in the one frame after, when the key that closed it still reads as pressed.
    // OPEN: the page is there, also when another window over it has the keys. Until it is gone no other mod can ask.
    void askShown(bool shown, bool open) { asking_ = shown || askWas_, askWas_ = shown, askOpen_ = open; }
    void askShown(bool shown) { askShown(shown, shown); }
    bool asking() const { return asking_; }

    std::vector<std::unique_ptr<Mod>>& mods() { return mods_; }
    Mod* find(const std::string& folder);
    const std::wstring& libDir() const { return libDir_; }  // scripts\lib: modules every mod can require
    Game& game() { return game_; }
    // Who swapped each picture last, by (ui picture, key): a map sprite is (false, sprite). A mod gives a picture back
    // only while it is still the one who swapped it.
    std::map<std::pair<bool, uint64_t>, const Mod*>& swapOwners() { return swapOwners_; }
    // The mod and its layer that are the phone's screen now (vh.phone.show; the last one wins), or no mod
    std::pair<const Mod*, int>& phoneOwner() { return phoneOwner_; }
    // The mod that tuned the car last (vh.radio.tune) and the station it chose, or no mod. was: the station the radio
    // was on just before, and at: when (the radio needs a moment to follow, so radioNow can still say was).
    struct RadioTune {
        const Mod* mod = nullptr;  // only compared, as phoneOwner_'s
        uint32_t station = 0;
        int64_t was = 0;
        ULONGLONG at = 0;
    };
    // Every vh.radio.tune the game answered comes through here, a failed one as no mod
    void radioTuned(const RadioTune& t) { radioTuner_ = t, radioTunes_++; }
    RadioTune& radioTuner() { return radioTuner_; }
    uint32_t generation() const { return gen_; }
    bool takeDirty() { bool d = dirty_; dirty_ = false; return d; }
    // page:open() and vh.back(): taken once by the menu. Open: mod and page index, -1 none.
    bool takeOpen(size_t* mod, size_t* page);
    bool takeBack() { bool b = back_; back_ = false; return b; }
    // ViceMenu.ini [lua] memory_mb: each mod's memory cap (8 to 1024 MB; 64 by default), from the next load.
    void setMemoryCap(size_t bytes) { memCap_ = bytes; }
    size_t memoryCap() const { return memCap_; }
    static constexpr double kSlowMs = 5.0;  // a mod above this per frame is named in the log and a notification
    // vh.ask_text: the menu shows its name page when this is set.
    bool takeAsk(std::string* title, std::string* start);

    // For the Lua functions (luahost.cpp).
    bool run(Mod& m, int nargs);  // calls the function under its NARGS arguments; turns the mod off when it fails
    void fail(Mod& m, const std::string& why);  // turns the mod off and says why
    void start(Mod& m, int fn);   // runs the function FN (a registry ref) in a coroutine of its own, where vh.wait works
    void markDirty() { dirty_ = true; }
    int& exportDepth() { return exportDepth_; }  // the calls to exports that are running inside each other
    void requestOpen(Mod& m, size_t page);
    void requestBack() { back_ = true; }
    bool requestAsk(Mod& m, const std::string& title, const std::string& start, int fn);
    // Closes every mod. REASON: their vh.on_unload functions get it first ("reload", "shutdown"); null runs none.
    void close(const char* reason = nullptr);
    // The console's "lua" line (F3): runs vicehook.lua.run's code, answers on vicehook.lua.result. Called by frame().
    void consoleRun(const std::string& json);

private:
    void unloading(Mod& m, const char* reason);
    void resume(Mod& m, lua_State* co, int ref);
    void dropGameThings(Mod& m);  // its map markers, phone tiles and sounds
    void dropNamed(Mod& m);       // only the NamedThings
    void putBack(Mod& m, const NamedThings& had, const std::vector<Mod::Swap>& swaps);  // logs how many the game refused
    void dropRadio(Mod& m);  // its radio stations, after the car has its own station back if this mod tuned it last
    RadioTune heldTune();                   // radioTuner_, or no mod when the player has picked another station since
    void tuneBack(const RadioTune& t);      // tunes the car to t again when no mod holds the radio
    bool load(Mod& m);

    Game& game_;
    std::vector<std::unique_ptr<Mod>> mods_;
    std::map<std::pair<bool, uint64_t>, const Mod*> swapOwners_;
    // Which mod's layer is on the phone's screen. The Mod* is only compared, never dereferenced: the mod may be gone by then.
    std::pair<const Mod*, int> phoneOwner_{nullptr, 0};
    RadioTune radioTuner_;
    uint32_t radioTunes_ = 0;  // vh.radio.tune calls so far
    int nextUid_ = 1;
    bool pauseDropSaid_ = false;  // the one log line about picks dropped from a full queue
    bool settingsDropSaid_ = false;  // the same for Settings rows
    struct Builtin { std::string folder; const char* manifest; const char* main; };
    std::vector<Builtin> builtins_;
    std::vector<std::string> off_;
    std::function<std::string(const std::string&)> asideWhy_;
    uint32_t gen_ = 0;
    bool dirty_ = false, back_ = false;
    int exportDepth_ = 0;
    long openMod_ = -1, openPage_ = -1;
    long askMod_ = -1;
    int askFn_ = -2;
    bool askNew_ = false, askOpen_ = false, asking_ = false, askWas_ = false;
    std::string askTitle_, askStart_, askBy_;  // askBy_: the folder of the mod that asked
    bool down_[256] = {}, pressed_[256] = {};
    std::vector<std::pair<int, bool>> keyQueue_;  // for vh.on_key, until the next frame
    std::vector<std::pair<std::string, std::string>> eventQueue_;
    std::wstring libDir_;
    std::map<std::string, std::map<std::string, std::string>> kept_;
    uint64_t watchedAt_ = 0;
    size_t memCap_ = 64u << 20;
};

// "0.9.0" -> 0x000900; 0 when it isn't a version.
uint32_t parseVersion(const std::string& s);

// The mod whose code runs now, while one of these lives. Both hosts use it (this one and lua/luauhost.cpp).
struct Running {
    static inline const char* name = nullptr;
    const char* was = name;
    explicit Running(const char* mod) { name = mod; }
    ~Running() { name = was; }
    Running(const Running&) = delete;
    Running& operator=(const Running&) = delete;
};

}  // namespace lh

// ViceHook.dll asks for this by name after a native faulted, so its log line names the mod. Null when no mod's code runs.
extern "C" __declspec(dllexport) const char* vicehookRunningMod();
