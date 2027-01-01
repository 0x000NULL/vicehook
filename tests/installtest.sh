#!/bin/sh
# installer/install.sh against made-up Wine and Proton prefixes and a WinMac folder in a temporary home, never your
# own. Run on Linux, macOS (CI runs both) or WSL from the repo's root:  sh tests/installtest.sh
set -u
repo=$(cd "$(dirname "$0")/.." && pwd)
t=$(mktemp -d)
fails=0
bin="$t/bin"
mkdir -p "$bin"
printf 'stand-in ViceHook.dll 1' > "$bin/ViceHook.dll"
printf 'stand-in ViceMenu.asi 1' > "$bin/ViceMenu.asi"
printf 'stand-in ViceLua.asi 1' > "$bin/ViceLua.asi"
printf 'stand-in ViceLuau.asi 1' > "$bin/ViceLuau.asi"
H="$t/home"

check() {  # check <what> <condition as a shell test string>
    if eval "$2"; then echo "pass $1"; else echo "FAIL $1"; fails=$((fails + 1)); echo "$out" | sed 's/^/    /'; fi
}
run() { out=$(env -u XDG_DATA_HOME -u WINEPREFIX -u VICTORY_HOME -u WINMAC_DIR sh "$repo/installer/install.sh" --bin "$bin" --home "$H" "$@" 2>&1); code=$?; }

steam="$H/.steam/steam/steamapps/compatdata/3240220/pfx/drive_c/users/steamuser/AppData/Local"
mkdir -p "$steam/victory"                                                     # VIctory ran here once
lutris="$H/Games/gta-vi/drive_c/users/me/AppData/Local/darner/mods"
mkdir -p "$lutris"                                                            # darner, in a Lutris prefix
heroic="$H/Games/Heroic/Prefixes/default/GTA6/drive_c/Games/larp"
mkdir -p "$heroic/mods" && : > "$heroic/larp.exe"                             # larp beside its exe, in Heroic
bottles="$H/.local/share/bottles/bottles/GTA/drive_c/vodka"
mkdir -p "$bottles/mods" && : > "$bottles/vodka.exe"                          # VODKA, in Bottles
umu="$H/Games/umu/umu-default/drive_c/users/steamuser/AppData/Local/victory"
mkdir -p "$umu"                                                               # VIctory under umu
mkdir -p "$H/Games/empty/drive_c/users/me/AppData/Local"                      # a prefix with no layer
winmac="$H/Downloads/WinMac-v0.1.11/target/x86_64-pc-windows-gnu/release"
mkdir -p "$winmac" && : > "$winmac/winmac.exe"                                 # WinMac on a Mac, unzipped in Downloads
other="$t/elsewhere/pfx"
mkdir -p "$other/drive_c/users/me/AppData/Local/victory" "$H/.config/lutris/games"
printf 'game:\n  exe: x.exe\n  prefix: %s\n' "$other" > "$H/.config/lutris/games/gta.yml"  # a Lutris prefix outside ~/Games

run --dry-run
check 'dry run: says it, changes nothing' '[ $code -eq 0 ] && echo "$out" | grep -q "Dry run: nothing was changed" && [ ! -e "$steam/victory/mods/ViceHook.dll" ]'
run
check 'Steam (Proton): VIctory mods folder made and filled' '[ -f "$steam/victory/mods/ViceHook.dll" ] && [ -f "$steam/victory/mods/ViceMenu.asi" ] && [ -f "$steam/victory/mods/ViceLua.asi" ]'
check 'Lutris: darner mods folder' '[ -f "$lutris/ViceHook.dll" ]'
check 'Heroic: larp mods folder beside larp.exe' '[ -f "$heroic/mods/ViceMenu.asi" ]'
check 'Bottles: VODKA mods folder beside vodka.exe' '[ -f "$bottles/mods/ViceHook.dll" ]'
check 'umu: VIctory mods folder' '[ -f "$umu/mods/ViceHook.dll" ]'
check 'a Lutris prefix named in its game file' '[ -f "$other/drive_c/users/me/AppData/Local/victory/mods/ViceHook.dll" ]'
check 'WinMac: mods folder made beside winmac.exe, with the WINMAC_MODS=1 note' '[ -f "$winmac/mods/ViceHook.dll" ] && echo "$out" | grep -q "WINMAC_MODS=1"'
check 'a prefix with no layer is left alone' '[ -z "$(find "$H/Games/empty" -name "*.dll")" ]'
check 'exit 0' '[ $code -eq 0 ]'
run
check 'again: already this version' '[ $code -eq 0 ] && echo "$out" | grep -q "already this version" && ! echo "$out" | grep -q "added"'
printf 'another mod s ViceHook.dll' > "$lutris/ViceHook.dll"
: > "$heroic/mods/ViceMenu.asi.off" && rm "$heroic/mods/ViceMenu.asi"
printf '[menu]\ngod=1\n' > "$lutris/ViceMenu.ini"
mkdir -p "$lutris/scripts/demo"; echo mine=1 > "$lutris/scripts/demo/config.ini"
run
check 'a different ViceHook.dll is backed up, then replaced' '[ "$(cat "$lutris/ViceHook.dll")" = "stand-in ViceHook.dll 1" ] && ls "$(dirname "$lutris")/ViceHook-backup"/ViceHook.dll.* >/dev/null 2>&1'
check 'a file turned off stays off' '[ ! -e "$heroic/mods/ViceMenu.asi" ] && echo "$out" | grep -q "turned off here"'
check 'ViceMenu.ini is kept' 'grep -q god=1 "$lutris/ViceMenu.ini" && echo "$out" | grep -q "kept (your settings)"'
check "a Lua mod's config.ini is kept" 'grep -q mine=1 "$lutris/scripts/demo/config.ini"'

# One menu on: ViceMenu.asi stays out of a folder with Kerosene.asi
km="$umu/mods"
menus() { [ "$(cd "$km" && ls | grep -E '^(Kerosene|ViceMenu)\.asi' | tr '\n' ' ')" = "$1" ]; }
rm "$km/ViceMenu.asi"; printf 'kerosene' > "$km/Kerosene.asi"
run
check 'Kerosene on: ViceMenu left out, the rest updated' '[ $code -eq 0 ] && menus "Kerosene.asi " && [ -f "$km/ViceLua.asi" ] && echo "$out" | grep -q "not installed: Kerosene is the menu here$"'
printf 'on' > "$km/ViceMenu.asi"
run --dry-run
check 'both on, a dry run: says it, changes nothing' 'menus "Kerosene.asi ViceMenu.asi " && echo "$out" | grep -q "would be turned off"'
run
check 'both on: ViceMenu turned off' '[ $code -eq 0 ] && menus "Kerosene.asi ViceMenu.asi.off " && [ "$(cat "$km/ViceMenu.asi.off")" = on ]'
printf 'on again' > "$km/ViceMenu.asi"
run
check 'both on and an older ViceMenu.asi.off: that one is backed up' 'menus "Kerosene.asi ViceMenu.asi.off " && [ "$(cat "$km/ViceMenu.asi.off")" = "on again" ] && [ "$(cat "$umu/ViceHook-backup"/ViceMenu.asi.off.*)" = on ]'
rm "$km/ViceMenu.asi.off"; mv "$km/Kerosene.asi" "$km/Kerosene.asi.off"
run
check 'Kerosene turned off: stays off, and it says no menu is on' '[ $code -eq 0 ] && menus "Kerosene.asi.off " && echo "$out" | grep -q "No menu is on here"'
rm "$km/Kerosene.asi.off"
run
check 'no Kerosene: ViceMenu is installed' 'menus "ViceMenu.asi "'
out=$(env -u XDG_DATA_HOME sh "$repo/installer/install.sh" --bin "$bin" --home "$t/nobody" 2>&1); code=$?
check 'no mods folder anywhere: says how to add one, exit 1' '[ $code -eq 1 ] && echo "$out" | grep -q "No mods folder found"'
out=$(env -u XDG_DATA_HOME WINEPREFIX="$other" sh "$repo/installer/install.sh" --bin "$bin" --home "$t/nobody" 2>&1); code=$?
check 'WINEPREFIX is looked at' '[ $code -eq 0 ] && echo "$out" | grep -q "already this version"'

# The other runners: a made-up home for each. "tree <path>..." makes files, and folders for paths that end in /
share=.local/share
al="$share/AmericasLauncher/prefix/drive_c"                   # AmericasLauncher's prefix
la="$al/users/steamuser/AppData/Local"
tree() {
    rm -rf "$t/one"; H="$t/one"; mkdir -p "$H"
    for f in "$@"; do
        case "$f" in */) mkdir -p "$H/$f" ;; *) mkdir -p "$H/$(dirname "$f")"; printf 'stand-in' > "$H/$f" ;; esac
    done
}
folders() { echo "$out" | sed -n "s|^[^ ][^:]*: $H/\(.*/mods\)\$|\1|p" | tr '\n' '|'; }   # the mods folders it named
loads() {  # loads <what> <mods folder>: a dry run finds that one and no other
    run --dry-run
    check "$1" '[ $code -eq 0 ] && [ "$(folders)" = "'"$2"'|" ] && [ -z "$(find "$H" -name "ViceLua.asi")" ]'
}
tells() {  # tells <what> <text>: says it, places nothing
    run
    check "$1: a message, nothing installed" '[ $code -eq 1 ] && echo "$out" | grep -qF "'"$2"'" && echo "$out" | grep -q "^Nothing installed" && [ -z "$(find "$H" -name "ViceLua.asi" -o -name mods)" ]'
}
tree "$la/larp-more-better/bin/larp.exe" "$la/larp-more-better/mods/"
loads 'larp-more-better from AmericasLauncher' "$la/larp-more-better/mods"
tree "$la/larp-more-better/bin/larp.exe"
loads 'larp-more-better with no mods folder yet' "$la/larp-more-better/mods"
# larp-more-better 0.9 has larp.exe and larp_runtime.dll in its main folder, and may not start with ViceHook's loader there
tree "$la/larp-more-better/larp.exe" "$la/larp-more-better/larp_runtime.dll"
loads 'larp-more-better 0.9, no bin and no mods folder yet' "$la/larp-more-better/mods"
check 'the same: no word about the loader' '! echo "$out" | grep -q "xinput1_4\|with no mods folder"'
tree "$al/users/steamuser/Local Settings/Application Data/larp-more-better/larp.exe"
loads 'the same in an older prefix' "$al/users/steamuser/Local Settings/Application Data/larp-more-better/mods"
tree "$al/LMB/larp.exe" "$al/LMB/larp_runtime.dll" "$al/LMB/mods/" "$al/LMB/xinput1_4.dll"
loads 'larp-more-better 0.9 in a folder elsewhere' "$al/LMB/mods"
check "the same: another mod's xinput1_4.dll gets no warning" '! echo "$out" | grep -q "ViceHook loader"'
printf 'V\000i\000c\000e\000H\000o\000o\000k\000L\000o\000a\000d\000e\000r\000.\000l\000o\000g\000' > "$H/$al/LMB/xinput1_4.dll"
loads "the same with ViceHook's loader beside larp.exe" "$al/LMB/mods"
check 'the same: a warning, and the loader stays' '[ "$(echo "$out" | grep -cF "Warning: $H/$al/LMB has the ViceHook loader (xinput1_4.dll).")" = 1 ] && echo "$out" | grep -q "it may not start" && [ -f "$H/$al/LMB/xinput1_4.dll" ]'
tree "$al/LMB/larp.exe" "$al/LMB/larp_runtime.dll"
tells 'larp-more-better 0.9 elsewhere with no mods folder' 'beside it and run this again.'
check 'the same: no word about the loader' '! echo "$out" | grep -q "xinput1_4\|GIMZZY"'
tree "$la/CNF-Larp-Community/bin/larp.exe"
loads 'LarpCity from AmericasLauncher' "$la/CNF-Larp-Community/mods"
tree "$share/larp/pfx/pfx/drive_c/Larp/bin/larp.exe" "$share/larp/pfx/pfx/drive_c/Larp/mods/"
loads "larp in its own launcher's prefix" "$share/larp/pfx/pfx/drive_c/Larp/mods"
tree "$al/Larp/bin/larp.exe" "$al/Larp/mods/" "$al/Larp/bin/mods/ViceHook.dll"
loads 'larp with two mods folders: the one that has ViceHook' "$al/Larp/bin/mods"
# ViceHook already in larp's own mods folder, which larp loads last: a new copy beside larp.exe would run instead
tree "$al/Larp/bin/larp.exe" "$al/Larp/mods/" "$la/larp/mods/ViceHook.dll"
loads "a larp with ViceHook in larp's own mods folder" "$la/larp/mods"
tree "$la/larp-more-better/bin/larp.exe" "$la/larp/mods/ViceHook.dll"
loads "larp-more-better with ViceHook in larp's own mods folder" "$la/larp/mods"
tree "$la/CNF-Larp-Community/bin/larp.exe" "$la/larp/mods/ViceMenu.ini"
loads "LarpCity from AmericasLauncher with a ViceMenu.ini in larp's own mods folder" "$la/larp/mods"
tree "$la/CNF-Larp-AMD/bin/larp.exe" "$la/CNF-Larp-AMD/bin/mods/"
loads 'Larp-AMD' "$la/CNF-Larp-AMD/bin/mods"
tree "$la/minixs/MiniXS.exe" "$la/minixs/mods/"
loads 'MiniXS' "$la/minixs/mods"
tree "$al/EngineHook/enginehook.exe" "$al/EngineHook/data/"
loads 'EngineHook that was started before, no mods folder yet' "$al/EngineHook/mods"
check 'EngineHook: what turns mods on again' 'echo "$out" | grep -q "EngineHook keeps all mods off after"'
tree "$al/Nerr/bin/larp-nerr.exe" "$al/Nerr/mods/"
loads 'Nerr' "$al/Nerr/mods"
check 'Nerr: what turns mods on' 'echo "$out" | grep -q "LARP_LOAD_MODS=1"'
tree "$al/CNF/bin/cnf.exe" "$al/CNF/bin/mods/"
loads 'CNF 2.0 with a mods folder beside cnf.exe' "$al/CNF/bin/mods"
check 'the same: names the loader and the release notes' '[ "$(echo "$out" | grep -c "Found CNF at .*/cnf.exe. If there is no new .*xinput1_4.dll.* release notes say what we tried on CNF\.")" = 1 ]'
printf 'V\000i\000c\000e\000H\000o\000o\000k\000L\000o\000a\000d\000e\000r\000.\000l\000o\000g\000' > "$H/$al/CNF/bin/xinput1_4.dll"
loads "the same with ViceHook's loader beside cnf.exe" "$al/CNF/bin/mods"
check 'the same: no word about the loader' '! echo "$out" | grep -q "xinput1_4"'
tree "$al/CNF/bin/cnf.exe" "$al/CNF/mods/"
loads 'CNF 2.0 with a mods folder beside bin' "$al/CNF/mods"
tree "$la/revictory/"
loads 'ReVIctory' "$la/revictory/mods"
check 'ReVIctory: what turns mods on' 'echo "$out" | grep -q "VICTORY_MODS=1"'
tree "$la/revictory/" "$al/GTA/victory.exe" "$al/GTA/game_scarlett_master.exe" "$al/GTA/mods/ViceHook.dll"
loads 'ReVIctory with ViceHook in the game folder' "$al/GTA/mods"
tree "$la/revictory/" "$al/Bogdy/victory.exe" "$al/Bogdy/mods/ViceHook.dll"
loads "ReVIctory with Bogdy's VIctory unzipped beside it: a victory.exe with no game is not the game folder" "$la/revictory/mods"
tree "$al/users/steamuser/AppData/Roaming/app.vglalala.vodka-rdna/mods/"
loads 'Vodka-RDNA' "$al/users/steamuser/AppData/Roaming/app.vglalala.vodka-rdna/mods"
tree "$al/users/steamuser/AppData/Roaming/app.kovak/mods/"
loads 'Kovak' "$al/users/steamuser/AppData/Roaming/app.kovak/mods"
tree "$share/VILauncher/target/a_b/bin/larp.exe" "$share/VILauncher/target/a_b/mods/"
loads 'a build from VILauncher' "$share/VILauncher/target/a_b/mods"
tree "$share/VILauncher/proton/pfx/drive_c/larp/larp.exe" "$share/VILauncher/proton/pfx/drive_c/larp/mods/"
loads "VILauncher's prefix" "$share/VILauncher/proton/pfx/drive_c/larp/mods"
vodka="$la/AmericasLauncher/sources/vodka/target/release"
tree "$vodka/vodka.exe" "$vodka/deps/vodka.exe"
loads 'a VODKA that AmericasLauncher built, no mods folder yet' "$vodka/mods"
tree "$vodka/vodka.exe" "$la/VODKA/mods/ViceHook.dll"
run
check 'the same with ViceHook in the installed VODKA too: both updated' '[ $code -eq 0 ] && cmp -s "$bin/ViceHook.dll" "$H/$vodka/mods/ViceHook.dll" && cmp -s "$bin/ViceHook.dll" "$H/$la/VODKA/mods/ViceHook.dll"'
tree "$la/VIctoryBogdy/victory-amd.exe" "$la/VIctoryBogdy/mods/ViceHook.dll" "$la/VIctoryBogdy/launcher/versions/v2.4.0/victory-amd.exe" "$la/VIctoryBogdy/launcher/versions/v2.4.0/mods/"
run
check "Bogdy's VIctory: its own ViceHook.dll replaced, said so, and backed up; its launcher's version too" '[ $code -eq 0 ] && echo "$out" | grep -q "comes with its own ViceHook.dll" && cmp -s "$bin/ViceHook.dll" "$H/$la/VIctoryBogdy/mods/ViceHook.dll" && [ "$(cat "$H/$la/VIctoryBogdy/ViceHook-backup"/ViceHook.dll.*)" = stand-in ] && [ -f "$H/$la/VIctoryBogdy/launcher/versions/v2.4.0/mods/ViceHook.dll" ]'
tree "$la/CNF-Larp/bin/larp.exe"
tells 'the original CNF-Larp' "If your build loads no mods (GIMZZY, the original CNF-Larp), also put ViceHook's"
tree "$la/gimzzylarp/bin/larp.exe"
tells 'GIMZZY' "If your build loads no mods (GIMZZY, the original CNF-Larp), also put ViceHook's"
tree "$la/gimzzylarp/bin/larp.exe" "$la/larp/mods/"
loads "GIMZZY with larp's own mods folder" "$la/larp/mods"
check "the same: says larp uses its own mods folder" 'echo "$out" | grep -qF "so larp uses its own, $H/$la/larp/mods. If your build loads no mods" && ! echo "$out" | grep -q "with no mods folder"'
tree "$al/CNF/bin/cnf.exe"
tells 'CNF 2.0' "with no mods folder. To try ViceHook there, make a"
tree "$al/Vesper/vesper/vesper.exe"
tells 'Vesper' 'It has no mod loader'
tree "$la/Kelvaroq/"
tells 'Kelvaroq' "It needs ViceHook's adapter"
tree "$al/Kovak/kovak.exe"
tells 'Kovak' 'if yours loads mods, make it and run this again'
tree "$al/EngineHook/enginehook.exe"
tells 'EngineHook that was only unzipped' 'Found EngineHook at'
tree "$al/Leonida/leonida.exe"
tells 'Leonida' 'Found Leonida at'
tree "$share/PengVIn/current/pengvin"
tells 'PengVIn' 'It only loads Linux mods'
tree "$al/GTA/mods/.keystone/" "$al/GTA/larp.exe"
run
check "a mods folder that is Keystone's is left alone" '[ $code -eq 1 ] && echo "$out" | grep -q "Found Keystone at" && [ -z "$(find "$H" -name "ViceLua.asi")" ]'
tree "$la/CNF-Larp/bin/larp.exe" "$la/larp-more-better/bin/larp.exe" "$la/larp-more-better/mods/"
loads 'one that loads no mods beside one that does: only that one' "$la/larp-more-better/mods"
tree "Games/a/drive_c/larp/larp.exe" "Games/b/drive_c/larp/larp.exe" "Games/b/drive_c/larp/mods/"
loads 'a larp with no mods folder does not stop the search of the next prefix' "Games/b/drive_c/larp/mods"

# Keystone's folder with ViceHook in it already: updated like any other, with or without a runner beside it
tree "$al/GTA/mods/.keystone/" "$al/GTA/mods/ViceHook.dll" "$al/GTA/larp.exe"
loads "ViceHook in Keystone's mods folder is updated" "$al/GTA/mods"
tree "$al/Other/mods/.keystone/" "$al/Other/mods/ViceHook.dll"
loads "ViceHook in Keystone's mods folder with no runner beside it is updated" "$al/Other/mods"
rm -rf "$t"
if [ $fails -gt 0 ]; then echo "FAIL: $fails"; exit 1; fi
echo PASS
