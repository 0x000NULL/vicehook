#!/bin/sh
# Installs or updates ViceHook on Linux, in the Wine and Proton prefixes the layers run in: VIctory (and its forks),
# darner, larp, VODKA and the other runners in docs/INSTALL.md; and on a Mac, beside WinMac's winmac.exe. Run it from the unzipped release:
#   sh install.sh             install into every mods folder it finds
#   sh install.sh --dry-run   only say what it would do
#
# It copies bin/ViceHook.dll, bin/ViceMenu.asi, bin/ViceLua.asi and bin/ViceLuau.asi into each mods folder. Nothing else there is touched: ViceMenu.ini
# (your settings), scripts/ and other mods stay. A file there that isn't one of these two releases' is copied to
# ViceHook-backup beside the mods folder first.
# One menu stays on: ViceMenu.asi is left out of a folder that has Kerosene.asi, and turned off (ViceMenu.asi.off)
# where both are on.
#
# Where it looks, in each prefix (drive_c/users/<user>/):
#   VIctory  AppData/Local/victory/mods (once the game ran under VIctory), or $VICTORY_HOME/mods
#   darner   AppData/Local/darner/mods
#   larp     AppData/Local/larp/mods, and the mods folder beside each larp.exe or vodka.exe in the prefix, or beside its
#            bin folder
#   ReVIctory  AppData/Local/revictory/mods
#   the runners AmericasLauncher and VILauncher put in AppData/Local, by name
# A runner that loads no mods gets a message and nothing else.
# and these prefixes:
#   $WINEPREFIX, ~/.wine
#   Steam (Proton)  <steam>/steamapps/compatdata/*/pfx, for ~/.steam/steam, ~/.local/share/Steam and the Flatpak
#   Lutris          ~/Games/*, and each game's prefix in ~/.config/lutris/games/*.yml
#   Heroic          ~/Games/Heroic/Prefixes/*/*, and the Flatpak's
#   Bottles         ~/.local/share/bottles/bottles/*, and the Flatpak's
#   umu             ~/Games/umu/*, ~/.local/share/umu/*
#   AmericasLauncher, VILauncher, larp  their own prefixes in $XDG_DATA_HOME (~/.local/share)
# and on a Mac, WinMac's folder ($WINMAC_DIR, ~/WinMac*, ~/Downloads/WinMac*, ~/Desktop/WinMac*, ~/Applications/WinMac*):
# mods beside each winmac.exe under its target folder, which WinMac loads with WINMAC_MODS=1.
# Options: --dry-run; --prefix <dir> to add a prefix; --mods-folder <dir> to add a mods folder; --winmac <dir> to add
# a WinMac folder; --home <dir> in place of $HOME (for tests).
set -eu

here=$(cd "$(dirname "$0")" && pwd)
bin="$here/bin"
dry=0
home=${HOME:-}
tab=$(printf '\t')
extra_prefixes=""
extra_mods=""
extra_winmac=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) dry=1 ;;
        --prefix) shift; extra_prefixes="$extra_prefixes
$1" ;;
        --mods-folder) shift; extra_mods="$extra_mods
$1" ;;
        --winmac) shift; extra_winmac="$extra_winmac
$1" ;;
        --home) shift; home=$1; XDG_DATA_HOME="" ;;
        --bin) shift; bin=$1 ;;
        *) echo "Unknown option $1 (see the top of install.sh)"; exit 1 ;;
    esac
    shift
done
for f in ViceHook.dll ViceMenu.asi ViceLua.asi ViceLuau.asi; do
    [ -f "$bin/$f" ] || { echo "No $f in $bin: run this from the unzipped ViceHook release."; exit 1; }
done

data=${XDG_DATA_HOME:-$home/.local/share}

# Every prefix: a folder with drive_c in it
prefixes() {
    {
        [ -n "${WINEPREFIX:-}" ] && echo "$WINEPREFIX"
        echo "$home/.wine"
        for steam in "$home/.steam/steam" "$home/.local/share/Steam" "$home/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
            for p in "$steam"/steamapps/compatdata/*/pfx; do echo "$p"; done
        done
        for p in "$home"/Games/*; do echo "$p"; done
        for f in "$home"/.config/lutris/games/*.yml; do
            [ -f "$f" ] && sed -n 's/^[[:space:]]*prefix:[[:space:]]*//p' "$f" | sed "s|^~|$home|; s/^['\"]//; s/['\"]$//"
        done
        for p in "$home"/Games/Heroic/Prefixes/*/* "$home"/.var/app/com.heroicgameslauncher.hgl/Games/Heroic/Prefixes/*/*; do echo "$p"; done
        for p in "$home"/.local/share/bottles/bottles/* "$home"/.var/app/com.usebottles.bottles/data/bottles/bottles/*; do echo "$p"; done
        for p in "$home"/Games/umu/* "$home"/.local/share/umu/*; do echo "$p"; done
        for p in "$data/AmericasLauncher/prefix" "$data/VILauncher/proton/pfx" "$data/larp/pfx/pfx"; do echo "$p"; done
        printf '%s\n' "$extra_prefixes"
    } | while IFS= read -r p; do [ -n "$p" ] && [ -d "$p/drive_c" ] && echo "$p"; done | sort -u
}

# What to tell the user about a runner that loads no mods, or needs a step by hand
note() { printf 'note\t%s\n' "$1"; }
# A mods folder with .keystone in it is Keystone's: never a target, unless ViceHook is in it already
is_keystone() {
    [ -d "$1/.keystone" ] || return 1
    if [ -f "$1/ViceHook.dll" ] || [ -f "$1/ViceMenu.ini" ] || [ -f "$1/ViceHook-installed.json" ]; then return 1; fi
    note "Found Keystone at $1. It only loads mods with a \`mod.json\`, so nothing was installed there."
}
kelvaroq_note() {
    note "Found Kelvaroq. It needs ViceHook's adapter: open its Mods page, choose Add a script hook, and pick \`ViceHookKelvaroq.dll\` from the loader zip."
}

# runner <exe> [loads]: one runner's program, as "layer<TAB>mods folder" or a note that says why there is none.
# "loads" is a runner known to load mods: its mods folder is made. The original CNF-Larp, GIMZZY's build and the larps
# that load mods are all named larp.exe: only a mods folder tells them apart.
runner() {
    exe=$1
    dir=$(dirname "$exe")
    up=$(dirname "$dir")
    case "$(basename "$exe" | tr '[:upper:]' '[:lower:]')" in
        larp.exe) layer=larp ;;
        larp-nerr.exe) layer='larp (Nerr)' ;;
        vodka.exe) layer=VODKA ;;
        kovak.exe) layer=Kovak ;;
        minixs.exe) layer=MiniXS ;;
        enginehook.exe) layer=EngineHook ;;
        victory-amd.exe|victory-nvidia.exe|victory-intel.exe) layer="Bogdy's VIctory" ;;
        victory.exe) case "$dir" in */VIctoryBogdy/*) layer="Bogdy's VIctory" ;; *) return 0 ;; esac ;;
        vesper.exe) note "Found Vesper at $exe. It has no mod loader, so nothing was installed there."; return 0 ;;
        kelvaroq-engine.exe) kelvaroq_note; return 0 ;;
        cnf.exe) layer=CNF ;;
        leonida.exe) note "Found Leonida at $exe. It only loads mods with a \`mod.json\`, so nothing was installed there."; return 0 ;;
        *) return 0 ;;
    esac
    # larp-more-better 0.9 has larp_runtime.dll beside larp.exe. It loads mods itself, so no word about putting
    # ViceHook's loader there, and one that is there (found by the name of its log, in UTF-16) gets a warning.
    lmb=""
    if [ "${layer#larp}" != "$layer" ] && [ -f "$dir/larp_runtime.dll" ]; then
        lmb=1
        if [ -f "$dir/xinput1_4.dll" ] && LC_ALL=C tr -d '\000' < "$dir/xinput1_4.dll" | LC_ALL=C grep -q 'ViceHookLoader\.log'; then
            note "Warning: $dir has the ViceHook loader (xinput1_4.dll). larp-more-better loads mods itself, and with the loader beside larp.exe it may not start. To take the loader off, delete that xinput1_4.dll."
        fi
    fi
    # The mods folder beside bin/ loads before the one beside the exe. ViceHook is updated where it already is, else
    # it goes in the first.
    above=""
    if [ "$(basename "$dir")" = bin ] || { [ "${layer#larp}" != "$layer" ] && [ -f "$up/larp-launcher.exe" ]; }; then above="$up/mods"; fi
    first=""
    make=""
    has=0
    # EngineHook loads the mods folder beside it, and doesn't make one. Its settings file or data there: it is the one
    # that is played
    if [ "$layer" = EngineHook ] && { [ -f "$dir/enginehook.toml" ] || [ -d "$dir/data" ]; }; then set -- "$1" loads; fi
    for m in "$above" "$dir/mods"; do
        if [ -z "$m" ] || is_keystone "$m"; then continue; fi
        [ -n "$make" ] || make=$m
        [ -d "$m" ] || continue
        [ -n "$first" ] || first=$m
        if [ -f "$m/ViceHook.dll" ] || [ -f "$m/ViceMenu.ini" ]; then has=1; printf '%s\t%s\n' "$layer" "$m"; fi
    done
    if [ -z "$first" ] && [ "${2:-}" = loads ]; then first=$make; fi
    # larp loads larp/mods in AppData too: with ViceHook in that one (mods_of names it), a second would never load
    own=""
    if [ $has -eq 0 ] && [ "${layer#larp}" != "$layer" ]; then
        for m in "$pfx"/drive_c/users/*/AppData/Local/larp/mods "$pfx"/drive_c/users/*/"Local Settings/Application Data"/larp/mods; do
            if [ -d "$m" ]; then own=$m; fi
            if [ -f "$m/ViceHook.dll" ] || [ -f "$m/ViceMenu.ini" ]; then has=1; fi
        done
    fi
    if [ $has -eq 0 ] && [ -n "$first" ]; then printf '%s\t%s\n' "$layer" "$first"; fi
    if [ -z "$make" ]; then return 0; fi  # only Keystone's
    if [ -z "$first" ]; then
        case "$layer$lmb" in
            larp*1) if [ -n "$own" ]; then note "Found larp at $exe. It has no \`mods\` folder beside it, so larp uses its own, $own."; return 0; fi
                note "Found larp at $exe, with no mods folder. Make a \`mods\` folder beside it and run this again." ;;
            larp*) if [ -n "$own" ]; then note "Found larp at $exe. It has no \`mods\` folder beside it, so larp uses its own, $own. If your build loads no mods (GIMZZY, the original CNF-Larp), make a \`mods\` folder beside it, run this again, and put ViceHook's \`xinput1_4.dll\` beside \`larp.exe\`. That is not tested on the original CNF-Larp."; return 0; fi
                note "Found larp at $exe, with no mods folder. Make a \`mods\` folder beside it and run this again. If your build loads no mods (GIMZZY, the original CNF-Larp), also put ViceHook's \`xinput1_4.dll\` beside \`larp.exe\`. That is not tested on the original CNF-Larp." ;;
            Kovak)
                for m in "$pfx"/drive_c/users/*/AppData/Roaming/app.kovak/mods "$pfx"/drive_c/users/*/"Application Data"/app.kovak/mods; do
                    if [ -d "$m" ]; then return 0; fi
                done
                note "Found Kovak at $exe, with no mods folder. Its mods folder is \`%APPDATA%\\app.kovak\\mods\`: if yours loads mods, make it and run this again." ;;
            VODKA) note "Skipped VODKA at $exe (no mods folder beside it): make that folder, or name it with --mods-folder" ;;
            CNF*) note "Found CNF at $exe, with no mods folder. To try ViceHook there, make a \`mods\` folder beside \`cnf.exe\`, run this again, and put ViceHook's \`xinput1_4.dll\` beside \`cnf.exe\`. ViceHook's release notes say what we tried on CNF." ;;
            *) note "Found $layer at $exe, with no mods folder. If yours loads mods, make a \`mods\` folder beside it and run this again." ;;
        esac
    elif [ "$layer" = CNF ]; then
        if ! { [ -f "$dir/xinput1_4.dll" ] && LC_ALL=C tr -d '\000' < "$dir/xinput1_4.dll" | LC_ALL=C grep -q 'ViceHookLoader\.log'; }; then
            note "Found CNF at $exe. If there is no new \`ViceHook.log\` in the \`mods\` folder after a start, put ViceHook's \`xinput1_4.dll\` beside \`cnf.exe\`. ViceHook's release notes say what we tried on CNF."
        fi
    elif [ "$layer" = EngineHook ]; then
        note "EngineHook keeps all mods off after a game that crashed or was force-closed. Its Mods page turns them on again."
    elif [ "$layer" = 'larp (Nerr)' ]; then
        note "Nerr loads mods only with LARP_LOAD_MODS=1. Its Mods page turns that on (Load local DLL and ASI mods)."
    elif [ "$layer" = "Bogdy's VIctory" ] && [ -f "$first/ViceHook.dll" ] && ! cmp -s "$first/ViceHook.dll" "$bin/ViceHook.dll"; then
        note "Bogdy's VIctory comes with its own ViceHook.dll, in $first. When this install replaces it, the old one is kept in ViceHook-backup beside that mods folder."
    fi
}
# runners_in <folder> [loads]: every runner's program in one folder
runners_in() {
    for e in "$1"/*.[eE][xX][eE]; do
        if [ -f "$e" ]; then runner "$e" "${2:-}"; fi
    done
}
# builds_in <folder>: what VILauncher built, in target/<owner>_<repo>
builds_in() {
    for build in "$1"/target/*; do
        for sub in "" /bin /Larp /Larp/bin /target/release; do runners_in "$build$sub"; done
    done
}

# The mods folders of one prefix, each as "layer<TAB>folder"
mods_of() {
    pfx=$1
    for u in "$1"/drive_c/users/*; do
        [ -d "$u" ] || continue
        local_app="$u/AppData/Local"
        [ -d "$local_app" ] || local_app="$u/Local Settings/Application Data"
        if [ -d "$local_app/victory" ]; then printf 'VIctory\t%s\n' "$local_app/victory/mods"; fi
        if [ -d "$local_app/darner" ]; then printf 'darner\t%s\n' "$local_app/darner/mods"; fi
        if [ -d "$local_app/larp/mods" ]; then printf 'larp\t%s\n' "$local_app/larp/mods"; fi
        if [ -d "$local_app/revictory" ]; then
            # ReVIctory loads the mods folder in the game folder first: ViceHook there is the one to update. A victory.exe
            # without the game beside it is another VIctory, unzipped.
            game=$(find "$1/drive_c" -maxdepth 6 -iname victory.exe -type f 2>/dev/null | while IFS= read -r e; do
                m="$(dirname "$e")/mods"
                if [ -f "$m/ViceHook.dll" ] && [ -f "$(dirname "$e")/game_scarlett_master.exe" ]; then printf 'ReVIctory\t%s\n' "$m"; fi
            done)
            if [ -n "$game" ]; then printf '%s\n' "$game"; else printf 'ReVIctory\t%s\n' "$local_app/revictory/mods"; fi
            note 'ReVIctory loads mods only with VICTORY_MODS=1: set it under Launch Overrides in its launcher.'
        fi
        # The runners too deep for the search below. The first two are known to load mods.
        for n in larp-more-better CNF-Larp-Community; do runners_in "$local_app/$n/bin" loads; done
        for n in CNF-Larp-AMD CNF-Larp gimzzylarp; do runners_in "$local_app/$n/bin"; done
        for v in "$local_app"/VIctoryBogdy/launcher/versions/*; do runners_in "$v"; done
        builds_in "$local_app/VILauncher"
        for root in "$local_app/AmericasLauncher" "$data/AmericasLauncher"; do
            release="$root/sources/vodka/target/release"
            [ -f "$release/vodka.exe" ] || continue
            runner "$release/vodka.exe" loads
            # AmericasLauncher 3.5.4 and later has it load the installed VODKA's mods folder first
            for m in "$local_app/VODKA/mods" "$local_app/vodka/mods"; do
                if [ -f "$m/ViceHook.dll" ]; then printf 'VODKA\t%s\n' "$m"; fi
            done
        done
        for r in "$u/AppData/Roaming" "$u/Application Data"; do
            if [ -d "$r/app.vglalala.vodka-rdna/mods" ] && ! is_keystone "$r/app.vglalala.vodka-rdna/mods"; then
                printf 'Vodka-RDNA\t%s\n' "$r/app.vglalala.vodka-rdna/mods"
            fi
            if [ -d "$r/app.kovak/mods" ] && ! is_keystone "$r/app.kovak/mods"; then printf 'Kovak\t%s\n' "$r/app.kovak/mods"; fi
        done
        for r in "$local_app" "$u/AppData/Roaming"; do if [ -d "$r/Kelvaroq" ]; then kelvaroq_note; fi; done
    done
    find "$1/drive_c" -maxdepth 6 \( -type d -name .keystone -o -type f \( -iname larp.exe -o -iname larp-nerr.exe \
        -o -iname vodka.exe -o -iname kovak.exe -o -iname minixs.exe -o -iname 'victory-*.exe' -o -iname vesper.exe \
        -o -iname kelvaroq-engine.exe -o -iname leonida.exe -o -iname cnf.exe -o -iname enginehook.exe \) \) 2>/dev/null | while IFS= read -r found_at; do
        case "$found_at" in
            */mods/.keystone) is_keystone "${found_at%/.keystone}" || printf 'Keystone\t%s\n' "${found_at%/.keystone}" ;;
            # larp-more-better 0.9 where AmericasLauncher puts it, with no bin folder: known to load mods
            "$1"/drive_c/users/*/AppData/Local/larp-more-better/larp.exe | \
            "$1"/drive_c/users/*/"Local Settings/Application Data"/larp-more-better/larp.exe) runner "$found_at" loads ;;
            *) runner "$found_at" ;;
        esac
    done
}

# macOS has shasum, not sha256sum
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

# WinMac (a layer for Macs) loads mods from the mods folder beside winmac.exe, which it builds under its own folder
winmac_mods() {
    {
        [ -n "${WINMAC_DIR:-}" ] && echo "$WINMAC_DIR"
        for d in "$home"/WinMac* "$home"/Downloads/WinMac* "$home"/Desktop/WinMac* "$home"/Applications/WinMac*; do echo "$d"; done
        printf '%s\n' "$extra_winmac"
    } | while IFS= read -r d; do [ -n "$d" ] && [ -d "$d/target" ] && echo "$d"; done | sort -u | while IFS= read -r d; do
        find "$d/target" -maxdepth 4 -iname winmac.exe -type f 2>/dev/null | while IFS= read -r exe; do
            printf 'WinMac\t%s\n' "$(dirname "$exe")/mods"
        done
    done
}

{
    prefixes | while IFS= read -r p; do mods_of "$p"; done
    pfx="$data/VILauncher/proton/pfx"
    builds_in "$data/VILauncher"
    if [ -f "$data/PengVIn/current/pengvin" ]; then note "Found PengVIn. It only loads Linux mods (\`.so\`), so ViceHook can't run there."; fi
    winmac_mods
    [ -n "${VICTORY_HOME:-}" ] && printf 'VIctory\t%s\n' "$VICTORY_HOME/mods"
    printf '%s\n' "$extra_mods" | while IFS= read -r m; do [ -n "$m" ] && printf 'added\t%s\n' "$m"; done
} | sort -u -t "$tab" -k2,2 > "${TMPDIR:-/tmp}/vicehook-targets.$$"

found=0
failed=0
winmac=0
while IFS="$tab" read -r layer dir; do
    [ "$layer" != note ] || continue
    found=$((found + 1))
    echo ""
    echo "$layer: $dir"
    [ "$layer" = WinMac ] && winmac=1
    [ $dry -eq 1 ] || mkdir -p "$dir"
    for f in ViceHook.dll ViceMenu.asi ViceLua.asi ViceLuau.asi; do
        to="$dir/$f"
        want=$(sha "$bin/$f")
        if [ "$f" = ViceMenu.asi ] && [ -f "$dir/Kerosene.asi" ] && [ -f "$to" ]; then
            bak="$(dirname "$dir")/ViceHook-backup"
            if [ $dry -eq 1 ]; then state="would be turned off"
            elif { [ ! -e "$to.off" ] || { mkdir -p "$bak" && cp "$to.off" "$bak/$f.off.$(date +%Y%m%d-%H%M%S)"; }; } && mv -f "$to" "$to.off"; then state="turned off"
            else state="NOT turned off, so two menus are on"; failed=$((failed + 1)); fi
            printf '  %-16s %s\n' "$f" "$state ($f.off): Kerosene is the menu here"
            continue
        fi
        if [ "$f" = ViceMenu.asi ] && [ ! -e "$to" ] && [ ! -e "$dir/Kerosene.asi" ] && { [ -e "$dir/Kerosene.asi.off" ] || [ -e "$dir/Kerosene.asi.disabled" ]; }; then
            printf '  %-16s %s\n' "$f" "not installed: Kerosene is the menu here, and it is turned off"
            echo "  No menu is on here. Take .off or .disabled off the end of the name of the menu you want in this folder."
            continue
        fi
        if [ "$f" = ViceMenu.asi ] && [ ! -e "$to" ] && [ -e "$dir/Kerosene.asi" ]; then
            printf '  %-16s %s\n' "$f" "not installed: Kerosene is the menu here"
            continue
        fi
        if [ -e "$to.off" ] || [ -e "$to.disabled" ]; then
            printf '  %-16s %s\n' "$f" "is turned off here, not installed"
            continue
        fi
        if [ -f "$to" ] && [ "$(sha "$to")" = "$want" ]; then
            printf '  %-16s %s\n' "$f" "already this version"
            continue
        fi
        state=added
        if [ -f "$to" ]; then
            bak="$(dirname "$dir")/ViceHook-backup"
            state="replaced; backup: $bak/$f.$(date +%Y%m%d-%H%M%S)"
            [ $dry -eq 1 ] || { mkdir -p "$bak" && cp "$to" "$bak/$f.$(date +%Y%m%d-%H%M%S)"; } || { printf '  %-16s %s\n' "$f" "NOT replaced: no backup"; failed=$((failed + 1)); continue; }
        fi
        if [ $dry -eq 1 ]; then state="would be $state"
        elif ! cp "$bin/$f" "$to"; then state="NOT copied"; failed=$((failed + 1)); fi
        printf '  %-16s %s\n' "$f" "$state"
    done
    [ -f "$dir/ViceMenu.ini" ] && printf '  %-16s %s\n' "ViceMenu.ini" "kept (your settings)"
done < "${TMPDIR:-/tmp}/vicehook-targets.$$"
notes=$(sed -n "s/^note$tab//p" "${TMPDIR:-/tmp}/vicehook-targets.$$")
rm -f "${TMPDIR:-/tmp}/vicehook-targets.$$"

echo ""
[ -z "$notes" ] || printf '%s\n\n' "$notes"
if [ $found -eq 0 ] && [ -n "$notes" ]; then
    echo "Nothing installed: the runners found load no mods, or need the step above first."
    exit 1
fi
if [ $found -eq 0 ]; then
    echo "No mods folder found. Run the game once under its layer, or give --mods-folder <dir> or --prefix <dir>."
    exit 1
fi
[ $winmac -eq 1 ] && echo "WinMac loads the mods folder only with WINMAC_MODS=1: start it with WINMAC_MODS=1 in front, as the README says."
[ $dry -eq 1 ] && echo "Dry run: nothing was changed."
if [ $failed -gt 0 ]; then echo "$failed file(s) not installed: see above."; exit 1; fi
exit 0
