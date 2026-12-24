# tools/vh.ps1 from new to an installed mod, for each kind, in a temp folder with a stand-in mods folder (it never
# touches a real one). -Lua names a Lua 5.4 (CI: build\Release\lua.exe); -Kinds picks which (default: all of them).
#   pwsh tests/vhcli.ps1 -Lua build\Release\lua.exe [-Kinds lua,js]
param([string]$Lua = 'lua', [string[]]$Kinds = @('lua', 'js', 'cs', 'cpp', 'rust'))
$ErrorActionPreference = 'Stop'
$Kinds = $Kinds -split ','  # pwsh -File passes lua,js as one string
$vh = Join-Path (Split-Path $PSScriptRoot) 'tools\vh.ps1'
$failed = 0
function Check([string]$what, [bool]$ok, [string]$detail = '') {
    if ($ok) { Write-Host "pass $what" } else { Write-Host "FAIL $what $detail"; $script:failed++ }
}
function Vh {
    $ok = $true
    $global:LASTEXITCODE = 0
    $out = try { & $vh @args *>&1 | Out-String } catch { $ok = $false; $_ | Out-String }
    [pscustomobject]@{ ok = $ok -and -not $LASTEXITCODE; out = $out }
}
$t = Join-Path ([IO.Path]::GetTempPath()) "vh-cli-$PID"
$mods = Join-Path $t 'mods'
New-Item -ItemType Directory -Force $mods | Out-Null
Set-Content (Join-Path $mods 'ViceHook.dll') 'stand-in'
try {
    if ('lua' -in $Kinds) {
        $r = Vh new lua 'CI Lua Mod' -Dir $t
        $m = Join-Path $t 'ci-lua-mod'
        Check 'lua: vh new makes the mod with its id and name' ($r.ok -and (Select-String -Path "$m\mod\manifest.ini" -Pattern '^id = ci-lua-mod$' -Quiet) -and (Select-String -Path "$m\mod\manifest.ini" -Pattern '^name = CI Lua Mod$' -Quiet)) $r.out
        $r = Vh test $m -Lua $Lua
        Check 'lua: vh test runs the template''s tests and they pass' ($r.ok -and $r.out -match 'tests passed \(lua\)') $r.out
        foreach ($f in 'store.json', 'store.json.bad', 'mod.log', 'mod.old.log') { Set-Content "$m\mod\$f" '{"from":"my own play"}' }
        $r = Vh package $m
        $zip = Join-Path $m 'dist\ci-lua-mod-0.1.0.zip'
        Check 'lua: vh package makes dist\ci-lua-mod-0.1.0.zip' ($r.ok -and (Test-Path $zip)) $r.out
        $ini = [IO.File]::ReadAllText("$m\mod\manifest.ini")
        foreach ($v in '1/2', '1:2') {
            [IO.File]::WriteAllText("$m\mod\manifest.ini", ($ini -replace '(?m)^version = 0\.1\.0', "version = $v"))
            $r = Vh package $m
            Check "lua: vh package with version ${v}: says what a version can be" (-not $r.ok -and $r.out -match "The mod's version is $v, and it goes in the zip's file name") $r.out
        }
        [IO.File]::WriteAllText("$m\mod\manifest.ini", $ini)
        $r = Vh deploy $zip -Mods $mods
        Check 'lua: vh deploy puts it in the mods folder''s scripts\ci-lua-mod' ($r.ok -and (Test-Path "$mods\scripts\ci-lua-mod\main.lua") -and (Test-Path "$mods\scripts\ci-lua-mod\manifest.ini")) $r.out
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $z = [IO.Compression.ZipFile]::OpenRead($zip)
        $names = $z.Entries.FullName
        $z.Dispose()
        Check 'lua: vh package leaves store.json and the logs out' (-not ($names -match 'store\.json|\.log')) ($names -join ', ')
        $z = [IO.Compression.ZipFile]::Open($zip, 'Update')
        $w = New-Object IO.StreamWriter($z.CreateEntry('scripts/ci-lua-mod/store.json').Open()); $w.Write('zip'); $w.Dispose()
        $w = New-Object IO.StreamWriter($z.CreateEntry('scripts/ci-lua-mod/config.ini').Open()); $w.Write('zip'); $w.Dispose()
        $z.Dispose()
        $r = Vh deploy $zip -Mods $mods
        $store = "$mods\scripts\ci-lua-mod\store.json"
        $config = "$mods\scripts\ci-lua-mod\config.ini"
        Check 'lua: vh deploy puts in a store.json and a config.ini where there is none' ($r.ok -and [IO.File]::ReadAllText($store) -eq 'zip' -and [IO.File]::ReadAllText($config) -eq 'zip') $r.out
        [IO.File]::WriteAllText($store, 'player'); [IO.File]::WriteAllText($config, 'player'); Set-Content "$mods\scripts\ci-lua-mod\main.lua" 'old'
        $r = Vh deploy $zip -Mods $mods
        Check 'lua: vh deploy keeps the store.json and the config.ini that are there and updates the rest' ($r.ok -and [IO.File]::ReadAllText($store) -eq 'player' -and [IO.File]::ReadAllText($config) -eq 'player' -and [IO.File]::ReadAllText("$mods\scripts\ci-lua-mod\main.lua").Trim() -ne 'old') $r.out
        Check 'lua: the zip is a package install.bat takes (vicemod.json, scripts\ci-lua-mod\)' ('vicemod.json' -in $names -and ($names -contains 'scripts/ci-lua-mod/main.lua') -and -not ($names | Where-Object { $_ -notmatch '^(vicemod.json|scripts/ci-lua-mod/.+)$' })) ($names -join ', ')
        # the same names as in tests/installtest.ps1
        $odd = @(
            'asi/ViceHook.dll', 'asi/vicehook.DLL', 'asi/ViceMenu.asi', 'asi/version.dll', 'asi/readme.txt', 'asi/sub/x.asi',
            'asi/x.asi.', 'asi/x.asi ', "asi/x`n.asi", 'asi/x.asi:y', 'asi/VICEHO~1.DLL', 'scripts/demo/con.txt', 'scripts/demo/x.lua.',
            'scripts/demo/x ', "scripts/demo/x`ty.lua", 'scripts/demo/x?.lua', 'scripts/demo//x.lua', 'scripts/demo/../x.lua', '../x.txt',
            '../mods2/x.txt', '/x.txt', 'C:/x.txt', 'scripts\demo\x.lua', 'asi\x.asi', "scripts/demo/x`ty/", 'other/x.txt')
        $put = {
            param([string[]]$entries)
            Remove-Item "$t\names.zip" -ErrorAction SilentlyContinue
            $z = [IO.Compression.ZipFile]::Open("$t\names.zip", 'Create')
            foreach ($n in $entries) {
                $w = New-Object IO.StreamWriter($z.CreateEntry($n).Open())
                $w.Write($(if ($n -eq 'vicemod.json') { '{"id": "demo", "name": "Demo", "version": "1.0.0"}' } else { 'x' })); $w.Dispose()
            }
            $z.Dispose()
        }
        $all = { @(Get-ChildItem $t -Recurse -Force | Where-Object { $_.Name -ne 'names.zip' } | ForEach-Object { "$($_.FullName) $(if (-not $_.PSIsContainer) { $_.Length; $_.LastWriteTimeUtc.Ticks })" }) -join "`n" }
        New-Item -ItemType Directory -Force "$t\mods2" | Out-Null
        $was = & $all
        $taken = @(foreach ($n in $odd) {
            & $put 'vicemod.json', 'asi/Demo.asi', 'scripts/demo/main.lua', $n
            if ((Vh deploy "$t\names.zip" -Mods $mods).ok -or (& $all) -ne $was) { $n -replace '[\x00-\x1f]', '?' }
        })
        Check "deploy refuses packages with file names that don't belong and writes nothing ($($odd.Count))" (-not $taken) ($taken -join ', ')
        & $put 'vicemod.json', 'asi/Demo.asi', 'asi/Demo Helper.v2.dll', 'scripts/demo/main.lua', 'scripts/demo/lib/', 'scripts/demo/lib/console.lua'
        $r = Vh deploy "$t\names.zip" -Mods $mods
        Check 'deploy takes a package with an .asi, a .dll and a Lua part' ($r.ok -and (Test-Path "$mods\Demo.asi") -and (Test-Path "$mods\Demo Helper.v2.dll") -and (Test-Path "$mods\scripts\demo\lib\console.lua")) $r.out
        $r = Vh deploy $zip -Mods $t
        Check 'deploy refuses a folder with no ViceHook.dll' (-not $r.ok -and $r.out -match 'no ViceHook.dll') $r.out
        # Zips vh deploy has to refuse: each has a good file first, which must not be left behind
        $far = Join-Path $t 'far\mods'
        New-Item -ItemType Directory -Force $far | Out-Null
        Set-Content (Join-Path $far 'ViceHook.dll') 'stand-in'
        foreach ($bad in 'scripts/x/../../../out.txt', 'scripts/x/..\..\..\out.txt', 'scripts/x/a:b.txt', '/scripts/x/out.txt', 'data/a.bin', 'other/a.txt') {
            $zip = Join-Path $t 'bad.zip'
            Remove-Item $zip -ErrorAction SilentlyContinue
            $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
            foreach ($name in 'vicemod.json', 'asi/good.asi', 'scripts/x/main.lua', $bad) {
                $w = New-Object IO.StreamWriter($z.CreateEntry($name).Open()); $w.Write('{"id":"x"}'); $w.Dispose()
            }
            $z.Dispose()
            $r = Vh deploy $zip -Mods $far
            $left = @(Get-ChildItem (Join-Path $t 'far') -Recurse -File | Where-Object Name -ne 'ViceHook.dll')
            Check "deploy refuses a zip with $bad and writes nothing" (-not $r.ok -and $r.out.Contains($bad.Split('/')[0]) -and -not $left -and -not (Test-Path "$t\out.txt")) "$($r.out) left: $($left.FullName -join ', ')"
        }
        # vh.bat passes its current folder in VH_FROM: a folder that is gone gets a plain message
        $env:VH_FROM = Join-Path $t 'gone'
        $r = Vh help
        $env:VH_FROM = $null
        Check 'vh says when the current folder is gone' (-not $r.ok -and $r.out -match "^vh: This terminal's folder is gone") $r.out
        foreach ($bad in 'C:\Mods\New', 'My "Best" Mod', 'My Mod"') {
            $r = Vh new lua $bad -Dir (Join-Path $t 'names')
            Check "new refuses the name $bad" (-not $r.ok -and $r.out -match 'quote mark in it' -and -not (Test-Path (Join-Path $t 'names'))) $r.out
        }
    }
    if ('js' -in $Kinds) {
        $r = Vh new js 'Spawn Thing' -Dir $t
        Check 'js: vh new makes spawn-thing\spawn-thing.js' ($r.ok -and (Test-Path "$t\spawn-thing\spawn-thing.js")) $r.out
        $r = Vh test "$t\spawn-thing"
        Check 'js: vh test checks its syntax' ($r.ok -and $r.out -match 'tests passed \(js\)') $r.out
        Add-Content "$t\spawn-thing\spawn-thing.js" 'function ('
        $r = Vh test "$t\spawn-thing"
        Check 'js: a syntax error fails vh test' (-not $r.ok) $r.out
        Set-Content "$t\spawn-thing\spawn-thing.js" (Get-Content (Join-Path (Split-Path $PSScriptRoot) 'examples\js\spawn-car.js') -Raw)
        $r = Vh package "$t\spawn-thing"
        Check 'js: a script is not packaged' (-not $r.ok -and $r.out -match "isn't packaged") $r.out
        $r = Vh deploy "$t\spawn-thing" -Mods $mods
        Check 'js: vh deploy copies it into mods\js' ($r.ok -and (Test-Path "$mods\js\spawn-thing.js")) $r.out
    }
    if ('cs' -in $Kinds) {
        $r = Vh new cs 'Heal Me' -Dir $t
        $r2 = Vh deploy "$t\heal-me" -Mods $mods
        Check 'cs: vh new makes HealMe.cs, and vh deploy copies it into mods\dotnet\scripts' ($r.ok -and $r2.ok -and (Test-Path "$mods\dotnet\scripts\HealMe.cs")) ($r.out + $r2.out)
    }
    if ('cpp' -in $Kinds) {
        $r = Vh new cpp 'Cpp Thing' -Dir $t
        Check 'cpp: vh new names the CMake target CppThing' ($r.ok -and -not (Select-String -Path "$t\cpp-thing\CMakeLists.txt" -Pattern 'MyPlugin' -Quiet) -and (Select-String -Path "$t\cpp-thing\CMakeLists.txt" -Pattern 'CppThing' -Quiet)) $r.out
        $r = Vh test "$t\cpp-thing"
        Check 'cpp: vh test builds it' ($r.ok -and (Test-Path "$t\cpp-thing\build\Release\CppThing.asi")) $r.out
        $r = Vh deploy "$t\cpp-thing" -Mods $mods
        Check 'cpp: vh deploy packages it and puts CppThing.asi beside ViceHook.dll' ($r.ok -and (Test-Path "$mods\CppThing.asi") -and (Test-Path "$t\cpp-thing\dist\cpp-thing-1.0.0.zip")) $r.out
    }
    if ('rust' -in $Kinds) {
        $r = Vh new rust 'Rust Thing' -Dir $t
        Check 'rust: vh new names the crate rust-thing' ($r.ok -and (Select-String -Path "$t\rust-thing\Cargo.toml" -Pattern '^name = "rust-thing"' -Quiet)) $r.out
        $env:CARGO_TARGET_DIR = $null
        $r = Vh test "$t\rust-thing"
        Check 'rust: vh test builds it' ($r.ok -and (Test-Path "$t\rust-thing\target\release\rust_thing.dll")) $r.out
        $r = Vh deploy "$t\rust-thing" -Mods $mods
        Check 'rust: vh deploy puts rust-thing.asi beside ViceHook.dll' ($r.ok -and (Test-Path "$mods\rust-thing.asi")) $r.out
    }
    $r = Vh new lua 'CI Lua Mod' -Dir $t
    if ('lua' -in $Kinds) { Check 'new refuses a folder that is there' (-not $r.ok -and $r.out -match 'already there') $r.out }
} finally {
    Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "FAIL: $failed failed"; exit 1 }
Write-Host 'PASS'
exit 0  # GitHub's shell ends with the last vh's exit code otherwise
