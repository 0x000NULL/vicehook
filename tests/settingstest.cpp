// ViceMenu's ini, key names and spawn search (menu/settings.h), without the game: build/Release/settingstest.exe
#include <cstdio>
#include <cstring>

#include "../menu/settings.h"
#include "../menu/wholefile.h"
#include "../menu/places.h"
#include "../menu/loadouts.h"
#include "../menu/hash64.h"
#include "../menu/profiles.h"
#include "../menu/modlist.h"
#include "../menu/modfiles.h"
#include "../menu/zipread.h"
#include "../menu/weaponlist.h"
#include "../menu/spawnlist.h"
#include "../menu/placelist.h"
#include "../menu/interiornames.h"
#include "../menu/weatherlist.h"
#include "../menu/scenariolist.h"
#include "../menu/cliplist.h"
#include "../menu/interiorlabels.h"
#include "../menu/savespage.h"

#include <set>

static int g_fail;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_fail++;
}

int main() {
    using namespace vm;
    // A damaged file: bad lines are counted and skipped, good lines still read, the last duplicate wins.
    Ini ini = Ini::parse("; comment\r\n[menu]\r\ngod=1\r\nrunRate=9\r\nthis line is junk\r\n=nokey\r\n[keys\r\n"
                         "open=F5\r\n[menu]\r\ngod=0\r\nweather=3\r\n[spawn]\r\nfavourites=0x0000000000000001, junk,0xAB\r\n");
    check(ini.bad == 3, "three bad lines counted");
    check(boolOr(ini.get("menu", "god"), true) == false, "last duplicate wins");
    check(choiceOr(ini.get("menu", "runRate"), 5, 2) == 2, "out-of-range choice falls back to its default");
    check(choiceOr(ini.get("menu", "weather"), 11, 0) == 3, "in-range choice read");
    check(choiceOr(ini.get("menu", "missing"), 4, 1) == 1, "missing choice keeps its default");
    check(ini.get("?", "open") && *ini.get("?", "open") == "F5", "rows under a broken header go to section ?");
    auto keys = keyList(ini.get("spawn", "favourites"), 50);
    check(keys.size() == 2 && keys[0] == 1 && keys[1] == 0xAB, "key list skips junk");
    long long n;
    check(!parseInt("12abc", &n) && parseInt("0x1F", &n) && n == 31 && parseInt("-3", &n) && n == -3, "whole numbers only");

    // Written, then read back the same.
    Ini out;
    out.set("menu", "god", "1");
    out.set("menu", "look", "2");
    out.set("keys", "open", "F4");
    Ini back = Ini::parse(out.text());
    check(back.bad == 0 && back.rows.size() == 3 && *back.get("keys", "open") == "F4" && *back.get("menu", "look") == "2",
          "round trip");

    // A comment after a [header]. A line that ends in ] reads as it always did, whatever the name holds.
    {
        Ini c = Ini::parse("[Keys] ; my keys\na=1\n[Two]# x\nb=2\n[Three]\t;[old]x\nc=3\n[a]b] ; c\nd=4\n[set; one]\ne=5\n");
        auto is = [&c](const char* s, const char* k, const char* v) { return c.get(s, k) && *c.get(s, k) == v; };
        check(c.bad == 0 && is("Keys", "a", "1") && is("Two", "b", "2") && is("Three", "c", "3") && is("a]b", "d", "4") &&
                  is("set; one", "e", "5"), "a ; or # comment after a [header] is left out of its name");
        Ini kept = Ini::parse("[profile: a] ; b]\na=1\n[x]y]\nb=2\n[z] text\nc=3\n[] ; none\nd=4\n[open ; no end\ne=5\n");
        check(kept.bad == 3 && kept.get("profile: a] ; b", "a") && kept.get("x]y", "b") && kept.get("?", "c") && kept.get("?", "d") &&
                  kept.get("?", "e"), "a name with a ] in it keeps its meaning, and text after the ] is still a bad header");

        // Every section and name ViceMenu writes, read by the rule from before and by this one
        auto before = [](const std::string& text) {
            std::vector<std::string> sections;
            for (size_t at = 0, nl; at < text.size(); at = nl + 1) {
                nl = std::min(text.find('\n', at), text.size());
                const std::string line = Ini::trim(text.substr(at, nl - at));
                if (!line.empty() && line[0] == '[')
                    sections.push_back(line.back() != ']' || line.size() < 3 ? "?" : Ini::trim(line.substr(1, line.size() - 2)));
            }
            return sections;
        };
        Ini full;
        for (const char* s : {"menu", "keys", "hotkeys", "spawn", "places", "loadout: a;b", "profile: [night] ; #2", "profile: x]", "outfit: # ;"})
            full.set(s, "k", s);
        const Ini again = Ini::parse(full.text());
        const std::vector<std::string> old = before(full.text());
        bool same = again.bad == 0 && again.rows.size() == full.rows.size() && old.size() == full.rows.size();
        for (size_t i = 0; same && i < old.size(); i++) same = again.rows[i].section == old[i] && again.rows[i].value == old[i];
        check(same, "a ViceMenu.ini reads the same as before, odd profile names too");
    }

    // Key names.
    check(vkFromName("F4") == VK_F4 && vkFromName("f24") == VK_F24 && vkFromName("F25") == 0, "F keys");
    check(vkFromName("numpad8") == VK_NUMPAD8 && vkFromName("NUMPAD") == 0, "numpad keys");
    check(vkFromName("x") == 'X' && vkFromName("7") == '7' && vkFromName("Return") == VK_RETURN, "letters, digits, names");
    check(vkFromName("0x6A") == VK_MULTIPLY && vkFromName("0x1FF") == 0 && vkFromName("banana") == 0, "hex and junk");
    bool round = true;
    for (int vk = 1; vk < 255; vk++)
        if (vkFromName(vkName(vk)) != vk) round = false, printf("  vk 0x%02X -> %s\n", vk, vkName(vk).c_str());
    check(round, "every key name reads back as its key");
    check(vkFromName("shift") == VK_SHIFT && vkFromName("CTRL") == VK_CONTROL && vkFromName("Alt") == VK_MENU &&
              vkFromName("LBUTTON") == VK_LBUTTON && vkFromName("RBUTTON") == VK_RBUTTON && vkFromName("MBUTTON") == VK_MBUTTON,
          "Shift, Ctrl, Alt and the mouse buttons have names");
    check(vkName(VK_SHIFT) == "0x10" && vkName(VK_CONTROL) == "0x11" && vkName(VK_MENU) == "0x12" && vkName(VK_LBUTTON) == "0x01",
          "those keys are still written as hex, as before they had names");
    check(vkLabel(VK_NUMPAD5) == "Num 5" && vkLabel(VK_MULTIPLY) == "Num *" && vkLabel(VK_F4) == "F4", "screen labels");

    // 0.7: menu keys with a second key each, routing, hotkeys and their conflicts, the update answer.
    {
        Bindings b;
        check(b.key[K_OPEN][0] == VK_F4 && b.key[K_UP][0] == VK_NUMPAD8 && b.key[K_DOWN][0] == VK_NUMPAD2 &&
                  b.key[K_LEFT][0] == VK_NUMPAD4 && b.key[K_RIGHT][0] == VK_NUMPAD6 && b.key[K_SELECT][0] == VK_NUMPAD5 &&
                  b.key[K_BACK][0] == VK_NUMPAD0 && b.key[K_FAV][0] == VK_MULTIPLY,
              "default keys: the 0.6 numpad keys, unchanged");
        check(b.menuKey(VK_UP) == K_UP && b.menuKey(VK_DOWN) == K_DOWN && b.menuKey(VK_LEFT) == K_LEFT &&
                  b.menuKey(VK_RIGHT) == K_RIGHT && b.menuKey(VK_RETURN) == K_SELECT && b.menuKey(VK_BACK) == K_BACK,
              "arrows, Enter and Backspace are menu keys too");

        // A 0.6 ini: its [keys] read as written, the second keys keep their defaults, nothing is counted bad.
        Ini old = Ini::parse("[menu]\ngod=1\ncheckUpdates=0\n[keys]\nopen=F4\nup=NUMPAD8\ndown=NUMPAD2\nleft=NUMPAD4\n"
                             "right=NUMPAD6\nselect=NUMPAD5\nback=NUMPAD0\nfavourite=MULTIPLY\n");
        Bindings o;
        int bad = 0;
        o.read(old, &bad);
        check(bad == 0 && memcmp(o.key, kKeyDefault, sizeof(o.key)) == 0 && o.hot.empty(), "a 0.6 ini reads with no change");
        Ini laptop = Ini::parse("[keys]\nup=UP\ndown=DOWN\nselect=RETURN\nback=BACK\n");  // the 0.6 README's laptop advice
        Bindings l;
        l.read(laptop, &bad);
        check(bad == 0 && l.menuKey(VK_UP) == K_UP && l.menuKey(VK_RETURN) == K_SELECT && l.menuKey(VK_NUMPAD8) == K_NONE,
              "a 0.6 laptop ini still works");

        // Routing: menu open vs closed.
        Route r = route(b, VK_UP, true);
        check(r.menuKey == K_UP && r.keepFromGame && !r.hot, "open: Up moves the menu and is kept from the game");
        r = route(b, VK_RETURN, true);
        check(r.menuKey == K_SELECT && r.keepFromGame, "open: Enter selects and is kept from the game");
        r = route(b, VK_BACK, true);
        check(r.menuKey == K_BACK && r.keepFromGame, "open: Backspace goes back and is kept from the game");
        r = route(b, VK_NUMPAD8, true);
        check(r.menuKey == K_UP && r.keepFromGame, "open: Num 8 moves the menu and is kept from the game");
        r = route(b, 'W', true);
        check(r.menuKey == K_NONE && !r.keepFromGame, "open: other keys still reach the game");
        bool closedToGame = true;
        for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_NUMPAD5}) {
            r = route(b, vk, false);
            closedToGame &= r.menuKey == K_NONE && !r.keepFromGame && !r.hot;
        }
        check(closedToGame, "closed: arrows, Enter, Backspace and the numpad go to the game");
        r = route(b, VK_F4, false);
        check(r.menuKey == K_OPEN && !r.keepFromGame, "closed: F4 opens the menu");

        // Hotkeys and their conflicts.
        std::string why;
        check(b.setHotkey("God mode", VK_F5, &why), "F5 for God mode");
        r = route(b, VK_F5, false);
        check(r.hot && r.hot->id == "God mode" && !r.keepFromGame, "closed: F5 runs God mode");
        r = route(b, VK_F5, true);
        check(!r.hot && r.menuKey == K_NONE, "open: hotkeys wait");
        check(!b.setHotkey("Repair and clean", VK_F5, &why) && why == "already the hotkey of God mode", "refused: another hotkey");
        check(!b.setHotkey("Repair and clean", VK_F4, &why) && why == "already the menu key Open / close", "refused: the open key");
        check(!b.setHotkey("Repair and clean", VK_RETURN, &why) && why == "already the menu key Select", "refused: Enter");
        check(!b.setHotkey("Repair and clean", VK_NUMPAD8, &why), "refused: Num 8");
        bool reserved = true;
        for (int vk : {VK_ESCAPE, VK_LBUTTON, VK_SHIFT, VK_INSERT, VK_OEM_3, VK_NUMLOCK, VK_GAMEPAD_A, 0})
            reserved &= !b.setHotkey("Repair and clean", vk ? vk : 0xFF, &why);
        check(reserved, "refused: Esc, mouse, Shift, Insert, `, NumLock, pad buttons");
        check(b.setHotkey("God mode", VK_F6, &why) && b.hot.size() == 1 && b.hot[0].vk == VK_F6, "a new key moves the hotkey");
        check(b.setHotkey("God mode", 0, &why) && b.hot.empty(), "key 0 removes it");
        check(b.setHotkey("Repair and clean", VK_F6, &why) && b.setHotkey("God mode", VK_F5, &why), "two hotkeys");
        check(!b.setMenuKey(K_UP, 1, VK_F6, &why) && why == "already the hotkey of Repair and clean", "refused: a menu key on a hotkey");
        check(!b.setMenuKey(K_UP, 1, VK_RETURN, &why) && why == "already the menu key Select", "refused: a menu key on another");
        check(b.setMenuKey(K_UP, 1, VK_NUMPAD8, &why), "a menu key's two keys may be the same");
        check(b.setMenuKey(K_UP, 1, 'I', &why) && b.menuKey('I') == K_UP && b.menuKey(VK_UP) == K_NONE, "second key changed");
        check(b.setMenuKey(K_LEFT, 1, 0, &why) && b.key[K_LEFT][1] == 0, "a second key can be cleared");
        check(!b.setMenuKey(K_LEFT, 0, 0, &why), "a first key can't");

        // Keys and hotkeys written, then read back the same.
        Ini w;
        b.write(w);
        Ini back2 = Ini::parse(w.text());
        Bindings c;
        bad = 0;
        c.read(back2, &bad);
        check(bad == 0 && memcmp(c.key, b.key, sizeof(c.key)) == 0 && c.hot.size() == 2 && c.hotkey(VK_F6) &&
                  c.hotkey(VK_F6)->id == "Repair and clean" && c.hotkey(VK_F5)->id == "God mode",
              "keys and hotkeys round trip");
        check(*back2.get("keys", "up2") == "I" && *back2.get("keys", "left2") == "none" && *back2.get("hotkeys", "F5") == "God mode",
              "written as up2=I, left2=none, F5=God mode");

        // Bad hotkey lines are skipped and counted: a taken key, a menu key, an unknown key, no item.
        Ini h = Ini::parse("[hotkeys]\nF5=God mode\nF5=Heal\nNUMPAD5=Heal\nBANANA=Heal\nF7=\nF8=Speed boost\n");
        Bindings d;
        bad = 0;
        d.read(h, &bad);
        check(bad == 4 && d.hot.size() == 2 && d.hotkey(VK_F5)->id == "God mode" && d.hotkey(VK_F8), "bad hotkey lines skipped");

        // ViceHook's console and reload keys, as ViceMenu reads them (getHookKey): ` and Insert unless moved.
        check(bindable(VK_INSERT, VK_OEM_3, VK_F7) && !bindable(VK_F7, VK_OEM_3, VK_F7) && !bindable(VK_OEM_3, VK_OEM_3, 0) &&
                  bindable(VK_OEM_3, 0, 0),
              "bindable: ViceHook's keys refused wherever they are; a key they left is free; 0 is no key");
        Bindings m;
        m.hookKey[1] = VK_F7;  // a plugin moved ViceHook's reload from Insert to F7
        check(!m.setHotkey("Heal", VK_F7, &why) && m.setHotkey("Heal", VK_INSERT, &why) && !m.setHotkey("Heal", VK_OEM_3, &why) &&
                  m.hotkey(VK_INSERT),
              "reload moved to F7: F7 refused, Insert free, ` still the console's");
        Bindings mr;
        mr.hookKey[1] = VK_F7;
        bad = 0;
        mr.read(Ini::parse("[hotkeys]\nINSERT=Heal\nF7=God mode\n"), &bad);
        check(bad == 0 && mr.hotkey(VK_INSERT) && mr.hotkey(VK_F7) && mr.hookKey[1] == VK_F7 &&
                  !mr.setHotkey("Repair and clean", VK_F7, &why) && why == "that key can't be bound",
              "reload moved to F7: the ini's F7 hotkey is kept (it waits for F7 to be free); the Keys page still refuses F7");

        // N55: which key can be ViceHook's console key (0) or reload key (1), and what is in the way of one that can't.
        Bindings hk;
        hk.setHotkey("God mode", VK_F5, &why, CH_CTRL);
        auto says = [&hk](int which, int vk, HookClashWhy want) { return hk.hookClash(which, vk).why == want; };
        check(says(0, VK_F10, HC_NONE) && says(1, VK_F10, HC_NONE) && says(0, 'O', HC_NONE) && says(0, VK_OEM_3, HC_NONE),
              "hook keys: a free key is fine, and so is the one it has");
        check(says(0, VK_LBUTTON, HC_BUTTON) && says(0, VK_XBUTTON2, HC_BUTTON) && says(1, VK_GAMEPAD_A, HC_BUTTON) &&
                  says(0, VK_SHIFT, HC_KEY) && says(0, VK_ESCAPE, HC_KEY) && says(1, VK_NUMLOCK, HC_KEY) && says(0, VK_LWIN, HC_KEY),
              "hook keys: refused: mouse, pad, Shift, Esc, NumLock, the Windows key");
        check(says(0, VK_INSERT, HC_OTHER) && says(1, VK_OEM_3, HC_OTHER) && hk.hookClash(0, VK_INSERT, 0).why == HC_NONE,
              "hook keys: refused: ViceHook's other key, unless that one moves too");
        check(hk.hookClash(0, VK_F4).menuKey == K_OPEN && hk.hookClash(1, VK_RETURN).menuKey == K_SELECT &&
                  says(0, VK_HOME, HC_MENU),
              "hook keys: refused: a menu key, its first or its second, and it says which");
        check(says(0, VK_F5, HC_HOTKEY) && hk.hookClash(0, VK_F5).hotkey->id == "God mode",
              "hook keys: refused: a hotkey's key, also when the hotkey needs Ctrl");

        // M7: chords (Ctrl, Shift, Alt), pad combos and on-foot / in-vehicle conditions.
        {
            Hotkey ch;
            const bool parsed = parseChord("ctrl+shift+F5", ch) && ch.vk == VK_F5 && ch.mods == (CH_CTRL | CH_SHIFT) && !ch.pad &&
                                !ch.when && parseChord("PAD LB+A IN VEHICLE", ch) && !ch.vk && ch.when == 2 &&
                                ch.pad == (padBit(VK_GAMEPAD_LEFT_SHOULDER) | padBit(VK_GAMEPAD_A)) &&
                                parseChord("F6 on foot", ch) && ch.vk == VK_F6 && ch.when == 1 && !parseChord("PAD A", ch) &&
                                !parseChord("CTRL+BANANA", ch) && !parseChord("HYPER+F5", ch) && !parseChord("PAD LB+Z", ch);
            check(parsed, "chords read: Ctrl+Shift+F5, a pad combo in a vehicle, F6 on foot; one button, an unknown key or modifier refused");
            Bindings k;
            check(k.setHotkey("God mode", VK_F5, &why, CH_CTRL) && k.setHotkey("Heal", VK_F5, &why) &&
                      k.setHotkey("Repair and clean", VK_UP, &why, CH_CTRL) && !k.setHotkey("Flip", VK_UP, &why) &&
                      why == "already the menu key Up",
                  "Ctrl+F5 and F5 are two hotkeys; Ctrl+Up is free, Up is the menu's");
            Route r1 = route(k, VK_F5, false, CH_CTRL), r2 = route(k, VK_F5, false, 0), r3 = route(k, VK_F5, false, CH_SHIFT);
            check(r1.hot && r1.hot->id == "God mode" && r2.hot && r2.hot->id == "Heal" && r3.hot && r3.hot->id == "Heal",
                  "Ctrl+F5 runs its own; F5 with Shift held (sprinting) still runs F5's");
            check(!k.setHotkey("Flip", VK_F5, &why, CH_CTRL) && why == "already the hotkey of God mode" &&
                      k.setWhen("God mode", 1, &why) && k.setHotkey("Flip", VK_F5, &why, CH_CTRL, 0, 2) &&
                      !k.setWhen("Flip", 0, &why) && k.hotkeyFor("Flip")->when == 2,
                  "conflicts: the same keys clash unless one works on foot and the other in a vehicle");
            check(k.match(VK_F5, CH_CTRL, 0, 1)->id == "God mode" && k.match(VK_F5, CH_CTRL, 0, 2)->id == "Flip",
                  "on foot Ctrl+F5 is God mode's, in a vehicle Flip's");
            const int lbA = padBit(VK_GAMEPAD_LEFT_SHOULDER) | padBit(VK_GAMEPAD_A);
            const int rbRight = padBit(VK_GAMEPAD_RIGHT_SHOULDER) | padBit(VK_GAMEPAD_DPAD_RIGHT);
            check(k.setHotkey("Speed boost", 0, &why, 0, lbA) && !k.setHotkey("Weather", 0, &why, 0, padBit(VK_GAMEPAD_A)) &&
                      why == "hold two or more buttons" && !k.setHotkey("Weather", 0, &why, 0, rbRight | padBit(VK_GAMEPAD_A)) &&
                      why == "RB + d-pad right opens the menu" && !k.setHotkey("Weather", 0, &why, 0, lbA),
                  "pad combos: LB+A taken once; one button and the open combo refused");
            Ini written;
            k.write(written);
            Bindings again;
            bad = 0;
            again.read(Ini::parse(written.text()), &bad);
            check(bad == 0 && again.hot.size() == k.hot.size() && *written.get("hotkeys", "CTRL+F5 ON FOOT") == "God mode" &&
                      *written.get("hotkeys", "CTRL+F5 IN VEHICLE") == "Flip" && *written.get("hotkeys", "PAD LB+A") == "Speed boost" &&
                      *written.get("hotkeys", "F5") == "Heal" && again.match(0, 0, lbA, 1)->id == "Speed boost",
                  "chords, combos and conditions written and read back; a plain key still F5=");
            check(chordName(*again.hotkeyFor("God mode"), true) == "Ctrl+F5" && chordName(*again.hotkeyFor("Speed boost"), true) == "LB+A",
                  "on screen: Ctrl+F5, LB+A");
            k.resetKeys();
            check(k.hotkeyFor("Repair and clean") && k.hotkeyFor("Heal"), "putting the menu keys back keeps chords");
        }

        // M8: profiles, [profile: Name] sections with [menu]'s keys.
        {
            int pbad = 0;
            auto ps = readProfiles(Ini::parse("[menu]\ngod=1\n[profile: Driving]\nvehGod=1\ngod=0\n[profile: Driving]\nseatbelt=1\n"
                                              "[profile:  ]\ngod=1\n[profile: Walk]\nsuperJump=1\n"), &pbad);
            check(pbad == 1 && ps.size() == 2 && ps[0].name == "Driving" && ps[0].values.size() == 3 && ps[0].values["god"] == "0" &&
                      ps[1].name == "Walk",
                  "profiles read: a section split in two joins, one with no name skipped");
            check(nextProfileName(ps) == "Profile 1" && keepProfile(ps, "Profile 1", {{"god", "1"}}) &&
                      nextProfileName(ps) == "Profile 2" && keepProfile(ps, "Walk", {{"fastRun", "1"}}) && ps.size() == 3 &&
                      ps[1].values.size() == 1 && ps[1].values["fastRun"] == "1",
                  "profiles: a new name adds one, a taken name replaces its settings");
            for (int i = 0; ps.size() < kMaxProfiles; i++) keepProfile(ps, "P" + std::to_string(i), {{"god", "1"}});
            check(!keepProfile(ps, "One too many", {}) && keepProfile(ps, "Walk", {{"god", "0"}}), "profiles: at most 8; one kept can still change");
            Ini pw;
            writeProfiles(pw, ps);
            pbad = 0;
            auto again = readProfiles(Ini::parse(pw.text()), &pbad);
            check(pbad == 0 && again.size() == ps.size() && again[0].values == ps[0].values && again[2].name == "Profile 1",
                  "profiles written and read back");
        }

        // #78: ViceMenu's own zip reader, for Wine and Proton, which have no tar.exe. A zip Python's zipfile made: a
        // folder, a deflated main.lua and a stored README.
        {
            const std::string z(
                "\x50\x4b\x03\x04\x14\x00\x00\x00\x00\x00\x00\x00\x21\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x08\x00"
                "\x00\x00\x73\x63\x72\x69\x70\x74\x73\x2f\x50\x4b\x03\x04\x14\x00\x00\x00\x08\x00\x94\x11\x92\x5d\x6c\x0a\x62\xaa"
                "\x2d\x00\x00\x00\x57\x03\x00\x00\x16\x00\x00\x00\x73\x63\x72\x69\x70\x74\x73\x2f\x72\x61\x64\x69\x6f\x2f\x6d\x61"
                "\x69\x6e\x2e\x6c\x75\x61\xd3\xd5\x55\x48\x54\x28\x4a\x4c\xc9\xcc\x57\xc8\xcd\x4f\xe1\x2a\xcb\xd0\xcb\xc9\x4f\xd7"
                "\x50\x2a\x2e\x49\x2c\xc9\xcc\xcf\x53\x50\x4d\x51\xd2\x1c\x15\x1c\x15\x1c\x15\x24\x4d\x10\x00\x50\x4b\x03\x04\x14"
                "\x00\x00\x00\x00\x00\x94\x11\x92\x5d\xcf\x62\x20\x19\x05\x00\x00\x00\x05\x00\x00\x00\x18\x00\x00\x00\x73\x63\x72"
                "\x69\x70\x74\x73\x2f\x72\x61\x64\x69\x6f\x2f\x52\x45\x41\x44\x4d\x45\x2e\x74\x78\x74\x70\x6c\x61\x69\x6e\x50\x4b"
                "\x01\x02\x14\x00\x14\x00\x00\x00\x00\x00\x00\x00\x21\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x08\x00"
                "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x00\x00\x00\x00\x73\x63\x72\x69\x70\x74\x73\x2f\x50\x4b\x01\x02"
                "\x14\x00\x14\x00\x00\x00\x08\x00\x94\x11\x92\x5d\x6c\x0a\x62\xaa\x2d\x00\x00\x00\x57\x03\x00\x00\x16\x00\x00\x00"
                "\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x26\x00\x00\x00\x73\x63\x72\x69\x70\x74\x73\x2f\x72\x61\x64\x69\x6f\x2f"
                "\x6d\x61\x69\x6e\x2e\x6c\x75\x61\x50\x4b\x01\x02\x14\x00\x14\x00\x00\x00\x00\x00\x94\x11\x92\x5d\xcf\x62\x20\x19"
                "\x05\x00\x00\x00\x05\x00\x00\x00\x18\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x87\x00\x00\x00\x73\x63"
                "\x72\x69\x70\x74\x73\x2f\x72\x61\x64\x69\x6f\x2f\x52\x45\x41\x44\x4d\x45\x2e\x74\x78\x74\x50\x4b\x05\x06\x00\x00"
                "\x00\x00\x03\x00\x03\x00\xc0\x00\x00\x00\xc2\x00\x00\x00\x00\x00",
                408);
            std::vector<vm::ZipEntry> es;
            std::string why, main, readme;
            check(vm::zipEntries(z, &es, &why) && es.size() == 3 && es[0].name == "scripts/" && es[1].name == "scripts/radio/main.lua" &&
                      es[1].method == 8 && es[2].method == 0,
                  "zip reader: the entries of a zip, deflated and stored");
            std::string want = "-- a radio mod\n";
            for (int i = 0; i < 40; i++) want += "vh.log(\"station %d\")\n";
            check(es.size() == 3 && vm::zipRead(z, es[1], &main, &why) && main == want, "zip reader: a deflated file comes out whole");
            check(es.size() == 3 && vm::zipRead(z, es[2], &readme, &why) && readme == "plain", "zip reader: a stored file");
            std::string bad = z;
            bad[bad.find("plain")] = 'P';  // the stored file's bytes, not its CRC
            check(es.size() == 3 && !vm::zipRead(bad, es[2], &readme, &why) && why.find("CRC-32") != std::string::npos,
                  "zip reader: a changed file is refused by its CRC-32");
            check(!vm::zipEntries("not a zip at all, but long enough to look", &es, &why) && why == "no zip end record",
                  "zip reader: not a zip");
            const std::string made = vm::zipStore({{"scripts/m/main.lua", "x = 1\n"}, {"vicemod.json", "{}"}});
            std::string got;
            check(vm::zipEntries(made, &es, &why) && es.size() == 2 && es[0].name == "scripts/m/main.lua" &&
                      vm::zipRead(made, es[0], &got, &why) && got == "x = 1\n",
                  "zip writer: a zip it makes reads back");
        }

        // An update keeps the player's saved values (vh.store's store.json) and config.ini, and a first install takes the zip's.
        {
            wchar_t base[MAX_PATH];
            GetTempPathW(MAX_PATH, base);
            const std::wstring t = std::wstring(base) + L"vh-modfiles-" + std::to_wstring(GetCurrentProcessId());
            const std::wstring from = t + L"\\from", to = t + L"\\to", fresh = t + L"\\fresh";
            auto put = [](const std::wstring& p, const char* text) {
                FILE* f = nullptr;
                if (_wfopen_s(&f, p.c_str(), L"wb") == 0) fputs(text, f), fclose(f);
            };
            auto get = [](const std::wstring& p) {
                std::string s;
                FILE* f = nullptr;
                if (_wfopen_s(&f, p.c_str(), L"rb") == 0) {
                    for (int c; (c = fgetc(f)) != EOF;) s += static_cast<char>(c);
                    fclose(f);
                }
                return s;
            };
            auto unpack = [&] {
                for (auto& p : {t, from, from + L"\\lib"}) CreateDirectoryW(p.c_str(), nullptr);
                put(from + L"\\main.lua", "new"), put(from + L"\\Store.json", "zip"), put(from + L"\\lib\\store.json", "zip"),
                    put(from + L"\\Config.ini", "zip"), put(from + L"\\lib\\config.ini", "zip");
            };
            unpack();
            check(vm::moveTree(from, fresh) && get(fresh + L"\\main.lua") == "new" && get(fresh + L"\\store.json") == "zip" &&
                      get(fresh + L"\\config.ini") == "zip" && get(fresh + L"\\lib\\store.json") == "zip",
                  "mod files: a first install takes the zip's store.json and config.ini");
            unpack();
            for (auto& p : {to, to + L"\\lib"}) CreateDirectoryW(p.c_str(), nullptr);
            put(to + L"\\main.lua", "old"), put(to + L"\\store.json", "player"), put(to + L"\\lib\\store.json", "old"),
                put(to + L"\\config.ini", "player"), put(to + L"\\lib\\config.ini", "old");
            check(vm::moveTree(from, to) && get(to + L"\\main.lua") == "new" && get(to + L"\\store.json") == "player" &&
                      get(to + L"\\config.ini") == "player",
                  "mod files: an update keeps the player's store.json and config.ini and replaces the rest");
            check(get(to + L"\\lib\\store.json") == "zip" && get(to + L"\\lib\\config.ini") == "zip",
                  "mod files: a store.json or config.ini in a folder of the mod is the mod's own");
            for (auto& p : {from, to, fresh}) {
                for (auto f : {L"\\lib\\store.json", L"\\lib\\config.ini", L"\\store.json", L"\\config.ini", L"\\main.lua"}) DeleteFileW((p + f).c_str());
                RemoveDirectoryW((p + L"\\lib").c_str()), RemoveDirectoryW(p.c_str());
            }
            // Only plain files and folders are moved, and removing the folder leaves everything outside it.
            unpack();
            check(vm::plainTree(from), "mod files: plain files and folders are fine");
            CreateDirectoryW(fresh.c_str(), nullptr);
            put(fresh + L"\\kept.txt", "kept");
            const std::wstring link = from + L"\\lib\\data";
            _wsystem((L"mklink /J \"" + link + L"\" \"" + fresh + L"\" >nul").c_str());
            check(GetFileAttributesW((link + L"\\kept.txt").c_str()) != INVALID_FILE_ATTRIBUTES, "mod files: the test's folder is set up");
            check(!vm::plainTree(from) && !vm::plainTree(link), "mod files: anything else is refused");
            check(!vm::moveTree(from, to) && !vm::moveTree(link, to) && get(fresh + L"\\kept.txt") == "kept" &&
                      GetFileAttributesW((to + L"\\lib\\data").c_str()) == INVALID_FILE_ATTRIBUTES,
                  "mod files: anything else is not moved");
            SetFileAttributesW((from + L"\\lib").c_str(), FILE_ATTRIBUTE_READONLY);
            check(vm::removeTree(from) && GetFileAttributesW(from.c_str()) == INVALID_FILE_ATTRIBUTES && get(fresh + L"\\kept.txt") == "kept",
                  "mod files: the folder is removed, files outside it stay");
            // A plugin with an accent in its name is found under its real name, the one the unpacked file has.
            const auto accent = vm::planZip({"vicemod.json", "asi/Caf\xC3\xA9.asi"}, R"({"id": "cafe", "name": "x", "version": "1"})");
            const std::wstring wide = accent.asi.size() == 1 ? vm::wideName(accent.asi[0]) : L"";
            check(accent.ok && wide == L"Caf\u00E9.asi", "mod files: a plugin's name with an accent");
            check(vm::wideName("Caf\xE9.asi", 1252) == L"Caf\u00E9.asi" && vm::wideName("").empty(), "mod files: a name in a Windows code page");
            check(vm::entryName("caf\x82.lua", false, 437) == "caf\xC3\xA9.lua" && vm::entryName("caf\xC3\xA9.lua", false, 437) == "caf\xC3\xA9.lua" &&
                      vm::entryName("a.lua", false).size() == 5, "mod files: a zip Explorer made, a name with an accent");
            put(t + L"\\Caf\u00E9.asi", "plugin");
            check(MoveFileExW((t + L"\\" + wide).c_str(), (fresh + L"\\" + wide).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) &&
                      get(fresh + L"\\Caf\u00E9.asi") == "plugin",
                  "mod files: a plugin with an accent in its name is moved");
            // An update takes out the plugins the new version doesn't have, when they are still the ones it put there.
            CreateDirectoryW(to.c_str(), nullptr);
            put(to + L"\\Old.asi", "aa"), put(to + L"\\Off.asi.off", "bb"), put(to + L"\\Mine.asi", "changed"), put(to + L"\\Same.asi", "dd");
            put(to + L"\\Busy.dll", "ee"), put(to + L"\\ViceMenu.asi", "ff"), put(t + L"\\Up.asi", "gg");
            vm::RecordedMod was;
            was.asi = {{"Old.asi", "AA"}, {"Off.asi", "BB"}, {"Mine.asi", "CC"}, {"same.asi", "DD"}, {"Busy.dll", "EE"}, {"ViceMenu.asi", "FF"},
                       {"../Up.asi", "GG"}, {"Gone.asi", "HH"}};
            HANDLE held = CreateFileW((to + L"\\Busy.dll").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool any = false;
            const auto stuck = vm::removeOldPlugins(to, was, {"Same.asi"}, get, &any);
            CloseHandle(held);
            check(any && get(to + L"\\Old.asi").empty() && get(to + L"\\Off.asi.off").empty(), "a package's update: old plugins go, one turned off too");
            check(get(to + L"\\Mine.asi") == "changed" && get(to + L"\\Same.asi") == "dd", "a package's update: a changed plugin and one it still has stay");
            check(get(to + L"\\ViceMenu.asi") == "ff" && get(t + L"\\Up.asi") == "gg", "a package's update: only a mod's own plugins");
            check(stuck.size() == 1 && stuck[0].first == "Busy.dll" && get(to + L"\\Busy.dll") == "ee", "a package's update: a plugin in use is kept track of");
            // Two packages with the same plugin: an update of one keeps what the other has.
            CreateDirectoryW((to + L"\\ViceHook-mods").c_str(), nullptr);
            put(to + L"\\ViceHook-mods\\demo.json", R"({"version":"1","asi":[{"file":"Mine.asi","sha256":"CC"}]})");
            put(to + L"\\ViceHook-mods\\two.json", R"({"version":"1","asi":[{"file":"Both.asi","sha256":"JJ"}]})");
            put(to + L"\\Both.asi", "jj");
            was.asi = {{"both.asi", "JJ"}};
            const auto others = vm::othersPlugins(to, "Demo", was.asi, get, get);
            check(others == std::vector<std::string>{"Both.asi"} && vm::removeOldPlugins(to, was, others, get, &any).empty() &&
                      get(to + L"\\Both.asi") == "jj",
                  "a package's update: a plugin another package has too stays");
            // With another build in it, the other package's record gets the hash of the one that is there.
            put(to + L"\\ViceHook-mods\\two.json", R"({"version":"1","asi":[{"file":"Mine.asi","sha256":"OLD"},{"file":"Both.asi","sha256":"OLD"}]})");
            vm::othersPlugins(to, "demo", was.asi, get, get);
            check(get(to + L"\\ViceHook-mods\\two.json") == R"({"version":"1","asi":[{"file":"Mine.asi","sha256":"OLD"},{"file":"Both.asi","sha256":"JJ"}]})",
                  "a package's update: the other package's record follows the plugin that is there");
            put(to + L"\\Both.asi", "changed"), was.asi = {{"Both.asi", "KK"}};
            vm::othersPlugins(to, "demo", was.asi, get, get);
            check(get(to + L"\\ViceHook-mods\\two.json").find("KK") == std::string::npos, "a package's update: not for a plugin the player changed");
            check(vm::removeTree(t) && GetFileAttributesW(t.c_str()) == INVALID_FILE_ATTRIBUTES, "mod files: the test's folder is removed");
        }

        // What a package's record says, as install.ps1 and ViceMenu write it.
        {
            const vm::RecordedMod ps = vm::recordedMod(
                "\xEF\xBB\xBF{\r\n  \"id\": \"demo\", \"name\": \"a \\\"b\\\" [\", \"version\": \"1.0.0\",\r\n  \"asi\": [ { \"file\": \"Caf\\u00e9.asi\", \"sha256\": \"AB\" },"
                " { \"file\": \"it\\u0027s.dll\", \"sha256\": \"cd\" } ],\r\n \"scripts\": true, \"data\": \"demo-data\", \"loose\": [] }");
            check(ps.read && ps.scripts && ps.data && !ps.other && ps.asi.size() == 2 && ps.asi[0].first == "Caf\xC3\xA9.asi" &&
                      ps.asi[0].second == "AB" && ps.asi[1].first == "it's.dll" && ps.asi[1].second == "cd",
                  "a package's record: install.bat's");
            const vm::RecordedMod ours = vm::recordedMod(R"({"id":"demo","name":"x","version":"1","asi":[],"scripts":false,"data":null})");
            check(ours.read && !ours.scripts && !ours.data && !ours.other && ours.asi.empty(), "a package's record: ViceMenu's");
            check(vm::recordedMod(R"({"version":"1","data":null,"loose":[{"file":"a","sha256":"b"}]})").other &&
                      vm::recordedMod(R"({"version":"1","files":{"file":"a","sha256":"b"}})").other,
                  "a package's record: loose and other files");
            check(!vm::recordedMod("").read && !vm::recordedMod(R"({"version":"1","asi":[{"file":"x.asi")").read &&
                      !vm::recordedMod(std::string(5000, '[')).read && !vm::recordedMod("[1]").read,
                  "a package's record: one that is cut short isn't one");
        }

        // M10: what the Mods page installs from a zip, and the versions it reads.
        {
            auto lua = planZip({"scripts/", "scripts/radio/", "scripts/radio/main.lua", "scripts/radio/util.lua"}, "");
            check(lua.ok && lua.id == "radio" && lua.scripts && !lua.package && lua.asi.empty(), "zip: a Lua mod zip");
            const std::string vm = R"({"id": "phone-app", "name": "Phone \"app\"", "version": "1.0.0"})";
            auto pkg = planZip({"vicemod.json", "asi/PhoneApp.asi", "scripts/phone-app/main.lua", "data/vicerpf-mod.json"}, vm);
            check(pkg.ok && pkg.package && pkg.id == "phone-app" && pkg.name == "Phone \"app\"" && pkg.asi.size() == 1 &&
                      pkg.asi[0] == "PhoneApp.asi" && pkg.scripts && pkg.data,
                  "zip: a package with a plugin, a Lua part and data");
            int refused = 0;
            for (auto& z : std::vector<std::vector<std::string>>{
                     {"scripts/a/main.lua", "scripts/b/main.lua"},          // two ids
                     {"scripts/a/../../ViceHook.dll", "scripts/a/main.lua"},  // a parent part
                     {"/scripts/a/main.lua"}, {"C:/x/main.lua"}, {"scripts\\a\\main.lua"},
                     {"scripts/a/util.lua"},                                 // no main.lua
                     {"readme.txt"}})
                refused += !planZip(z, "").ok;
            for (auto& z : std::vector<std::vector<std::string>>{
                     {"vicemod.json", "asi/ViceHook.dll"}, {"vicemod.json", "asi/sub/x.asi"}, {"vicemod.json", "other/x"},
                     {"vicemod.json", "scripts/phone-app/util.lua"}, {"vicemod.json"}})
                refused += !planZip(z, vm).ok;
            refused += !planZip({"vicemod.json", "asi/x.asi"}, R"({"id": "a b", "name": "x", "version": "1"})").ok;
            check(refused == 13, "zip: two ids, unsafe paths, no main.lua, stray files, our own DLLs, a bad id refused (13)");
            for (const char* id : {"nul", "con", "com1", "NUL"})
                check(!planZip({"vicemod.json", "asi/x.asi"}, "{\"id\": \"" + std::string(id) + "\", \"name\": \"x\", \"version\": \"1\"}").ok,
                      "zip: an id that Windows keeps for a device is refused");
            // The same names as in tests/installtest.ps1, and three only this rule sees.
            std::string taken;
            for (const char* n : {
                     "asi/ViceHook.dll", "asi/vicehook.DLL", "asi/ViceMenu.asi", "asi/version.dll", "asi/readme.txt", "asi/sub/x.asi",
                     "asi/x.asi.", "asi/x.asi ", "asi/x\n.asi", "asi/x.asi:y", "asi/VICEHO~1.DLL", "scripts/phone-app/con.txt",
                     "scripts/phone-app/x.lua.", "scripts/phone-app/x ", "scripts/phone-app/x\ty.lua", "scripts/phone-app/x?.lua",
                     "scripts/phone-app//x.lua", "scripts/phone-app/../x.lua", "../x.txt", "../mods2/x.txt", "/x.txt", "C:/x.txt",
                     "scripts\\phone-app\\x.lua", "asi\\x.asi", "scripts/phone-app/x\ty/", "other/x.txt",
                     "scripts/phone-app/COM1", "scripts/phone-app/lpt\xC2\xB9.txt", "scripts/phone-app/nul .txt"})
                if (planZip({"vicemod.json", "asi/PhoneApp.asi", "scripts/phone-app/main.lua", n}, vm).ok) taken += std::string(" ") + n;
            check(taken.empty(), ("zip: file names that don't belong are refused" + taken).c_str());
            check(planZip({"vicemod.json", "asi/PhoneApp.ASI", "asi/Phone Helper.v2.dll", "scripts/phone-app/", "scripts/phone-app/main.lua",
                           "scripts/phone-app/lib/console.lua", "scripts/phone-app/.luarc.json", "scripts/phone-app/com10.lua"}, vm).ok,
                  "zip: a package with an .asi, a .dll and a Lua part");
            check(zipStart("PK\x03\x04rest") && !zipStart("PK") && !zipStart("PKG/main.lua") && !zipStart(""), "zip: how a zip file starts");
            check(versionIn("v1.2.0") == 0x010200 && versionIn("garage-1.10.3") == 0x010A03 && versionIn("1.2") == 0 &&
                      versionIn("x") == 0 && versionIn("v300.0.0") == 0,
                  "versions: the first a.b.c of a tag");
            check(jsonField(R"({"tag_name":"v0.12.0","name":"x"})", "tag_name") == "v0.12.0" && jsonField("{}", "id").empty(),
                  "json: a string field");
        }

        // NumLock hint: only when NumLock is off and a numpad key is a menu key.
        Bindings noNum;
        for (int k = K_OPEN; k < K_COUNT; k++) noNum.key[k][0] = VK_F13 + k;
        check(numLockHint(Bindings(), false) && !numLockHint(Bindings(), true) && !numLockHint(noNum, false), "NumLock hint");

        // The update answer: missing or unreadable is "not answered" (ask once), and only yes checks.
        std::string one = "1", zero = "0", on = "on", junk = "maybe";
        check(updateAnswer(nullptr) == -1 && updateAnswer(&junk) == -1 && updateAnswer(&one) == 1 &&
                  updateAnswer(&on) == 1 && updateAnswer(&zero) == 0,
              "update answer: missing -1, yes 1, no 0");
        check(updateAnswer(old.get("menu", "checkUpdates")) == 0 && updateAnswer(laptop.get("menu", "checkUpdates")) == -1,
              "a 0.6 ini's checkUpdates=0 is an answer; none asks");
    }

    // About's long lines wrap to the panel: every row fits, nothing is lost, rows break after a space, \ or ;.
    {
        std::string layer = "Layer: VIctory (or a fork) (victory.exe; game image victory-image-b99f876b74d4a77f-p2f9ea84c.dll)";
        std::string log = "Log: C:\\Users\\some.user\\AppData\\Local\\victory\\mods\\ViceHook.log";
        bool fits = true, whole = true;
        for (auto* l : {&layer, &log}) {
            auto rows = wrapRows(*l, 40);
            std::string joined;
            for (size_t i = 0; i < rows.size(); i++) {
                fits &= rows[i].size() <= 40;
                joined += i ? rows[i].substr(4) : rows[i];
                printf("  [%s]\n", rows[i].c_str());
            }
            std::string want = *l;  // the space a row starts without is the only thing dropped
            want.erase(std::remove(want.begin(), want.end(), ' '), want.end());
            joined.erase(std::remove(joined.begin(), joined.end(), ' '), joined.end());
            whole &= joined == want;
        }
        check(fits && whole, "About lines wrap to 40 characters, nothing lost");
        check(wrapRows("Natives bound: 6820", 40).size() == 1 && wrapRows("", 40).empty(), "short lines stay whole");
    }
    // Copy for bug report: the text reaches the clipboard as plain Unicode text, read back the way a paste reads it.
    // The clipboard's text before the test is put back after. With the desktop locked Windows refuses every program the
    // clipboard (OpenClipboard: access denied), so there is nothing to test: that is reported as a skip, not a pass.
    if (!OpenClipboard(nullptr)) {
        printf("skip Copy for bug report: Windows refuses the clipboard here (error %lu; a locked desktop does this)\n",
               GetLastError());
    } else {
        CloseClipboard();
        auto readClip = [](std::wstring* out) {
            if (!OpenClipboard(nullptr)) return false;
            HANDLE h = GetClipboardData(CF_UNICODETEXT);
            const wchar_t* p = h ? static_cast<const wchar_t*>(GlobalLock(h)) : nullptr;
            if (p) *out = p, GlobalUnlock(h);
            CloseClipboard();
            return p != nullptr;
        };
        std::wstring before, got;
        bool hadText = readClip(&before);
        std::string report = "ViceHook 0.7.0\r\nGame build: 1794606036 (Xbox Series 1.0.2.1)\r\n"
                             "Layer: larp (larp.exe; game image larp-image-1.dll)\r\nNatives bound: 6820\r\n"
                             "Log: H:\\GTA6\\Larp\\mods\\ViceHook.log\r\n";
        bool copied = copyText(report);
        bool read = readClip(&got);
        std::wstring want(report.begin(), report.end());  // ASCII: widened byte for byte
        check(copied && read && got == want, "Copy for bug report: the clipboard holds the text");
        if (hadText) {
            std::string b8(WideCharToMultiByte(CP_UTF8, 0, before.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
            WideCharToMultiByte(CP_UTF8, 0, before.c_str(), -1, &b8[0], static_cast<int>(b8.size()), nullptr, nullptr);
            b8.resize(strlen(b8.c_str()));
            copyText(b8);
        }
    }

    // Search.
    check(matchesQuery("banshee", "BAN"), "substring, any case");
    check(matchesQuery("prop_am_gurney_01a", "gurney 01") && !matchesQuery("prop_am_gurney_01a", "gurney 02"),
          "every word must match");
    // Search over options (M1): the page's title counts, the English label too, every word must match
    check(matchesItem("Display", "Speedometer", "Speedometer", "speedo") && matchesItem("Display", "Speedometer", "", "display speed") &&
              matchesItem("Player", "God mode", "God mode", "GOD") && !matchesItem("Player", "God mode", "God mode", "god vehicle"),
          "search: an option by its label, its page's title and the words of both, any case");
    check(matchesItem("\xe7\x8e\xa9\xe5\xae\xb6", "\xe6\x97\xa0\xe6\x95\x8c", "God mode", "god") && !matchesItem("Player", "", "", "x"),
          "search: an option shown in another language is found by its English label");
    check(!matchesQuery("banshee", "") && !matchesQuery("banshee", "   "), "an empty query matches nothing");
    {   // Language files (M5): header lines, English<tab>translation, a byte-order mark, CRLF; bad lines counted
        Language l;
        int bad = 0;
        const bool ok = parseLanguage("\xEF\xBB\xBF# language: Deutsch\r\n# code: de\r\n# machine-made: yes\r\n"
                                      "Player\tSpieler\r\nGod mode\tGottmodus\r\nno tab here\r\na\tb\tc\r\nempty\t\r\n",
                                      l, &bad);
        check(ok && l.name == "Deutsch" && l.code == "de" && l.machine && l.text.size() == 2 && l.text["Player"] == "Spieler" &&
                  bad == 3,
              "languages: a file's name, code, machine-made mark and texts; three bad lines counted");
        Language none;
        check(!parseLanguage("Player\tSpieler\n", none) && !parseLanguage("# language: X\n", none),
              "languages: a file without a language name or a code is not a language");
    }
    // Animation names as the game's scripts push them (M14): the kneel dictionary's clip "base"
    check(joaat("base") == 0x44E21C90u && joaat("BASE") == 0x44E21C90u &&
              joaat("gameplay@creatures@land@reptile@alligator@melee@attack@land") == 0x3BF978D0u,
          "animations: names hash as the game's scripts give them");
    // The menu's rows under the mouse (M3): rows start at 0.2, 0.05 high; 14 shown from row 10
    check(menuRowAt(0.19f, 0.2f, 0.05f, 10, 14) == -1 && menuRowAt(0.2f, 0.2f, 0.05f, 10, 14) == 10 &&
              menuRowAt(0.26f, 0.2f, 0.05f, 10, 14) == 11 && menuRowAt(0.2f + 14 * 0.05f + 0.001f, 0.2f, 0.05f, 10, 14) == -1,
          "mouse: the row under the cursor, none above or below the rows");
    check(menuFirstRow(-1, 20, 40, 14) == 13 && menuFirstRow(-1, 2, 40, 14) == 0 && menuFirstRow(-1, 39, 40, 14) == 26 &&
              menuFirstRow(5, 10, 40, 14) == 5 && menuFirstRow(5, 30, 40, 14) == 23 && menuFirstRow(30, 35, 40, 14) == 26 &&
              menuFirstRow(3, 5, 10, 14) == 0,
          "mouse: the first row shown: centred on the cursor, where the wheel put it while the cursor is in view, never past the end");
    {   // The wheel: a long page scrolls 3 rows a notch with the cursor kept in view; a page that fits moves the cursor
        int f = 10, c = 12;
        menuWheel(-1, f, c, 40, 14);
        int f2 = 0, c2 = 3;
        menuWheel(-2, f2, c2, 40, 14);
        int f3 = 0, c3 = 2;
        menuWheel(1, f3, c3, 8, 14);
        int f4 = 0, c4 = 7;
        menuWheel(-3, f4, c4, 8, 14);
        int f5 = 0, c5 = 0;
        menuWheel(2, f5, c5, 8, 14);
        check(f == 13 && c == 13 && f2 == 6 && c2 == 6 && c3 == 1 && f3 == 0 && c4 == 7 && c5 == 0,
              "mouse: the wheel scrolls a long page 3 rows a notch, and moves the cursor on a page that fits");
    }
    // Favourite options (M2): the names round trip; empty names, repeats and more than the cap are dropped
    std::vector<std::string> favNames = splitNames(" God mode |Speedometer||God mode|Freeze clock", 10);
    check(favNames == std::vector<std::string>{"God mode", "Speedometer", "Freeze clock"} &&
              splitNames(joinNames(favNames), 10) == favNames && splitNames("a|b|c", 2).size() == 2 && splitNames("", 10).empty(),
          "favourites: names read and written back, empty and repeated ones dropped, at most the cap");
    {
        Ini fav = Ini::parse("[favourites]\r\nitems=God mode|Speedometer\r\n");
        check(splitNames(fav.get("favourites", "items"), 50).size() == 2, "favourites: read from ViceMenu.ini's [favourites] items");
    }
    check(searchChar('A') == 'a' && searchChar('5') == '5' && searchChar(VK_OEM_MINUS) == '_' && searchChar(VK_F1) == 0,
          "typed characters");

    // 0.8: saved positions ([teleports]) and prop sets.
    {
        std::vector<Place> places = {{"Beach house", 1.5f, -2.25f, 3.125f, 90.f}, {"  two words ", -2950.f, -6374.39f, 3.63f, -45.5f}};
        Ini w;
        writePlaces(w, places);
        int bad = 0;
        std::vector<Place> got = readPlaces(Ini::parse(w.text()), &bad);
        check(bad == 0 && got.size() == 2 && got[0].name == "Beach house" && got[0].x == 1.5f && got[0].y == -2.25f &&
                  got[0].z == 3.125f && got[0].heading == 90.f && got[1].name == "two words" && got[1].heading == -45.5f,
              "positions: written and read back");
        bad = 0;
        got = readPlaces(Ini::parse("[teleports]\n1=1 2 3 0 Home\n2=1 2 nan 0 Bad\n3=1 2 3 0\n4=junk\n5=4 5 6 7 Shop = big\n"), &bad);
        check(bad == 3 && got.size() == 2 && got[1].name == "Shop = big" && got[1].heading == 7.f,
              "positions: bad rows skipped and counted, = in a name kept");
        bad = 0;
        got = readPlaces(Ini::parse("[positions]\np1=10.5 20 30\np3=1 2 3\np2=x\n"), &bad);
        check(bad == 1 && got.size() == 2 && got[0].name == "Position 1" && got[0].x == 10.5f && got[1].name == "Position 3",
              "positions: a 0.7 ini's p1..p3 read as Position 1..3");
        bad = 0;
        got = readPlaces(Ini::parse("[positions]\np1=1 2 3\n[teleports]\n1=4 5 6 0 Kept\n"), &bad);
        check(got.size() == 1 && got[0].name == "Kept", "positions: [teleports] wins over the old slots");
        std::vector<Place> many;
        for (int i = 0; i < 500; i++) many.push_back({"P" + std::to_string(i), float(i), 0, 0, 0});
        Ini m;
        writePlaces(m, many);
        bad = 0;
        check(readPlaces(Ini::parse(m.text()), &bad).size() == 500 && bad == 0, "positions: no fixed slot limit (500)");
        check(nextPlaceName({{"Position 1", 0, 0, 0, 0}, {"Position 3", 0, 0, 0, 0}}) == "Position 2", "positions: next free name");
        check(upgradeHotkeyId("Go to position 2") == "Go to Position 2" && upgradeHotkeyId("Save position 3") == "Save this position now" &&
                  upgradeHotkeyId("Go to position 4") == "Go to position 4" && upgradeHotkeyId("God mode") == "God mode",
              "positions: 0.7 hotkeys follow the slots");
        check(cleanName("  a\tb\r\n ") == "ab" && cleanName(std::string(60, 'x')).size() == kMaxName, "names cleaned and capped");
        std::string zh = std::string(14, 'x') + "\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD";
        check(cleanName(zh).size() == 14 + 24, "names are not cut inside a UTF-8 character");
        check(nameChar('A', false) == 'a' && nameChar('A', true) == 'A' && nameChar('7', false) == '7' && nameChar('7', true) == 0 &&
                  nameChar(VK_OEM_MINUS, false) == '-' && nameChar(VK_OEM_MINUS, true) == '_' && nameChar(VK_F1, false) == 0,
              "name keys");

        std::vector<PropRec> set = {{0x69A90EE1885248A2ull, -2950.f, -6374.394f, 3.631f, 0.f, 0.f, 90.f},
                                    {0x0000000000000001ull, 1.f, 2.f, 3.f, -10.5f, 45.25f, -180.f}};
        int pbad = 0;
        std::vector<PropRec> back2 = parsePropSet(propSetText(set), &pbad);
        check(pbad == 0 && back2.size() == 2 && back2[0].model == set[0].model && back2[0].x == -2950.f && back2[0].y == -6374.394f &&
                  back2[0].yaw == 90.f && back2[1].pitch == -10.5f && back2[1].roll == 45.25f && back2[1].yaw == -180.f,
              "props: written and read back");
        pbad = 0;
        back2 = parsePropSet("# c\r\n0x10 1 2 3 0 0 0\r\n\r\n0x0 1 2 3 0 0 0\n12 1 2 3 0 0 0\n0x11 1 2 3 0 0\n"
                             "0x12 1 2 3 0 0 0 extra\n0x13 1 2 inf 0 0 0\n0x14 -1 -2 -3 1 2 3",
                             &pbad);
        check(pbad == 5 && back2.size() == 2 && back2[0].model == 0x10 && back2[1].model == 0x14 && back2[1].z == -3.f,
              "props: bad lines skipped and counted, CRLF and no last newline read");
        check(setFileName(" My set_1 ") == "My set_1.txt" && setFileName("a/b\\c:d*?") == "abcd.txt" && setFileName("  ") == "",
              "props: set file names");

        // Push and Fly go this way. The game gives radians: read as degrees, every camera pointed almost north.
        const float deg = 3.14159265f / 180.f;
        auto points = [](Dir a, float x, float y, float z) {
            return std::fabs(a.x - x) < 0.001f && std::fabs(a.y - y) < 0.001f && std::fabs(a.z - z) < 0.001f;
        };
        check(points(cameraDirection(0.f, 0.f), 0.f, 1.f, 0.f), "camera direction: yaw 0 is north");
        check(points(cameraDirection(0.f, 90.f * deg), -1.f, 0.f, 0.f), "camera direction: yaw 90 degrees is west");
        check(points(cameraDirection(0.f, -90.f * deg), 1.f, 0.f, 0.f), "camera direction: yaw -90 degrees is east");
        check(points(cameraDirection(0.f, 180.f * deg), 0.f, -1.f, 0.f), "camera direction: yaw 180 degrees is south");
        check(points(cameraDirection(30.f * deg, 0.f), 0.f, 0.8660f, 0.5f), "camera direction: pitch 30 degrees points up");
        check(points(cameraDirection(-30.f * deg, 90.f * deg), -0.8660f, 0.f, -0.5f), "camera direction: pitch -30 degrees points down");
    }

    // ViceMenu.ini held by another program at start is not a first start: no save until it was read once.
    {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        const std::wstring path = std::wstring(tmp) + L"vh-settingstest-" + std::to_wstring(GetCurrentProcessId()) + L".ini";
        DeleteFileW(path.c_str());
        std::string text, why;
        FirstRead none;
        check(!none.look(path, &text, 1 << 20, &why) && none.known && !none.tell(), "first read: no file is a first start, and a save may write it");
        if (FILE* f = _wfopen(path.c_str(), L"wb")) fputs("[menu]\ngod=1\n", f), fclose(f);
        HANDLE held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        FirstRead r;
        check(held != INVALID_HANDLE_VALUE && !r.look(path, &text, 1 << 20, &why) && !r.known && why == "another program has it open",
              "first read: a file another program has open is not a first start, and nothing is saved");
        check(r.tell() && !r.tell(), "first read: that is said once");
        CloseHandle(held);
        check(r.look(path, &text, 1 << 20, &why) && r.known && text == "[menu]\ngod=1\n" && !r.tell(),
              "first read: the next look reads it, and a save may write it");
        FirstRead big;
        check(!big.look(path, &text, 4, &why) && !big.known && text.empty(), "first read: a file over the limit is not cut short and saved");
        DeleteFileW(path.c_str());
    }

    // ViceMenu.ini changed on disk.
    {
        FileWatch w;
        check(!w.moved(100) && w.moved(100), "watch: the file as loaded is read once it held for two looks");
        check(!w.moved(100), "watch: the same time is no change");
        check(!w.moved(200) && !w.moved(300) && w.moved(300) && !w.moved(300), "watch: a time still moving waits, then is read once");
        w.retry();
        check(w.moved(300), "watch: a failed read is tried again");
        check(FileWatch::changed("[menu]\ngod=1\n", "[menu]\ngod=0\n"), "watch: other text is read again");
        check(!FileWatch::changed("[menu]\ngod=0\n", "[menu]\ngod=0\n"), "watch: ViceMenu's own write is skipped");
        check(!FileWatch::changed("", "[menu]\ngod=0\n"), "watch: an empty read (mid-write) is skipped");
    }

    // #18: "Give every weapon" gives the wheel's weapons only; tools, sports items and Other are left to their groups.
    {
        // By group, not by count: menu/weaponlist.h is regenerated for each game build.
        int every = 0, all = 0;
        bool rule = true;
        for (auto& g : kWeapons) {
            all += g.count;
            if (g.every) every += g.count;
            bool leftOut = !strcmp(g.title, "Tools") || !strcmp(g.title, "Sports") || !strcmp(g.title, "Other");
            rule &= g.every != leftOut;
        }
        check(rule, "weapons: tools, sports and other are left out of every weapon, the weapon groups (pistols to melee) are in");
        check(every > 0 && every < all, "weapons: every weapon is some of the weapons, not none or all");
    }

    // Static previews are optional. A failed lookup and a successful registration are both cached.
    {
        PreviewCache cache;
        std::vector<std::string> paths;
        auto load = [&](const std::string& path) {
            paths.push_back(path);
            if (path == "VicePreviews\\vehicles\\demo.webp") return 0;
            if (path == "VicePreviews\\props\\demo.png") return 7;
            return -1;
        };
        const Preview car{Preview::Vehicle, 1, "demo"}, prop{Preview::Prop, 1, "demo"};
        const Preview item{Preview::Weapon, 0xabcd};
        check(cache.texture({}, load) == -1 && paths.empty(), "rows without previews skip lookup");
        check(cache.texture(car, load) == 0 && cache.texture(car, load) == 0 && paths.size() == 1,
              "WebP first, texture zero is valid and cached");
        check(cache.texture(prop, load) == 7 && paths.size() == 3 && paths[1] == "VicePreviews\\props\\demo.webp",
              "category separates keys, PNG fallback");
        check(cache.texture(item, load) == -1 && cache.texture(item, load) == -1 && paths.size() == 5 &&
                  paths[3] == "VicePreviews\\weapons\\0000abcd.webp" && paths[4] == "VicePreviews\\weapons\\0000abcd.png",
              "inventory filenames use eight lowercase hex digits, missing files stay quiet");
    }

    {   // M11: the Peds list is every character kit in the game's files (tools/spawnlist.py), each key once; saved looks
        // are model keys in [looks] saved, at most 200
        int models = 0, animals = 0;
        std::set<uint64_t> seen;
        bool unique = true;
        for (int g = 0; g < kPeds.count; g++) {
            models += kPeds.groups[g].count;
            if (!strncmp(kPeds.groups[g].title, "Animals", 7)) animals += kPeds.groups[g].count;
            for (int i = 0; i < kPeds.groups[g].count; i++) unique &= seen.insert(kPeds.groups[g].models[i].key).second;
        }
        check(models >= 2540 && kPeds.count == 24 && animals == 260 && unique, "peds: 2,540 or more, 24 categories, the 260 animal kits, each once");
        std::string saved;
        for (int i = 0; i < 205; i++) saved += (i ? ", " : "") + hex64(0x1000 + i);
        Ini looks = Ini::parse("[looks]\nsaved=" + saved + "\n");
        auto back = keyList(looks.get("looks", "saved"), 200);
        check(back.size() == 200 && back[0] == 0x1000 && back[199] == 0x1000 + 199, "saved looks: read back, at most 200");
    }

    {   // M12: the map's regions and activity spots (tools/placelist.py): every kind, names from the game's text, on the map
        int named = 0, kinds[std::size(kPlaceKinds)] = {};
        std::set<uint32_t> hashes;
        bool onMap = true;
        for (const MapPlace& p : kPlaces) {
            named += p.named;
            kinds[p.kind]++;
            hashes.insert(p.hash);
            onMap &= std::fabs(p.x) < 15000 && std::fabs(p.y) < 15000;
        }
        int regions = 0;
        bool everyKind = true;
        for (int k = 0; k < static_cast<int>(std::size(kinds)); k++) k < 7 ? regions += kinds[k] : everyKind &= kinds[k] > 0;
        check(regions == 1086 && std::size(kPlaces) >= 2757 && everyKind && named >= 94 && onMap && kinds[3] == 50 && kinds[4] == 172,
              "places: 1,086 map regions with ground, 2,757 or more with the activity spots, every kind, 94 or more named, on the map");
        // and the interiors' names (tools/interiornames.py): sorted by key, and the one seen in game names right
        bool sorted = true, seen = false;
        for (size_t i = 0; i < std::size(kInteriorNames); i++) {
            if (i) sorted &= kInteriorNames[i - 1].key < kInteriorNames[i].key;
            seen |= kInteriorNames[i].key == 0x0D6D53BB4FF27AAAull && !strcmp(kInteriorNames[i].name, "nm04_clt_3_gf");
        }
        check(std::size(kInteriorNames) >= 961 && sorted && seen, "interiors: names sorted by key, nm04_clt_3_gf as seen in game");
        // M13: the game's weather types and time-cycle presets (tools/weatherlist.py)
        int presets = 0;
        for (const TimecycleGroup& g : kTimecycles) presets += g.count;
        check(std::size(kWeatherTypes) == 167 && presets >= 4500, "weather: 167 weather types (HAIL goes to a type the game lacks), 4,500 or more time-cycle presets");
        // M18: spawn by a typed name or key: the name's key is the spawn list's (tools/spawnlist.py's name64)
        check(vm::name64("prop_am_gurney_01a") == 0x69A90EE1885248A2ull && vm::name64("PROP_AM_GURNEY_01A") == 0x69A90EE1885248A2ull &&
                  vm::typedModelKey(" prop_am_gurney_01a ") == 0x69A90EE1885248A2ull &&
                  vm::typedModelKey("0x69A90EE1885248A2") == 0x69A90EE1885248A2ull && vm::typedModelKey("69a90ee1885248a2") == 0x69A90EE1885248A2ull &&
                  vm::typedModelKey("") == 0,
              "spawn by name or key: name64 as the spawn list, typed keys read");
        {   // every name of the lists hashes to its key
            int bad = 0;
            for (const SpawnShelf& sh : kProps)
                for (int g = 0; g < sh.count; g++)
                    for (int i = 0; i < sh.groups[g].count; i++) bad += vm::name64(sh.groups[g].models[i].name) != sh.groups[g].models[i].key;
            check(bad == 0, "spawn by name: every prop name hashes to its key");
        }
        // M15: the menu's own regeneration: x10 for 8 s at 60 frames a second gives 80 points, capped at the max; a
        // frame half a minute late gives no more than half a second's worth; Off gives none
        {
            float carry = 0.f;
            int h = 100;
            for (int f = 0; f < 480; f++) h = vm::regenStep(carry, 10.f, 1.f / 60.f, h, 400);
            float c2 = 0.f, c3 = 0.f;
            const int late = vm::regenStep(c2, 10.f, 30.f, 100, 400), capped = vm::regenStep(c3, 10.f, 0.5f, 398, 400);
            float c4 = 0.f;
            const int off = vm::regenStep(c4, 0.f, 8.f, 100, 400);
            check(h >= 179 && h <= 180 && late == 105 && capped == 400 && off == 100,
                  "regeneration: 10 points a second, capped at the max, no burst after a pause, none when off");
        }
        // M16: loadouts in ViceMenu.ini read back as written; a bad row is counted, not read; 20 at most
        {
            std::vector<vm::Loadout> ls = {{"Street run", {0x63701876u, 0x29EB8AE0u}}, {"Loadout 2", {}}};
            vm::Ini ini;
            vm::writeLoadouts(ini, ls);
            ini.set("loadouts", "3", "zz,12 Broken");
            int bad = 0;
            const auto back = vm::readLoadouts(ini, &bad);
            check(back.size() == 2 && back[0].name == "Street run" && back[0].weapons == ls[0].weapons && back[1].weapons.empty() &&
                      bad == 1 && vm::nextLoadoutName(ls) == "Loadout 1",
                  "loadouts: written and read back, a bad row counted");
            vm::Ini many;
            for (int i = 1; i <= 25; i++) many.set("loadouts", std::to_string(i), "63701876 L" + std::to_string(i));
            check(vm::readLoadouts(many, &bad).size() == vm::kMaxLoadouts, "loadouts: 20 at most");
        }
        // M18: every object model under the game's props and vegetation (tools/spawnlist.py), each once
        {
            std::set<uint64_t> keys;
            int n = 0;
            bool pack = false, plant = false;
            for (const SpawnShelf& sh : kProps)
                for (int g = 0; g < sh.count; g++)
                    for (int i = 0; i < sh.groups[g].count; i++) {
                        n++, keys.insert(sh.groups[g].models[i].key);
                        pack |= !strcmp(sh.groups[g].models[i].name, "cvar_am_barrel_lube_01a");
                        plant |= !strcmp(sh.groups[g].models[i].name, "veg_pot_philodendron_sml_01");
                    }
            check(n >= 26531 && static_cast<int>(keys.size()) == n && pack && plant,
                  "objects: 26,531 or more object models, no key twice, pack props and philodendron in");
        }
        // M12: the names the game shows for its interiors, with positions (tools/interiorlabels.py)
        {
            std::set<std::string> names;
            bool rusty = false;
            for (const InteriorLabel& l : kInteriorLabels) names.insert(l.name), rusty |= !strcmp(l.name, "The Rusty Anchor");
            check(std::size(kInteriorLabels) >= 1000 && names.size() >= 700 && rusty, "interiors: 1,000 or more named positions, 700 or more names");
        }
        // M14: the game's scenarios (tools/scenariolist.py), each with a name and a hash of its own
        int scen = 0;
        bool scenNamed = true;
        std::set<uint32_t> scenHashes;
        for (const ScenarioGroup& g : kScenarioGroups)
            for (int i = 0; i < g.count; i++) scen++, scenNamed &= g.items[i].name[0] != 0, scenHashes.insert(g.items[i].hash);
        check(scen >= 742 && std::size(kScenarioGroups) == 20 && scenNamed && static_cast<int>(scenHashes.size()) == scen,
              "animations: 742 or more scenarios in 20 categories, each named, no hash twice");
    {   // Clips (M14): the game's own, by group; every dictionary has a clip and none is named twice
        int clips = 0, dicts = 0, bad = 0;
        std::set<std::string> seen;
        for (const ClipGroup& g : kClipGroups)
            for (int i = 0; i < g.count; i++, dicts++) {
                const std::string all = g.dicts[i].clips;
                bad += all.empty() || !seen.insert(g.dicts[i].dict).second;
                clips += 1 + static_cast<int>(std::count(all.begin(), all.end(), '|'));
            }
        check(clips >= 1424 && dicts >= 6000 && std::size(kClipGroups) == 6 && bad == 0,
              "animations: 1,424 or more clips in 6 groups, every dictionary once with a clip");
    }
    }

    {   // Files are written whole: the old one stays until the new one is complete
        wchar_t dir[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        const std::wstring path = dir + (L"vm-write-" + std::to_wstring(GetCurrentProcessId()) + L".txt"), link = path + L".old", tmp = path + L".tmp";
        const auto held = [](const std::wstring& p) {
            std::string s, why;
            return readWhole(p, &s, 1 << 20, 1, &why) == FileRead::Read ? s : "(" + why + ")";
        };
        const bool made = writeWhole(path, "first", 1) && held(path) == "first";
        CreateHardLinkW(link.c_str(), path.c_str(), nullptr);  // a second name for the old file: a write in place would show here
        check(made && writeWhole(path, "second", 1) && held(path) == "second" && held(link) == "first",
              "write whole: the new text goes to a file of its own, and the old file is never cut short");
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        check(h != INVALID_HANDLE_VALUE && !writeWhole(path, "third", 2) && held(path) == "second" &&
                  GetFileAttributesW(tmp.c_str()) == INVALID_FILE_ATTRIBUTES,
              "write whole: when the file can't be replaced it says so, the old text stays, and no .tmp is left");
        CloseHandle(h);
        const bool can = canWrite(path);
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
        const bool readOnly = canWrite(path);
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        check(can && !readOnly && !canWrite(tmp) && held(path) == "second" && GetFileAttributesW(tmp.c_str()) == INVALID_FILE_ATTRIBUTES,
              "can write: yes for a file, no for a read-only one and for none, and nothing is written");
        DeleteFileW(path.c_str()), DeleteFileW(link.c_str());
    }
    {   // [lua] memory_mb has no page: a save writes back what the file had
        const auto saved = [](const char* text, int* mb, int* bad) {
            LuaMemory m;
            m.read(Ini::parse(text), bad);
            *mb = m.mb;
            Ini out;
            m.write(out);
            const std::string* v = out.get("lua", "memory_mb");
            return v ? *v : std::string("(none)");
        };
        int mb = 0, bad = 0;
        check(saved("[lua]\nmemory_mb = 128\n", &mb, &bad) == "128" && mb == 128 && !bad, "lua memory: a save keeps memory_mb");
        check(saved("[menu]\nlanguage = en\n", &mb, &bad) == "(none)" && mb == 64 && !bad, "lua memory: not in the file is 64 MB, and no line is added");
        check(saved("[lua]\nmemory_mb = 4096\n", &mb, &bad) == "4096" && mb == 64 && bad == 1,
              "lua memory: a value out of range counts as bad, is 64 MB, and stays in the file to be put right");
    }
    {   // B87: a mod's own .ini, changed one line at a time
        const std::string t = "\xEF\xBB\xBF; mine\r\n\r\ntop=1\r\n[Car]\r\n speed = 60 ; km/h\r\njunk line\r\nnote=a;b\r\n[Two]\r\nx=1\r\n[car]\r\nSPEED=70\r\n";
        const std::string v80 = "80";
        auto swapped = [&](const std::string& a, const std::string& b) { std::string s = t; return s.replace(s.find(a), a.size(), b); };
        std::string got;
        const Ini ini = Ini::parse(t.substr(3));
        check(iniFind(ini, "CAR", "Speed", &got) && got == "70" && iniFind(ini, "car", "note", &got) && got == "a;b" &&
                  iniFind(ini, "", "top", &got) && got == "1" && !iniFind(ini, "car", "x", &got),
              "own ini: names ignore case, the last of a doubled key counts, a ; inside a word is text");
        check(iniSet(t, "car", "speed", &v80) == swapped("SPEED=70", "SPEED=80"), "own ini: a set changes the last one's value, every other byte stays");
        check(iniSet(t, "TWO", "x", &v80) == swapped("x=1", "x=80") && iniSet(t, "", "top", &v80) == swapped("top=1", "top=80") &&
                  iniSet(t, "two", "y", &v80) == swapped("x=1\r\n", "x=1\r\ny=80\r\n") && iniSet(t, "", "new", &v80) == swapped("top=1\r\n", "top=1\r\nnew=80\r\n"),
              "own ini: a new key goes under its section's last one");
        std::string out = swapped(" speed = 60 ; km/h\r\n", "");
        out.erase(out.find("SPEED=70\r\n"), 10);
        check(iniSet(t, "car", "speed", nullptr) == out && iniSet(t, "car", "none", nullptr) == t, "own ini: a key taken out goes each time it is there");
        check(iniSet("a = 1 ; why\n", "", "a", &v80) == "a = 80 ; why\n" && iniSet("a = ; why\n", "", "a", &v80) == "a = 80 ; why\n" &&
                  iniSet("[s]\na=1", "s", "b", &v80) == "[s]\na=1\nb=80\n" && iniSet("", "s", "b", &v80) == "[s]\r\nb=80\r\n" &&
                  iniSet("a=1\n", "s", "b", &v80) == "a=1\n\n[s]\nb=80\n",
              "own ini: comments stay behind a value, new lines end as the file's do");
        check(iniNameOk("", "a b") && iniNameOk("a.b", "k") && !iniNameOk("a]", "k") && !iniNameOk("a", "") && !iniNameOk("a", "k=") &&
                  !iniNameOk("a", ";k") && !iniNameOk("a", "[k") && !iniNameOk("a", " k") && !iniNameOk("a\n", "k") && !iniNameOk("?", "k") &&
                  !iniNameOk("a", std::string("k\0k", 3)),
              "own ini: names a line can't hold are refused");
        check(iniValueOk("") && iniValueOk("a;b") && iniValueOk("#1") && !iniValueOk("a ;b") && !iniValueOk(";b") && !iniValueOk("a\nb") &&
                  !iniValueOk(" a") && !iniValueOk(std::string("a\0", 2)),
              "own ini: values that would read back as something else are refused");
        double d = 0;
        check(parseFloat("0.5", &d) && d == 0.5 && parseFloat("+2", &d) && d == 2 && parseFloat("-1e3", &d) && d == -1000 && !parseFloat("", &d) &&
                  !parseFloat("0,5", &d) && !parseFloat("1x", &d) && !parseFloat("inf", &d) && !parseFloat("nan", &d) && !parseFloat("1e999", &d),
              "own ini: a decimal number has a point, nothing after it, and an end");
    }

    // B69: the Save backups page. SavesDesk stands between the page and the thread that calls ViceHook.
    {
        const std::string text =
            "{\"id\": \"20261222-211400\", \"before\": false, \"time\": \"20261222-211400\", \"runner\": \"larp\", \"bytes\": 12, \"saves\": [\"Player\", \"SARC0001\"]}\n"
            "{\"id\": \"20261221-090000-before\", \"before\": true, \"time\": \"20261221-090000\", \"runner\": \"larp\", \"bytes\": 9, \"saves\": [\"a \\\"b\\\"\"]}\n"
            "{\"time\": \"20261220-090000\", \"saves\": []}\n";
        const auto two = parseSavesList(text);
        check(two.size() == 2 && two[0].id == "20261222-211400" && !two[0].before && two[0].saves.size() == 2 && two[0].saves[1] == "SARC0001",
              "saves: the list is read, and a line with no id is left out");
        check(two.size() == 2 && two[1].before && two[1].saves.size() == 1 && two[1].saves[0] == "a \"b\"", "saves: a copy from before a restore");
        check(parseSavesList("").empty(), "saves: an empty list");
        std::string many;
        for (int i = 0; i < 500; i++) many += text.substr(0, text.find('\n') + 1);
        check(parseSavesList(many).size() == 500, "saves: a long list");
        const SavesInfo three = parseSavesInfo("C:\\saves\nID\nthe restore waits: another game");
        check(three.saves == "C:\\saves" && three.queued == "ID" && three.last == "the restore waits: another game", "saves: savesInfo's three lines");
        check(parseSavesInfo("").last.empty() && parseSavesInfo("x").saves == "x", "saves: a short savesInfo");
        check(saveState(-7) == SaveState::Busy && saveState(9) == SaveState::Busy && saveState(-1) == SaveState::Off, "saves: an unknown state is Busy");

        // Each state's line and buttons
        const SavesInfo none, queued{"s", "ID", ""};
        auto is = [](const SavesView& v, SavesLine line, bool backUp, bool cancel, bool putIn, bool choose) {
            return v.line == line && v.backUp == backUp && v.cancel == cancel && v.putIn == putIn && v.choose == choose;
        };
        check(is(savesView(false, false, SaveState::Idle, none), SavesLine::Reading, 0, 0, 0, 0), "saves page: nothing known yet");
        check(is(savesView(true, false, SaveState::Off, none), SavesLine::Off, 0, 0, 0, 0), "saves page: OFF has no button");
        check(is(savesView(true, false, SaveState::Idle, none), SavesLine::Idle, 1, 0, 0, 1), "saves page: IDLE backs up and lets you choose");
        check(is(savesView(true, false, SaveState::Busy, none), SavesLine::Busy, 0, 0, 0, 0), "saves page: BUSY has no button");
        check(is(savesView(true, true, SaveState::Idle, none), SavesLine::Busy, 0, 0, 0, 0), "saves page: BUSY while a call is on its way");
        check(is(savesView(true, false, SaveState::Pending, queued), SavesLine::Pending, 1, 1, 0, 0), "saves page: PENDING can be cancelled, and no other copy chosen");
        check(is(savesView(true, false, SaveState::Pending, none), SavesLine::Unreadable, 0, 1, 0, 0), "saves page: a record that can't be read");
        check(is(savesView(true, false, SaveState::Finishing, queued), SavesLine::Finishing, 0, 0, 0, 0), "saves page: FINISHING can't be cancelled");
        check(is(savesView(true, false, SaveState::Asking, queued), SavesLine::Asking, 1, 1, 1, 0), "saves page: ASKING puts in or cancels");

        // What ViceHook said last
        check(savesSaid("") == SavesSaid::Nothing && savesSaid("a new copy is made") == SavesSaid::Made &&
                  savesSaid("nothing is new since the last copy") == SavesSaid::Same &&
                  savesSaid("no copy made, ViceHook.log says why") == SavesSaid::NotMade &&
                  savesSaid("the restore is cancelled") == SavesSaid::Cancelled &&
                  savesSaid("the copy ID is put in at the next start") == SavesSaid::Queued &&
                  savesSaid("the copy ID is back in place") == SavesSaid::BackInPlace,
              "saves: each known result has its own text");
        check(savesSaid("the restore can't start, SARC0001 is half written") == SavesSaid::Text &&
                  savesSaid("the copy ID is put in at the next start, but not while this is so: a game is open") == SavesSaid::Text,
              "saves: a refusal is shown as ViceHook wrote it");

        // The desk: a worker thread that answers what it is told
        SavesGot answer;
        answer.state = SaveState::Idle;
        answer.info.saves = "s";
        answer.copies = two;
        SavesJob job;
        auto serve = [&](SavesDesk& d, uint64_t now, bool open) {  // one job, answered; false: nothing was due
            job = {};
            if (!d.next(now, open, job)) return false;
            SavesGot g = answer;
            g.listed = job.list;
            if (!g.listed) g.copies.clear();
            d.got(g);
            return true;
        };
        SavesDesk d;
        check(!serve(d, 1000, false), "saves: nothing is asked while the page is closed");
        d.opened();
        check(serve(d, 1000, true) && job.call == SavesJob::None && job.list && d.haveList && d.copies.size() == 2 && d.dirty, "saves: opening the page reads the list");
        d.dirty = false;
        int looks = 0, lists = 0;
        for (uint64_t t = 1001; t <= 11000; t++)
            if (serve(d, t, true)) looks++, lists += job.list;
        check(looks == 20 && lists == 0 && !d.dirty, "saves: two looks a second, the list only when something changed");
        check(d.next(12000, true, job) && !d.next(13000, true, job), "saves: one job at a time");
        d.got(answer);

        // The question
        d.choose(two[0].id);
        check(d.ask == two[0].id && !d.working(), "saves: choosing a copy only asks");
        check(serve(d, 20000, true) && job.call == SavesJob::None, "saves: nothing is queued while the question is open");
        d.no();
        check(serve(d, 21000, true) && job.call == SavesJob::None && !d.yes(), "saves: no queues nothing, and a yes after it neither");
        d.choose(two[1].id);
        d.dirty = false;
        check(d.yes() && d.working() && d.dirty && d.view().line == SavesLine::Busy && d.ask.empty(), "saves: yes shows the page at work");
        check(!d.yes() && !d.backUp() && !d.cancel(), "saves: no second call while one is on its way");
        answer.state = SaveState::Pending, answer.info.queued = two[1].id, answer.info.last = "the copy X is put in at the next start";
        check(serve(d, 21001, true) && job.call == SavesJob::Restore && job.id == two[1].id, "saves: yes queues the chosen copy, at once");
        check(d.view().line == SavesLine::Pending && !d.working(), "saves: the page then waits for the restart");
        check(serve(d, 21501, true) && job.call == SavesJob::None && job.list, "saves: the list is read again after a call");
        d.choose(two[0].id);
        check(d.ask.empty(), "saves: no other copy can be chosen while one is queued");
        d.choose(two[1].id);
        check(d.ask.empty(), "saves: nor the queued one again");
        answer.state = SaveState::Asking;
        serve(d, 21501 + kSavesEvery, true);
        d.choose(two[0].id);
        const bool other = d.ask.empty();
        d.choose(two[1].id);
        check(other && d.ask == two[1].id, "saves: ASKING asks about the queued copy only");
        check(d.yes() && serve(d, 21501 + kSavesEvery, true) && job.call == SavesJob::Restore && job.id == two[1].id, "saves: and a yes puts that one in");
        answer.state = SaveState::Pending;
        serve(d, 21501 + 2 * kSavesEvery, true);
        check(d.cancel() && serve(d, 21502 + 2 * kSavesEvery, true) && job.call == SavesJob::Cancel, "saves: a queued copy can be cancelled");
        answer.state = SaveState::Idle, answer.info.queued.clear(), answer.info.last = "the restore can't start, SARC0001 is half written";
        check(serve(d, 23100, true) && d.info.last == answer.info.last && d.view().choose, "saves: a refusal reaches the page, and you can choose again");
        check(d.backUp() && serve(d, 23101, true) && job.call == SavesJob::BackUp && job.id.empty(), "saves: back up now");
        answer.state = SaveState::Finishing;
        serve(d, 23700, true);
        d.choose(two[0].id);
        check(d.ask.empty() && !d.cancel() && !d.backUp(), "saves: nothing can be chosen or cancelled while a start finishes");
        SavesDesk lost;
        lost.opened();
        check(lost.next(1000, true, job), "saves: a job with no thread");
        lost.failed();
        check(!lost.known && lost.next(1500, true, job) && job.list, "saves: is asked again");
        SavesDesk start;
        start.starting = true;
        answer.state = SaveState::Busy;
        check(serve(start, 1000, false) && !job.list && serve(start, 1500, false), "saves: the start's result is waited for with the menu closed");

        // The notice, once per restore
        std::string told;
        const SavesInfo back{"s", "", "the copy ID is back in place"}, waits{"s", "ID", "the restore waits: another game is open"};
        check(savesNotice(SaveState::Idle, back, told) && told.empty(), "saves: a restore that worked is told");
        check(!savesNotice(SaveState::Idle, none, told), "saves: the next start says nothing");
        check(!savesNotice(SaveState::Idle, {"s", "", "a new copy is made"}, told), "saves: a copy is no restore");
        check(!savesNotice(SaveState::Busy, back, told), "saves: nothing is told before the start is done");
        check(!savesNotice(SaveState::Off, {"", "", "ViceHook doesn't know this runner"}, told), "saves: off says nothing");
        check(savesNotice(SaveState::Pending, waits, told) && !savesNotice(SaveState::Pending, waits, told), "saves: one that waits is told once");
        check(savesNotice(SaveState::Asking, {"s", "ID", "the restore waits: the saves are newer"}, told), "saves: and again when it asks");
        check(savesNotice(SaveState::Idle, {"s", "", "the restore was called off: a link"}, told) && told.empty(), "saves: one that failed is told");
        const SavesInfo stuck{"s", "ID", "the saves are still in vicehook-before-1: locked"};
        check(savesNotice(SaveState::Finishing, stuck, told) && savesNotice(SaveState::Finishing, stuck, told) && savesNotice(SaveState::Idle, stuck, told) && told.empty(),
              "saves: saves that are set aside are told at every start");
        check(savesStuck(stuck) && !savesStuck(waits) && !savesStuck(back) && !savesStuck(none), "saves: and only they ask to close the game without saving");

        // Words
        const SaveTime now = saveTime("20270101-080000");
        check(saveDay(saveTime("20270101-000000"), now) == SaveDay::Today && saveDay(saveTime("20261231-235959"), now) == SaveDay::Yesterday &&
                  saveDay(saveTime("20261230-235959"), now) == SaveDay::Other && saveDay(saveTime("20270102-000000"), now) == SaveDay::Other,
              "saves: today and yesterday, over a new year too");
        check(saveClock(saveTime("20261222-211400"), true) == "9:14 PM" && saveClock(saveTime("20261222-000500"), true) == "12:05 AM" &&
                  saveClock(saveTime("20261222-211400"), false) == "21:14" && saveDate(saveTime("20261222-211400")) == "2026-12-22",
              "saves: a copy's time");
        check(!saveTime("").ok && !saveTime("20261322-211400").ok && !saveTime("2026122x-211400").ok, "saves: a time that is none");
        check(fitNames({"Player", "SARC0001", "SARC0002", "SARC0003"}, 20) == "Player, SARC0001 +2" && fitNames({"a", "b"}, 20) == "a, b" &&
                  fitNames({"SARC0001", "b"}, 1) == "SARC0001 +1" && fitNames({}, 9).empty(),
              "saves: as many names as fit");
        const std::vector<std::string> seven = {"Player", "SARC0001", "SARC0002", "SARC0003", "SARC0004", "SARC0005", "SARC0006"};
        check(copyRow("2026-12-22 11:31 AM", seven, 44) == "2026-12-22 11:31 AM: Player, SARC0001 +5" &&
                  copyRow("2026-12-22 11:31 AM (before a restore)", seven, 44) == "2026-12-22 11:31 AM (before a restore)" &&
                  copyRow("today 9:14 PM (before a restore)", seven, 44) == "today 9:14 PM (before a restore): Player +6" &&
                  copyRow("today 9:14 PM", {}, 44) == "today 9:14 PM",
              "saves: a row whose names don't fit has none, so it stays in the menu");
        const auto lines = wrapText("one two three", 7);
        check(lines.size() == 2 && lines[0] == "one two" && lines[1] == "three", "saves: a long line is cut at a space");
        check(wrapText("abcdefgh", 3).size() == 3 && wrapText("", 3).empty(), "saves: a word too long for a line");
        check(wrapText("\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xBD\xA0", 4) == std::vector<std::string>({"\xE4\xBD\xA0\xE5\xA5\xBD", "\xE4\xBD\xA0"}),
              "saves: Chinese is cut between characters");
    }
    {   // the open pages after the menu was built again (N63)
        using V = std::vector<int>;
        const std::vector<size_t> rows = {5, 3, 0, 2};  // page 2 is only filled when it is opened
        check(pagesKept({0, 1, 3}, rows) == V({0, 1, 3}), "pages: all still there");
        check(pagesKept({0, 1, 2, 9}, rows) == V({0, 1}), "pages: back to the one before an empty page");
        check(pagesKept({0, 1, 4, 3}, rows) == V({0, 1}), "pages: back to the one before a page that is gone");
        check(pagesKept({0, -1}, rows) == V({0}) && pagesKept({}, rows) == V({0}) && pagesKept({7}, rows) == V({0}),
              "pages: the main page always stays");
    }
    printf(g_fail ? "FAIL: %d\n" : "PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
