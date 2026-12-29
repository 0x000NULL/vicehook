# The first Lua mod from the unzipped release, on a PC with nothing else: the release folder is staged as release.ps1
# does, in a folder with a space in its name, and vh.bat runs there with no Lua on PATH. vh new, test and deploy have to
# work, and each error has to say what to do, with no PowerShell stack. About a minute: independent cases run at once.
# It never touches a real mods folder: every run gets a made-up tree for the folders the installer looks in
# (-SearchRoot and the variables in Start-Vh), and no run goes without them.
# $Build is a finished Release build of this tree; it is only read.
#   pwsh tests/vhzip.ps1 [-Build build]
param([string]$Build = 'build')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($Build)) { $Build = Join-Path $root $Build }
$failed = 0
$clock = [Diagnostics.Stopwatch]::StartNew()
function Check([string]$what, [bool]$ok, [string]$detail = '') {
    if ($ok) { Write-Host "pass $what ($([int]$clock.Elapsed.TotalSeconds) s)" } else { Write-Host "FAIL $what`n$detail"; $script:failed++ }
}
$t = Join-Path ([IO.Path]::GetTempPath()) "vh zip $PID"
$stage = Join-Path $t 'ViceHook release'
$ps5 = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
$path = "$env:SystemRoot\System32;$env:SystemRoot\System32\WindowsPowerShell\v1.0"

# A PC of its own: the folders a layer would have, with ViceHook.dll in those of $hooked
function New-Pc([string]$name, [string[]]$hooked = @(), [string[]]$plain = @()) {
    $pc = Join-Path $t "pc $name"
    foreach ($d in 'Local', 'Roaming', 'User', 'Games') { New-Item -ItemType Directory -Force (Join-Path $pc $d) | Out-Null }
    foreach ($m in $hooked + $plain) { New-Item -ItemType Directory -Force (Join-Path $pc $m) | Out-Null }
    foreach ($m in $hooked) { Set-Content -LiteralPath (Join-Path $pc "$m\ViceHook.dll") 'stand-in' }
    $pc
}

# Starts vh in $from with $line, as typed at a prompt. $pwsh runs vh.ps1 with PowerShell 7 and not vh.bat. $typed is
# whole command lines, typed in $from in a Windows PowerShell that blocks scripts, as Windows does by default (the policy
# is that process's own: nothing on the PC changes).
function Start-Vh([string]$pc, [string]$from, [string]$line, [switch]$pwsh, [string[]]$typed, [string]$temp) {
    $p = New-Object Diagnostics.ProcessStartInfo
    $p.FileName = "$env:SystemRoot\System32\cmd.exe"
    $run = if ($pwsh) { "`"$((Get-Process -Id $PID).Path)`" -NoProfile -File `"$from\vh.ps1`"" } else { "`"$from\vh.bat`"" }
    $p.Arguments = "/d /s /c `"$run $line`""
    $p.WorkingDirectory = $pc
    if ($typed) {
        $all = "if ((Get-ExecutionPolicy) -ne 'Restricted') { 'the policy is not Restricted'; exit 9 }`n" + (($typed | ForEach-Object { "$_`nif (-not `$? -or `$LASTEXITCODE) { exit 1 }" }) -join "`n")
        $p.FileName = $ps5
        $p.Arguments = "-NoProfile -ExecutionPolicy Restricted -EncodedCommand $([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($all)))"
        $p.WorkingDirectory = $from
    }
    $p.UseShellExecute = $false; $p.RedirectStandardOutput = $true; $p.RedirectStandardError = $true
    [void]$p.Environment.Remove('PSModulePath')  # this PowerShell's own
    $p.Environment['PATH'] = $path
    $p.Environment['LOCALAPPDATA'] = "$pc\Local"; $p.Environment['APPDATA'] = "$pc\Roaming"; $p.Environment['USERPROFILE'] = "$pc\User"
    if ($temp) { $p.Environment['TEMP'] = $temp; $p.Environment['TMP'] = $temp }
    foreach ($v in 'DARNER_HOME', 'LARP_MODS_DIR', 'VICTORY_HOME') { $p.Environment[$v] = "$pc\none" }
    $run = [Diagnostics.Process]::Start($p)
    [pscustomobject]@{ run = $run; o = $run.StandardOutput.ReadToEndAsync(); e = $run.StandardError.ReadToEndAsync() }
}
function Wait-Vh($vh) {
    if (-not $vh.run.WaitForExit(120000)) { $vh.run.Kill($true); return [pscustomobject]@{ code = -1; out = 'still running after 2 minutes' } }
    [pscustomobject]@{ code = $vh.run.ExitCode; out = $vh.o.Result + $vh.e.Result }
}
$errors = [Collections.Generic.List[object]]::new()  # name, the text that says what to do, the started run
function Expect([string]$name, [string]$text, $vh) { $errors.Add(@($name, $text, $vh)) }

New-Item -ItemType Directory -Force $t | Out-Null
try {
    # As release.ps1 stages it, then what a release needs of it
    $out = & cmake --install $Build --config Release --prefix $stage 2>&1 | Out-String
    if ($LASTEXITCODE) { throw "cmake --install $Build failed ($LASTEXITCODE). Build it first: cmake --build $Build --config Release`n$out" }
    $lacks = 'vh.bat', 'vh.ps1', 'install.ps1', 'install.bat', 'templates\lua\mod\main.lua', 'lua.exe' | Where-Object { -not (Test-Path -LiteralPath "$stage\$_") }
    Check 'the release has vh.bat, install.ps1, the Lua template and lua.exe' (-not $lacks) "it lacks $($lacks -join ', ')"
    Check 'lua.exe is not in bin\, which the installer copies into mods folders' (-not (Test-Path -LiteralPath "$stage\bin\lua.exe"))
    $dead = @([regex]::Matches((Get-Content -LiteralPath "$stage\docs\vh.md" -Raw), '\]\(([^)#:]+)[^):]*\)') | ForEach-Object { $_.Groups[1].Value } | Where-Object { -not (Test-Path -LiteralPath "$stage\docs\$_") })
    Check "docs\vh.md's links work in the release" (-not $dead) "dead: $($dead -join ', ')"
    $notice = Get-Content -LiteralPath "$stage\NOTICE.md" -Raw
    Check "NOTICE.md in the release has Lua's licence and names lua.exe" ($notice -match 'Lua\.org, PUC-Rio' -and $notice -match 'lua\.exe')
    $yml = Get-Content -LiteralPath "$root\.github\workflows\release.yml" -Raw
    Check 'release.yml signs lua.exe, checks its signature twice and attests it' ([regex]::Matches($yml, 'lua\.exe').Count -ge 5 -and $yml -match 'stage/lua\.exe') "$([regex]::Matches($yml, 'lua\.exe').Count) mentions"

    $one = New-Pc 'one' 'Local\larp\mods'
    $seven = New-Pc 'seven' 'Local\darner\mods'
    $none = New-Pc 'none'
    $plain = New-Pc 'plain' @() 'Local\larp\mods'
    $typed = New-Pc 'typed' 'Local\larp\mods'
    $brackets = New-Pc 'in [1]' 'Local\larp\mods'
    $two = New-Pc 'two' 'Local\larp\mods', 'Local\darner\mods'
    # The release with a part missing
    foreach ($gone in 'lua.exe', 'templates') {
        $part = Join-Path $t "no $gone"
        New-Item -ItemType Directory $part | Out-Null
        foreach ($f in 'vh.bat', 'vh.ps1', 'install.ps1', 'lua.exe', 'templates') { if ($f -ne $gone) { Copy-Item -LiteralPath "$stage\$f" $part -Recurse } }
    }

    # vh.ps1 with no release around it, as the test-mod action runs it
    New-Item -ItemType Directory "$t\alone" | Out-Null
    foreach ($f in 'vh.bat', 'vh.ps1') { Copy-Item -LiteralPath "$stage\$f" "$t\alone" }

    # The commands of docs/vh.md's first mod, word for word. Every deploy searches only $typed\Games, and nothing runs
    # when the steps aren't the three known ones, so a change in the docs can't reach a real mods folder.
    $steps = @((Get-Content -LiteralPath "$root\docs\vh.md" -Raw) -split '(?m)^## ' | Where-Object { $_ -match '^Your first Lua mod' } |
        ForEach-Object { [regex]::Matches($_, '(?m)^ {7}(\.\\vh.*?)\r?$') } | ForEach-Object { $_.Groups[1].Value })
    $known = $steps.Count -eq 3 -and $steps[0] -match ' new ' -and $steps[1] -match ' test ' -and $steps[2] -match ' deploy '
    Check 'docs/vh.md has the three commands of a first mod' $known ($steps -join "`n")
    $steps = @($steps | ForEach-Object { if ($_ -match ' deploy( |$)') { "$_ -SearchRoot `"$typed\Games`"" } else { $_ } })
    $first = if ($known) { Start-Vh $typed $stage -typed $steps }

    $new = @(Start-Vh $one $stage 'new lua "My First Mod" -Dir "my mods\"'), @(Start-Vh $seven $stage 'new lua "My First Mod"' -pwsh), @(Start-Vh $brackets $stage 'new lua "My First Mod"')
    Expect 'no template' 'Unzip the whole ViceHook release again' (Start-Vh $none "$t\no templates" 'new lua Thing')
    Expect 'a bad name' 'needs a letter from a to z or a digit' (Start-Vh $none $stage 'new lua "!!!"')
    Expect 'no name' 'Try: .\vh.bat new lua "My Mod"' (Start-Vh $none $stage 'new lua')
    Expect 'an unknown kind' 'lua, cpp, rust, js or cs' (Start-Vh $none $stage 'new python Thing')
    Expect 'a name without quotes' 'Put quotes around a name' (Start-Vh $none $stage 'new lua My First Mod')
    Expect 'an unknown command' 'run .\vh.bat help' (Start-Vh $none $stage 'depoly')
    Expect 'an unknown option' 'run .\vh.bat help' (Start-Vh $none $stage "deploy -Folder x -SearchRoot `"$none\Games`"")
    Expect 'an option with no value' '-Mods needs a value' (Start-Vh $none $stage "deploy -SearchRoot `"$none\Games`" -Mods")
    Expect 'a \ before the closing quote' 'drop the last \' (Start-Vh $none $stage "deploy `"my mod\`" -Mods `"$none\Games`" -SearchRoot `"$none\Games`"")
    Expect 'a \ before the closing quote of an option' 'drop the last \' (Start-Vh $none $stage "deploy mine -SearchRoot `"$none\Games\`" -Mods `"$none\Games`"")
    Expect 'a mod folder that is not there' 'make a mod first' (Start-Vh $none $stage "deploy nothing -SearchRoot `"$none\Games`"")
    $new = $new | ForEach-Object { Wait-Vh $_ }
    $mod = "$one\my mods\my-first-mod"; $mod7 = "$seven\my-first-mod"
    Check 'vh new makes the mod (Windows PowerShell, PowerShell 7)' (-not ($new | Where-Object code) -and (Test-Path -LiteralPath "$mod\mod\main.lua") -and (Test-Path -LiteralPath "$mod7\mod\main.lua")) $new.out
    Check 'vh new makes the mod in a current folder with [ ] in its name' (Test-Path -LiteralPath "$brackets\my-first-mod\mod\main.lua") $new[2].out

    # The same mod with a test that fails
    Copy-Item -LiteralPath $mod "$none\failing" -Recurse
    Add-Content -LiteralPath "$none\failing\tests\test_main.lua" "`ntest('one that fails', function() eq(1, 2) end)"
    # A TEMP with letters no single code page has (Polish and Russian)
    $temp = "$t\temp $([char]0x141) $([char]0x416)"
    New-Item -ItemType Directory $temp | Out-Null
    $test = @(Start-Vh $one $stage "test `"$mod`"" -temp $temp), @(Start-Vh $seven $stage 'test my-first-mod' -pwsh), @(Start-Vh $brackets $stage 'test my-first-mod')
    Expect 'a failing mod test' 'Read the FAIL lines above' (Start-Vh $none $stage 'test failing')
    Expect 'a missing lua.exe' 'Unzip the whole ViceHook release again' (Start-Vh $none "$t\no lua.exe" "test `"$mod`"")
    Expect 'no Lua and no release around vh' 'the lua input of the test-mod action' (Start-Vh $none "$t\alone" "test `"$mod`"")
    Expect 'a -Lua that is not there' 'leave -Lua out' (Start-Vh $none $stage "test `"$mod`" -Lua C:\nothing\lua.exe")
    Expect 'a mod that is there already' 'Give the mod another name' (Start-Vh $one $stage 'new lua "My First Mod" -Dir "my mods"')
    $test = $test | ForEach-Object { Wait-Vh $_ }
    Check 'vh test runs its tests with no Lua on PATH (all three)' (-not ($test | Where-Object code) -and @($test | Where-Object { $_.out -match 'tests passed \(lua\)' }).Count -eq 3) $test.out

    # A copy each: vh deploy writes dist\ in the mod's folder. clean stays as it is, so it can be copied while the deploys run
    $clean = "$t\clean mod"
    foreach ($to in $clean, "$none\mine", "$plain\mine", "$two\mine") { Copy-Item -LiteralPath $mod $to -Recurse }
    $deploy = @(Start-Vh $one $stage "deploy `"$mod`" -SearchRoot `"$one\Games`""), @(Start-Vh $seven $stage "deploy my-first-mod -SearchRoot `"$seven\Games`"" -pwsh), @(Start-Vh $brackets $stage "deploy my-first-mod -Mods Local\larp\mods -SearchRoot Games")
    Expect 'no mods folder found' 'Run the game once under your layer' (Start-Vh $none $stage "deploy mine -SearchRoot `"$none\Games`"")
    Expect 'a mods folder without ViceHook' 'Run install.bat first' (Start-Vh $plain $stage "deploy mine -SearchRoot `"$plain\Games`"")
    Expect 'more than one mods folder' '-Mods "' (Start-Vh $two $stage "deploy mine -SearchRoot `"$two\Games`"")
    Expect 'a -Mods without ViceHook' 'no ViceHook.dll. If it' (Start-Vh $plain $stage "deploy mine -Mods `"$plain\Games`" -SearchRoot `"$plain\Games`"")
    foreach ($v in '1/2', '..\..\out') {
        $bad = Join-Path $none "version $($errors.Count)"
        Copy-Item -LiteralPath $clean $bad -Recurse
        $ini = Get-Content -LiteralPath "$bad\mod\manifest.ini" -Raw
        Set-Content -LiteralPath "$bad\mod\manifest.ini" ($ini -replace '(?m)^version\s*=[^\r\n]*', "version = $v") -NoNewline
        Expect "the version $v" "The mod's version is $v, and it goes in the zip's file name" (Start-Vh $none $stage "package `"$bad`"")
    }
    $deploy = $deploy | ForEach-Object { Wait-Vh $_ }
    # The package it made, with another CRC-32 for main.lua in the zip's list
    $b = [IO.File]::ReadAllBytes((Get-ChildItem -LiteralPath "$mod\dist" -Filter *.zip)[0].FullName)
    $s = [Text.Encoding]::Latin1.GetString($b)
    $at = $s.LastIndexOf('scripts/my-first-mod/main.lua') - 46
    if ($at -lt 0 -or $s.Substring($at, 4) -ne "PK$([char]1)$([char]2)") { throw 'main.lua is not where a zip lists it' }
    $b[$at + 16] = $b[$at + 16] -bxor 1
    [IO.File]::WriteAllBytes("$two\damaged.zip", $b)
    Expect 'a damaged zip' 'is damaged, so nothing was deployed' (Start-Vh $two $stage "deploy damaged.zip -Mods Local\larp\mods -SearchRoot Games")
    Check 'vh deploy finds the mods folder by itself and names it (both)' (-not ($deploy | Where-Object code) -and (Test-Path -LiteralPath "$one\Local\larp\mods\scripts\my-first-mod\main.lua") -and
        (Test-Path -LiteralPath "$seven\Local\darner\mods\scripts\my-first-mod\main.lua") -and $deploy[0].out.Contains("$one\Local\larp\mods")) $deploy.out
    Check 'vh deploy takes folders relative to a current folder with [ ] in its name' (Test-Path -LiteralPath "$brackets\Local\larp\mods\scripts\my-first-mod\main.lua") $deploy[2].out
    $first = if ($known) { Wait-Vh $first } else { [pscustomobject]@{ code = 1; out = 'not run: the steps are not the three known ones' } }
    Check "docs/vh.md's commands work in a Windows PowerShell that blocks scripts" ($first.code -eq 0 -and (Test-Path -LiteralPath "$typed\Local\larp\mods\scripts\my-first-mod\main.lua")) "exit $($first.code)`n$($first.out)"

    foreach ($x in $errors) {
        $r = Wait-Vh $x[2]
        Check "error: $($x[0])" ($r.code -eq 1 -and $r.out.Contains($x[1]) -and $r.out -notmatch 'At line|\.ps1:\d|CategoryInfo|FullyQualifiedErrorId|Exception') "exit $($r.code), want 1 and: $($x[1])`n$($r.out)"
    }
    Check 'the failed deploys wrote nothing in a mods folder' (-not (Get-ChildItem -LiteralPath $none, $plain, $two -Recurse -Directory -Filter scripts | Where-Object { $_.FullName -match '\\mods\\' }))
} finally {
    Remove-Item -LiteralPath $t -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "FAIL: $failed failed"; exit 1 }
Write-Host 'PASS'
exit 0  # GitHub's shell ends with the last vh's exit code otherwise
