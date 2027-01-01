# The installer against made-up folder trees, never your own mods folders. installer/install.ps1 runs as a child
# Windows PowerShell 5.1, as install.bat starts it, and each check reads its exit code and a line it printed. The
# stand-ins for other projects' ViceHook.dll come from tests/fakehook.c, built in Release:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tests\installtest.ps1 build\Release
# Release zips stay out of git, so an older official build is a stand-in too, in a copy of install.ps1's table.
# It runs its parts at the same time, each in a process and a folder of its own; -Part runs one: -Part kerosene
param([Parameter(Mandatory)][string]$Build, [string]$Part)
$ErrorActionPreference = 'Stop'
$Build = (Resolve-Path -LiteralPath $Build).Path
$repo = Split-Path $PSScriptRoot
$t = Join-Path ([IO.Path]::GetTempPath()) "vh-installtest-$PID"  # a folder per run: two runs at once don't meet
if (Test-Path -LiteralPath $t) { Remove-Item -LiteralPath $t -Recurse -Force }
$bin = "$t\bin"
New-Item -ItemType Directory -Path $bin | Out-Null
Copy-Item -LiteralPath "$Build\ViceHook.dll", "$Build\ViceMenu.asi" -Destination $bin
$fork, $lean, $newer, $other, $vise = 'fork', 'lean', 'newer', 'other', 'vise' | ForEach-Object { "$Build\fakehook_$_.dll" }
$dummy = "$t\dummy.txt"
[IO.File]::WriteAllText($dummy, 'not a DLL')
$empty = "$t\empty.dll"
[IO.File]::WriteAllBytes($empty, [byte[]]@())
$loader = "$t\loader.dll"  # stands for an older ViceHook loader (xinput1_4.dll, Kerosene's), found by the name of its log
[IO.File]::WriteAllBytes($loader, [Text.Encoding]::Unicode.GetBytes('loaded into ViceHookLoader.log'))
$ours = "$t\loader\xinput1_4.dll"  # and for this release's, in the loader folder -LoaderFrom names
New-Item -ItemType Directory -Path (Split-Path $ours) | Out-Null
[IO.File]::WriteAllBytes($ours, [Text.Encoding]::Unicode.GetBytes('this one, ViceHookLoader.log'))
$fails = 0
$trees = 0

# Not Get-FileHash, which Windows PowerShell can't find under PowerShell 7's module path
function Get-Hash([string]$path) {
    [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($path)))
}
function Put([string]$from, [string]$to) {
    New-Item -ItemType Directory -Force -Path (Split-Path $to) | Out-Null
    Copy-Item -LiteralPath $from -Destination $to -Force
}
# A new tree with a VIctory mods folder; $put: path in the tree -> the file to copy there
function New-Tree([hashtable]$put = @{}) {
    $script:trees++
    $r = "$t\$script:trees"
    New-Item -ItemType Directory -Force -Path "$r\LocalAppData\victory\mods" | Out-Null
    foreach ($k in $put.Keys) { Put $put[$k] "$r\$k" }
    $r
}
# Everything install.ps1 looks at is inside the tree. A folder that doesn't exist stands for none, not '': Windows
# PowerShell drops an empty argument to a program it starts, so the next option would take its place.
function Invoke-Install([string]$r, [string[]]$more = @(), [string]$ps1 = "$repo\installer\install.ps1", [string]$larpModsDir, [string]$victoryHome, [string]$darnerHome) {
    if (-not $larpModsDir) { $larpModsDir = "$r\none" }
    if (-not $victoryHome) { $victoryHome = "$r\none" }
    if (-not $darnerHome) { $darnerHome = "$r\none" }
    # Kerosene, the default menu, from no release unless a run gives one: never from GitHub, so ViceMenu as its fallback
    if ($more -notcontains '-Menu' -and $more -notcontains '-KeroseneUrl') { $more += '-KeroseneUrl', ([Uri]"$t\no-kerosene.json").AbsoluteUri }
    # -Loader and -RemoveLoader refuse the options that find folders, so those runs give only -LocalAppData
    if ($more -contains '-Loader' -or $more -contains '-RemoveLoader') {
        $script:out = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $ps1 -LocalAppData "$r\LocalAppData" @more)
        $script:code = $LASTEXITCODE
        return
    }
    $script:out = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $ps1 -From $bin `
        -SearchRoot "$r\Games" -LocalAppData "$r\LocalAppData" -AppData "$r\AppData" -DarnerHome $darnerHome `
        -LarpModsDir $larpModsDir -VictoryHome $victoryHome @more)
    $script:code = $LASTEXITCODE
}
# The last run exited with $code and printed a line matching $pattern, and $also holds
function Assert-Run([string]$what, [int]$code, [string]$pattern, [bool]$also = $true) {
    $ok = $script:code -eq $code -and @($script:out -match $pattern).Count -and $also
    Write-Host "$(if ($ok) { 'pass' } else { 'FAIL' }) $what"
    if ($ok) { return }
    $script:fails++
    Write-Host "  exit $($script:code), wanted $code and a line matching: $pattern"
    $script:out | ForEach-Object { Write-Host "    $_" }
}

$mods = 'LocalAppData\victory\mods'
$vh = "$mods\ViceHook.dll"
$vm = "$mods\ViceMenu.asi"
$bak = 'LocalAppData\victory\ViceHook-backup'
$mine = Get-Hash "$bin\ViceHook.dll"

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
function New-Zip([string]$path, [hashtable]$entries) {  # entry name -> text; names with / as the zip spec has them
    $z = [IO.Compression.ZipFile]::Open($path, 'Create')
    try {
        foreach ($k in $entries.Keys) {
            $w = New-Object IO.StreamWriter($z.CreateEntry($k).Open())
            try { $w.Write($entries[$k]) } finally { $w.Dispose() }
        }
    } finally { $z.Dispose() }
    $path
}
function Set-BadCrc([string]$path) {  # the zip's CRC-32 of its first file, changed: as if a byte of the file had been
    $b = [IO.File]::ReadAllBytes($path)
    $at = [Text.Encoding]::GetEncoding(28591).GetString($b).IndexOf("PK$([char]1)$([char]2)", [StringComparison]::Ordinal)
    $b[$at + 16] = $b[$at + 16] -bxor 255
    [IO.File]::WriteAllBytes($path, $b)
    $path
}
# vicerpf and the game, for the mod packages: stand-ins. This vicerpf always has an empty line and a warning on its error
# output, as the real one does when two mods change the same file
$fake = "$t\vicerpf\vicerpf.cmd"
New-Item -ItemType Directory -Force -Path (Split-Path $fake) | Out-Null
[IO.File]::WriteAllText($fake, "@echo off`r`necho %* >> `"%~dp0calls.txt`"`r`necho vicerpf stand-in: %1 %2`r`n(echo.) 1>&2`r`necho warning: %2 by the stand-in 1>&2`r`nexit /b %FAKE_VICERPF_EXIT%`r`n")
[IO.File]::WriteAllText("$t\vicerpf\vicerpf_mods.dll", 'the loader stand-in')
$game = "$t\game"
New-Item -ItemType Directory -Force -Path $game | Out-Null
[IO.File]::WriteAllText("$game\game_scarlett_master.exe", 'the game stand-in')
$pkg = @('-Vicerpf', $fake, '-GameDir', $game, '-NoPrompt', '-GameProcess', 'no-such-game')
$env:FAKE_VICERPF_EXIT = '0'
$one = New-Zip "$t\one.zip" @{ 'scripts/one/main.lua' = 'vh.log("one")' }
$two = New-Zip "$t\two.zip" @{ 'scripts/two/main.lua' = 'vh.log("two")' }

# B74: zips dropped on install.bat. The real install.bat, started the way Explorer starts it (cmd /c, a path quoted only
# when it has a space), with an install.ps1 beside it that hands everything to the real one inside the tree.
$run = '-NoPrompt', '-GameProcess', 'no-such-game'
$dropDir = "$t\drop here"
New-Item -ItemType Directory -Force -Path $dropDir | Out-Null
Copy-Item -LiteralPath "$repo\installer\install.bat" -Destination $dropDir
function Invoke-Drop([string]$r, [string[]]$paths, [string]$bat = "$dropDir\install.bat", [string]$cwd = $repo) {
    $q = { "'" + $args[0].Replace("'", "''") + "'" }
    [IO.File]::WriteAllText("$dropDir\install.ps1", "& $(& $q "$repo\installer\install.ps1") -From $(& $q $bin) -SearchRoot $(& $q "$r\Games") -LocalAppData $(& $q "$r\LocalAppData") " +
        "-AppData $(& $q "$r\AppData") -DarnerHome $(& $q "$r\none") -LarpModsDir $(& $q "$r\none") -VictoryHome $(& $q "$r\none") $run @args`r`nexit `$LASTEXITCODE`r`n", (New-Object Text.UTF8Encoding $true))
    if ((Split-Path $bat) -ne $dropDir) { Copy-Item -LiteralPath "$dropDir\install.ps1" -Destination (Split-Path $bat) }
    $line = @($paths | ForEach-Object { if ($_ -match '^[^"].* ') { "`"$_`"" } else { $_ } }) -join ' '
    $i = New-Object Diagnostics.ProcessStartInfo 'cmd.exe', "/c `"`"$bat`" $line`""
    $i.UseShellExecute = $false; $i.CreateNoWindow = $true; $i.WorkingDirectory = $cwd
    $i.RedirectStandardInput = $true; $i.RedirectStandardOutput = $true; $i.RedirectStandardError = $true
    $p = [Diagnostics.Process]::Start($i)
    $p.StandardInput.Close()  # pause returns at once
    $err = $p.StandardError.ReadToEndAsync()
    $text = $p.StandardOutput.ReadToEnd()
    $p.WaitForExit()
    $script:out = @(($text + $err.Result) -split "`r?`n")
    $script:code = $p.ExitCode
}
$none = { -not (Test-Path "$r\$mods\scripts") }  # nothing went in

# With no -Part: all of them at once, their lines printed part by part
$parts = @([regex]::Matches([IO.File]::ReadAllText($PSCommandPath), '(?m)^if \(\$Part -eq ''(\w+)''\)') | ForEach-Object { $_.Groups[1].Value })
if (-not $parts) { throw 'no parts found in this file, so nothing was tested' }
if ($Part -and $parts -notcontains $Part) { throw "no part named $Part. There are: $($parts -join ', ')" }
if (-not $Part) {
    $jobs = foreach ($name in $parts) {
        $i = New-Object Diagnostics.ProcessStartInfo 'powershell.exe', "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" `"$Build`" -Part $name"
        $i.UseShellExecute = $false; $i.CreateNoWindow = $true; $i.RedirectStandardOutput = $true; $i.RedirectStandardError = $true
        $p = [Diagnostics.Process]::Start($i)
        @{ name = $name; process = $p; out = $p.StandardOutput.ReadToEndAsync(); err = $p.StandardError.ReadToEndAsync() }
    }
    $bad = @(foreach ($j in $jobs) {
        $j.process.WaitForExit()
        Write-Host "== $($j.name), $([int]($j.process.ExitTime - $j.process.StartTime).TotalSeconds) s"
        Write-Host ($j.out.Result + $j.err.Result).TrimEnd()
        if ($j.process.ExitCode -or $j.out.Result -notmatch '(?m)^PASS\r?$') { $j.name }
    })
    Remove-Item -LiteralPath $t -Recurse -Force
    if ($bad) { Write-Host "FAIL: $($bad -join ', ')"; exit 1 }
    Write-Host "PASS: $($jobs.Count) parts"
    exit 0
}

if ($Part -eq 'layers') {
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi"; "$mods\ViceHook - Copy.dll" = $newer }
Invoke-Install $r
Assert-Run 'this version: already this version' 0 '^  ViceHook\.dll +already this version$'
Assert-Run 'this version: nothing changed' 0 '^Nothing changed: every folder already has this version\.$'
Assert-Run 'a second ViceHook in the folder is named' 0 '^  ViceHook - Copy\.dll +a second ViceHook'

# An older official build, known by its hash: tools/add-official.ps1, as a release adds its own two files, calls the
# lean fork and the dummy the files of 0.3.3 (a version never released) in a copy of install.ps1. Run twice: the
# second changes nothing.
$ps1 = "$t\install.ps1"
Copy-Item -LiteralPath "$repo\installer\install.ps1" -Destination $ps1
$leanHash, $dummyHash = (Get-Hash $lean).Replace('-', ''), (Get-Hash $dummy).Replace('-', '')
foreach ($i in 1, 2) {
    $out = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\tools\add-official.ps1" $ps1 0.3.3 $leanHash $dummyHash)
    $code = $LASTEXITCODE
}
Assert-Run 'add-official: a second run changes nothing' 0 'already knows 0\.3\.3$' `
    (@(Select-String -LiteralPath $ps1 -SimpleMatch "= 'ViceHook.dll 0.3.3'").Count -eq 1)
$r = New-Tree @{ $vh = $lean; $vm = $dummy }
Invoke-Install $r @() $ps1
Assert-Run 'official: replaced, no backup' 0 '^  ViceHook\.dll +replaced \(was 0\.3\.3\)$' ((Get-Hash "$r\$vh") -eq $mine -and -not (Test-Path "$r\$bak"))
Assert-Run 'official: its ViceMenu.asi too' 0 '^  ViceMenu\.asi +replaced \(was 0\.3\.3\)$' ((Get-Hash "$r\$vm") -eq (Get-Hash "$bin\ViceMenu.asi"))

$r = New-Tree @{ $vh = $empty }
Invoke-Install $r
Assert-Run 'damaged: replaced, with a backup' 0 '^  ViceHook\.dll +replaced: it was damaged \(empty, or not a DLL\); backup: ' `
    ((Get-Hash "$r\$vh") -eq $mine -and (Get-Item "$r\$bak\ViceHook.dll").Length -eq 0)

$r = New-Tree @{ $vh = $other }
Invoke-Install $r '-DryRun'
Assert-Run 'not ViceHook, dry run: kept as it is, exit 1' 1 '^  Kept as it is: the ViceHook\.dll here is not ViceHook'
Invoke-Install $r
Assert-Run 'not ViceHook: kept as it is, ViceMenu.asi not added' 1 '^  Kept as it is: the ViceHook\.dll here is not ViceHook' `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $other) -and -not (Test-Path "$r\$vm"))
Assert-Run 'not ViceHook: two files not installed, and not "Nothing changed"' 1 '^2 file\(s\) not installed: see above\.$' `
    (-not ($out -match '^Nothing changed'))
Invoke-Install $r '-Replace'
Assert-Run 'not ViceHook, -Replace: replaced, with a backup' 0 "^  ViceHook\.dll +replaced: it was not ViceHook but another mod's file of the same name; backup: " `
    ((Get-Hash "$r\$vh") -eq $mine -and (Get-Hash "$r\$bak\ViceHook.dll") -eq (Get-Hash $other))

$r = New-Tree @{ $vh = $newer; $vm = $dummy }
Invoke-Install $r
Assert-Run 'newer: kept, with its ViceMenu.asi' 0 '^  ViceHook 127\.0\.0 is already there, newer than this \d+\.\d+\.\d+: kept \(install\.bat -Replace replaces it\)$' `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $newer) -and (Get-Hash "$r\$vm") -eq (Get-Hash $dummy))
Assert-Run 'newer: nothing changed' 0 '^Nothing changed: every folder already has this version or a newer one\.$'

$r = New-Tree @{ $vh = $fork; $vm = $dummy; "$mods\Kerosene.asi" = $dummy }
Invoke-Install $r '-DryRun'
Assert-Run 'fork, dry run: would be replaced, nothing changed' 0 "^  ViceHook\.dll +would be replaced: it was a build of ACDevkit's fork \(ViceHook 0\.3\.4\), probably Kerosene's; backup: " `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $fork) -and -not (Test-Path "$r\$bak"))
$path = $env:PSModulePath
$env:PSModulePath = "C:\Program Files\PowerShell\7\Modules;$path"  # as when install.bat is started from a pwsh 7 prompt
try { Invoke-Install $r } finally { $env:PSModulePath = $path }
Assert-Run "fork, under PowerShell 7's module path: replaced, with a backup" 0 "^  ViceHook\.dll +replaced: it was a build of ACDevkit's fork \(ViceHook 0\.3\.4\), probably Kerosene's; backup: $([regex]::Escape("$r\$bak\ViceHook.dll"))$" `
    ((Get-Hash "$r\$vh") -eq $mine -and (Get-Hash "$r\$bak\ViceHook.dll") -eq (Get-Hash $fork))
Assert-Run 'fork: its mod may put it back' 0 "^ +If Kerosene's installer or updater puts its own copy back, ViceMenu says so in game: run install\.bat again\.$"
Assert-Run 'fork: the unknown ViceMenu.asi beside it is backed up too' 0 '^  ViceMenu\.asi +replaced: it was not an official build; backup: ' `
    ((Get-Hash "$r\$bak\ViceMenu.asi") -eq (Get-Hash $dummy))
Put $fork "$r\$vh"
Invoke-Install $r
Assert-Run 'the same fork again: no second backup' 0 "backup: $([regex]::Escape("$r\$bak\ViceHook.dll"))$" (@(Get-ChildItem "$r\$bak").Count -eq 2)
Put $lean "$r\$vh"
Invoke-Install $r
Assert-Run "the fork's 0.3.2: a backup with the time in its name" 0 "fork \(ViceHook 0\.3\.2\), probably Kerosene's; backup: .*\\ViceHook-\d{8}-\d{6}\.dll$" `
    (@(Get-ChildItem "$r\$bak").Count -eq 3)

# Mods folders with the same parent share a backup folder: no backup writes over another
$r = New-Tree @{ $vh = $fork; 'LocalAppData\victory\more\ViceHook.dll' = $lean; "$bak\ViceHook.dll" = $dummy }
Invoke-Install $r @('-ModsFolder', "$r\LocalAppData\victory\more")
$copies = @(Get-ChildItem "$r\$bak" | ForEach-Object { Get-Hash $_.FullName } | Sort-Object) -join ','
Assert-Run 'two mods folders, one backup folder: every backup kept' 0 "fork \(ViceHook 0\.3\.2\), left by a mod you removed\?; backup: " `
    ($copies -eq ((@($dummy, $fork, $lean | ForEach-Object { Get-Hash $_ }) | Sort-Object) -join ','))

# -ListFolders (vh deploy asks it): the mods folders an install would go into, and nothing written
$r = New-Tree
Invoke-Install $r @('-ListFolders')
Assert-Run '-ListFolders: names the mods folder, nothing written' 0 ('^' + [regex]::Escape("$r\$mods") + '$') (-not (Test-Path "$r\$vh"))

$r = New-Tree @{ $vh = $fork; $bak = $dummy }  # a file where the backup folder goes
$why = "^  ViceHook\.dll +NOT replaced: it could not be backed up to $([regex]::Escape("$r\$bak"))$"
Invoke-Install $r '-DryRun'
Assert-Run "no backup possible, dry run: not replaced, exit 1" 1 $why
Invoke-Install $r
Assert-Run 'no backup possible: not replaced, nor ViceMenu.asi added' 1 $why ((Get-Hash "$r\$vh") -eq (Get-Hash $fork) -and -not (Test-Path "$r\$vm"))

Copy-Item -LiteralPath "$bin\ViceHook.dll" -Destination "$t\rebuild.dll"
[IO.File]::AppendAllText("$t\rebuild.dll", ' ')  # the same version, another hash
$r = New-Tree @{ $vh = "$t\rebuild.dll" }
Invoke-Install $r
Assert-Run 'a rebuild: replaced' 0 '^  ViceHook\.dll +replaced: it was a rebuild of ViceHook \d+\.\d+\.\d+, left by a mod you removed\?; backup: '

$b = [IO.File]::ReadAllBytes($newer)
$i = [BitConverter]::ToString($b).IndexOf('B8-00-00-7F-00-C3', [StringComparison]::Ordinal)  # mov eax, 0x7F0000; ret
if ($i -lt 0) { throw "$newer has no mov eax, 0x7F0000; ret: build it in Release" }
$b[$i / 3 + 1] = 7; $b[$i / 3 + 2] = 3; $b[$i / 3 + 3] = 0  # 0.3.7: no release, neither official nor the fork's
[IO.File]::WriteAllBytes("$t\unofficial.dll", $b)
$r = New-Tree @{ $vh = "$t\unofficial.dll"; "$mods\Other.asi" = $dummy }
Invoke-Install $r
Assert-Run 'an unofficial 0.3.7: replaced, the plugin beside it named' 0 '^  ViceHook\.dll +replaced: it was an unofficial ViceHook 0\.3\.7, probably from the mod with Other\.asi; backup: '
$b[$i / 3 + 1] = 5  # 0.3.5: Kerosene 0.12's build of ACDevkit's fork
[IO.File]::WriteAllBytes("$t\fork035.dll", $b)
$r = New-Tree @{ $vh = "$t\fork035.dll" }
Invoke-Install $r
Assert-Run "the fork's 0.3.5: named as the fork" 0 "^  ViceHook\.dll +replaced: it was a build of ACDevkit's fork \(ViceHook 0\.3\.5\)"

# VISE's own ViceHook.dll is left as it is (surpass.md: "When VISE is already installed"), unless -Replace
$r = New-Tree @{ $vh = $vise }  # 0.6.0, a version ViceHook was released as: VISE's exports come first
Invoke-Install $r
Assert-Run "VISE's ViceHook.dll: kept as it is" 1 "^  Kept as it is: the ViceHook\.dll here is VISE's own" ((Get-Hash "$r\$vh") -eq (Get-Hash $vise))
Invoke-Install $r @('-Replace')
Assert-Run "VISE's ViceHook.dll: -Replace replaces it" 0 "^  ViceHook\.dll +replaced: it was VISE's own ViceHook, left by a mod you removed\?; backup: "

$r = New-Tree @{ $vh = $lean; "$mods\ZombieMode.asi" = $dummy }
Invoke-Install $r
Assert-Run 'ZombieMode.asi: kept as it is' 1 '^  Kept as it is: ZombieMode\.asi \(Leonida Undead\) needs its own ViceHook\.dll' `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $lean) -and -not (Test-Path "$r\$vm"))
$undead = "$t\undead.asi"  # stands for a Leonida Undead that runs on this ViceHook, found by a call it looks up
[IO.File]::WriteAllBytes($undead, [byte[]](0, 200) + [Text.Encoding]::ASCII.GetBytes('getTextWidthFont') + [byte[]](0, 255))
$r = New-Tree @{ $vh = $lean; "$mods\ZombieMode.asi" = $undead }
Invoke-Install $r
Assert-Run 'ZombieMode.asi that knows getTextWidthFont: updated' 0 "^  ViceHook\.dll +replaced: .*, probably Leonida Undead's; backup: " `
    ((Get-Hash "$r\$vh") -eq (Get-Hash "$bin\ViceHook.dll") -and (Test-Path "$r\$vm") -and
     (Get-Hash "$r\$mods\ZombieMode.asi") -eq (Get-Hash $undead))

$r = New-Tree @{ "$vh.disabled" = $fork }
New-Item -ItemType Directory -Path "$r\LocalAppData\larp" | Out-Null
Invoke-Install $r
Assert-Run "turned off in VODKA's launcher: not added" 1 "^  ViceHook\.dll +is turned off here \(in VODKA's launcher\), not installed$" `
    (-not (Test-Path "$r\$vh") -and -not (Test-Path "$r\$vm"))
Assert-Run 'turned off: ViceMenu.asi waits for it' 1 '^  ViceMenu\.asi +NOT copied: it needs the new ViceHook\.dll, which was not copied$'
Assert-Run 'larp but no larp.exe: where else to look' 1 '^No larp\.exe found\. larp loads the mods folders beside its program first'
$r = New-Tree @{ "$vm.off" = $dummy }
Invoke-Install $r
Assert-Run "turned off as .off: not added" 1 "^  ViceMenu\.asi +is turned off here \(in VODKA's launcher\), not installed$" `
    ((Get-Hash "$r\$vh") -eq $mine -and -not (Test-Path "$r\$vm"))

$r = New-Tree @{ $vh = $fork }
$lock = [IO.File]::Open("$r\$vh", 'Open', 'Read', 'Read')  # as the game holds a DLL it runs: readable, not writable
try {
    Invoke-Install $r '-DryRun'
    Assert-Run 'in use, dry run: not copied, exit 1' 1 '^  ViceHook\.dll +NOT copied \(in use\? close the game and run this again\)$'
    Assert-Run 'in use, dry run: ViceMenu.asi waits for it' 1 '^  ViceMenu\.asi +NOT copied: it needs the new ViceHook\.dll, which was not copied$'
    Invoke-Install $r
    Assert-Run 'in use: not copied, no backup' 1 '^  ViceHook\.dll +NOT copied \(in use\? close the game and run this again\)$' (-not (Test-Path "$r\$bak"))
    Assert-Run 'in use: ViceMenu.asi waits for it, not added' 1 '^  ViceMenu\.asi +NOT copied: it needs the new ViceHook\.dll' (-not (Test-Path "$r\$vm"))
    Assert-Run 'in use: both files not installed' 1 '^2 file\(s\) not installed: see above\.$'
} finally { $lock.Dispose() }

$r = New-Tree @{ $vh = $fork }
Set-ItemProperty -LiteralPath "$r\$vh" -Name IsReadOnly -Value $true  # as some archive tools leave it: not in use
Invoke-Install $r
Assert-Run 'read-only: replaced' 0 "^  ViceHook\.dll +replaced: it was a build of ACDevkit's fork \(ViceHook 0\.3\.4\)" ((Get-Hash "$r\$vh") -eq $mine)

$r = New-Tree @{
    'Games\larp\bin\larp.exe' = $dummy; 'Games\larp\bin\xinput1_4.dll' = $loader; 'Games\larp\bin\ViceHook.dll' = $fork
    'LocalAppData\larp\readme.txt' = $dummy  # larp's own folder, last in its order: no new copy there either
    'Games\larp\mods\readme.txt' = $dummy; 'Games\larp\bin\mods\readme.txt' = $dummy
    'Games\other\app\larp.exe' = $dummy; 'Games\other\app\mods\readme.txt' = $dummy; 'Games\other\mods\ViceHook.dll' = $fork
}
Invoke-Install $r
Assert-Run 'larp: the ViceHook loader beside it is named' 0 '\\Games\\larp\\bin has the ViceHook loader \(xinput1_4\.dll\)\. .*install\.bat -RemoveLoader'
Assert-Run 'larp: a ViceHook.dll beside larp.exe is named' 0 '^Warning: .*\\Games\\larp\\bin\\ViceHook\.dll, beside larp\.exe'
Assert-Run 'larp in bin: a new install goes to the mods folder beside bin only' 0 '^larp: .*\\Games\\larp\\mods$' `
    ((Get-Hash "$r\Games\larp\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\Games\larp\bin\mods\ViceHook.dll") -and
     -not (Test-Path "$r\LocalAppData\larp\mods\ViceHook.dll"))
Assert-Run 'larp: a folder it loads first holds another ViceHook, left as it is' 0 "^Warning: larp loads $([regex]::Escape("$r\Games\other\mods")) first" `
    ((Get-Hash "$r\Games\other\mods\ViceHook.dll") -eq (Get-Hash $fork))

$r = New-Tree @{
    'Games\larp\bin\larp.exe' = $dummy; 'Games\larp\bin\mods\ViceMenu.ini' = $dummy
    'Games\larp\mods\ViceHook.dll' = $lean; 'Games\larp\mods\ZombieMode.asi' = $dummy
}
Invoke-Install $r
Assert-Run 'larp: the folder it loads first was kept as it is' 1 "^Warning: larp loads $([regex]::Escape("$r\Games\larp\mods")) first, where ViceHook\.dll was kept as it is: ViceMenu\.asi in $([regex]::Escape("$r\Games\larp\bin\mods")) can't run on it\.$"
}

if ($Part -eq 'darner') {
# DARNER_HOME moves darner's data, not its mods. DARNER_HOME\mods only with darner.exe there or in a folder right in it.
$dLocal = 'LocalAppData\darner\mods\ViceHook.dll'
$dHome = 'DarnerHome\mods\ViceHook.dll'
$dOld = '^There is a ViceHook in .*\\DarnerHome\\mods too\. darner doesn''t load mods from there'
function Test-Is([string]$path, [string]$hash) { (Test-Path -LiteralPath $path) -and (Get-Hash $path) -eq $hash }
foreach ($exe in 'darner.exe', 'bin\darner.exe') {
    $r = New-Tree @{ "DarnerHome\$exe" = $dummy; $dHome = $lean; 'LocalAppData\darner\settings.txt' = $dummy }
    Invoke-Install $r -darnerHome "$r\DarnerHome"
    Assert-Run "darner: DARNER_HOME\mods with $exe in DARNER_HOME" 0 '^darner: .*\\DarnerHome\\mods$' `
        ((Test-Is "$r\$dHome" $mine) -and -not (Test-Path "$r\$dLocal") -and -not @($out -match $dOld).Count)
}
$r = New-Tree @{ 'DarnerHome\a\b\darner.exe' = $dummy }
Invoke-Install $r -darnerHome "$r\DarnerHome"
Assert-Run 'darner: two folders down is not in DARNER_HOME, and no word about an old copy without one' 0 '^darner: .*\\LocalAppData\\darner\\mods$' `
    ((Test-Is "$r\$dLocal" $mine) -and -not (Test-Path "$r\DarnerHome\mods") -and -not @($out -match $dOld).Count)
$r = New-Tree @{ $dHome = $lean; 'DarnerHome\mods\ViceMenu.ini' = $dummy }
Invoke-Install $r -darnerHome "$r\DarnerHome"
Assert-Run 'darner: an old copy in DARNER_HOME\mods is named once and left as it is' 0 $dOld `
    ((Test-Is "$r\$dLocal" $mine) -and (Test-Is "$r\$dHome" (Get-Hash $lean)) -and
     @(Get-ChildItem -LiteralPath "$r\DarnerHome" -Recurse -File).Count -eq 2 -and @($out -match $dOld).Count -eq 1)
Invoke-Install $r @('-Uninstall') -darnerHome "$r\DarnerHome"
Assert-Run 'darner: -Uninstall names the old copy too' 0 $dOld (-not (Test-Path "$r\$dLocal") -and (Test-Path "$r\$dHome"))
$r = New-Tree @{ $dHome = $lean }
Invoke-Install $r @('-ModsFolder', "$r\DarnerHome\mods") -darnerHome "$r\DarnerHome"
Assert-Run 'darner: -ModsFolder with DARNER_HOME\mods installs there' 0 '^given: .*\\DarnerHome\\mods$' `
    ((Test-Is "$r\$dHome" $mine) -and -not @($out -match $dOld).Count)
Invoke-Install $r @('-Uninstall', '-ModsFolder', "$r\DarnerHome\mods") -darnerHome "$r\DarnerHome"
Assert-Run 'darner: -Uninstall -ModsFolder takes the old copy out, as that line says' 0 '^given: .*\\DarnerHome\\mods$' `
    (-not (Test-Path "$r\$dHome") -and -not @($out -match $dOld).Count)
$r = New-Tree @{ 'DarnerHome\settings.txt' = $dummy }
Invoke-Install $r @('-Uninstall') -darnerHome "$r\DarnerHome"
Assert-Run 'darner: -Uninstall makes no folder' 0 '^darner: .*\\LocalAppData\\darner\\mods$' (-not (Test-Path "$r\LocalAppData\darner"))
}

if ($Part -eq 'loader') {
# An install larp already runs is updated where it is: a new copy in a folder larp loads earlier would run instead
$r = New-Tree @{ 'Games\larp\bin\larp.exe' = $dummy; 'Games\larp\mods\readme.txt' = $dummy; 'Games\larp\bin\mods\ViceMenu.ini' = $dummy }
Invoke-Install $r
Assert-Run 'larp: an install in bin\mods is updated there, with no copy ahead of it' 0 '^larp: .*\\Games\\larp\\bin\\mods$' `
    ((Get-Hash "$r\Games\larp\bin\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\Games\larp\mods\ViceHook.dll"))
$r = New-Tree @{
    'Games\larp\bin\larp.exe' = $dummy; 'Games\larp\mods\readme.txt' = $dummy; 'Games\larp\bin\mods\readme.txt' = $dummy
    'LocalAppData\larp\mods\ViceMenu.ini' = $dummy
}
Invoke-Install $r
Assert-Run "larp: an install in larp's own folder is updated there only" 0 '^larp: .*\\LocalAppData\\larp\\mods$' `
    ((Get-Hash "$r\LocalAppData\larp\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\Games\larp\mods\ViceHook.dll") -and
     -not (Test-Path "$r\Games\larp\bin\mods\ViceHook.dll"))

$r = New-Tree @{ 'LocalAppData\VODKA\vodka.exe' = $dummy; 'LocalAppData\VODKA\xinput1_4.dll' = $loader; 'Extra\readme.txt' = $dummy }
$config = "$r\AppData\app.skuza.vodka\launcher-config.json"
New-Item -ItemType Directory -Path (Split-Path $config) | Out-Null
[IO.File]::WriteAllText($config, (@{ paths = @{ larpExe = "$r\LocalAppData\VODKA\vodka.exe"; modsDir = "$r\Extra" } } | ConvertTo-Json))
Invoke-Install $r
Assert-Run 'VODKA in LocalAppData' 0 '^VODKA: .*\\LocalAppData\\VODKA\\mods$' ((Get-Hash "$r\LocalAppData\VODKA\mods\ViceHook.dll") -eq $mine)
Assert-Run "VODKA: a new install leaves the launcher's extra mods folder out" 0 '^VODKA: ' (-not (Test-Path "$r\Extra\ViceHook.dll"))
Assert-Run 'VODKA: the loader beside its vodka.exe is named' 0 '\\LocalAppData\\VODKA has the ViceHook loader \(xinput1_4\.dll\)'
Remove-Item -LiteralPath "$r\LocalAppData\VODKA\mods\ViceHook.dll", "$r\LocalAppData\VODKA\mods\ViceMenu.asi"
Put $dummy "$r\Extra\ViceMenu.ini"
Invoke-Install $r
Assert-Run "VODKA: the launcher's extra mods folder, where ViceMenu ran" 0 "^VODKA \(launcher's extra mods folder\): .*\\Extra$" `
    ((Get-Hash "$r\Extra\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\LocalAppData\VODKA\mods\ViceHook.dll"))
[IO.File]::WriteAllText($config, '{ not json')
Invoke-Install $r
Assert-Run "VODKA: a launcher-config.json it can't read" 0 '^Could not read .*launcher-config\.json'

# LARP_MODS_DIR, which VODKA loads first: no new copy there ahead of the install beside vodka.exe
$r = New-Tree @{ 'LocalAppData\VODKA\vodka.exe' = $dummy; 'LocalAppData\VODKA\mods\ViceMenu.ini' = $dummy; 'LarpMods\readme.txt' = $dummy }
Invoke-Install $r -larpModsDir "$r\LarpMods"
Assert-Run 'LARP_MODS_DIR: no new copy ahead of the install beside vodka.exe' 0 '^VODKA: .*\\LocalAppData\\VODKA\\mods$' `
    ((Get-Hash "$r\LocalAppData\VODKA\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\LarpMods\ViceHook.dll"))
Remove-Item -LiteralPath "$r\LocalAppData\VODKA\mods" -Recurse
Put $dummy "$r\LarpMods\ViceMenu.ini"
Invoke-Install $r -larpModsDir "$r\LarpMods"
Assert-Run 'LARP_MODS_DIR: an install there is updated there' 0 '^larp / VODKA \(LARP_MODS_DIR\): .*\\LarpMods$' `
    ((Get-Hash "$r\LarpMods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\LocalAppData\VODKA\mods\ViceHook.dll"))

# The loader (-Loader, -RemoveLoader): one file beside a layer's program, never in a mods folder
$r = New-Tree @{ 'Games\gimzzy\bin\larp.exe' = $dummy; 'Games\a\bin\larp.exe' = $dummy; 'Games\a\bin\xinput1_4.dll' = $loader
                 'Games\b\bin\larp.exe' = $dummy; 'Games\b\bin\xinput1_4.dll' = $dummy; 'Games\none\readme.txt' = $dummy }
$g = "$r\Games\gimzzy\bin"
Invoke-Install $r @('-Loader', $g)
Assert-Run 'loader: none beside install.ps1, which release file has it' 1 "^No ViceHook loader in .*\\loader: it is xinput1_4\.dll in the release's ViceHook-loader-<version>-x64\.zip\." `
    (-not (Test-Path "$g\xinput1_4.dll"))
Invoke-Install $r @('-Loader', "$r\Games\none", '-LoaderFrom', (Split-Path $ours))
Assert-Run 'loader: a folder with no program' 1 '^No program \(\.exe\) in .*\\Games\\none: name the folder'
Invoke-Install $r @('-Loader', $g, '-LoaderFrom', (Split-Path $ours), '-DryRun')
Assert-Run 'loader, dry run: would be added, nothing written' 0 '^.*\\gimzzy\\bin\\xinput1_4\.dll, the ViceHook loader, would be added$' (-not (Test-Path "$g\xinput1_4.dll"))
Invoke-Install $r @('-Loader', $g, '-LoaderFrom', (Split-Path $ours))
Assert-Run 'loader: added beside the program' 0 '^.*\\gimzzy\\bin\\xinput1_4\.dll, the ViceHook loader, added$' `
    ((Get-Hash "$g\xinput1_4.dll") -eq (Get-Hash $ours) -and -not (Test-Path "$r\Games\gimzzy\bin\mods") -and -not (Test-Path "$r\$mods\xinput1_4.dll"))
Assert-Run 'loader: no ViceHook.dll for it yet, where to install one' 0 'there is none beside .*\\gimzzy\\bin yet: install\.bat -ModsFolder'
Invoke-Install $r @('-Loader', $g, '-LoaderFrom', (Split-Path $ours))
Assert-Run 'loader: the same file, said so' 0 '^.*\\gimzzy\\bin\\xinput1_4\.dll is already this ViceHook loader\.$'
Invoke-Install $r @('-Loader', "$r\Games\a\bin", '-LoaderFrom', (Split-Path $ours))
Assert-Run 'loader: an older ViceHook loader replaced, with a backup' 0 "xinput1_4\.dll, the ViceHook loader, replaced: it was an older ViceHook loader; backup: $([regex]::Escape("$r\Games\a\ViceHook-backup\xinput1_4.dll"))$" `
    ((Get-Hash "$r\Games\a\bin\xinput1_4.dll") -eq (Get-Hash $ours) -and (Get-Hash "$r\Games\a\ViceHook-backup\xinput1_4.dll") -eq (Get-Hash $loader))
$x = "$r\Games\b\bin\xinput1_4.dll"
Invoke-Install $r @('-Loader', "$r\Games\b\bin", '-LoaderFrom', (Split-Path $ours))
Assert-Run "loader: another mod's xinput1_4.dll kept" 1 'Kept as it is: .*, and only one xinput1_4\.dll can sit beside the program\. install\.bat -Loader .* -Replace' `
    ((Get-Hash $x) -eq (Get-Hash $dummy))
$v = "$r\Games\vise\bin"  # VISE's own is found by the name of the file it loads
Put $dummy "$v\larp.exe"
[IO.File]::WriteAllBytes("$v\xinput1_4.dll", [Text.Encoding]::Unicode.GetBytes('it loads vise_core.dll'))
$h = Get-Hash "$v\xinput1_4.dll"
Invoke-Install $r @('-Loader', $v, '-LoaderFrom', (Split-Path $ours))
Assert-Run "loader: VISE's xinput1_4.dll kept, and named" 1 "^Kept as it is: .* is VISE's file, which VISE starts through, and only one xinput1_4\.dll can sit beside the program\." ((Get-Hash "$v\xinput1_4.dll") -eq $h)
Invoke-Install $r @('-Loader', $v, '-LoaderFrom', (Split-Path $ours), '-Replace', '-DryRun')
Assert-Run "loader -Replace, dry run: says it was VISE's file" 0 "it was VISE's file; backup: " ((Get-Hash "$v\xinput1_4.dll") -eq $h)
Invoke-Install $r @('-RemoveLoader', "$r\Games\b\bin")
Assert-Run "-RemoveLoader: another mod's xinput1_4.dll kept" 1 "^Kept as it is: .* is not the ViceHook loader but another mod's file\.$" ((Get-Hash $x) -eq (Get-Hash $dummy))
Invoke-Install $r @('-Loader', "$r\Games\b\bin", '-LoaderFrom', (Split-Path $ours), '-Replace', '-DryRun')
Assert-Run "loader -Replace, dry run: nothing written" 0 "would be replaced: it was another mod's file; backup: " `
    ((Get-Hash $x) -eq (Get-Hash $dummy) -and -not (Test-Path "$r\Games\b\ViceHook-backup"))
Invoke-Install $r @('-Loader', "$r\Games\b\bin", '-LoaderFrom', (Split-Path $ours), '-Replace')
Assert-Run "loader -Replace: another mod's file replaced, with a backup" 0 "replaced: it was another mod's file; backup: " `
    ((Get-Hash $x) -eq (Get-Hash $ours) -and (Get-Hash "$r\Games\b\ViceHook-backup\xinput1_4.dll") -eq (Get-Hash $dummy))
$lock = [IO.File]::Open("$g\xinput1_4.dll", 'Open', 'Read', 'Read')  # as a running larp.exe holds it
try { Invoke-Install $r @('-RemoveLoader', $g) } finally { $lock.Dispose() }
Assert-Run '-RemoveLoader, in use: not removed' 1 'xinput1_4\.dll was NOT removed \(in use\?' (Test-Path "$g\xinput1_4.dll")
Invoke-Install $r @('-RemoveLoader', $g, '-DryRun')
Assert-Run '-RemoveLoader, dry run: nothing removed' 0 'xinput1_4\.dll, the ViceHook loader, would be removed\.$' (Test-Path "$g\xinput1_4.dll")
Invoke-Install $r @('-RemoveLoader', $g)
Assert-Run '-RemoveLoader: the ViceHook loader removed' 0 'xinput1_4\.dll, the ViceHook loader, removed\.$' (-not (Test-Path "$g\xinput1_4.dll"))
Invoke-Install $r @('-RemoveLoader', $g)
Assert-Run '-RemoveLoader again: nothing to remove' 0 '^No xinput1_4\.dll in .*: nothing to remove\.$'

# A loader file that can't be read (held open with no sharing) is said to be unreadable, not another mod's file
$u = "$r\Games\a\bin\xinput1_4.dll"
$lock = [IO.File]::Open($u, 'Open', 'ReadWrite', 'None')
try {
    Invoke-Install $r @('-Loader', "$r\Games\a\bin", '-LoaderFrom', (Split-Path $ours))
    $c1, $o1 = $script:code, $script:out
    Invoke-Install $r @('-Loader', "$r\Games\a\bin", '-LoaderFrom', (Split-Path $ours), '-Replace')
    $c2, $o2 = $script:code, $script:out
    Invoke-Install $r @('-RemoveLoader', "$r\Games\a\bin")
} finally { $lock.Dispose() }
Assert-Run '-RemoveLoader, unreadable: said so, kept' 1 'xinput1_4\.dll could not be read \(in use\? no access\?\), so it was not removed\.$' (Test-Path $u)
$script:code, $script:out = $c1, $o1
Assert-Run '-Loader, unreadable: said so, kept' 1 'xinput1_4\.dll could not be read \(in use\? no access\?\), so it was not replaced\.$' ((Get-Hash $u) -eq (Get-Hash $ours))
$script:code, $script:out = $c2, $o2
Assert-Run '-Loader -Replace, unreadable: said so, kept' 1 'xinput1_4\.dll could not be read \(in use\? no access\?\), so it was not replaced\.$'

# larp-more-better 0.9: larp_runtime.dll beside larp.exe, in its main folder. It loads mods itself and may not start with
# the ViceHook loader beside larp.exe: never put there, and one that is there is named. Nothing is taken away by itself.
foreach ($c in @(
    @{ what = 'in LocalAppData'; dir = 'LocalAppData\larp-more-better'; more = @{} },
    @{ what = 'in a folder elsewhere'; dir = 'Games\LMB'; more = @{ 'Games\LMB\mods\readme.txt' = $dummy } }
)) {
    $d = $c.dir
    $e = [regex]::Escape($d)
    $r = New-Tree (@{ "$d\larp.exe" = $dummy; "$d\larp_runtime.dll" = $dummy } + $c.more)
    Invoke-Install $r
    Assert-Run "larp-more-better 0.9 $($c.what): found, its mods folder gets the files" 0 "^larp: .*\\$e\\mods$" `
        ((Test-Path "$r\$d\mods\ViceHook.dll") -and -not @($out -match 'xinput1_4\.dll|RemoveLoader').Count)
    foreach ($replace in @(), @('-Replace')) {
        Invoke-Install $r (@('-Loader', "$r\$d", '-LoaderFrom', (Split-Path $ours)) + $replace)
        Assert-Run "larp-more-better 0.9 $($c.what): -Loader $replace refused, nothing written" 1 "^The ViceHook loader was not put in .*\\$e`: larp-more-better is there .* it may not start\. Nothing was changed\.$" `
            (-not (Test-Path "$r\$d\xinput1_4.dll") -and -not @($out -match 'RemoveLoader').Count)
    }
    Put $loader "$r\$d\xinput1_4.dll"
    $take = "install\.bat -RemoveLoader `"$([regex]::Escape("$r\$d"))`"$"
    Invoke-Install $r
    Assert-Run "larp-more-better 0.9 $($c.what): a loader beside larp.exe gets a warning, and stays" 0 "^Warning: .*\\$e has the ViceHook loader \(xinput1_4\.dll\)\. .* it may not start\. To take the loader off: $take" `
        ((Get-Hash "$r\$d\xinput1_4.dll") -eq (Get-Hash $loader))
    Invoke-Install $r @('-Loader', "$r\$d", '-LoaderFrom', (Split-Path $ours), '-Replace')
    Assert-Run "larp-more-better 0.9 $($c.what): -Loader -Replace over an older loader refused, how to take it off" 1 "^The loader is there already\. To take it off: $take" `
        ((Get-Hash "$r\$d\xinput1_4.dll") -eq (Get-Hash $loader) -and -not (Get-ChildItem $r -Recurse -Filter 'ViceHook-backup'))
    Invoke-Install $r @('-RemoveLoader', "$r\$d")
    Assert-Run "larp-more-better 0.9 $($c.what): -RemoveLoader takes it off" 0 'xinput1_4\.dll, the ViceHook loader, removed\.$' (-not (Test-Path "$r\$d\xinput1_4.dll"))
}
# Another mod's xinput1_4.dll there is no ViceHook loader: no warning, and kept
$r = New-Tree @{ 'Games\LMB\larp.exe' = $dummy; 'Games\LMB\larp_runtime.dll' = $dummy; 'Games\LMB\xinput1_4.dll' = $dummy; 'Games\LMB\mods\readme.txt' = $dummy }
Invoke-Install $r
Assert-Run "larp-more-better 0.9: another mod's xinput1_4.dll gets no warning" 0 '^larp: .*\\Games\\LMB\\mods$' (-not @($out -match 'ViceHook loader').Count)
Invoke-Install $r @('-Loader', "$r\Games\LMB", '-LoaderFrom', (Split-Path $ours), '-Replace')
Assert-Run "larp-more-better 0.9: -Loader -Replace over another mod's file refused, kept" 1 '^The ViceHook loader was not put in ' `
    ((Get-Hash "$r\Games\LMB\xinput1_4.dll") -eq (Get-Hash $dummy) -and -not @($out -match 'RemoveLoader').Count)
# With no mods folder beside it: found, and no word about putting the loader there, with larp's own folder or without
foreach ($own in $false, $true) {
    $r = New-Tree @{ 'Games\LMB\larp.exe' = $dummy; 'Games\LMB\larp_runtime.dll' = $dummy }
    if ($own) { Put $dummy "$r\LocalAppData\larp\readme.txt" }
    Invoke-Install $r
    Assert-Run "larp-more-better 0.9 with no mods folder$(if ($own) { ", and larp's own in AppData" }): found, no word about the loader" 0 'Found larp at .*\\Games\\LMB\\larp\.exe' (-not @($out -match 'xinput1_4|GIMZZY').Count)
}
# LARP_MODS_DIR is not for the one in the main folder either
$r = New-Tree @{ 'LocalAppData\larp-more-better\larp.exe' = $dummy; 'LarpMods\ViceHook.dll' = $lean }
Invoke-Install $r -larpModsDir "$r\LarpMods"
Assert-Run 'larp-more-better 0.9 in LocalAppData: LARP_MODS_DIR is left alone' 0 '^larp: .*\\LocalAppData\\larp-more-better\\mods$' `
    ((Get-Hash "$r\LarpMods\ViceHook.dll") -eq (Get-Hash $lean))

# -Loader and -RemoveLoader refuse the options that mean nothing to them, before anything is written
$r = New-Tree @{ 'Games\gimzzy\bin\larp.exe' = $dummy }
$g = "$r\Games\gimzzy\bin"
function Invoke-Raw([string[]]$more) {
    $script:out = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\installer\install.ps1" -LocalAppData "$r\LocalAppData" @more)
    $script:code = $LASTEXITCODE
}
Invoke-Raw @('-Loader', $g, '-LoaderFrom', (Split-Path $ours), '-ModsFolder', "$g\mods")
Assert-Run '-Loader with -ModsFolder: refused, nothing written' 1 "^-ModsFolder can't be given with -Loader: " `
    (-not (Test-Path "$g\xinput1_4.dll") -and -not (Test-Path "$g\mods"))
Invoke-Raw @('-RemoveLoader', $g, '-Mod', "$t\none.zip", '-Depth', '2')
Assert-Run '-RemoveLoader with -Mod and -Depth: both named' 1 "^-Mod, -Depth can't be given with -RemoveLoader: "
foreach ($o in 'SearchRoot', 'From', 'DarnerHome', 'LarpModsDir', 'AppData') {
    Invoke-Raw @('-Loader', $g, '-LoaderFrom', (Split-Path $ours), "-$o", $g)
    Assert-Run "-Loader with -$o`: refused" 1 "^-$o can't be given with -Loader: " (-not (Test-Path "$g\xinput1_4.dll"))
}
Invoke-Raw @('-Loader', $g, '-LoaderFrom', (Split-Path $ours), '-Replace', '-DryRun')
Assert-Run '-Loader with -Replace, -DryRun and -LoaderFrom: allowed' 0 'would be added$'

# A loader in the release's bin\ (a mistake in packing) is never copied into a mods folder
Copy-Item -LiteralPath $ours -Destination "$bin\xinput1_4.dll"
$r = New-Tree
try { Invoke-Install $r } finally { Remove-Item -LiteralPath "$bin\xinput1_4.dll" }
Assert-Run 'xinput1_4.dll in bin\: not copied into mods' 0 '^  ViceHook\.dll +added$' (-not (Test-Path "$r\$mods\xinput1_4.dll"))
}

if ($Part -eq 'packages') {
# Mod packages (docs/PACKAGE.md): vicemod.json with asi/, scripts/<id>/ and data/. vicerpf is a stand-in that logs
# what it was asked and exits with FAKE_VICERPF_EXIT; the game folder holds a stand-in game_scarlett_master.exe.
$manifest = '{"id": "demo", "name": "Demo package", "version": "1.0.0", "author": "test", "game_build": "1.0.2.1"}'
$full = New-Zip "$t\demo.zip" @{
    'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'; 'scripts/demo/main.lua' = 'vh.log("demo")'
    'data/vicerpf-mod.json' = '{"name": "demo-data", "version": "1.0.0"}'; 'data/common.rpf/data/version.txt' = 'changed'
}

$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
$calls = if (Test-Path "$t\vicerpf\calls.txt") { [IO.File]::ReadAllText("$t\vicerpf\calls.txt") } else { '' }
Assert-Run 'package with all three parts: the .asi with its SHA-256, the Lua mod, data through vicerpf' 0 `
    '^  Demo\.asi +added \(not checked by ViceHook; SHA-256 [0-9a-f]{64}\)$' `
    ((Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\scripts\demo\main.lua") -and
     $calls -match "^mod install $([regex]::Escape($game)) .*vicemod-demo-\d+ --mods $([regex]::Escape("$r\$mods"))" -and
     (Test-Path "$r\$mods\vicerpf_mods.dll") -and (Test-Path "$r\$mods\ViceHook-mods\demo.json") -and
     -not (Test-Path "$r\$mods\ViceHook.dll") -and -not ($script:out -match 'RemoteException'))
$installed = $r
Assert-Run 'package with data: a warning vicerpf gives is shown, and the install goes on' 0 '^    warning: install by the stand-in' `
    (([IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json).data -eq 'demo-data')

# As pasted into the question: in quotes, with a \ at the end. vicerpf would read that \ and its own closing quote as a quote
$r = New-Tree
$spaced = "$t\game two"
New-Item -ItemType Directory -Force -Path $spaced, "$r\LocalAppData\ViceHook" | Out-Null
Copy-Item -Path "$game\*" -Destination $spaced
[IO.File]::WriteAllText("$r\LocalAppData\ViceHook\installer.json", (@{ gameDir = "`"$spaced\`"" } | ConvertTo-Json))
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
Invoke-Install $r @('-Mod', $full, '-MinFreeGB', '0', '-Vicerpf', $fake, '-NoPrompt', '-GameProcess', 'no-such-game')
$calls = if (Test-Path "$t\vicerpf\calls.txt") { [IO.File]::ReadAllText("$t\vicerpf\calls.txt") } else { '' }
Assert-Run 'package with data: a game folder in quotes with a \ at the end reaches vicerpf without them' 0 '^  data +installed by vicerpf' `
    ($calls -match "^mod install `"$([regex]::Escape($spaced))`" ")
Remove-Item -LiteralPath $r -Recurse -Force
$r = New-Tree
New-Item -ItemType Directory -Force -Path "$r\LocalAppData\ViceHook" | Out-Null
[IO.File]::WriteAllText("$r\LocalAppData\ViceHook\installer.json", '{"gameDir": "\"\""}')
Invoke-Install $r @('-Mod', $full, '-MinFreeGB', '0', '-Vicerpf', $fake, '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'package with data: only quotes for a game folder is no game folder' 1 "^A package's data\\ needs the game folder" `
    (-not (Test-Path "$r\$mods\Demo.asi"))
Remove-Item -LiteralPath $r -Recurse -Force

# data/a can't be a file and a folder: unpacking stops there, as it does on a full disk
$r = New-Tree
$half = New-Zip "$t\half.zip" @{
    'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'
    'data/vicerpf-mod.json' = '{"name": "demo-data", "version": "1.0.0"}'; 'data/common.rpf/a' = 'a file'; 'data/common.rpf/a/b' = 'in a folder'
}
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
Invoke-Install $r (@('-Mod', $half, '-MinFreeGB', '0') + $pkg)
$rec = if (Test-Path "$r\$mods\ViceHook-mods\demo.json") { [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json }
Assert-Run "a package whose data can't be unpacked: said, vicerpf not run, the plugin is in the record" 1 '^  data +NOT installed: ' `
    ("$($rec.asi.file)" -eq 'Demo.asi' -and -not $rec.data -and -not (Test-Path "$t\vicerpf\calls.txt") -and (Test-Path "$r\$mods\Demo.asi"))
Remove-Item -LiteralPath $r -Recurse -Force

Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
Invoke-Install $installed (@('-RemoveMod', 'demo') + $pkg)
$calls = if (Test-Path "$t\vicerpf\calls.txt") { [IO.File]::ReadAllText("$t\vicerpf\calls.txt") } else { '' }
Assert-Run 'package removed: its .asi, its Lua folder, its data through vicerpf, its record' 0 '^  Demo\.asi +removed$' `
    (-not (Test-Path "$installed\$mods\Demo.asi") -and -not (Test-Path "$installed\$mods\scripts\demo") -and
     $calls -match '^mod uninstall .* demo-data --mods ' -and -not (Test-Path "$installed\$mods\ViceHook-mods\demo.json"))

# This vicerpf works once and is gone after it, as when a virus scanner takes it: the second mod's data is still in
$twoData = New-Zip "$t\two-data.zip" @{
    'vicemod.json' = $manifest.Replace('"demo"', '"two"'); 'data/vicerpf-mod.json' = '{"name": "two-data", "version": "1.0.0"}'; 'data/common.rpf/b.txt' = 'b'
}
$r = New-Tree
Invoke-Install $r (@('-Mod', "$full,$twoData", '-MinFreeGB', '0') + $pkg)
$once = "$t\once\vicerpf.cmd"
New-Item -ItemType Directory -Force -Path (Split-Path $once) | Out-Null
[IO.File]::WriteAllText($once, "@del `"%~f0`" & exit 0`r`n")
Invoke-Install $r (@('-RemoveMod', 'demo,two') + @($pkg | ForEach-Object { if ($_ -eq $fake) { $once } else { $_ } }))
Assert-Run "-RemoveMod: a vicerpf that can't start is not taken for one that worked, and the record stays" 1 '^  data +NOT removed: vicerpf couldn''t start$' `
    (@($script:out -match '^  data +removed by vicerpf \(demo-data\)$').Count -and -not (Test-Path "$r\$mods\ViceHook-mods\demo.json") -and
     (Test-Path "$r\$mods\ViceHook-mods\two.json"))
Remove-Item -LiteralPath $r -Recurse -Force

$r = New-Tree
$path = $env:PATH
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"  # no vicerpf on it
try { Invoke-Install $r @('-Mod', $full, '-GameDir', $game, '-NoPrompt', '-GameProcess', 'no-such-game') } finally { $env:PATH = $path }
Assert-Run 'package with data\, no vicerpf: refused, nothing written' 1 'needs vicerpf, and none was found: give it with -Vicerpf' `
    (-not (Test-Path "$r\$mods\Demo.asi"))

$r = New-Tree
$wrong = New-Zip "$t\not-vicerpf.zip" @{ 'vicerpf.exe' = 'not the release' }
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
try { Invoke-Install $r @('-Mod', $full, '-GameDir', $game, '-GetVicerpf', '-VicerpfUrl', ([Uri]$wrong).AbsoluteUri, '-NoPrompt', '-GameProcess', 'no-such-game') }
finally { $env:PATH = $path }
Assert-Run 'a vicerpf download with the wrong SHA-256: not used, nothing written' 1 "^The vicerpf download's SHA-256 is [0-9a-f]{64}, not the " `
    (-not (Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path "$repo\installer\vicerpf"))

$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg[0..4] + @('-GameProcess', 'powershell'))
Assert-Run 'a package while the game runs: refused, nothing written' 1 '^The game is running \(powershell\.exe\): close it' `
    (-not (Test-Path "$r\$mods\Demo.asi"))
# The names it looks for when -GameProcess isn't given. Get-Process takes a whole name: vodka doesn't find vodka-continued
$params = [Management.Automation.Language.Parser]::ParseFile("$repo\installer\install.ps1", [ref]$null, [ref]$null).ParamBlock.Parameters
$names = @(($params | Where-Object { $_.Name.VariablePath.UserPath -eq 'GameProcess' }).DefaultValue.SafeGetValue())
$missing = @('game_scarlett_master', 'victory', 'larp', 'vodka', 'vodka-continued', 'darner', 'enginehook' | Where-Object { $names -notcontains $_ })
Assert-Run "a package while the game runs: each program is looked for$(if ($missing) { ", missing: $missing" })" 1 '^The game is running ' (-not $missing)

$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '1000000') + $pkg)
Assert-Run 'a package with too little disk space for data\: data not installed, the rest is' 1 '^  data +NOT installed: \d+ GB free on .*, and a rebuild can need 1000000 GB' `
    ((Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path "$r\$mods\vicerpf_mods.dll"))

$r = New-Tree
$bad = New-Zip "$t\carries-vicehook.zip" @{ 'vicemod.json' = $manifest; 'asi/ViceHook.dll' = 'a copy' }
Invoke-Install $r (@('-Mod', $bad) + $pkg)
Assert-Run 'a package carrying ViceHook.dll: refused' 1 'a package never carries ViceHook\.dll' (-not (Test-Path "$r\$mods\ViceHook.dll"))

# File names that don't belong in a package. tests/vhcli.ps1 has the same names for vh deploy
$odd = @(
    'asi/ViceHook.dll', 'asi/vicehook.DLL', 'asi/ViceMenu.asi', 'asi/version.dll', 'asi/readme.txt', 'asi/sub/x.asi',
    'asi/x.asi.', 'asi/x.asi ', "asi/x`n.asi", 'asi/x.asi:y', 'asi/VICEHO~1.DLL', 'scripts/demo/con.txt', 'scripts/demo/x.lua.',
    'scripts/demo/x ', "scripts/demo/x`ty.lua", 'scripts/demo/x?.lua', 'scripts/demo//x.lua', 'scripts/demo/../x.lua', '../x.txt',
    '../mods2/x.txt', '/x.txt', 'C:/x.txt', 'scripts\demo\x.lua', 'asi\x.asi', "scripts/demo/x`ty/", 'other/x.txt')
$r = New-Tree
[IO.File]::WriteAllText("$r\$mods\Other.asi", 'here before')
$all = { @(Get-ChildItem -LiteralPath $r -Recurse -Force | ForEach-Object { "$($_.FullName) $(if (-not $_.PSIsContainer) { $_.Length; $_.LastWriteTimeUtc.Ticks })" }) -join "`n" }
$was = & $all
$taken = @(foreach ($n in $odd) {
    $bad = New-Zip "$t\odd-name.zip" @{ 'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'; 'scripts/demo/main.lua' = 'x'; ($n -replace '[\x00-\x1f]', '^') = 'x' }
    $raw = [Text.Encoding]::GetEncoding(28591)  # Windows PowerShell can't make a zip with every name: written in after
    [IO.File]::WriteAllText($bad, $raw.GetString([IO.File]::ReadAllBytes($bad)).Replace(($n -replace '[\x00-\x1f]', '^'), $n), $raw)
    Invoke-Install $r (@('-Mod', $bad) + $pkg)
    Remove-Item -LiteralPath $bad
    if ($code -ne 1 -or (& $all) -ne $was) { $n -replace '[\x00-\x1f]', '?' }
})
Write-Host "$(if ($taken) { 'FAIL' } else { 'pass' }) packages with file names that don't belong: refused, nothing written ($($odd.Count)) $taken"
if ($taken) { $fails++ }
$good = New-Zip "$t\plain-names.zip" @{ 'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'; 'asi/Demo Helper.v2.dll' = 'its dll'
                                       'scripts/demo/main.lua' = 'x'; 'scripts/demo/lib/' = ''; 'scripts/demo/lib/console.lua' = 'x' }
Invoke-Install $r (@('-Mod', $good) + $pkg)
Assert-Run 'a package with an .asi, a .dll and a Lua part: installed' 0 '.' `
    ((Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\Demo Helper.v2.dll") -and (Test-Path "$r\$mods\scripts\demo\lib\console.lua"))

# The same mod with loose data (data/<mount>/<path>, no vicerpf-mod.json): copied to loose\<id>, where vicerpf_mods.dll
# reads it in place of the game's files. No vicerpf, no game folder, nothing rebuilt.
$looseZip = New-Zip "$t\demo-loose.zip" @{
    'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'
    'data/common/data/version.txt' = 'changed'; 'data/g/common.rpf' = 'a whole archive'
}
$r = New-Tree
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"  # no vicerpf on it
try { Invoke-Install $r @('-Mod', $looseZip, '-NoPrompt', '-GameProcess', 'no-such-game') } finally { $env:PATH = $path }
$rec = if (Test-Path "$r\$mods\ViceHook-mods\demo.json") { [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json }
Assert-Run 'the same mod with loose data: into loose\demo, no vicerpf asked, each file recorded' 0 '^  loose\\demo +added, 2 files read in place of the game''s$' `
    ([IO.File]::ReadAllText("$r\$mods\loose\demo\common\data\version.txt") -eq 'changed' -and
     [IO.File]::ReadAllText("$r\$mods\loose\demo\g\common.rpf") -eq 'a whole archive' -and (Test-Path "$r\$mods\Demo.asi") -and
     -not (Test-Path "$t\vicerpf\calls.txt") -and @($rec.loose).Count -eq 2 -and @($rec.loose)[0].sha256 -match '^[0-9A-F]{64}$')
Assert-Run 'loose data with no vicerpf_mods.dll there: the installer says the loader is needed' 0 'loose files need vicerpf''s mod loader, 0\.2\.0 or newer' $true

$looseV2 = New-Zip "$t\demo-loose-2.zip" @{
    'vicemod.json' = $manifest.Replace('1.0.0', '2.0.0'); 'data/common/data/version.txt' = 'changed again'
}
Invoke-Install $r @('-Mod', $looseV2, '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'loose data updated: the new file in, the one the new version dropped taken out' 0 '^  loose\\demo +updated, 1 files read in place of the game''s$' `
    ([IO.File]::ReadAllText("$r\$mods\loose\demo\common\data\version.txt") -eq 'changed again' -and
     -not (Test-Path "$r\$mods\loose\demo\g"))

[IO.File]::WriteAllText("$r\$mods\loose\demo\common\data\version.txt", 'edited by the player')
Invoke-Install $r @('-RemoveMod', 'demo', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'loose data removed: a file changed since is kept, the record goes' 0 '^  loose\\demo +1 changed since the package put them there: kept$' `
    ((Test-Path "$r\$mods\loose\demo\common\data\version.txt") -and -not (Test-Path "$r\$mods\ViceHook-mods\demo.json"))
Remove-Item -LiteralPath "$r\$mods\loose\demo\common\data\version.txt"
Invoke-Install $r @('-Mod', $looseV2, '-NoPrompt', '-GameProcess', 'no-such-game')
Invoke-Install $r @('-RemoveMod', 'demo', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'loose data removed: its files and empty folders go, the loose folder stays' 0 '^  loose\\demo +1 files removed$' `
    (-not (Test-Path "$r\$mods\loose\demo") -and (Test-Path "$r\$mods\loose"))

$r = New-Tree
$up = New-Zip "$t\loose-up.zip" @{ 'vicemod.json' = $manifest; 'data/common/../../../evil.txt' = 'out of its folder' }
Invoke-Install $r @('-Mod', $up, '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'a package with .. in a data/ path: refused, nothing written' 1 'has a path that leaves its folder: refused' `
    (-not (Test-Path "$r\evil.txt") -and -not (Test-Path "$r\$mods\loose"))
$colon = New-Zip "$t\loose-colon.zip" @{ 'vicemod.json' = $manifest; 'data/common/c:x.txt' = 'a drive in the name' }
Invoke-Install $r @('-Mod', $colon, '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'a package with a colon in a data/ path: refused' 1 'has a path that leaves its folder: refused' (-not (Test-Path "$r\$mods\loose"))
$noMount = New-Zip "$t\loose-nomount.zip" @{ 'vicemod.json' = $manifest; 'data/version.txt' = 'where to?' }
Invoke-Install $r @('-Mod', $noMount, '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'loose data not under a mount, no vicerpf-mod.json: refused' 1 'data/version\.txt is not under data/<mount>/ \(common, platform, update or g\), and data/ has no vicerpf-mod\.json' `
    (-not (Test-Path "$r\$mods\loose"))

# tools\vicemod.ps1 makes a package that install.bat takes
$src = "$t\packsrc"
New-Item -ItemType Directory -Force -Path "$src\lua\lib", "$src\data" | Out-Null
[IO.File]::WriteAllText("$src\vicemod.json", $manifest)
[IO.File]::WriteAllText("$src\Demo.asi", 'the demo plugin')
[IO.File]::WriteAllText("$src\lua\main.lua", 'vh.log("demo")')
[IO.File]::WriteAllText("$src\lua\lib\util.lua", 'return {}')
[IO.File]::WriteAllText("$src\data\vicerpf-mod.json", '{"name": "demo-data", "version": "1.0.0"}')
$packed = "$t\packed.zip"
$null = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\tools\vicemod.ps1" -Manifest "$src\vicemod.json" `
    -Asi "$src\Demo.asi" -Scripts "$src\lua" -Data "$src\data" -Out $packed
$r = New-Tree
Invoke-Install $r (@('-Mod', $packed, '-MinFreeGB', '0') + $pkg)
Assert-Run 'a package made by tools\vicemod.ps1 installs' 0 '^  scripts\\demo +added$' `
    ((Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\scripts\demo\lib\util.lua"))

# A mod's saved values and settings (store.json, config.ini): an update keeps the player's, a first install takes the zip's
[IO.File]::WriteAllText("$src\lua\store.json", '{"from":"zip"}')
[IO.File]::WriteAllText("$src\lua\store.json.bad", '{broken')
foreach ($f in 'mod.log', 'mod.old.log') { [IO.File]::WriteAllText("$src\lua\$f", 'my own play') }
[IO.File]::WriteAllText("$src\lua\lib\store.json", '{"from":"zip"}')
$null = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\tools\vicemod.ps1" -Manifest "$src\vicemod.json" -Scripts "$src\lua" -Out $packed
$z = [IO.Compression.ZipFile]::OpenRead($packed)
$inside = @($z.Entries | ForEach-Object { $_.FullName } | Sort-Object) -join ' '
$z.Dispose()
$script:code = 0; $script:text = $inside
Assert-Run 'tools\vicemod.ps1 leaves the store.json and the logs at the top of the Lua folder out' 0 '.' `
    ($inside -eq 'scripts/demo/lib/store.json scripts/demo/lib/util.lua scripts/demo/main.lua vicemod.json')
foreach ($kind in 'package', 'Lua mod zip') {
    $in = @{ 'scripts/demo/main.lua' = 'new'; 'scripts/demo/Store.json' = '{"from":"zip"}'; 'scripts/demo/lib/store.json' = 'new'
        'scripts/demo/Config.ini' = 'zip'; 'scripts/demo/lib/config.ini' = 'new' }
    if ($kind -eq 'package') { $in['vicemod.json'] = $manifest }
    $stored = New-Zip "$t\stored-$($kind.Length).zip" $in
    $r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
    Invoke-Install $r @('-Mod', $stored, '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a $kind with a store.json and a config.ini, first install: they are installed" 0 '^  scripts\\demo +added' `
        ([IO.File]::ReadAllText("$r\$mods\scripts\demo\store.json") -eq '{"from":"zip"}' -and
         [IO.File]::ReadAllText("$r\$mods\scripts\demo\config.ini") -eq 'zip')
    [IO.File]::WriteAllText("$r\$mods\scripts\demo\store.json", '{"from":"player"}')
    [IO.File]::WriteAllText("$r\$mods\scripts\demo\config.ini", 'player')
    foreach ($f in 'main.lua', 'lib\store.json', 'lib\config.ini') { [IO.File]::WriteAllText("$r\$mods\scripts\demo\$f", 'old') }
    Invoke-Install $r @('-Mod', $stored, '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a $kind with a store.json and a config.ini, update: the player's are kept, the other files are the new ones" 0 '^  scripts\\demo +updated' `
        ([IO.File]::ReadAllText("$r\$mods\scripts\demo\store.json") -eq '{"from":"player"}' -and
         [IO.File]::ReadAllText("$r\$mods\scripts\demo\main.lua") -eq 'new' -and
         [IO.File]::ReadAllText("$r\$mods\scripts\demo\config.ini") -eq 'player' -and
         [IO.File]::ReadAllText("$r\$mods\scripts\demo\lib\config.ini") -eq 'new' -and
         [IO.File]::ReadAllText("$r\$mods\scripts\demo\lib\store.json") -eq 'new')
}

# A zip Windows can list but not unpack (LZMA): refused, and the installed mod stays as it was
$lzma = @{
    'Lua mod zip' = 'UEsDBD8AAgAOAAAAIVxuCNoeFwAAAAQAAAAVAAAAc2NyaXB0cy9kZW1vL21haW4ubHVhCQQFAF0AAIAAABbgfGUH/////4AAAABQSwECPwA/AAIADgAAACFc' +
        'bgjaHhcAAAAEAAAAFQAAAAAAAAAAAAAAgAEAAAAAc2NyaXB0cy9kZW1vL21haW4ubHVhUEsFBgAAAAABAAEAQwAAAEoAAAAAAA=='
    'package' = 'UEsDBBQAAAAAAAAAIVzyB+z8LQAAAC0AAAAMAAAAdmljZW1vZC5qc29ueyJpZCI6ImRlbW8iLCJuYW1lIjoiRGVtbyIsInZlcnNpb24iOiIyLjAuMCJ9UEsD' +
        'BD8AAgAOAAAAIVxuCNoeFwAAAAQAAAAVAAAAc2NyaXB0cy9kZW1vL21haW4ubHVhCQQFAF0AAIAAABbgfGUH/////4AAAABQSwMEPwACAA4AAAAhXA2+1RoU' +
        'AAAAAQAAABwAAABkYXRhL2NvbW1vbi9kYXRhL3ZlcnNpb24udHh0CQQFAF0AAIAAABlB+////+AAAABQSwECFAAUAAAAAAAAACFc8gfs/C0AAAAtAAAADAAA' +
        'AAAAAAAAAAAAgAEAAAAAdmljZW1vZC5qc29uUEsBAj8APwACAA4AAAAhXG4I2h4XAAAABAAAABUAAAAAAAAAAAAAAIABVwAAAHNjcmlwdHMvZGVtby9tYWlu' +
        'Lmx1YVBLAQI/AD8AAgAOAAAAIVwNvtUaFAAAAAEAAAAcAAAAAAAAAAAAAACAAaEAAABkYXRhL2NvbW1vbi9kYXRhL3ZlcnNpb24udHh0UEsFBgAAAAADAAMA' +
        'xwAAAO8AAAAAAA=='
}
foreach ($kind in $lzma.Keys) {
    $r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
    $in = @{ 'scripts/demo/main.lua' = '-- 1' }
    if ($kind -eq 'package') { $in['vicemod.json'] = $manifest; $in['data/common/data/version.txt'] = '1' }
    $one = New-Zip "$t\one-$($kind.Length).zip" $in
    Invoke-Install $r @('-Mod', $one, '-NoPrompt', '-GameProcess', 'no-such-game')
    $files = { @(Get-ChildItem -LiteralPath $r -Recurse -Force -File | ForEach-Object { "$($_.FullName) $((Get-FileHash -LiteralPath $_.FullName).Hash)" }) -join "`n" }
    $was = & $files
    [IO.File]::WriteAllBytes("$t\lzma.zip", [Convert]::FromBase64String($lzma[$kind]))
    Invoke-Install $r @('-Mod', "$t\lzma.zip", '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a $kind that can't be unpacked: refused, the installed mod as it was" 1 "lzma\.zip can't be unpacked: .+ Nothing was changed\.$" `
        ((& $files) -eq $was -and [IO.File]::ReadAllText("$r\$mods\scripts\demo\main.lua") -eq '-- 1')
    $in['scripts/demo/main.lua'] = '-- 3'
    $crc = Set-BadCrc (New-Zip "$t\crc-$($kind.Length).zip" $in)
    Invoke-Install $r @('-Mod', $crc, '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a $kind with a damaged file: refused, the installed mod as it was" 1 "crc-\d+\.zip can't be unpacked: .+ is not whole .+ Nothing was changed\.$" `
        ((& $files) -eq $was)
    $in['scripts/demo/main.lua'] = '-- 2'
    $two = New-Zip "$t\two-$($kind.Length).zip" $in
    Invoke-Install $r @('-Mod', $two, '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a $kind that can be: updates it" 0 '^  scripts\\demo +updated' ([IO.File]::ReadAllText("$r\$mods\scripts\demo\main.lua") -eq '-- 2')
}

# A zip Explorer made: a name with an accent in the PC's OEM code page, and nothing that says so
$oem = [int](Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Nls\CodePage').OEMCP
if ($oem -eq 65001) { $oem = 437 }
$cafe = "caf$([char]0xE9).lua"
$enc = [Text.Encoding]::GetEncoding($oem)
if ($enc.GetString($enc.GetBytes($cafe)) -ne $cafe) { $cafe = 'cafe.lua' }  # a code page without that letter
$z = [IO.Compression.ZipFile]::Open("$t\explorer.zip", 'Create', $enc)
try {
    foreach ($n in 'main.lua', $cafe) { $w = New-Object IO.StreamWriter($z.CreateEntry("scripts/demo/$n").Open()); try { $w.Write('-- hi') } finally { $w.Dispose() } }
} finally { $z.Dispose() }
$r = New-Tree
Invoke-Install $r @('-Mod', "$t\explorer.zip", '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'a zip Explorer made, with an accent in a file name: the file keeps its name' 0 '^  scripts\\demo +added' `
    (Test-Path -LiteralPath "$r\$mods\scripts\demo\$cafe")
foreach ($id in 'nul', 'com1') {
    $r = New-Tree
    Invoke-Install $r @('-Mod', (New-Zip "$t\device-$id.zip" @{ 'vicemod.json' = $manifest -replace '"demo"', "`"$id`""; 'asi/Dev.asi' = 'a plugin' }), '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "a package with the id $id, which Windows keeps for a device: refused" 1 'vicemod\.json needs an id' (-not (Test-Path "$r\$mods\Dev.asi"))
}

# VIctory with VICTORY_HOME set keeps its data there, not in %LOCALAPPDATA%\victory
$r = New-Tree
New-Item -ItemType Directory -Force -Path "$r\VictoryData" | Out-Null
Invoke-Install $r -victoryHome "$r\VictoryData"
Assert-Run 'VICTORY_HOME: ViceHook goes to its mods folder, not to %LOCALAPPDATA%\victory' 0 '^  ViceHook\.dll +added$' `
    ((Test-Path "$r\VictoryData\mods\ViceHook.dll") -and -not (Test-Path "$r\$vh"))

# A record with lines that name files outside the mods folder, each with its right SHA-256: those files stay and are
# named, and the rest of the package goes
$r = New-Tree
Invoke-Install $r (@('-Mod', $looseZip) + $pkg)
$demoRec = "$r\$mods\ViceHook-mods\demo.json"
$doc = [IO.File]::ReadAllText($demoRec) | ConvertFrom-Json
$oneLoose = @($doc.loose)[0].file
New-Item -ItemType Directory -Force -Path "$r\$mods\Demo", "$r\$mods\loose\other" | Out-Null
foreach ($n in 'beside.asi', 'beside.txt', 'whole.txt', 'mods\Demo\a.txt', 'mods\loose\other\x.txt') { [IO.File]::WriteAllText("$r\$mods\..\$n", 'text') }
function New-Line([string]$file, [string]$at) { [pscustomobject]@{ file = $file; sha256 = (Get-Hash $at).Replace('-', '') } }
$up = "$r\$mods\.."
$doc.asi = @(New-Line '..\beside.asi' "$up\beside.asi") + @($doc.asi)
$doc | Add-Member -Force files @((New-Line '..\beside.txt' "$up\beside.txt"), (New-Line "$up\whole.txt" "$up\whole.txt"), (New-Line 'Demo\a.txt' "$up\mods\Demo\a.txt"))
$doc.loose = @(New-Line '../other/x.txt' "$up\mods\loose\other\x.txt") + @($doc.loose)
[IO.File]::WriteAllText($demoRec, ($doc | ConvertTo-Json -Depth 4))
Invoke-Install $r @('-RemoveMod', 'demo', '-DryRun', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run '-RemoveMod: a dry run names the same lines' 0 '^  \.\.\\beside\.asi +left alone: it is not in this mods folder$' `
    (($out -match '^  \.\.\\beside\.txt +left alone') -and ($out -match 'whole\.txt +left alone') -and ($out -match '\.\./other/x\.txt: left alone') -and
     (Test-Path "$r\$mods\Demo.asi") -and (Test-Path $demoRec))
Invoke-Install $r @('-RemoveMod', 'demo', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run '-RemoveMod: a line that names a file outside the mods folder is passed over and named, the rest goes' 0 `
    '^  \.\.\\beside\.asi +left alone: it is not in this mods folder$' `
    ((Test-Path "$up\beside.asi") -and (Test-Path "$up\beside.txt") -and (Test-Path "$up\whole.txt") -and (Test-Path "$r\$mods\loose\other\x.txt") -and
     ($out -match '^  \.\.\\beside\.txt +left alone') -and ($out -match 'whole\.txt +left alone') -and ($out -match '\.\./other/x\.txt: left alone') -and
     -not (Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path "$r\$mods\Demo") -and $oneLoose -and
     -not (Test-Path "$r\$mods\loose\demo") -and -not (Test-Path $demoRec))

# What counts as a place inside a mods folder, also one at the top of a drive (D:, kept without its \)
$ast = [Management.Automation.Language.Parser]::ParseFile("$repo\installer\install.ps1", [ref]$null, [ref]$null)
$fn = $ast.Find({ $args[0] -is [Management.Automation.Language.FunctionDefinitionAst] -and $args[0].Name -eq 'Test-Inside' }, $true)
$wrong = @('there is no Test-Inside')
if ($fn) {
    . ([scriptblock]::Create($fn.Extent.Text))
    $cwd = [Environment]::CurrentDirectory
    [Environment]::CurrentDirectory = $t
    try {
        $wrong = @(foreach ($d in $t.Substring(0, 2), "$t\mods") {
            foreach ($n in 'ViceHook.dll', 'Kerosene\a..b.png', 'Kerosene/..b/x.txt', 'a..\b') { if (-not (Test-Inside $d $n)) { "$d $n" } }
            foreach ($n in '..', '..\x', '../x', 'x\..\y', 'x\..', 'C:x', 'C:\x', '\x', '/x', '\\pc\x', '.', '.\', '') { if (Test-Inside $d $n) { "$d $n" } }
        })
    } finally { [Environment]::CurrentDirectory = $cwd }
}
$script:out = $wrong; $script:code = $wrong.Count
if (-not $wrong) { $script:out = @('all right') }
Assert-Run 'a file name from a record: inside the mods folder or not, also at the top of a drive' 0 '^all right$'

# A new version whose old record names a loose file outside the package's folder: the file stays
$r = New-Tree
Invoke-Install $r (@('-Mod', $looseZip) + $pkg)
$demoRec = "$r\$mods\ViceHook-mods\demo.json"
New-Item -ItemType Directory -Force -Path "$r\$mods\loose\other\empty" | Out-Null
[IO.File]::WriteAllText("$r\$mods\loose\other\x.txt", 'text')
$doc = [IO.File]::ReadAllText($demoRec) | ConvertFrom-Json
$doc.loose = @(New-Line '../other/x.txt' "$r\$mods\loose\other\x.txt") + @([pscustomobject]@{ sha256 = '0' }) + @($doc.loose)
[IO.File]::WriteAllText($demoRec, ($doc | ConvertTo-Json -Depth 4))
Invoke-Install $r (@('-Mod', $looseV2) + $pkg)
Assert-Run "a package updated: a loose file outside its folder stays, and the old version's files go" 0 '\.\./other/x\.txt: left alone' `
    ((Test-Path "$r\$mods\loose\other\x.txt") -and (Test-Path "$r\$mods\loose\other\empty") -and -not (Test-Path "$r\$mods\loose\demo\g") -and
     [IO.File]::ReadAllText("$r\$mods\loose\demo\common\data\version.txt") -eq 'changed again')

# Records with a line that has no file name, an empty folder of the player's, and a record that is no record
$r = New-Tree
Invoke-Install $r (@('-Mod', $looseZip) + $pkg)
$demoRec = "$r\$mods\ViceHook-mods\demo.json"
New-Item -ItemType Directory -Force -Path "$r\$mods\Mine\empty" | Out-Null
$doc = [IO.File]::ReadAllText($demoRec) | ConvertFrom-Json
$doc | Add-Member -Force files @([pscustomobject]@{ file = 'Mine\gone.txt'; sha256 = '0' })
$doc.asi = @([pscustomobject]@{ sha256 = '0' }) + @($doc.asi)
$doc.loose = @([pscustomobject]@{ sha256 = '0' }) + @($doc.loose)
[IO.File]::WriteAllText($demoRec, ($doc | ConvertTo-Json -Depth 4))
Invoke-Install $r @('-RemoveMod', 'demo', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run '-RemoveMod: a line with no file name is passed over, and an empty folder of the player''s stays' 0 `
    '^  \(no name\) +left alone: the record names no file here$' `
    ((Test-Path "$r\$mods\Mine\empty") -and -not (Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path "$r\$mods\loose\demo") -and -not (Test-Path $demoRec))
foreach ($bad in '{ "version": "1', '[]', '') {
    Invoke-Install $r (@('-Mod', $looseZip) + $pkg)
    [IO.File]::WriteAllText($demoRec, $bad)
    Invoke-Install $r @('-RemoveMod', 'demo', '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run "-RemoveMod: a record with '$bad' in it can't be read: said, nothing removed" 1 `
        "^  ViceHook-mods\\demo\.json can't be read: nothing removed$" ((Test-Path "$r\$mods\Demo.asi") -and [IO.File]::ReadAllText($demoRec) -eq $bad)
    Remove-Item -LiteralPath $demoRec
}

# The name of a package's data goes to vicerpf, so only a name vicerpf takes
foreach ($bad in '-x', '..\x', 'C:\x', '--mods') {
    $r = New-Tree
    Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
    $demoRec = "$r\$mods\ViceHook-mods\demo.json"
    $doc = [IO.File]::ReadAllText($demoRec) | ConvertFrom-Json
    $doc.data = $bad
    [IO.File]::WriteAllText($demoRec, ($doc | ConvertTo-Json -Depth 4))
    Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
    if ($bad -eq '-x') {
        Invoke-Install $r (@('-RemoveMod', 'demo', '-DryRun') + $pkg)
        Assert-Run '-RemoveMod: a dry run says the same about a data name vicerpf does not take' 0 '^  data +left alone: vicerpf has no mod named -x$' (Test-Path $demoRec)
    }
    Invoke-Install $r (@('-RemoveMod', 'demo') + $pkg)
    Assert-Run "-RemoveMod: data named $bad is not given to vicerpf, the rest goes" 0 "^  data +left alone: vicerpf has no mod named $([regex]::Escape($bad))$" `
        (-not (Test-Path "$t\vicerpf\calls.txt") -and -not (Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path $demoRec))
}
$badData = New-Zip "$t\bad-data.zip" @{ 'vicemod.json' = $manifest; 'data/vicerpf-mod.json' = '{"name": "-x", "version": "1.0.0"}'; 'data/common.rpf/a.txt' = 'a' }
$r = New-Tree
Invoke-Install $r (@('-Mod', $badData, '-MinFreeGB', '0') + $pkg)
Assert-Run 'a package whose data has a name vicerpf does not take: refused, nothing written' 1 'data/vicerpf-mod\.json: the name can have letters' `
    (-not (Test-Path "$t\vicerpf\calls.txt") -and -not (Test-Path "$r\$mods\ViceHook-mods"))

$r = New-Tree @{ "$mods\Demo.asi.disabled" = $dummy }
$asiOnly = New-Zip "$t\asi-only.zip" @{ 'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin' }
Invoke-Install $r (@('-Mod', $asiOnly) + $pkg)
Assert-Run "a package's .asi turned off in VODKA's launcher stays off" 0 "^  Demo\.asi +kept off \(turned off in VODKA's launcher\)$" `
    (-not (Test-Path "$r\$mods\Demo.asi"))
$next = $manifest.Replace('1.0.0', '2.0.0')
$renamed = New-Zip "$t\renamed.zip" @{ 'vicemod.json' = $next; 'asi/New.asi' = 'the new plugin' }

# An update takes out what the last version had and the new one doesn't: here all of it, for an .asi with a new name
$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
[IO.File]::WriteAllText("$r\$mods\scripts\demo\store.json", 'saved')
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
$env:FAKE_VICERPF_EXIT = '1'
try { Invoke-Install $r (@('-Mod', $renamed) + $pkg) } finally { $env:FAKE_VICERPF_EXIT = '0' }
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's update: data vicerpf can't take out stays in the record" 1 '.' ($rec.data -eq 'demo-data')
Remove-Item -LiteralPath $r -Recurse -Force
$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
[IO.File]::WriteAllText("$r\$mods\scripts\demo\store.json", 'saved')
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
Invoke-Install $r (@('-Mod', $renamed, '-DryRun') + $pkg)
Assert-Run "a package's update: a dry run says what would go and takes nothing out" 0 "^  Demo\.asi +would be removed: the new version doesn't have it$" `
    ((Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\scripts\demo\main.lua") -and -not (Test-Path "$t\vicerpf\calls.txt"))
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
$calls = if (Test-Path "$t\vicerpf\calls.txt") { [IO.File]::ReadAllText("$t\vicerpf\calls.txt") } else { '' }
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's update: the plugin the new version doesn't have goes" 0 "^  Demo\.asi +removed: the new version doesn't have it$" `
    (-not (Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\New.asi") -and "$($rec.asi.file)" -eq 'New.asi')
Assert-Run "a package's update: the Lua part the new version doesn't have goes to ViceHook-backup" 0 "^  scripts\\demo +moved to .*: the new version doesn't have it$" `
    (-not (Test-Path "$r\$mods\scripts\demo") -and -not $rec.scripts -and
     (Get-ChildItem (Join-Path (Split-Path "$r\$mods") 'ViceHook-backup\scripts-demo-*\store.json')))
Assert-Run "a package's update: the data the new version doesn't have goes through vicerpf" 0 '^  data +removed by vicerpf \(demo-data\)$' `
    ($calls -match '(?m)^mod uninstall .* demo-data --mods ' -and -not $rec.data)

# An update that can't put all of its files in leaves the last version's, and the next run finishes it
$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
[IO.File]::WriteAllText("$r\$mods\New.asi", 'in the way')
(Get-Item -LiteralPath "$r\$mods\New.asi").IsReadOnly = $true
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's update whose plugin can't be written: the last version's parts stay, here and in the record" 1 "^  What the last version had and this one doesn't stays" `
    ((Test-Path "$r\$mods\Demo.asi") -and (Test-Path "$r\$mods\scripts\demo\main.lua") -and -not (Test-Path "$t\vicerpf\calls.txt") -and
     "$($rec.asi.file)" -eq 'Demo.asi' -and $rec.scripts -and $rec.data -eq 'demo-data')
(Get-Item -LiteralPath "$r\$mods\New.asi").IsReadOnly = $false
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's update run again once it can: the last version's parts go" 0 "^  Demo\.asi +removed: the new version doesn't have it$" `
    (-not (Test-Path "$r\$mods\Demo.asi") -and -not (Test-Path "$r\$mods\scripts\demo") -and "$($rec.asi.file)" -eq 'New.asi' -and -not $rec.data)
$r = New-Tree
Invoke-Install $r (@('-Mod', $full, '-MinFreeGB', '0') + $pkg)
Remove-Item -LiteralPath "$t\vicerpf\calls.txt" -ErrorAction SilentlyContinue
$otherData = New-Zip "$t\other-data.zip" @{ 'vicemod.json' = $next; 'data/vicerpf-mod.json' = '{"name": "other-data", "version": "2.0.0"}'; 'data/common.rpf/a.txt' = 'a' }
Invoke-Install $r (@('-Mod', $otherData, '-MinFreeGB', '1000000') + $pkg)
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's update with no room for its data: the last version's plugin, Lua part and data stay" 1 '^  data +NOT installed: \d+ GB free' `
    (-not (Test-Path "$t\vicerpf\calls.txt") -and $rec.data -eq 'demo-data' -and (Test-Path "$r\$mods\Demo.asi") -and
     "$($rec.asi.file)" -eq 'Demo.asi' -and $rec.scripts -and (Test-Path "$r\$mods\scripts\demo\main.lua"))

# A plugin turned off goes too, and one the player changed stays
$r = New-Tree
$twoAsi = New-Zip "$t\two-asi.zip" @{ 'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'; 'asi/Other.asi' = 'the other plugin' }
Invoke-Install $r (@('-Mod', $twoAsi) + $pkg)
Rename-Item -LiteralPath "$r\$mods\Demo.asi" 'Demo.asi.off'
[IO.File]::WriteAllText("$r\$mods\Other.asi", 'changed by the player')
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
Assert-Run "a package's update: an old plugin that is turned off goes, a changed one stays" 0 "^  Other\.asi +kept: the new version doesn't have it, but it changed since the package put it there$" `
    (-not (Test-Path "$r\$mods\Demo.asi.off") -and [IO.File]::ReadAllText("$r\$mods\Other.asi") -eq 'changed by the player')

# A file two packages have stays until the last of them goes
$r = New-Tree
$both1 = New-Zip "$t\both1.zip" @{ 'vicemod.json' = $manifest; 'asi/Demo.asi' = 'the demo plugin'; 'asi/Both.dll' = 'the same library' }
$both2 = New-Zip "$t\both2.zip" @{ 'vicemod.json' = $manifest.Replace('"demo"', '"two"'); 'asi/Two.asi' = 'the second plugin'; 'asi/Both.dll' = 'the same library' }
Invoke-Install $r (@('-Mod', $both1) + $pkg)
Invoke-Install $r (@('-Mod', $both2) + $pkg)
Assert-Run 'two packages with the same file: both are listed' 0 '.' ((Test-Path "$r\$mods\ViceHook-mods\demo.json") -and (Test-Path "$r\$mods\ViceHook-mods\two.json"))
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
Assert-Run 'two packages with the same file: an update of one that drops it keeps it' 0 '^  Both\.dll +kept: two has it too$' `
    ((Test-Path "$r\$mods\Both.dll") -and -not (Test-Path "$r\$mods\Demo.asi"))
Invoke-Install $r (@('-Mod', $both1) + $pkg)
Invoke-Install $r (@('-RemoveMod', 'demo') + $pkg)
Assert-Run 'two packages with the same file: -RemoveMod of one keeps it' 0 '^  Both\.dll +kept: two has it too$' `
    ((Test-Path "$r\$mods\Both.dll") -and -not (Test-Path "$r\$mods\Demo.asi"))
Invoke-Install $r (@('-RemoveMod', 'two') + $pkg)
Assert-Run 'two packages with the same file: it goes with the last one' 0 '^  Both\.dll +removed$' (-not (Test-Path "$r\$mods\Both.dll"))
# Each with its own build of it: the one that is there goes with the last package, whichever that is
$both3 = New-Zip "$t\both3.zip" @{ 'vicemod.json' = $manifest.Replace('"demo"', '"two"'); 'asi/Two.asi' = 'the second plugin'; 'asi/Both.dll' = 'a newer library' }
foreach ($order in @('two', 'demo'), @('demo', 'two')) {
    $r = New-Tree
    Invoke-Install $r (@('-Mod', $both1) + $pkg)
    Invoke-Install $r (@('-Mod', $both3) + $pkg)
    Invoke-Install $r (@('-RemoveMod', $order[0]) + $pkg)
    Assert-Run "two builds of the same file: -RemoveMod $($order[0]) keeps it" 0 "^  Both\.dll +kept: $($order[1]) has it too$" (Test-Path "$r\$mods\Both.dll")
    Invoke-Install $r (@('-RemoveMod', $order[1]) + $pkg)
    Assert-Run "two builds of the same file: it goes with $($order[1])" 0 '^  Both\.dll +removed$' (-not (Test-Path "$r\$mods\Both.dll"))
}
$r = New-Tree
Invoke-Install $r (@('-Mod', $both1) + $pkg)
Invoke-Install $r (@('-Mod', $both2) + $pkg)
Invoke-Install $r (@('-RemoveMod', 'demo,two', '-DryRun') + $pkg)
Assert-Run 'two packages with the same file: -DryRun of both says it goes' 0 '^  Both\.dll +would be removed$' (Test-Path "$r\$mods\Both.dll")

$r = New-Tree
Invoke-Install $r @('-Mod', $looseZip, '-NoPrompt', '-GameProcess', 'no-such-game')
Invoke-Install $r (@('-Mod', $renamed) + $pkg)
Assert-Run "a package's update: the loose files go when the new version has none" 0 "^  loose\\demo +2 of the last version's files removed: the new version doesn't have them$" `
    (-not (Test-Path "$r\$mods\loose\demo"))

# A plugin turned off after the install: an update keeps it off and still knows it, so -RemoveMod takes it out
$r = New-Tree
Invoke-Install $r (@('-Mod', $asiOnly) + $pkg)
Rename-Item -LiteralPath "$r\$mods\Demo.asi" 'Demo.asi.off'
Invoke-Install $r (@('-Mod', $asiOnly) + $pkg)
$rec = [IO.File]::ReadAllText("$r\$mods\ViceHook-mods\demo.json") | ConvertFrom-Json
Assert-Run "a package's plugin turned off: an update keeps it off and in the record" 0 '^  Demo\.asi +kept off' `
    ((Test-Path "$r\$mods\Demo.asi.off") -and -not (Test-Path "$r\$mods\Demo.asi") -and "$($rec.asi.file)" -eq 'Demo.asi')
Invoke-Install $r (@('-RemoveMod', 'demo') + $pkg)
Assert-Run '-RemoveMod takes out a plugin that is turned off' 0 '^  Demo\.asi\.off +removed$' (-not (Test-Path "$r\$mods\Demo.asi.off"))

# The vicerpf a package's data\ goes through: -Update puts the new one in %LOCALAPPDATA%\ViceHook\vicerpf and leaves the
# folder of the player's install.bat alone, so the newer of the two is used. Stand-ins with a version that log their calls.
$csc = "$env:SystemRoot\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
function New-Vicerpf([string]$version, [string]$to) {
    New-Item -ItemType Directory -Force -Path $to | Out-Null
    [IO.File]::WriteAllText("$t\vicerpf.cs", "[assembly: System.Reflection.AssemblyFileVersion(`"$version`")] class P { static void Main(string[] a) {
        System.IO.File.AppendAllText(System.AppDomain.CurrentDomain.BaseDirectory + `"ran.txt`", string.Join(`" `", a)); } }")
    # Windows can hold the last case's exe for a moment after it ended. An old stand-in must never take the new one's place.
    for ($try = 1; $true; $try++) {
        $said = & $csc /nologo "/out:$to\vicerpf.exe" "$t\vicerpf.cs"
        if ($LASTEXITCODE -eq 0) { break }
        if ($try -ge 20) { throw "the stand-in vicerpf.exe $version was not built: $said" }
        Start-Sleep -Milliseconds 500
    }
    [IO.File]::WriteAllText("$to\vicerpf_mods.dll", "the loader of $version")
}
$ps1 = "$t\player\install.ps1"
Put "$repo\installer\install.ps1" $ps1
$beside = "$t\player\vicerpf"
$given = "$t\given"
New-Vicerpf '0.9.10' $given
$path = $env:PATH
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"  # no vicerpf on it
try {
    foreach ($c in @(
        @{ what = 'after an update: the new one, not the old one beside install.bat'; old = '0.9.9'; new = '0.9.10'; used = 'home' }
        @{ what = 'a newer one beside install.bat is used'; old = '0.9.10'; new = '0.9.9'; used = 'beside' }
        @{ what = 'the same version in both: the one beside install.bat'; old = '0.9.9'; new = '0.9.9'; used = 'beside' }
        @{ what = '-Vicerpf wins over both'; old = '0.9.9'; new = '0.9.10'; used = 'given'; more = @('-Vicerpf', "$given\vicerpf.exe") })) {
        $r = New-Tree
        $at = @{ home = "$r\LocalAppData\ViceHook\vicerpf"; beside = $beside; given = $given }
        Remove-Item -LiteralPath "$beside\ran.txt", "$given\ran.txt" -ErrorAction SilentlyContinue
        New-Vicerpf $c.old $beside
        New-Vicerpf $c.new "$t\vicerpf"  # beside bin\, as in the release zip: the install copies it
        Invoke-Install $r @() $ps1
        Invoke-Install $r (@('-Mod', $full, '-GameDir', $game, '-MinFreeGB', '0', '-NoPrompt', '-GameProcess', 'no-such-game') + @($c.more | Where-Object { $_ })) $ps1
        $ran = @($at.Keys | Where-Object { Test-Path "$($at[$_])\ran.txt" })
        Assert-Run "vicerpf: $($c.what)" 0 '^  data +installed by vicerpf ' ("$ran" -eq $c.used -and
            [IO.File]::ReadAllText("$r\$mods\vicerpf_mods.dll") -eq [IO.File]::ReadAllText("$($at[$c.used])\vicerpf_mods.dll"))
    }
} finally { $env:PATH = $path }

# A vicerpf in %LOCALAPPDATA%\ViceHook\vicerpf that is newer than the zip's stays, and an older one is replaced. The
# newer one's loader is replaced only when it is an older one of ours: a stand-in called 0.0.1 in this copy's table.
$oldLoader = 'the loader of 0.10.0'
$ownLoader = "$t\own-loader.dll"
[IO.File]::WriteAllText($ownLoader, $oldLoader)
$text = [IO.File]::ReadAllText("$repo\installer\install.ps1")
[IO.File]::WriteAllText($ps1, $text.Replace('$oldLoaders = @{', "`$oldLoaders = @{`n    '$((Get-Hash $ownLoader).Replace('-', ''))' = '0.0.1'"))
Remove-Item -LiteralPath $beside -Recurse -Force
New-Vicerpf '0.9.10' "$t\vicerpf"
$r = New-Tree
$home2 = "$r\LocalAppData\ViceHook\vicerpf"
$is = { param($exe, $loader) (Get-Hash "$home2\vicerpf.exe") -eq $exe -and [IO.File]::ReadAllText("$home2\vicerpf_mods.dll") -eq $loader }
$zipExe = Get-Hash "$t\vicerpf\vicerpf.exe"
New-Vicerpf '0.9.9' $home2
Invoke-Install $r @() $ps1
Assert-Run 'vicerpf: an older one is replaced' 0 '^vicerpf copied to ' (& $is $zipExe 'the loader of 0.9.10')
New-Vicerpf '0.10.0' $home2
$own = Get-Hash "$home2\vicerpf.exe"
Put $dummy "$home2\mine.txt"
Invoke-Install $r @('-DryRun') $ps1
Assert-Run 'vicerpf: a dry run says that a newer one is kept' 0 '^vicerpf in .*: kept, 0\.10\.0 is newer ' ((& $is $own $oldLoader) -and [bool]($out -match 'vicerpf_mods\.dll in .*: would be replaced \(was 0\.0\.1\)'))
Invoke-Install $r @() $ps1
Assert-Run 'vicerpf: a newer one is kept, its older loader is replaced' 0 '^vicerpf_mods\.dll in .*ViceHook\\vicerpf: replaced \(was 0\.0\.1\)$' `
    ((& $is $own 'the loader of 0.9.10') -and (Test-Path "$home2\mine.txt") -and -not @($out -match '^vicerpf copied to ').Count)
[IO.File]::WriteAllText("$home2\vicerpf_mods.dll", 'a loader of their own')
Invoke-Install $r @() $ps1
Assert-Run "vicerpf: a newer one is kept with a loader this installer doesn't know" 0 '^vicerpf in .*: kept, 0\.10\.0 is newer ' (& $is $own 'a loader of their own')
}

if ($Part -eq 'others') {
# D7: other launchers' packages. Keystone's mod.json and VISE's mods.json put their plugin in; what ViceHook can't run
# (a Luau mod, a Keystone script or framework, files beside the plugin) is refused with why.
$ks = '{"spec": 1, "id": "someone.horn", "name": "Horn", "version": "1.0.0", "kind": "plugin", "framework": {"id": "vicehook"}, "entry": "plugins/Horn.asi", "builds": ["*"]}'
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\ks.zip" @{ 'mod.json' = $ks; 'plugins/Horn.asi' = 'the horn plugin'; 'README.md' = 'about' })) + $pkg)
Assert-Run "Keystone mod.json: a ViceHook plugin's entry goes into the mods folder" 0 '^  Horn\.asi +added' `
    ((Test-Path "$r\$mods\Horn.asi") -and (Test-Path "$r\$mods\ViceHook-mods\someone_horn.json"))
$ksShvi = $ks.Replace('"vicehook"', '"scripthook-vi"').Replace('plugins/Horn.asi', 'Horn.asi')
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\ks-folder.zip" @{ 'someone.horn/mod.json' = $ksShvi; 'someone.horn/Horn.asi' = 'the horn plugin' })) + $pkg)
Assert-Run 'Keystone mod.json in a folder of its own: a ScriptHook VI plugin goes in too' 0 '^  Horn\.asi +added' (Test-Path "$r\$mods\Horn.asi")
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\ks-script.zip" @{ 'mod.json' = $ks.Replace('"plugin"', '"script"').Replace('"vicehook"', '"vise"').Replace('plugins/Horn.asi', 'main.luau'); 'main.luau' = 'print(1)' })) + $pkg)
Assert-Run 'Keystone mod.json: a VISE script is refused, with why' 1 'is a script for vise, and ViceHook runs only Lua scripts' (-not (Test-Path "$r\$mods\main.luau"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\ks-native.zip" @{ 'mod.json' = $ks.Replace('"vicehook"', '"native"'); 'plugins/Horn.asi' = 'x' })) + $pkg)
Assert-Run "Keystone mod.json: a native plugin (Keystone's loader) is refused" 1 "needs Keystone's own loader" (-not (Test-Path "$r\$mods\Horn.asi"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\ks-extra.zip" @{ 'mod.json' = $ks; 'plugins/Horn.asi' = 'x'; 'plugins/Horn/sound.wav' = 'y' })) + $pkg)
Assert-Run 'Keystone mod.json: files beside the plugin are not left behind: refused' 1 'is beside the plugin, and this installer places only the plugin' (-not (Test-Path "$r\$mods\Horn.asi"))
$viseJson = '{"schema": "vise.mod_package.v1", "id": "car-shop", "name": "Car Shop", "version": "2.0.0", "type": "plugin", "files": ["plugins/CarShop.asi"]}'
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise.zip" @{ 'mods.json' = $viseJson; 'plugins/CarShop.asi' = 'the shop plugin' })) + $pkg)
Assert-Run "VISE mods.json: a plugin goes into the mods folder" 0 '^  CarShop\.asi +added' (Test-Path "$r\$mods\CarShop.asi")
# A Luau mod in mods.json: its scripts/*.luau and scripts/lib/*.luau go into scripts\ for ViceLuau, and -RemoveMod
# takes them out; a .luau file outside scripts/ is refused
$luauJson = $viseJson.Replace('"plugin"', '"luau"').Replace('["plugins/CarShop.asi"]', '["scripts/shop.luau", "scripts/lib/shop_math.luau"]')
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise-luau.zip" @{ 'mods.json' = $luauJson; 'scripts/shop.luau' = 'vise.log("shop")'; 'scripts/lib/shop_math.luau' = 'return {}'; 'README.md' = 'about' })) + $pkg)
Assert-Run 'VISE mods.json: a Luau mod goes into scripts\ for ViceLuau' 0 '^  scripts +2 of 2 files written' `
    ((Test-Path "$r\$mods\scripts\shop.luau") -and (Test-Path "$r\$mods\scripts\lib\shop_math.luau") -and (Test-Path "$r\$mods\ViceHook-mods\car-shop.json"))
Invoke-Install $r @('-RemoveMod', 'car-shop', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'VISE mods.json: -RemoveMod takes the Luau mod out' 0 '.' (-not (Test-Path "$r\$mods\scripts\shop.luau") -and -not (Test-Path "$r\$mods\scripts\lib\shop_math.luau"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise-luau-out.zip" @{ 'mods.json' = $luauJson.Replace('scripts/shop.luau', 'shop.luau'); 'shop.luau' = 'x'; 'scripts/lib/shop_math.luau' = 'y' })) + $pkg)
Assert-Run 'VISE mods.json: a .luau file outside scripts/ is refused' 1 'shop\.luau is not a scripts/<name>\.luau or scripts/lib/<name>\.luau' (-not (Test-Path "$r\$mods\scripts"))

# Two Luau mods with their own builds of the same lib file
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\luau-a.zip" @{ 'mods.json' = $luauJson; 'scripts/shop.luau' = 'a'; 'scripts/lib/shop_math.luau' = 'return 1' })) + $pkg)
Invoke-Install $r (@('-Mod', (New-Zip "$t\luau-b.zip" @{ 'mods.json' = $luauJson.Replace('"car-shop"', '"boat-shop"').Replace('shop.luau', 'boats.luau'); 'scripts/boats.luau' = 'b'; 'scripts/lib/shop_math.luau' = 'return 2' })) + $pkg)
Invoke-Install $r (@('-RemoveMod', 'boat-shop') + $pkg)
Assert-Run 'two Luau mods with the same lib file: -RemoveMod of one keeps it' 0 '^  scripts +1 file removed, 1 kept \(another mod has them too\)$' (Test-Path "$r\$mods\scripts\lib\shop_math.luau")
Invoke-Install $r (@('-RemoveMod', 'car-shop') + $pkg)
Assert-Run 'two Luau mods with the same lib file: it goes with the last one' 0 '^  scripts +2 files removed$' (-not (Test-Path "$r\$mods\scripts\lib\shop_math.luau"))

# VISE's one-folder package (vise.mod.json, docs/modding-guide.md): a made-up one. The folder goes to packages\<id>\
# for ViceLuau, its listed .asi into the mods folder, its .so stays out; -RemoveMod takes it all out. An id that isn't
# the folder's name and a plugin named like one of VISE's bridges are refused
$oneJson = '{"schema": "vise.mod.v1", "id": "vise_trailer", "name": "Trailer", "version": "0.4.4", "entry": "scripts/main.luau", "plugins": ["plugins/trailer-cash.asi", "plugins/libtrailer-cash.so"], "load_order": 0}'
$oneFiles = @{ 'vise_trailer/vise.mod.json' = $oneJson; 'vise_trailer/scripts/main.luau' = 'local c = require("@/core")'
    'vise_trailer/scripts/lib/core.luau' = 'return {}'; 'vise_trailer/assets/logo.png' = 'png'; 'vise_trailer/plugins/trailer-cash.asi' = 'the cash plugin'
    'vise_trailer/plugins/libtrailer-cash.so' = 'for Linux' }
$r = New-Tree; $pk = "$r\$mods\packages\vise_trailer"
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise-folder.zip" $oneFiles)) + $pkg)
Assert-Run 'vise.mod.json: the package goes to packages\<id>\, its .asi into the mods folder' 0 '^  trailer-cash\.asi +added' `
    ((Test-Path "$r\$mods\trailer-cash.asi") -and (Test-Path "$pk\vise.mod.json") -and (Test-Path "$pk\scripts\main.luau") -and
     (Test-Path "$pk\scripts\lib\core.luau") -and (Test-Path "$pk\assets\logo.png") -and -not (Test-Path "$pk\plugins") -and
     (Test-Path "$r\$mods\ViceHook-mods\vise_trailer.json"))
Invoke-Install $r @('-RemoveMod', 'vise_trailer', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'vise.mod.json: -RemoveMod takes the package and its plugin out' 0 '.' `
    (-not (Test-Path "$r\$mods\trailer-cash.asi") -and -not (Test-Path "$pk\scripts\main.luau") -and -not (Test-Path "$pk\vise.mod.json"))
$r = New-Tree
$wrong = @{}; foreach ($k in $oneFiles.Keys) { $wrong[$k.Replace('vise_trailer/', 'other_name/')] = $oneFiles[$k] }
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise-folder-wrong.zip" $wrong)) + $pkg)
Assert-Run "vise.mod.json: an id that isn't the folder's name is refused" 1 "the folder is other_name and vise\.mod\.json's id is vise_trailer" (-not (Test-Path "$r\$mods\packages"))
$r = New-Tree
$bridge = @{}; foreach ($k in $oneFiles.Keys) { $bridge[$k.Replace('trailer-cash', 'vise-menu')] = $oneFiles[$k].Replace('trailer-cash', 'vise-menu') }
Invoke-Install $r (@('-Mod', (New-Zip "$t\vise-folder-bridge.zip" $bridge)) + $pkg)
Assert-Run "vise.mod.json: a plugin named like a VISE bridge is refused" 1 "has the name of one of VISE's own bridges" (-not (Test-Path "$r\$mods\vise-menu.asi"))

# VISE's .vmod (vise.vmod.v1): a made-up package. Its plugins/ goes in once every file's SHA-256 is the listed one; a
# Luau script, a wrong hash, and Nerr's .vmod (same name, no vmod.json of VISE's) are refused
function Get-TextSha([string]$text) { [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($text))).Replace('-', '').ToLower() }
function New-Vmod([string]$path, [hashtable]$payload, [hashtable]$hashes = @{}) {
    $files = [ordered]@{}
    foreach ($k in $payload.Keys) { $files[$k] = if ($hashes[$k]) { $hashes[$k] } else { Get-TextSha $payload[$k] } }
    $doc = [ordered]@{ schema = 'vise.vmod.v1'; id = 'night-taxi'; name = 'Night Taxi'; version = '1.2.0'; author = 'someone'; min_vise_version = '0.8.0'; depends = @(); files = $files }
    $entries = @{ 'vmod.json' = ($doc | ConvertTo-Json -Depth 3) }
    foreach ($k in $payload.Keys) { $entries[$k] = $payload[$k] }
    New-Zip $path $entries
}
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Vmod "$t\taxi.vmod" @{ 'plugins/NightTaxi.asi' = 'the taxi plugin' })) + $pkg)
Assert-Run "VISE .vmod: its plugin goes into the mods folder" 0 '^  NightTaxi\.asi +added' `
    ((Test-Path "$r\$mods\NightTaxi.asi") -and (Test-Path "$r\$mods\ViceHook-mods\night-taxi.json"))
Invoke-Install $r @('-RemoveMod', 'night-taxi', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run "VISE .vmod: -RemoveMod takes it out" 0 '^  NightTaxi\.asi +removed' (-not (Test-Path "$r\$mods\NightTaxi.asi"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Vmod "$t\taxi-hash.vmod" @{ 'plugins/NightTaxi.asi' = 'the taxi plugin' } @{ 'plugins/NightTaxi.asi' = '0' * 64 })) + $pkg)
Assert-Run "VISE .vmod: a file whose SHA-256 isn't the listed one is refused" 1 "NightTaxi\.asi's SHA-256 is not the one vmod\.json gives" (-not (Test-Path "$r\$mods\NightTaxi.asi"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Vmod "$t\taxi-luau.vmod" @{ 'plugins/NightTaxi.asi' = 'x'; 'scripts/night-taxi/main.luau' = 'print(1)' })) + $pkg)
Assert-Run "VISE .vmod: a Luau script is refused, with why" 1 "is a Luau script, which needs VISE's Luau runtime" (-not (Test-Path "$r\$mods\NightTaxi.asi"))
$r = New-Tree
Invoke-Install $r (@('-Mod', (New-Zip "$t\nerr.vmod" @{ 'manifest.json' = '{"name": "Nerr mod"}'; 'mod.asi' = 'x' })) + $pkg)
Assert-Run "Nerr's .vmod (no VISE vmod.json): refused" 1 "is a \.vmod that isn't VISE's" (-not (Test-Path "$r\$mods\mod.asi"))
[IO.File]::WriteAllText("$t\nerr2.vmod", 'not a zip at all')
Invoke-Install $r (@('-Mod', "$t\nerr2.vmod") + $pkg)
Assert-Run "Nerr's .vmod that isn't a zip: refused" 1 "is a \.vmod that isn't VISE's"
}

if ($Part -eq 'records') {
# G1: what an install placed is recorded; -Doctor, -Toggle, -Uninstall read it; a failed step puts the others back;
# -Update checks the download's SHA-256 first.
$rec = "$mods\ViceHook-installed.json"
$r = New-Tree
Invoke-Install $r
$list = if (Test-Path "$r\$rec") { [IO.File]::ReadAllText("$r\$rec") | ConvertFrom-Json }
Assert-Run 'record: ViceHook-installed.json lists both files with their SHA-256' 0 '^  ViceHook\.dll +added$' `
    ($list -and @($list.files).Count -eq 2 -and @($list.files | Where-Object { $_.file -eq 'ViceHook.dll' })[0].sha256 -eq $mine.Replace('-', ''))
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: a fresh install has no problems' 0 '^No problems found\.$'
Put $newer "$r\$mods\ViceHook - Copy.dll"
Put $dummy "$r\$mods\xinput1_4.dll"
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: a second ViceHook and the loader in mods are problems' 1 '^2 problem\(s\) found: see above\.$' `
    (@($script:out -match '^  PROBLEM ViceHook - Copy\.dll').Count -eq 1)
Remove-Item -LiteralPath "$r\$mods\ViceHook - Copy.dll", "$r\$mods\xinput1_4.dll"
Invoke-Install $r @('-Toggle', 'ViceMenu.asi')
Assert-Run '-Toggle: ViceMenu.asi turned off' 0 '^  ViceMenu\.asi +turned off \(ViceMenu\.asi\.off\)$' `
    ((Test-Path "$r\$vm.off") -and -not (Test-Path "$r\$vm"))
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: a turned-off ViceMenu.asi is said, not a problem' 0 '^  ok +ViceMenu\.asi +turned off$'
# B33: a plugin's manifest. One asks for an export ViceHook hasn't, a newer ViceHook and a tool that isn't there; one
# asks only for what is there; a manifest with no .asi beside it is skipped.
Put $dummy "$r\$mods\Needs.asi"
[IO.File]::WriteAllText("$r\$mods\Needs.manifest.ini", "[plugin]`r`nmin_vicehook = 99.0.0`r`nexports = scriptRegister, noSuchExport`r`ntools = no-such-tool.exe`r`n")
Put $dummy "$r\$mods\Fine.asi"
[IO.File]::WriteAllText("$r\$mods\Fine.manifest.ini", "[plugin]`r`nmin_vicehook = 0.1.0`r`nexports = scriptRegister`r`n")
[IO.File]::WriteAllText("$r\$mods\Alone.manifest.ini", "[plugin]`r`nexports = noSuchExport`r`n")
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: a plugin whose manifest needs a missing export, a newer ViceHook and a missing tool is a problem, with each reason' 1 `
    "^  PROBLEM Needs\.asi +won't load: it needs ViceHook 99\.0\.0 or newer \(this is [0-9.]+\); it needs the export noSuchExport, which this ViceHook doesn't have; it needs no-such-tool\.exe, which isn't here" `
    ((@($script:out -match '^  ok +Fine\.asi +has what its manifest needs$').Count -eq 1) -and -not ($script:out -match 'Alone'))
Remove-Item -LiteralPath "$r\$mods\Needs.asi", "$r\$mods\Needs.manifest.ini", "$r\$mods\Fine.asi", "$r\$mods\Fine.manifest.ini", "$r\$mods\Alone.manifest.ini"
Invoke-Install $r @('-Toggle', 'ViceMenu.asi')
Assert-Run '-Toggle: and back on' 0 '^  ViceMenu\.asi +turned on$' ((Test-Path "$r\$vm") -and -not (Test-Path "$r\$vm.off"))
Invoke-Install $r @('-Toggle', '..\x.asi')
Assert-Run '-Toggle: a path is refused' 1 'is not a \.asi or \.dll file name$'
[IO.File]::WriteAllText("$r\$mods\ViceMenu.ini", "[menu]`r`ngod=1`r`n")
[IO.File]::AppendAllText("$r\$vm", 'changed')
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: the recorded ViceHook.dll removed' 0 '^  ViceHook\.dll +removed$' (-not (Test-Path "$r\$vh"))
Assert-Run '-Uninstall: a file changed since is kept, so are the settings' 0 '^  ViceMenu\.asi +kept: it changed since' `
    ((Test-Path "$r\$vm") -and (Test-Path "$r\$mods\ViceMenu.ini"))
$listed = { if (Test-Path "$r\$rec") { @(([IO.File]::ReadAllText("$r\$rec") | ConvertFrom-Json).files | ForEach-Object { $_.file } | Sort-Object) -join ' ' } else { '' } }
Assert-Run '-Uninstall: the list stays, with only the changed file' 0 '.' ((& $listed) -eq 'ViceMenu.asi')
Invoke-Install $r @('-Uninstall', '-DryRun')
Assert-Run '-Uninstall, dry run: the list stays' 0 '^  ViceMenu\.asi +kept: it changed since' ((& $listed) -eq 'ViceMenu.asi')
Remove-Item -LiteralPath "$r\$vm"
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: run again once the changed file is gone, it finishes' 0 '^  ViceMenu\.asi +already gone$' `
    (-not (Test-Path "$r\$rec") -and (Test-Path "$r\$mods\ViceMenu.ini"))

# Files turned off during an update: the older version stays in the list, and -Uninstall takes it out by the list. The
# older release has a ViceHook.dll of its own, so the list has to name the right one of the two.
$both = "$t\twobins"
$pairs = { if (Test-Path "$r\$rec") { @(([IO.File]::ReadAllText("$r\$rec") | ConvertFrom-Json).files | ForEach-Object { "$($_.file)=$($_.sha256)" } | Sort-Object) -join ' ' } else { '' } }
$pair = { param($v, $n) "$n=" + (Get-Hash "$both\$v\bin\$n").Replace('-', '') }
foreach ($v in 'old', 'new') {
    New-Item -ItemType Directory -Force -Path "$both\$v\bin" | Out-Null
    Copy-Item -LiteralPath "$bin\ViceHook.dll", "$bin\ViceMenu.asi" -Destination "$both\$v\bin"
    foreach ($n in 'ViceLuau.asi', 'ViceLua.asi') { [IO.File]::WriteAllText("$both\$v\bin\$n", "$n, $v") }
}
[IO.File]::AppendAllText("$both\old\bin\ViceHook.dll", 'old')
$left = { @(Get-ChildItem -LiteralPath "$r\$mods" -Recurse -File | ForEach-Object { $_.Name } | Sort-Object) -join ' ' }
$mainBin = $bin
$r = New-Tree @{ "$mods\Mine.asi.off" = $dummy }
try {
    $bin = "$both\old\bin"
    Invoke-Install $r
    Move-Item -LiteralPath "$r\$mods\ViceLuau.asi" -Destination "$r\$mods\ViceLuau.asi.off"
    Move-Item -LiteralPath "$r\$mods\ViceLua.asi" -Destination "$r\$mods\ViceLua.asi.disabled"
    $bin = "$both\new\bin"
    Invoke-Install $r
} finally { $bin = $mainBin }
Assert-Run 'turned off, then an update: the list names every file, each with the SHA-256 of the one that is there' 1 '^  ViceLuau\.asi +is turned off here' `
    ((& $pairs) -eq (@((& $pair 'new' 'ViceHook.dll'), (& $pair 'old' 'ViceLua.asi'), (& $pair 'old' 'ViceLuau.asi'), (& $pair 'new' 'ViceMenu.asi')) -join ' '))
Invoke-Install $r @('-Uninstall')
Assert-Run 'turned off, then an update: -Uninstall leaves no file of ours, and what is not listed' 0 '^  ViceLuau\.asi\.off +removed$' `
    ((& $left) -eq 'Mine.asi.off')

# The same with the turned-off file edited: kept, still listed, and taken out of the list once it is gone
$r = New-Tree
try {
    $bin = "$both\old\bin"
    Invoke-Install $r
    Move-Item -LiteralPath "$r\$mods\ViceLuau.asi" -Destination "$r\$mods\ViceLuau.asi.off"
    [IO.File]::AppendAllText("$r\$mods\ViceLuau.asi.off", ' edited')
    $bin = "$both\new\bin"
    Invoke-Install $r
} finally { $bin = $mainBin }
Invoke-Install $r @('-Uninstall')
Assert-Run 'turned off and edited: -Uninstall keeps it and still lists it' 0 '^  ViceLuau\.asi\.off +kept: it changed since' `
    ((& $left) -eq 'ViceHook-installed.json ViceLuau.asi.off' -and (& $listed) -eq 'ViceLuau.asi')
Remove-Item -LiteralPath "$r\$mods\ViceLuau.asi.off"
Invoke-Install $r @('-Uninstall')
Assert-Run 'turned off and edited: once it is gone, -Uninstall takes the list out too' 0 '^  ViceLuau\.asi +already gone$' ((& $left) -eq '')

# Our older copy turned off, and the same file put back on beside it before the update: two SHA-256s for one name
$r = New-Tree
try {
    $bin = "$both\old\bin"
    Invoke-Install $r
    Copy-Item -LiteralPath "$r\$mods\ViceLuau.asi" -Destination "$r\$mods\ViceLuau.asi.off"
    [IO.File]::WriteAllText("$r\$mods\ViceLuau.asi", 'ViceLuau.asi, new')
    $bin = "$both\new\bin"
    Invoke-Install $r
} finally { $bin = $mainBin }
$twice = & $pairs
Invoke-Install $r @('-Doctor')
Assert-Run 'one file on and an older one of ours off: -Doctor does not call it changed' 0 '^  ok +ViceLuau\.asi\.off +turned off$' (-not ($out -match 'changed since'))
Invoke-Install $r @('-Uninstall')
Assert-Run 'one file on and an older one of ours off: both are listed, and -Uninstall takes both' 0 '^  ViceLuau\.asi\.off +removed$' `
    ((& $left) -eq '' -and $twice.Contains((& $pair 'old' 'ViceLuau.asi')) -and $twice.Contains((& $pair 'new' 'ViceLuau.asi')))

# The list is written to a new file, then swapped in. A hard link keeps showing the old one: its text changes when it is
# written over.
$r = New-Tree
try {
    $bin = "$both\old\bin"
    Invoke-Install $r
    New-Item -ItemType HardLink -Path "$r\link.json" -Value "$r\$rec" | Out-Null
    $was = & $pairs
    $text = [IO.File]::ReadAllText("$r\link.json")
    $bin = "$both\new\bin"
    Invoke-Install $r
} finally { $bin = $mainBin }
Assert-Run 'the list: an update never writes over the old one, and leaves no second file' 0 '^  ViceLuau\.asi +' `
    ([IO.File]::ReadAllText("$r\link.json") -eq $text -and (& $pairs) -ne $was -and (& $pairs).Contains((& $pair 'new' 'ViceHook.dll')) -and -not (Test-Path "$r\$rec.new"))

Assert-Run 'an update: a file from the last install is not called unofficial' 0 '^  ViceLuau\.asi +replaced: it came from an earlier install; backup: ' `
    (-not ($out -match '^  ViceLuau\.asi +replaced: it was not an official build'))
[IO.File]::AppendAllText("$r\$mods\ViceLuau.asi", ' edited')
try { $bin = "$both\new\bin"; Invoke-Install $r } finally { $bin = $mainBin }
Assert-Run 'an update: a file changed since the last install is' 0 '^  ViceLuau\.asi +replaced: it was not an official build; backup: '

# What a write that stopped halfway leaves: nothing goes, and the list stays
$whole = [IO.File]::ReadAllText("$r\$rec")
foreach ($c in @(@('no bytes', ''), @('{}', '{}'), @('no files', '{ "version": "0.30.0", "files": [] }'), @('half a list', $whole.Substring(0, [int]($whole.Length / 2))))) {
    [IO.File]::WriteAllText("$r\$rec", $c[1])
    $was = & $left
    Invoke-Install $r @('-Uninstall')
    Assert-Run "a list with $($c[0]): -Uninstall says so, removes nothing and keeps the list" 1 "^  ViceHook-installed\.json can't be read: nothing removed$" `
        ((& $left) -eq $was -and [IO.File]::ReadAllText("$r\$rec") -eq $c[1])
}
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: half a list is a problem' 1 "^  PROBLEM ViceHook-installed\.json +can't be read"
Invoke-Install $r
Invoke-Install $r @('-Uninstall')
Assert-Run 'a list that could not be read: the next install writes a whole one, and -Uninstall works again' 0 '^  ViceHook\.dll +removed$' `
    (-not (Test-Path "$r\$rec") -and -not (Test-Path "$r\$vh"))

# A swap that stopped halfway can leave only the new list. ViceHook.dll is gone too, so only that file says the folder is ours.
foreach ($half in $false, $true) {
    $r = New-Tree
    Invoke-Install $r
    Move-Item -LiteralPath "$r\$rec" -Destination "$r\$rec.new"
    Remove-Item -LiteralPath "$r\$vh"
    if ($half) {
        $text = [IO.File]::ReadAllText("$r\$rec.new")
        [IO.File]::WriteAllText("$r\$rec.new", $text.Substring(0, [int]($text.Length / 2)))
        Invoke-Install $r @('-Uninstall')
        Assert-Run 'half of a new list and no old one: passed over, like no list' 0 '^  Nothing of ViceHook here' ((Test-Path "$r\$vm") -and -not (Test-Path "$r\$rec"))
        continue
    }
    Invoke-Install $r @('-Uninstall', '-DryRun')
    Assert-Run 'only the new list is left, dry run: it is read and stays where it is' 0 '^  ViceMenu\.asi +would be removed$' ((Test-Path "$r\$rec.new") -and -not (Test-Path "$r\$rec"))
    Invoke-Install $r @('-Uninstall')
    Assert-Run 'only the new list is left: -Uninstall goes by it and takes everything out' 0 '^  ViceMenu\.asi +removed$' ((& $left) -eq '')
}

# A list that also names a file outside the mods folder, with its right SHA-256: that file stays, and the rest goes
foreach ($c in @(@{ what = '..\'; line = { '..\beside.txt' }; at = "$mods\..\beside.txt" },
                 @{ what = 'C:\'; line = { "$r\whole.txt" }; at = 'whole.txt' },
                 @{ what = '\'; line = { "$r\rooted.txt".Substring(2) }; at = 'rooted.txt' })) {
    $r = New-Tree
    Invoke-Install $r
    $out1 = "$r\$($c.at)"
    [IO.File]::WriteAllText($out1, 'not from the installer')
    $doc = [IO.File]::ReadAllText("$r\$rec") | ConvertFrom-Json
    $doc.files = @([pscustomobject]@{ file = (& $c.line); sha256 = (Get-Hash $out1).Replace('-', '') }) + @($doc.files)
    [IO.File]::WriteAllText("$r\$rec", ($doc | ConvertTo-Json -Depth 3))
    $name = Split-Path $out1 -Leaf
    $passed = '^  ViceHook-installed\.json: 1 line names no file of this mods folder, passed over$'
    Invoke-Install $r @('-Uninstall', '-DryRun')
    Assert-Run "a list with a $($c.what) line: a dry run of -Uninstall says it is passed over" 0 $passed ((Test-Path "$r\$vh") -and -not ($out -match [regex]::Escape($name)))
    Invoke-Install $r @('-Uninstall')
    Assert-Run "a list with a $($c.what) line: -Uninstall passes over it and takes the rest out" 0 '^  ViceHook\.dll +removed$' `
        (($out -match $passed) -and (Test-Path -LiteralPath $out1) -and (& $left) -eq '' -and -not ($out -match [regex]::Escape($name)))
}

# Only such lines: -Uninstall and -Doctor say so. The list is a whole one, so not "can't be read"
$r = New-Tree
Invoke-Install $r
[IO.File]::WriteAllText("$r\$mods\..\beside.txt", 'not from the installer')
$text = @{ version = '0.30.0'; files = @(@{ file = '..\beside.txt'; sha256 = (Get-Hash "$r\$mods\..\beside.txt").Replace('-', '') }) } | ConvertTo-Json -Depth 3
[IO.File]::WriteAllText("$r\$rec", $text)
Invoke-Install $r @('-Uninstall')
Assert-Run 'a list with only files outside the mods folder: -Uninstall says that, removes nothing and keeps the list' 1 `
    '^  ViceHook-installed\.json names only files outside this mods folder: nothing removed$' `
    ((Test-Path "$r\$mods\..\beside.txt") -and (Test-Path "$r\$vh") -and [IO.File]::ReadAllText("$r\$rec") -eq $text)
Invoke-Install $r @('-Doctor')
Assert-Run '-Doctor: a list with only files outside the mods folder' 1 '^  PROBLEM ViceHook-installed\.json +names only files outside this mods folder'

# Two dots inside a name are a name like any other
$r = New-Tree
Invoke-Install $r
New-Item -ItemType Directory -Force -Path "$r\$mods\Kerosene" | Out-Null
[IO.File]::WriteAllText("$r\$mods\Kerosene\a..b.png", 'a picture')
$doc = [IO.File]::ReadAllText("$r\$rec") | ConvertFrom-Json
$doc.files = @($doc.files) + @([pscustomobject]@{ file = 'Kerosene\a..b.png'; sha256 = (Get-Hash "$r\$mods\Kerosene\a..b.png").Replace('-', '') })
[IO.File]::WriteAllText("$r\$rec", ($doc | ConvertTo-Json -Depth 3))
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: a file with two dots in its name goes too' 0 '^  Kerosene\\a\.\.b\.png +removed$' (-not (Test-Path "$r\$mods\Kerosene") -and -not ($out -match 'passed over'))

# Kerosene\ as a link to a folder somewhere else: the link stays, and so do the empty folders in that place
$r = New-Tree
Invoke-Install $r
New-Item -ItemType Directory -Force -Path "$r\elsewhere\empty" | Out-Null
New-Item -ItemType Junction -Path "$r\$mods\Kerosene" -Value "$r\elsewhere" | Out-Null
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: a Kerosene folder that is a link stays, with the empty folders in it' 0 '^  ViceHook\.dll +removed$' `
    ((Test-Path "$r\elsewhere\empty") -and (Test-Path "$r\$mods\Kerosene"))
if (Test-Path "$r\$mods\Kerosene") { [IO.Directory]::Delete("$r\$mods\Kerosene") }

# An empty Kerosene folder that is in use can't be removed: the next mods folder still gets its turn
$r = New-Tree
New-Item -ItemType Directory -Force -Path "$r\lmd", "$r\$mods\Kerosene" | Out-Null
Invoke-Install $r -larpModsDir "$r\lmd"
$cwd = [Environment]::CurrentDirectory
[Environment]::CurrentDirectory = "$r\$mods\Kerosene"
try { Invoke-Install $r @('-Uninstall') -larpModsDir "$r\lmd" } finally { [Environment]::CurrentDirectory = $cwd }
Assert-Run '-Uninstall: a folder that is in use does not stop the next mods folder' 0 '^  ViceHook\.dll +removed$' `
    ((Test-Path "$r\$mods\Kerosene") -and -not (Test-Path "$r\$vh") -and -not (Test-Path "$r\lmd\ViceHook.dll") -and -not (Test-Path "$r\lmd\ViceHook-installed.json"))

# A list that can't be written, in both of two mods folders: each says so, and both get their files
$lmdRec = 'lmd\ViceHook-installed.json'
$r = New-Tree
New-Item -ItemType Directory -Path "$r\lmd" | Out-Null
try {
    $bin = "$both\old\bin"
    Invoke-Install $r -larpModsDir "$r\lmd"
    foreach ($f in $rec, $lmdRec) { (Get-Item -LiteralPath "$r\$f").IsReadOnly = $true }
    $was = & $pairs
    $bin = "$both\new\bin"
    Invoke-Install $r -larpModsDir "$r\lmd"
} finally { $bin = $mainBin }
Assert-Run 'a read-only list: a line for each folder, the run goes on, and the exit code says it failed' 1 '^  ViceHook-installed\.json NOT written' `
    (@($out -match '^  ViceHook-installed\.json NOT written').Count -eq 2 -and (Get-Hash "$r\lmd\ViceHook.dll") -eq $mine -and (Get-Hash "$r\$vh") -eq $mine -and
        (& $pairs) -eq $was -and -not (Test-Path "$r\$rec.new"))
[IO.File]::AppendAllText("$r\lmd\ViceMenu.asi", 'changed')
Remove-Item -LiteralPath "$r\lmd\ViceHook.dll", "$r\$vh"
Invoke-Install $r @('-Uninstall') -larpModsDir "$r\lmd"
Assert-Run '-Uninstall: a read-only list that has to stay is said, and the run goes on' 1 '^  ViceHook-installed\.json NOT updated' (Test-Path "$r\$lmdRec")
$r = New-Tree
Invoke-Install $r
(Get-Item -LiteralPath "$r\$rec").IsReadOnly = $true
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: a read-only list goes with the files' 0 '^  ViceHook\.dll +removed$' ((& $left) -eq '')
$r = New-Tree
Invoke-Install $r
$lock = [IO.File]::Open("$r\$rec", 'Open', 'Read', 'Read')
try { Invoke-Install $r @('-Uninstall') } finally { $lock.Dispose() }
Assert-Run '-Uninstall: a list in use is said' 1 '^  ViceHook-installed\.json NOT removed' ((& $left) -eq 'ViceHook-installed.json')

# The write of that list (Write-Whole) on its own, while something else holds the file: for a moment, and all the time
$ast = [Management.Automation.Language.Parser]::ParseFile("$repo\installer\install.ps1", [ref]$null, [ref]$null)
$fn = $ast.Find({ $args[0] -is [Management.Automation.Language.FunctionDefinitionAst] -and $args[0].Name -eq 'Write-Whole' }, $true)
. ([scriptblock]::Create($fn.Extent.Text))
$held = "$(New-Tree)\held.json"
foreach ($long in $false, $true) {
    [IO.File]::WriteAllText($held, 'old')
    $lock = [IO.File]::Open($held, 'Open', 'Read', 'Read')
    $up = New-Object Threading.ManualResetEvent $false  # the other thread runs: it can take a second to start
    $ps = [PowerShell]::Create().AddScript('param($f, $up) [void]$up.Set(); [Threading.Thread]::Sleep(300); $f.Dispose()').AddArgument($lock).AddArgument($up)
    $wait = if (-not $long) { $ps.BeginInvoke(); [void]$up.WaitOne(30000) }
    $threw = $false
    try { Write-Whole $held 'new' } catch { $threw = $true } finally {
        if ($wait) { [void]$ps.EndInvoke($wait) }
        $ps.Dispose()
        $lock.Dispose()
    }
    $script:code = [int]$threw
    $script:out = @("threw $threw, now: $([IO.File]::ReadAllText($held))")
    if ($long) { Assert-Run 'a list held all the time: given up, the old one whole, nothing left beside it' 1 'now: old$' (-not (Test-Path "$held.new")) }
    else { Assert-Run 'a list held for a moment: written' 0 'now: new$' (-not (Test-Path "$held.new")) }
}

# Only the list left of ViceHook.dll, ViceMenu.ini and it, in the second of larp's two folders: still a folder of ours
$r = New-Tree @{ 'Games\L\larp.exe' = $dummy }
Remove-Item -LiteralPath "$r\LocalAppData\victory" -Recurse
$away = "$r\AppData\larp\mods"
New-Item -ItemType Directory -Force -Path $away, "$r\LocalAppData\larp\mods" | Out-Null
Invoke-Install $r
$away = @(Get-ChildItem -LiteralPath $r -Recurse -Filter 'ViceHook-installed.json' | ForEach-Object { $_.DirectoryName })[0]
Remove-Item -LiteralPath "$away\ViceHook.dll"
if (Test-Path "$away\ViceMenu.ini") { Remove-Item -LiteralPath "$away\ViceMenu.ini" }
New-Item -ItemType Directory -Path "$r\Games\L\mods" | Out-Null
Invoke-Install $r @('-Uninstall')
Assert-Run '-Uninstall: a mods folder with only the list of ours is found' 0 '^  ViceMenu\.asi +removed$' `
    (-not (Test-Path "$away\ViceMenu.asi") -and -not (Test-Path "$away\ViceHook-installed.json"))

# A way back: ViceMenu.asi held by the game (readable, not writable) after ViceHook.dll was replaced puts the old
# ViceHook.dll back, so the folder keeps a pair that runs together
$r = New-Tree @{ $vh = $fork; $vm = $dummy }
$lock = [IO.File]::Open("$r\$vm", 'Open', 'Read', 'Read')
try { Invoke-Install $r } finally { $lock.Dispose() }
Assert-Run 'way back: ViceMenu.asi in use, so ViceHook.dll is put back as it was' 1 '^  ViceHook\.dll +put back as it was, since a file after it failed$' `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $fork) -and -not (Test-Path "$r\$rec"))

# -Update: a release zip and its .sha256, as GitHub serves them (here as files)
$rel = "$t\release"
New-Item -ItemType Directory -Force -Path "$rel\src\bin" | Out-Null
Copy-Item -LiteralPath "$bin\ViceHook.dll", "$bin\ViceMenu.asi" -Destination "$rel\src\bin"
$relZip = "$rel\ViceHook-9.9.9-windows-x64.zip"
Compress-Archive -Path "$rel\src\*" -DestinationPath $relZip
$sum = (Get-Hash $relZip).Replace('-', '').ToLower()
[IO.File]::WriteAllText("$relZip.sha256", "0000000000000000000000000000000000000000000000000000000000000000 *ViceHook-9.9.9-windows-x64.zip`n")
$r = New-Tree @{ $vh = $fork }
Invoke-Install $r @('-UpdateUrl', ([Uri]$relZip).AbsoluteUri)
Assert-Run '-Update: a download whose SHA-256 is not its .sha256 is not installed' 1 'not installed\. Nothing was changed\.$' `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $fork))
[IO.File]::WriteAllText("$relZip.sha256", "$sum *ViceHook-9.9.9-windows-x64.zip`n")
$whole = [IO.File]::ReadAllBytes($relZip)
$null = Set-BadCrc $relZip
[IO.File]::WriteAllText("$relZip.sha256", "$((Get-Hash $relZip).Replace('-', '').ToLower()) *ViceHook-9.9.9-windows-x64.zip`n")
Invoke-Install $r @('-UpdateUrl', ([Uri]$relZip).AbsoluteUri)
Assert-Run '-Update: a download with a damaged file is not installed' 1 "^The download can't be unpacked: .+ Nothing was changed\.$" `
    ((Get-Hash "$r\$vh") -eq (Get-Hash $fork))
[IO.File]::WriteAllBytes($relZip, $whole)
[IO.File]::WriteAllText("$relZip.sha256", "$sum *ViceHook-9.9.9-windows-x64.zip`n")
Invoke-Install $r @('-UpdateUrl', ([Uri]$relZip).AbsoluteUri)
Assert-Run '-Update: checked, then installed' 0 '^Downloaded .*\(SHA-256 checked\): installing it$' `
    ((Get-Hash "$r\$vh") -eq $mine -and (Test-Path "$r\$vm"))
Invoke-Install $r @('-Update', '-Uninstall')
Assert-Run '-Update with -Uninstall: one at a time' 1 '^Give one of '

# vicerpf\ beside bin\ (as in the release zip): copied to %LOCALAPPDATA%\ViceHook\vicerpf for rpfModInstall, and
# taken out by -Uninstall once no mods folder has ViceHook.dll
Put $dummy "$t\vicerpf\vicerpf.exe"
Put $dummy "$t\vicerpf\vicerpf_mods.dll"
$r = New-Tree
$home2 = "$r\LocalAppData\ViceHook\vicerpf"
Invoke-Install $r @('-DryRun')
Assert-Run 'vicerpf, dry run: would be copied' 0 '^vicerpf would be copied to ' (-not (Test-Path $home2))
Invoke-Install $r
Assert-Run 'vicerpf: copied for the game' 0 '^vicerpf copied to .*\(for vicerpf mods installed from in game\)$' `
    ((Test-Path "$home2\vicerpf.exe") -and (Test-Path "$home2\vicerpf_mods.dll") -and -not (Test-Path "$r\$mods\vicerpf_mods.dll"))
Invoke-Install $r @('-Uninstall')
Assert-Run 'vicerpf: -Uninstall removes the copy' 0 '^Removed .*ViceHook\\vicerpf$' (-not (Test-Path $home2))
Remove-Item -LiteralPath "$t\vicerpf" -Recurse -Force

# Other projects in the same layer (D10): VISE and Menyoo DX12 beside the program, GrandTheftMenu and a ScriptHook VI
# fork in mods\. Installing, checking and uninstalling ViceHook leaves every one of their files as it was.
$theirs = 'LocalAppData\victory\xinput1_4.dll', 'LocalAppData\victory\vise_core.dll', 'LocalAppData\victory\vise.ini',
    'LocalAppData\victory\plugins\a.dll', 'LocalAppData\victory\dxgi.dll', 'LocalAppData\victory\MenyooDX12.dll',
    'LocalAppData\victory\menyooStuff\x.xml', "$mods\GTM_Host.dll", "$mods\GTM\plugins\GTM_PC.asi",
    "$mods\shvi\shvi_core.dll", "$mods\shvi\plugins\b.asi"
$put = @{}
foreach ($f in $theirs) { $put[$f] = $vise }
$r = New-Tree $put
$same = { -not @($theirs | Where-Object { -not (Test-Path "$r\$_") -or (Get-Hash "$r\$_") -ne (Get-Hash $vise) }).Count }
# VISE beside a program that isn't larp: a run that can't ask skips the layer, Enter skips it, Y installs
Invoke-Install $r
Assert-Run 'VISE beside it, no one to ask: the layer is skipped' 0 '^Skipped .*: VISE is there\. .*in a window where it can ask' ((& $same) -and -not (Test-Path "$r\$vh"))
$env:VICEHOOK_INSTALL_TEST_ANSWER = ' '
try { Invoke-Install $r } finally { Remove-Item Env:VICEHOOK_INSTALL_TEST_ANSWER }
Assert-Run 'VISE beside it, Enter: the layer is skipped' 0 '^Skipped .*: VISE is there\. .*run install\.bat again' ((& $same) -and -not (Test-Path "$r\$vh"))
Assert-Run 'VISE beside it: the question says only larp is tested' 0 '^VISE is in .*only tested on larp\. Enter skips this layer, or type Y'
$env:VICEHOOK_INSTALL_TEST_ANSWER = 'Y'
try { Invoke-Install $r } finally { Remove-Item Env:VICEHOOK_INSTALL_TEST_ANSWER }
Assert-Run 'VISE beside it, Y: ViceHook added' 0 '^  ViceHook\.dll +added$' ((& $same) -and (Test-Path "$r\$vh"))
Assert-Run 'VISE beside it, Y: says which mods go where' 0 "^Installing ViceHook beside VISE in .*\. Put mods made for ViceHook in the mods folder, and leave VISE's own plugins in"
# On larp the two ran together: Enter installs, N skips, and a run that can't ask still skips
$lv = New-Tree @{ 'Games\larp\bin\larp.exe' = $dummy; 'Games\larp\bin\vise_core.dll' = $vise; 'Games\larp\bin\ViceHook.dll' = $vise
                  'Games\larp\mods\readme.txt' = $dummy }
$kept = { (Get-Hash "$lv\Games\larp\bin\vise_core.dll") -eq (Get-Hash $vise) -and (Get-Hash "$lv\Games\larp\bin\ViceHook.dll") -eq (Get-Hash $vise) }
$ours = "$lv\Games\larp\mods\ViceHook.dll"
Invoke-Install $lv
Assert-Run 'VISE on larp, no one to ask: the layer is skipped' 0 '^Skipped .*: VISE is there\. ' ((& $kept) -and -not (Test-Path $ours))
$env:VICEHOOK_INSTALL_TEST_ANSWER = 'n'
try { Invoke-Install $lv } finally { Remove-Item Env:VICEHOOK_INSTALL_TEST_ANSWER }
Assert-Run 'VISE on larp, N: the layer is skipped' 0 '^Skipped .*: VISE is there\. ' ((& $kept) -and -not (Test-Path $ours))
$env:VICEHOOK_INSTALL_TEST_ANSWER = ' '
try { Invoke-Install $lv } finally { Remove-Item Env:VICEHOOK_INSTALL_TEST_ANSWER }
Assert-Run 'VISE on larp, Enter: ViceHook added in the mods folder' 0 '^  ViceHook\.dll +added$' ((& $kept) -and (Test-Path $ours))
Invoke-Install $r @('-Doctor')
Assert-Run 'other projects beside it: -Doctor changes none of their files' $script:code '.' (& $same)
# With VISE there, -Doctor says whose xinput1_4.dll and ViceHook.dll are where, and which ViceHook mods sit in VISE's
# plugins folder. The stand-ins only have the name that is looked for in them.
$viseLoader, $hookMod = "$t\vise-loader.dll", "$t\hook-mod.asi"
[IO.File]::WriteAllBytes($viseLoader, [Text.Encoding]::Unicode.GetBytes('it loads vise_core.dll'))
[IO.File]::WriteAllBytes($hookMod, [Text.Encoding]::ASCII.GetBytes('it imports vicehook.dll'))
$vd = 'LocalAppData\victory'
$d = New-Tree @{ "$vd\vise_core.dll" = $dummy; "$vd\xinput1_4.dll" = $viseLoader; "$vd\ViceHook.dll" = $vise; "$vd\plugins\Horn.asi" = $hookMod
                 "$vd\plugins\Other.asi" = $dummy; $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
$off = "$t\vise-folder-off.ini"
[IO.File]::WriteAllText($off, "[plugins]`r`nvise_folder = 0`r`n")
$files = { @(Get-ChildItem -LiteralPath $d -Recurse -File | ForEach-Object { "$($_.FullName) $(Get-Hash $_.FullName)" }) -join '|' }
Invoke-Install $d @('-Doctor')
Assert-Run '-Doctor, VISE: a ViceHook mod in plugins is fine' 0 `
    '^  ok +plugins\\Horn\.asi +a ViceHook mod\. It runs from here, unless mods has it too$' (-not ($script:out -match 'Other\.asi'))
Put "$Build\viseplug_shvi.asi" "$d\$vd\plugins\Script.asi"
Invoke-Install $d @('-Doctor')
Assert-Run '-Doctor, VISE: a ScriptHook VI plugin that uses ViceHook has to move' 1 `
    "^  PROBLEM plugins\\Script\.asi +a ViceHook mod in VISE's folder\. .*move it to mods$" (@($script:out -match '^1 problem\(s\) found').Count -eq 1)
Remove-Item -LiteralPath "$d\$vd\plugins\Script.asi"
Put $off "$d\$vd\mods\ViceHook.ini"
$was = & $files
Invoke-Install $d @('-Doctor')
Assert-Run '-Doctor, VISE: with vise_folder=0 a ViceHook mod in plugins is the one problem' 1 `
    "^  PROBLEM plugins\\Horn\.asi +a ViceHook mod in VISE's folder\. ViceHook is in mods, so this may not start: move it to mods$" `
    (@($script:out -match '^1 problem\(s\) found').Count -eq 1 -and -not ($script:out -match 'Other\.asi'))
Assert-Run "-Doctor, VISE: says whose xinput1_4.dll and ViceHook.dll are where" 1 "^  ok +xinput1_4\.dll +VISE's own$" `
    (@($script:out -match "^  ok +ViceHook\.dll +VISE's own \(it says 0\.6\.0\)$").Count -eq 1 -and
     @($script:out -match '^  ok +mods\\ViceHook\.dll +ViceHook [0-9.]+$').Count -eq 1 -and
     @($script:out -match '^  ok +two ViceHooks +only the one that loads first runs').Count -eq 1)
Assert-Run '-Doctor, VISE: changes nothing' 1 '^VISE: .*\\victory$' ((& $files) -eq $was)
Remove-Item -LiteralPath "$d\$vd\mods\ViceHook.ini"
Put $lean "$d\$vh"  # a ViceHook from before it looked in VISE's folder
Invoke-Install $d @('-Doctor')
Assert-Run '-Doctor, VISE: with an older ViceHook too' 1 '^  PROBLEM plugins\\Horn\.asi .* may not start: move it to mods$'
Put "$bin\ViceHook.dll" "$d\$vh"
Remove-Item -LiteralPath "$d\$vd\plugins\Horn.asi"
Put $dummy "$d\$vd\xinput1_4.dll"
Invoke-Install $d @('-Doctor')
Assert-Run "-Doctor, VISE: another mod's xinput1_4.dll in its place is a problem" 1 `
    "^  PROBLEM xinput1_4\.dll +another mod's file, not VISE's, so VISE may not start$" (@($script:out -match '^1 problem\(s\) found').Count -eq 1)
Remove-Item -LiteralPath "$d\$vh", "$d\$vm"
Put $viseLoader "$d\$vd\xinput1_4.dll"
Put $hookMod "$d\$vd\plugins\Horn.asi"
Invoke-Install $d @('-Doctor')
Assert-Run '-Doctor, VISE: with no ViceHook in mods, a ViceHook mod in plugins is not named' $script:code '^VISE: ' (-not ($script:out -match 'Horn\.asi|two ViceHooks'))
# As on larp: VISE in bin\ and the mods folder beside bin\, given with -ModsFolder. VISE doesn't look there for a ViceHook,
# so its own can load too, and then ViceHook leaves VISE's folder alone
$d = New-Tree @{ 'Games\l\bin\vise_core.dll' = $dummy; 'Games\l\bin\xinput1_4.dll' = $viseLoader; 'Games\l\bin\plugins\Horn.asi' = $hookMod
                 'Games\l\mods\ViceHook.dll' = "$bin\ViceHook.dll" }
Invoke-Install $d @('-Doctor', '-ModsFolder', "$d\Games\l\mods")
Assert-Run '-Doctor, VISE in bin\: ViceHook in the mods folder beside bin\ loads the mod' $script:code '^  ok +plugins\\Horn\.asi .* unless \.\.\\mods has it too$'
Put $vise "$d\Games\l\bin\ViceHook.dll"
Invoke-Install $d @('-Doctor', '-ModsFolder', "$d\Games\l\mods")
Assert-Run "-Doctor, VISE in bin\: not with VISE's own ViceHook.dll there" 1 '^  PROBLEM plugins\\Horn\.asi .* ViceHook is in \.\.\\mods,' `
    (@($script:out -match '^VISE: .*\\l\\bin$').Count -eq 1)
Invoke-Install $r @('-Uninstall')
Assert-Run 'other projects beside it: -Uninstall removes only ViceHook' 0 '^  ViceHook\.dll +removed$' ((& $same) -and -not (Test-Path "$r\$vh"))

# Two Lua mods in one run, as install.bat hands them over (-File: a.zip,b.zip is one string)
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Install $r @('-Mod', "$one,$two", '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'two Lua mods in one run (-Mod a.zip,b.zip through install.bat): both installed' 0 '.' `
    ((Test-Path "$r\$mods\scripts\one\main.lua") -and (Test-Path "$r\$mods\scripts\two\main.lua"))
}

if ($Part -eq 'drop') {
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Drop $r @($one)
Assert-Run 'a zip dropped on install.bat: installed' 0 '.' (Test-Path "$r\$mods\scripts\one\main.lua")
$n = 0
foreach ($name in 'two mods.zip', 'a,b.zip', 'mod (1).zip', 'mod(1).zip', 'a&b.zip', 'a & b.zip', 'a^b.zip', '100%.zip', 'wow!.zip', "it's.zip", '[x].zip', 'a^&b.zip', 'c^&ver&.zip', 'd&ver&.zip', '!OS!.zip') {
    $n++
    $z = New-Zip "$t\$name" @{ "scripts/drop$n/main.lua" = 'vh.log("x")' }
    $r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
    Invoke-Drop $r @($z)
    Assert-Run "dropped on install.bat: $name" 0 '.' ((Test-Path "$r\$mods\scripts\drop$n\main.lua") -and -not @($script:out -match 'not recognized|Microsoft Windows \[').Count)
}
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Drop $r @("$t\a&b.zip", $one, "$t\two mods.zip")
Assert-Run 'three zips dropped at once, one with an &: all installed' 0 '.' `
    ((Test-Path "$r\$mods\scripts\drop5\main.lua") -and (Test-Path "$r\$mods\scripts\one\main.lua") -and (Test-Path "$r\$mods\scripts\drop1\main.lua"))
# From a shared folder, as \\server\share\mod.zip: this PC's own share of the drive, where there is one
$share = '\\localhost\' + $one.Replace(':', '$')
if (Test-Path -LiteralPath $share) {
    $r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
    Invoke-Drop $r @($share)
    Assert-Run 'a zip dropped from a shared folder: installed' 0 '.' (Test-Path "$r\$mods\scripts\one\main.lua")
} else { Write-Host 'skip  a zip dropped from a shared folder: this account cannot open \\localhost\<drive>$' }
# Another mod's install.bat calls ours: what was dropped on that one is not ours to install
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
New-Item -ItemType Directory -Force -Path "$t\outer" | Out-Null
[IO.File]::WriteAllText("$t\outer\install.bat", "@call `"$dropDir\install.bat`" -Menu None`r`n")
Invoke-Drop $r @($one) "$t\outer\install.bat"
Assert-Run "another mod's install.bat calls it: the file dropped on that one is left alone" 0 '^Nothing changed: ' (& $none)
[IO.File]::WriteAllText("$t\outer\install.bat", "@call `"$dropDir\install.bat`" `"$one`"`r`n")
Invoke-Drop $r @("$t\a&b.zip") "$t\outer\install.bat"
Assert-Run "another mod's install.bat calls it, an & on its own line: says to rename, installs nothing" 1 '^A file name with an & in it' (& $none)
# The & in install.bat's own folder, and the zip typed without its folder, as PowerShell hands both over
New-Item -ItemType Directory -Force -Path "$t\R&D" | Out-Null
Copy-Item -LiteralPath "$repo\installer\install.bat" -Destination "$t\R&D"
Copy-Item -LiteralPath $one -Destination "$t\R&D\typed.zip"
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Drop $r @('typed.zip', '-Menu', 'None') "$t\R&D\install.bat" "$t\R&D"
Assert-Run "a zip and an option typed for an install.bat in R&D: says the options go first" 1 '^With an & in the command, the options go first: ' (& $none)
Invoke-Drop $r @('typed.zip') "$t\R&D\install.bat" "$t\R&D"
Assert-Run "a zip typed without its folder for an install.bat in R&D: installed" 0 '^  scripts\\' (-not (& $none))
}

if ($Part -eq 'modnames') {
# The same names with -Mod, in quotes as you type them: all in one run, since a comma goes between two zips
$names = 'two mods.zip', 'mod (1).zip', 'mod(1).zip', 'a&b.zip', 'a & b.zip', 'a^b.zip', '100%.zip', '%OS%.zip', 'wow!.zip', '!OS!.zip', "it's.zip", '[x].zip', 'a^&b.zip', 'c^&ver&.zip', 'd&ver&.zip'
$n = 0
$zips = foreach ($name in $names) { $n++; New-Zip "$t\$name" @{ "scripts/named$n/main.lua" = 'vh.log("x")' } }
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Install $r @('-Mod', ($zips -join ','), '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'install.ps1 -Mod with odd names: exit 0' 0 '.'
$n = 0
foreach ($name in $names) { $n++; Assert-Run "install.ps1 -Mod: $name" 0 '.' (Test-Path -LiteralPath "$r\$mods\scripts\named$n\main.lua") }
# Through install.bat. cmd itself puts the value in for %OS%, so that name is left out
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
Invoke-Drop $r @('-Mod', "`"$(@($zips | Where-Object { $_ -notlike '*%OS%*' }) -join ',')`"")
$clean = -not @($script:out -match 'not recognized|Microsoft Windows \[').Count
$n = 0
foreach ($name in $names) {
    $n++
    if ($name -eq '%OS%.zip') { continue }
    Assert-Run "install.bat -Mod: $name" 0 '.' ($clean -and (Test-Path -LiteralPath "$r\$mods\scripts\named$n\main.lua"))
}
}

if ($Part -eq 'dropbad') {
# A bad one says what is wrong and what to do, and nothing goes in
[IO.File]::WriteAllText("$t\page.zip", '<html>not found</html>')
[IO.File]::WriteAllText("$t\mod.rar", 'Rar!')
[IO.File]::WriteAllText("$t\Trainer.asi", 'MZ')
$whole = [IO.File]::ReadAllBytes($two)
[IO.File]::WriteAllBytes("$t\half.zip", [byte[]]$whole[0..([int]($whole.Length / 2))])
New-Item -ItemType Directory -Force -Path "$t\unzipped mod" | Out-Null
$own = New-Zip "$t\ViceHook-9.9.9-windows-x64.zip" @{ 'bin/ViceHook.dll' = 'x'; 'install.bat' = 'x'; 'install.ps1' = 'x' }
$slashes = New-Zip "$t\slashes.zip" @{ 'scripts\s\main.lua' = 'x' }
$loose = New-Zip "$t\loose.zip" @{ 'Trainer.asi' = 'x'; 'readme.txt' = 'x' }
$source = New-Zip "$t\mod-main.zip" @{ 'mod-main/scripts/m/main.lua' = 'x'; 'mod-main/README.md' = 'x' }
$other = New-Zip "$t\pictures.zip" @{ 'a.png' = 'x' }
$pair = New-Zip "$t\pair.zip" @{ 'scripts/a/main.lua' = 'x'; 'scripts/b/main.lua' = 'x'; 'scripts/b/b.lua' = 'x' }
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi" }
foreach ($c in @(
    @('a web page saved as a zip', "$t\page.zip", 'is not a zip, or only part of one: .* Download it again\. Nothing was changed\.$'),
    @('half a zip', "$t\half.zip", 'Download it again\. Nothing was changed\.$'),
    @('a .rar', "$t\mod.rar", 'is not a zip, and install\.bat only takes zips\. Look on the mod''s page for a zip'),
    @('a plugin', "$t\Trainer.asi", 'is a plugin, not a zip\. If you trust who made it, copy it into the mods folder yourself'),
    @('a folder', "$t\unzipped mod", 'is a folder\. Give install\.bat the mod''s zip as you downloaded it'),
    @('a zip that is gone', "$t\gone.zip", '^No file .*gone\.zip\. Check the path'),
    @("ViceHook's own zip", $own, 'is ViceHook itself, not a mod\. Unzip it to a folder and double-click the install\.bat in there'),
    @('a zip with \ between folders', $slashes, 'Unzip it, zip the same files again in Explorer'),
    @('a zip with a loose plugin', $loose, '^It has a plugin in it, Trainer\.asi\. If you trust who made it, unzip it and copy'),
    @("a mod's source", $source, '^It looks like a mod''s source, or a mod in a folder of its own\. Get the zip from the mod''s release page\.$'),
    @('a zip with two Lua mods', $pair, '^It has 2 Lua mods in it, a and b, and install\.bat takes one mod a zip\. Get each mod''s own zip, or unzip this one'),
    @('a zip of something else', $other, "^Look on the mod's page for another zip"))) {
    Invoke-Drop $r @($one, $c[1])  # a good one with it: that one stays out too
    Assert-Run "dropped on install.bat, $($c[0]): says what to do, installs nothing" 1 $c[2] (& $none)
}
$lock = [IO.File]::Open($two, 'Open', 'ReadWrite', 'None')
try { Invoke-Drop $r @($two) } finally { $lock.Dispose() }
Assert-Run 'dropped on install.bat, a zip another program has open: says so' 1 'two\.zip could not be opened: .* Nothing was changed\.$' (& $none)
Invoke-Drop $r @('-Updte')
Assert-Run 'install.bat with a mistyped option: named, nothing changed' 1 '^-Updte is not an option of install\.bat\.' (& $none)
Remove-Item -LiteralPath "$dropDir\install.ps1"
$i = New-Object Diagnostics.ProcessStartInfo 'cmd.exe', "/c `"`"$dropDir\install.bat`" `""
$i.UseShellExecute = $false; $i.CreateNoWindow = $true; $i.RedirectStandardInput = $true; $i.RedirectStandardOutput = $true
$p = [Diagnostics.Process]::Start($i); $p.StandardInput.Close()
$script:out = @($p.StandardOutput.ReadToEnd() -split "`r?`n"); $p.WaitForExit(); $script:code = $p.ExitCode
Assert-Run 'install.bat run from inside the zip: says to unzip it first' 1 '^install\.ps1 is not beside install\.bat\. Unzip the whole ViceHook zip'
}

if ($Part -eq 'kerosene') {
# K3: Kerosene, the default menu. Fake releases as GitHub's API gives them (here as files): the larp and
# victory-darner zips with Ashton's ViceHook.dll, loader and SDL3 beside Kerosene's files, and a SHA256SUMS file.
function New-KeroRelease([string]$name, [hashtable]$extra = @{}, [string]$zipName = 'Kerosene-9.9.9-victory-darner.zip', [switch]$BadHash) {
    $d = "$t\kero-$name"
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    $entries = @{ 'mods/Kerosene.asi' = 'kerosene plugin'; 'mods/Kerosene/items.txt' = 'items'; 'mods/Kerosene/themes/a.ini' = 'theme'
                  'mods/ViceHook.dll' = "Ashton's ViceHook"; 'bin/xinput1_4.dll' = 'his loader'; 'sdl3/SDL3.dll' = 'sdl'; 'install.bat' = 'x' }
    foreach ($k in $extra.Keys) { $entries[$k] = $extra[$k] }
    $zip = New-Zip "$d\$zipName" $entries
    $sum = if ($BadHash) { '0' * 64 } else { (Get-Hash $zip).Replace('-', '').ToLower() }
    [IO.File]::WriteAllText("$d\Kerosene-9.9.9-SHA256SUMS.txt", "$sum  $zipName`n")
    $rel = @{ tag_name = 'v9.9.9'; prerelease = $false; draft = $false; assets = @(
        @{ name = $zipName; browser_download_url = ([Uri]$zip).AbsoluteUri },
        @{ name = 'Kerosene-9.9.9-SHA256SUMS.txt'; browser_download_url = ([Uri]"$d\Kerosene-9.9.9-SHA256SUMS.txt").AbsoluteUri }) }
    [IO.File]::WriteAllText("$d\release.json", ($rel | ConvertTo-Json -Depth 4))
    ([Uri]"$d\release.json").AbsoluteUri
}
$kOnly = { param($r) (Test-Path "$r\$mods\Kerosene.asi") -and (Test-Path "$r\$mods\Kerosene\themes\a.ini") -and (Get-Hash "$r\$vh") -eq $mine -and
    -not (Test-Path "$r\$vm") -and -not (Test-Path "$r\$mods\xinput1_4.dll") -and -not (Test-Path "$r\$mods\SDL3.dll") -and -not (Test-Path "$r\$mods\sdl3") }
$noK = { param($r) (Test-Path "$r\$vm") -and -not (Test-Path "$r\$mods\Kerosene.asi") -and -not (Test-Path "$r\$mods\Kerosene") }
$good = New-KeroRelease 'good'
$r = New-Tree
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Assert-Run 'Kerosene: the default, checked, only Kerosene.asi and its folder copied' 0 '^Kerosene v9\.9\.9 from github\.com/ACDevkit/Kerosene \(Kerosene-9\.9\.9-victory-darner\.zip, SHA-256 checked\)$' (& $kOnly $r)
Assert-Run 'Kerosene: recorded for -Uninstall' 0 '.' ((Get-Content -Raw "$r\$mods\ViceHook-installed.json") -match '"kerosene":\s+"9\.9\.9"')
Invoke-Install $r @('-KeroseneUrl', $good, '-Doctor')
Assert-Run 'Kerosene: -Doctor names it' 0 '^  ok +Kerosene\.asi +Kerosene v9\.9\.9 \(install\.bat put it here\)$'
Invoke-Install $r @('-Uninstall')
Assert-Run 'Kerosene: -Uninstall removes it and its folder' 0 '^  Kerosene\.asi +removed$' (-not (Test-Path "$r\$mods\Kerosene.asi") -and -not (Test-Path "$r\$mods\Kerosene"))
$crc = New-KeroRelease 'crc'
$crcZip = Set-BadCrc "$t\kero-crc\Kerosene-9.9.9-victory-darner.zip"
[IO.File]::WriteAllText("$t\kero-crc\Kerosene-9.9.9-SHA256SUMS.txt", "$((Get-Hash $crcZip).Replace('-', '').ToLower())  Kerosene-9.9.9-victory-darner.zip`n")
$fallbacks = [ordered]@{
    'a damaged file' = $crc
    'a name Windows keeps for a device' = New-KeroRelease 'nul' @{ 'mods/Kerosene/nul.txt' = 'x' }
    'bad hash' = New-KeroRelease 'bad' -BadHash
    'wrong name' = New-KeroRelease 'name' -zipName 'Kerosene-9.9.9-windows.zip'
    'a path that leaves its folder' = New-KeroRelease 'trav' @{ 'mods/Kerosene/../../evil.asi' = 'evil' }
    'offline' = ([Uri]"$t\kero-none\release.json").AbsoluteUri
}
foreach ($c in $fallbacks.Keys) {
    $r = New-Tree
    Invoke-Install $r @('-KeroseneUrl', $fallbacks[$c], '-NoPrompt')
    Assert-Run "Kerosene, $c`: ViceMenu installed instead" 0 '^Kerosene was not installed: .*\. ViceMenu is installed instead\.$' `
        ((& $noK $r) -and -not @(Get-ChildItem -Recurse -LiteralPath $r -Filter evil.asi).Count)
}
# A file of Kerosene's that the player changed is backed up before the new one goes over it; one this installer put
# there isn't
$next = New-KeroRelease 'next' @{ 'mods/Kerosene/items.txt' = 'new items'; 'mods/Kerosene/themes/a.ini' = 'new theme' }
$r = New-Tree
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
[IO.File]::WriteAllText("$r\$mods\Kerosene\themes\a.ini", 'my theme')
Invoke-Install $r @('-KeroseneUrl', $next, '-NoPrompt')
$kept = @(Get-ChildItem -LiteralPath $r -Recurse -File | Where-Object { $_.Directory.Name -eq 'ViceHook-backup' })
Assert-Run 'Kerosene, an update over a file the player changed: a copy of it is kept' 0 '^  Kerosene +1 of the files here copied to .+ViceHook-backup first' `
    ($kept.Count -eq 1 -and [IO.File]::ReadAllText($kept[0].FullName) -eq 'my theme' -and [IO.File]::ReadAllText("$r\$mods\Kerosene\themes\a.ini") -eq 'new theme')
# A plain update keeps ViceMenu (and Lua mods); -Menu Kerosene turns it off, -Menu ViceMenu back on
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi"; "$mods\ViceMenu.ini" = $dummy }
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Assert-Run 'Kerosene: an update of a folder with ViceMenu keeps ViceMenu' 0 '^  ViceMenu\.asi +already this version$' (& $noK $r)
Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', 'Kerosene')
Assert-Run 'Kerosene: -Menu Kerosene turns ViceMenu off, settings kept' 0 '^  ViceMenu\.asi +turned off \(ViceMenu\.asi\.off\)$' `
    ((& $kOnly $r) -and (Test-Path "$r\$vm.off") -and (Test-Path "$r\$mods\ViceMenu.ini"))
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Assert-Run 'Kerosene: an update of a folder with Kerosene keeps Kerosene' 0 '^  Kerosene +v9\.9\.9, already this version$' (& $kOnly $r)
Invoke-Install $r @('-Menu', 'ViceMenu')
Assert-Run 'Kerosene: -Menu ViceMenu turns ViceMenu back on' 0 '^  ViceMenu\.asi +turned on$' ((Test-Path "$r\$vm") -and -not (Test-Path "$r\$vm.off"))
Assert-Run 'Kerosene: -Menu ViceMenu turns Kerosene off' 0 '^  Kerosene\.asi +turned off \(Kerosene\.asi\.off\)$' `
    ((Test-Path "$r\$mods\Kerosene.asi.off") -and -not (Test-Path "$r\$mods\Kerosene.asi"))
# The menu switched either way: -Uninstall takes the menu before it out too, on or turned off
$oursLeft = { param($r) @(Get-ChildItem -LiteralPath "$r\$mods" -Recurse -File | Where-Object { $_.Name -ne 'ViceMenu.ini' }).Count }
Invoke-Install $r @('-Uninstall')
Assert-Run 'Kerosene, then ViceMenu: -Uninstall takes both out' 0 '^  Kerosene\.asi\.off +removed$' `
    ((& $oursLeft $r) -eq 0 -and (Test-Path "$r\$mods\ViceMenu.ini"))
$r = New-Tree
Invoke-Install $r @('-Menu', 'ViceMenu')
Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', 'Kerosene')
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')  # and an update after it
Invoke-Install $r @('-Uninstall')
Assert-Run 'ViceMenu, then Kerosene: -Uninstall takes ViceMenu.asi.off out too' 0 '^  ViceMenu\.asi\.off +removed$' ((& $oursLeft $r) -eq 0)
# Kerosene turned off during an update: its files stay listed
$r = New-Tree
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Invoke-Install $r @('-Toggle', 'Kerosene.asi')
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Invoke-Install $r @('-Uninstall')
Assert-Run 'Kerosene turned off, then an update: -Uninstall takes it out' 0 '^  Kerosene\.asi\.off +removed$' `
    ((& $oursLeft $r) -eq 0 -and -not (Test-Path "$r\$mods\Kerosene"))

# An install stopped after its copies, before the list of what is here is written (a copy of install.ps1 that ends there):
# -Uninstall still takes it all out, and the files an older list had
$stopLine = '    # What is here now, for -Uninstall: '
$text = [IO.File]::ReadAllText("$repo\installer\install.ps1")
if ([regex]::Matches($text, [regex]::Escape($stopLine)).Count -ne 1) { throw 'installer\install.ps1 has no single place to stop at' }
$stops = "$t\install-stops.ps1"
[IO.File]::WriteAllText($stops, $text.Replace($stopLine, "    if (`$here) { [Environment]::Exit(7) }`n$stopLine"))
foreach ($c in 'a new install', 'an update') {
    $r = New-Tree
    if ($c -eq 'an update') { Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt') }
    Invoke-Install $r @('-KeroseneUrl', $next, '-NoPrompt') $stops
    Assert-Run "$c that is stopped halfway" 7 '.' (Test-Path "$r\$mods\Kerosene.asi")
    Invoke-Install $r @('-Uninstall')
    Assert-Run "$c that is stopped halfway: -Uninstall takes it all out" 0 '^  ViceHook\.dll +removed$' ((& $oursLeft $r) -eq 0)
}

# B88: one menu is on after an install, whatever was on before: each menu missing, on or turned off. The answers typed at
# the question go to a copy of install.ps1 that asks although its input is a pipe.
$oldK = "$t\old-kerosene.asi"
[IO.File]::WriteAllText($oldK, 'an older Kerosene')
$km = "$mods\Kerosene.asi"
function New-MenuTree([string]$v, [string]$k, [string]$off = '.off') {
    $put = @{ $vh = "$bin\ViceHook.dll" }
    if ($v -eq 'on') { $put[$vm] = "$bin\ViceMenu.asi" } elseif ($v -eq 'off') { $put["$vm$off"] = "$bin\ViceMenu.asi" }
    if ($k -eq 'on') { $put[$km] = $oldK } elseif ($k -eq 'off') { $put["$km$off"] = $oldK }
    New-Tree $put
}
function Get-MenusOn([string]$r) { @('Kerosene', 'ViceMenu' | Where-Object { Test-Path -LiteralPath "$r\$mods\$_.asi" }) -join '+' }
$askLine = '(?m)^\$ask = .*$'
$text = [IO.File]::ReadAllText("$repo\installer\install.ps1")
if ([regex]::Matches($text, $askLine).Count -ne 1) { throw 'installer\install.ps1 has no single $ask line' }
$asks = "$t\install-asks.ps1"
[IO.File]::WriteAllText($asks, [regex]::Replace($text, $askLine, '$$ask = $$true'))
function Invoke-Answer([string]$r, [string]$answer) {
    $script:out = @($answer | & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $asks -From $bin -SearchRoot "$r\Games" `
        -LocalAppData "$r\LocalAppData" -AppData "$r\AppData" -DarnerHome "$r\none" -LarpModsDir "$r\none" -VictoryHome "$r\none" -KeroseneUrl $good)
    $script:code = $LASTEXITCODE
}
foreach ($v in 'none', 'on', 'off') {
    foreach ($k in 'none', 'on', 'off') {
        $was = "ViceMenu $v, Kerosene $k"
        foreach ($m in 'Kerosene', 'ViceMenu') {
            $r = New-MenuTree $v $k
            Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', $m)
            Assert-Run "one menu, $was, -Menu $m`: only $m is on" 0 '.' ((Get-MenusOn $r) -eq $m)
        }
        $r = New-MenuTree $v $k
        Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
        if ($v -ne 'on' -and $k -eq 'off') {
            Assert-Run "one menu, $was, -NoPrompt: Kerosene stays off, and it says no menu is on" 0 '^  No menu is on here\. install\.bat -Menu Kerosene ' `
                ((Get-MenusOn $r) -eq '' -and (Get-Hash "$r\$km.off") -eq (Get-Hash $oldK))
        } else {
            $m = if ($v -eq 'on') { 'ViceMenu' } else { 'Kerosene' }
            Assert-Run "one menu, $was, -NoPrompt: only $m is on" 0 '.' ((Get-MenusOn $r) -eq $m)
        }
        if ($v -eq 'on' -or $k -eq 'on') { continue }  # no question then
        $r = New-MenuTree $v $k
        Invoke-Answer $r ''
        Assert-Run "one menu, $was, Enter at the question: only Kerosene is on" 0 'Kerosene v9\.9\.9 ' ((Get-MenusOn $r) -eq 'Kerosene')
        $r = New-MenuTree $v $k
        Invoke-Answer $r 'ViceMenu'
        Assert-Run "one menu, $was, ViceMenu at the question: only ViceMenu is on" 0 '.' ((Get-MenusOn $r) -eq 'ViceMenu')
    }
}
$r = New-MenuTree 'on' 'off' '.disabled'
Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', 'Kerosene')
Assert-Run 'one menu, Kerosene.asi.disabled, -Menu Kerosene: on and updated, ViceMenu off' 0 '^  ViceMenu\.asi +turned off ' `
    ((Get-MenusOn $r) -eq 'Kerosene' -and [IO.File]::ReadAllText("$r\$km") -eq 'kerosene plugin' -and -not (Test-Path "$r\$km.disabled"))
# A copy that is on beside one turned off before: the one turned off makes way, after a backup
$r = New-MenuTree 'on' 'on'
Put $dummy "$r\$vm.off"
Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', 'Kerosene')
Assert-Run 'one menu, ViceMenu.asi and ViceMenu.asi.off: the older .off is backed up' 0 '^  ViceMenu\.asi +turned off ' `
    ((Get-MenusOn $r) -eq 'Kerosene' -and (Get-Hash "$r\$vm.off") -eq (Get-Hash "$bin\ViceMenu.asi") -and
        @(Get-ChildItem -LiteralPath "$r\$bak" -Recurse -File | Where-Object { (Get-Hash $_.FullName) -eq (Get-Hash $dummy) }).Count -eq 1)
# Kerosene can't be downloaded: the menu that is there is used
$offline = $fallbacks['offline']
$r = New-MenuTree 'on' 'none'
Invoke-Install $r @('-KeroseneUrl', $offline, '-Menu', 'Kerosene')
Assert-Run 'one menu, no download, ViceMenu on: it stays on' 0 '^Kerosene was not installed: .*\. ViceMenu stays on\.$' ((Get-MenusOn $r) -eq 'ViceMenu')
$r = New-MenuTree 'on' 'off'
Invoke-Install $r @('-KeroseneUrl', $offline, '-Menu', 'Kerosene')
Assert-Run 'one menu, no download, ViceMenu on and Kerosene off: one is on' 0 '^Kerosene was not \w+: ' ((Get-MenusOn $r) -in 'ViceMenu', 'Kerosene')
$r = New-MenuTree 'off' 'none'
Invoke-Install $r @('-KeroseneUrl', $offline, '-NoPrompt')
Assert-Run 'one menu, no download, -NoPrompt, ViceMenu off: it stays off, and it says no menu is on' 1 'ViceMenu is turned off here, so no menu is on\. ' ((Get-MenusOn $r) -eq '')
Invoke-Install $r @('-KeroseneUrl', $offline, '-Menu', 'Kerosene')
Assert-Run 'one menu, no download, -Menu Kerosene, ViceMenu off: ViceMenu is turned on' 0 '\. ViceMenu is installed instead\.$' ((Get-MenusOn $r) -eq 'ViceMenu')
$r = New-Tree
Invoke-Install $r @('-KeroseneUrl', $good, '-NoPrompt')
Invoke-Install $r @('-KeroseneUrl', $offline, '-NoPrompt')
Assert-Run 'one menu, an update without a download: Kerosene stays, no ViceMenu beside it' 0 '^Kerosene was not updated: .*\. The one here stays\.$' (& $kOnly $r)
Invoke-Install $r @('-Uninstall')
Assert-Run 'one menu, then -Uninstall: Kerosene is still in the list' 0 '^  Kerosene\.asi +removed$' ((& $oursLeft $r) -eq 0)
foreach ($m in 'Kerosene', 'ViceMenu') {
    $r = if ($m -eq 'Kerosene') { New-MenuTree 'on' 'off' } else { New-MenuTree 'off' 'on' }
    $before = Get-MenusOn $r
    Invoke-Install $r @('-KeroseneUrl', $good, '-Menu', $m, '-DryRun')
    Assert-Run "one menu, -Menu $m -DryRun: says $before would be turned off, changes nothing" 0 "^  $before\.asi +would be turned off " ((Get-MenusOn $r) -eq $before)
}
}

if ($Part -eq 'modlist') {
# The mod list (-ListMods, -FromList): a made-up list on this PC naming zips beside it. A Lua mod zip goes in as -Mod
# would; a plain .asi zip by its entry's copy rules, recorded so -RemoveMod takes it out. A wrong size or SHA-256, a
# download that isn't a GitHub release file, a copy rule onto ViceHook.dll and an unknown id change nothing.
$ld = "$t\list"
New-Item -ItemType Directory -Force -Path $ld | Out-Null
function Get-FileSha([string]$p) { (Get-Hash $p).Replace('-', '').ToLower() }
$luaZip = New-Zip "$ld\clock.zip" @{ 'scripts/clock/main.lua' = 'vh.log("clock")' }
$wheelZip = New-Zip "$ld\wheel.zip" @{ 'README.md' = 'read me'; 'mods/Wheel.asi' = 'the wheel plugin'; 'mods/Wheel/config.ini' = 'size=1'; 'mods/Wheel/art/a.png' = 'png' }
$badZip = New-Zip "$ld\hook.zip" @{ 'mods/Hook.asi' = 'a plugin'; 'mods/ViceHook.dll' = 'a ViceHook of its own' }
$recZip = New-Zip "$ld\list-in-zip.zip" @{ 'mods/Own.asi' = 'a plugin'; 'mods/ViceHook-installed.json' = '{}' }
$modsZip = New-Zip "$ld\record.zip" @{ 'mods/Rec.asi' = 'a plugin'; 'mods/clock.json' = '{}' }
$slashZip = New-Zip "$ld\morph.zip" @{ 'mods\Morph.asi' = 'a plugin zipped with \ between folders'; 'mods\Morph.png' = 'png' }
function New-ListEntry([string]$id, [string]$file, $copy = $null, [string]$url = '', [string]$sha = '', [long]$size = 0) {
    $e = [ordered]@{ id = $id; name = "The $id mod"; author = 'someone'; repo = "someone/$id"; version = '1.0.0'; summary = "what $id does"
                     url = $(if ($url) { $url } else { Split-Path $file -Leaf }); size = $(if ($size) { $size } else { (Get-Item $file).Length })
                     sha256 = $(if ($sha) { $sha } else { Get-FileSha $file }) }
    if ($copy) { $e.copy = $copy }
    $e
}
$crcList = Set-BadCrc (New-Zip "$ld\damaged.zip" @{ 'mods/Rec.asi' = 'a plugin' })
$listDoc = [ordered]@{ schema = 1; updated = '2026-12-18'; mods = @(
    (New-ListEntry 'clock' $luaZip),
    (New-ListEntry 'wheel' $wheelZip @(@{ from = 'mods/Wheel.asi'; to = 'Wheel.asi' }, @{ from = 'mods/Wheel/'; to = 'Wheel/' })),
    (New-ListEntry 'badhash' $luaZip -sha ('0' * 64)),
    (New-ListEntry 'faraway' $luaZip -url 'https://example.com/clock.zip'),
    (New-ListEntry 'hook' $badZip @(@{ from = 'mods/'; to = '' })),
    (New-ListEntry 'ownlist' $recZip @(@{ from = 'mods/'; to = '' })),
    (New-ListEntry 'record' $modsZip @(@{ from = 'mods/clock.json'; to = 'ViceHook-mods/clock.json' })),
    (New-ListEntry 'record2' $modsZip @(@{ from = 'mods/Rec.asi'; to = 'Rec.asi' }, @{ from = 'mods/'; to = './/vicehook-MODS//' })),
    (New-ListEntry 'dot' $recZip @(@{ from = 'mods/ViceHook-installed.json'; to = 'ViceHook-installed.json.' })),
    (New-ListEntry 'newlist' $recZip @(@{ from = 'mods/ViceHook-installed.json'; to = 'ViceHook-installed.json.new' })),
    (New-ListEntry 'short' $modsZip @(@{ from = 'mods/Rec.asi'; to = 'VICEHO~1.DLL' })),
    (New-ListEntry 'con' $luaZip),
    (New-ListEntry 'device' $modsZip @(@{ from = 'mods/Rec.asi'; to = 'Rec/nul.txt' })),
    (New-ListEntry 'othersdk' $modsZip @(@{ from = 'mods/Rec.asi'; to = 'ViceModSdk.asi' })),
    (New-ListEntry 'damaged' $crcList @(@{ from = 'mods/Rec.asi'; to = 'Rec.asi' })),
    (New-ListEntry 'morph' $slashZip @(@{ from = 'mods/Morph.asi'; to = 'Morph.asi' }, @{ from = 'mods/Morph.png'; to = 'Morph.png' }))) }
$listFile = "$ld\list.json"
[IO.File]::WriteAllText($listFile, ($listDoc | ConvertTo-Json -Depth 5))
$lst = @('-ListUrl', $listFile, '-NoPrompt', '-GameProcess', 'no-such-game')

$r = New-Tree
Invoke-Install $r (@('-ListMods') + $lst)
Assert-Run 'mod list: -ListMods shows every entry and changes nothing' 0 '^  wheel +The wheel mod 1\.0\.0 by someone: what wheel does$' `
    (@($script:out -match '^  (clock|wheel|badhash|faraway|hook|morph) ').Count -eq 6 -and -not (Test-Path "$r\$vh"))
$share = '\\localhost\' + $listFile.Replace(':', '$')
if (Test-Path -LiteralPath $share) {
    Invoke-Install $r @('-ListMods', '-ListUrl', $share, '-NoPrompt', '-GameProcess', 'no-such-game')
    Assert-Run 'mod list: a list in a shared folder' 0 '^  wheel +The wheel mod 1\.0\.0'
} else { Write-Host 'skip  mod list: a list in a shared folder: this account cannot open \\localhost\<drive>$' }
Invoke-Install $r (@('-FromList', 'clock') + $lst)
Assert-Run 'mod list: a Lua mod zip from the list goes in as -Mod would, size and SHA-256 checked' 0 '^The clock mod 1\.0\.0 by someone, from the mod list: clock\.zip \(size and SHA-256 checked' `
    ((Test-Path "$r\$mods\scripts\clock\main.lua") -and -not (Test-Path "$r\$vh"))
Invoke-Install $r (@('-FromList', 'wheel') + $lst)
Assert-Run 'mod list: a plain .asi zip by its copy rules, the config folder beside it, a record' 0 '^  Wheel\.asi +added \(not checked by ViceHook' `
    ((Test-Path "$r\$mods\Wheel.asi") -and (Test-Path "$r\$mods\Wheel\config.ini") -and (Test-Path "$r\$mods\Wheel\art\a.png") -and
     -not (Test-Path "$r\$mods\README.md") -and ([IO.File]::ReadAllText("$r\$mods\ViceHook-mods\wheel.json") -match 'config\.ini'))
[IO.File]::WriteAllText("$r\$mods\Wheel\config.ini", 'size=2')  # the player's own change: kept
Invoke-Install $r @('-RemoveMod', 'wheel', '-NoPrompt', '-GameProcess', 'no-such-game')
Assert-Run 'mod list: -RemoveMod takes the .asi and its files out, keeps a changed file' 0 '^  Wheel +1 file removed, 1 kept \(changed since\)$' `
    (-not (Test-Path "$r\$mods\Wheel.asi") -and -not (Test-Path "$r\$mods\Wheel\art") -and (Test-Path "$r\$mods\Wheel\config.ini"))
$r = New-Tree
Invoke-Install $r (@('-FromList', 'morph') + $lst)
Assert-Run 'mod list: a zip that has \ between folders (made on Windows) matches its copy rules' 0 '^  Morph\.asi +added' `
    ((Test-Path "$r\$mods\Morph.asi") -and (Test-Path "$r\$mods\Morph.png"))
foreach ($c in @(
    @{ id = 'badhash'; what = 'a download that is not the approved file'; pat = '^badhash: the download is not the file the list approved' },
    @{ id = 'faraway'; what = 'a download that is not a GitHub release file'; pat = '^faraway: its download is not a GitHub release file' },
    @{ id = 'hook'; what = 'a copy rule that would put ViceHook.dll in the mods folder'; pat = '^hook: it would put ViceHook\.dll in the mods folder' },
    @{ id = 'ownlist'; what = 'a copy rule that would put ViceHook-installed.json in the mods folder'; pat = '^ownlist: it would put ViceHook-installed\.json in the mods folder' },
    @{ id = 'record'; what = 'a copy rule into ViceHook-mods'; pat = '^record: it would put ViceHook-mods\\clock\.json in the mods folder' },
    @{ id = 'record2'; what = 'a copy rule into ViceHook-mods, written another way'; pat = '^record2: it would put vicehook-MODS\\' },
    @{ id = 'dot'; what = 'a copy rule to ViceHook-installed.json with a dot at the end'; pat = '^dot: it would put ViceHook-installed\.json in the mods folder' },
    @{ id = 'short'; what = 'a copy rule to a short name of Windows'; pat = '^short: VICEHO~1\.DLL is a short name Windows makes for another file' },
    @{ id = 'newlist'; what = 'a copy rule to ViceHook-installed.json.new'; pat = '^newlist: it would put ViceHook-installed\.json\.new in the mods folder' },
    @{ id = 'con'; what = 'an id Windows keeps for a device'; pat = '^con is not a package id' },
    @{ id = 'device'; what = 'a copy rule to a name Windows keeps for a device'; pat = '^device: Rec/nul\.txt is not a ' },
    @{ id = 'othersdk'; what = 'a copy rule that would put a loader in the mods folder'; pat = '^othersdk: it would put ViceModSdk\.asi in the mods folder' },
    @{ id = 'damaged'; what = 'a zip with a damaged file'; pat = "^damaged: its zip can't be unpacked: .+ is not whole" },
    @{ id = 'nothere'; what = 'an id the list does not have'; pat = '^nothere is not in the mod list' })) {
    $r = New-Tree
    Invoke-Install $r (@('-FromList', $c.id) + $lst)
    Assert-Run "mod list: $($c.what) is refused, nothing changed" 1 $c.pat (-not (Test-Path "$r\$mods\ViceHook-mods") -and -not (Test-Path "$r\$vh"))
}
}

if ($Part -eq 'modloader') {
# Our older vicerpf_mods.dll in a mods folder. The real ones stay out of git, so a stand-in is called 0.0.1 in a copy of
# install.ps1's table. The shipped script takes no hash from outside.
$ps1 = "$t\install.ps1"
$old = "$t\old-loader.dll"
[IO.File]::WriteAllText($old, 'an older loader stand-in')
$src = [IO.File]::ReadAllText("$repo\installer\install.ps1")
$row = "`$oldLoaders = @{`n    '$((Get-Hash $old).Replace('-', ''))' = '0.0.1'"
[IO.File]::WriteAllText($ps1, $src.Replace('$oldLoaders = @{', $row))
$zipped = "$t\vicerpf\vicerpf_mods.dll"
Put $dummy "$t\vicerpf\vicerpf.exe"  # with it, vicerpf\ is the zip's
$ml = "$mods\vicerpf_mods.dll"
$oldHash, $zipHash, $dummyHash = (Get-Hash $old), (Get-Hash $zipped), (Get-Hash $dummy)
$is = { param($path, $hash) (Test-Path -LiteralPath "$r\$path" -PathType Leaf) -and (Get-Hash "$r\$path") -eq $hash }
$quiet = { -not @($out -match 'vicerpf_mods').Count }
$no2nd = { -not @(Get-ChildItem "$r\$mods" -Filter 'vicerpf_mods*' | Where-Object { $_.Name -ne 'vicerpf_mods.dll' }).Count }

$r = New-Tree @{ $ml = $old; 'second\mods\vicerpf_mods.dll' = $old }
$both = '-ModsFolder', "$r\second\mods"
Invoke-Install $r (@('-DryRun') + $both) $ps1
Assert-Run 'mod loader: a dry run says what it would do and changes nothing' 0 'victory\\mods: would be replaced \(was 0\.0\.1\); backup: ' `
    ((& $is $ml $oldHash) -and (& $is 'second\mods\vicerpf_mods.dll' $oldHash) -and -not (Test-Path "$r\$bak") -and -not (Test-Path "$r\second\ViceHook-backup") -and (& $no2nd))
Invoke-Install $r $both $ps1
Assert-Run 'mod loader: an older one of ours is backed up and replaced' 0 'victory\\mods: replaced \(was 0\.0\.1\); backup: ' `
    ((& $is $ml $zipHash) -and (& $is "$bak\vicerpf_mods.dll" $oldHash) -and (& $no2nd))
Assert-Run 'mod loader: in every mods folder' 0 'second\\mods: replaced \(was 0\.0\.1\); backup: ' `
    ((& $is 'second\mods\vicerpf_mods.dll' $zipHash) -and (& $is 'second\ViceHook-backup\vicerpf_mods.dll' $oldHash))
Invoke-Install $r $both $ps1
Assert-Run "mod loader: the zip's own one there: no line, no change" 0 '^Nothing changed: ' ((& $quiet) -and (& $is $ml $zipHash) -and @(Get-ChildItem "$r\$bak" -ErrorAction SilentlyContinue).Count -eq 1)
Invoke-Install $r (@('-Uninstall') + $both) $ps1
Assert-Run 'mod loader: -Uninstall leaves it and its backup' 0 '^  ViceHook\.dll +removed' ((& $is $ml $zipHash) -and (& $is "$bak\vicerpf_mods.dll" $oldHash))

$r = New-Tree @{ $ml = $zipped }
Invoke-Install $r @() $ps1
Assert-Run "mod loader: the zip's own one there on a first install: no line, no backup" 0 '^  ViceHook\.dll +added' ((& $quiet) -and (& $is $ml $zipHash) -and -not (Test-Path "$r\$bak"))
$r = New-Tree @{ $vh = "$bin\ViceHook.dll"; $vm = "$bin\ViceMenu.asi"; $ml = $old }
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: replaced alone, the folder is listed as changed' 0 '^Changed:$' (& $is $ml $zipHash)
$r = New-Tree
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: none there, none added' 0 '^  ViceHook\.dll +added' ((& $quiet) -and -not (Test-Path "$r\$ml"))

$r = New-Tree @{ $ml = $old }
[IO.File]::SetAttributes("$r\$ml", 'ReadOnly')
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: a read-only one is replaced' 0 'victory\\mods: replaced \(was 0\.0\.1\); backup: ' ((& $is $ml $zipHash) -and (& $is "$bak\vicerpf_mods.dll" $oldHash) -and (& $no2nd))

# A folder that fails doesn't cost the others their new loader
$r = New-Tree @{ $ml = $old; "$vh.disabled" = $dummy; 'second\mods\vicerpf_mods.dll' = $old }
Invoke-Install $r @('-ModsFolder', "$r\second\mods") $ps1
Assert-Run 'mod loader: ViceHook.dll turned off in one folder: replaced in both' 1 'second\\mods: replaced ' ((& $is $ml $zipHash) -and (& $is 'second\mods\vicerpf_mods.dll' $zipHash))
$r = New-Tree @{ $ml = $old; $vh = $other; 'second\mods\vicerpf_mods.dll' = $old }
Invoke-Install $r @('-ModsFolder', "$r\second\mods") $ps1
Assert-Run "mod loader: a folder with another mod's ViceHook.dll is left alone, the other gets it" 1 'victory\\mods: an older one \(0\.0\.1\), kept with the rest of the folder$' `
    ((& $is $ml $oldHash) -and (& $is $vh (Get-Hash $other)) -and (& $is 'second\mods\vicerpf_mods.dll' $zipHash))

# The shipped script doesn't know the stand-in, so to it this is any unknown build
$r = New-Tree @{ $ml = $old }
Invoke-Install $r
Assert-Run 'mod loader: an unknown build is kept, with one line' 0 "victory\\mods: kept, it is a build this installer doesn't know$" `
    ((& $is $ml $oldHash) -and @($out -match 'vicerpf_mods').Count -eq 1 -and -not (Test-Path "$r\$bak"))

$r = New-Tree @{ $ml = $old; 'second\mods\vicerpf_mods.dll' = $old }
foreach ($dry in $true, $false) {
    $lock = [IO.File]::Open("$r\$ml", 'Open', 'Read', 'Read')  # as the game holds it: others can read it, not write or delete
    try { Invoke-Install $r (@('-ModsFolder', "$r\second\mods") + @(if ($dry) { '-DryRun' })) $ps1 } finally { $lock.Dispose() }
    Assert-Run "mod loader: in use$(if ($dry) { ', a dry run' }): one line, the old one whole" 1 'victory\\mods: NOT replaced \(in use\? close the game and run this again\)$' `
        ((& $is $ml $oldHash) -and @($out -match 'victory\\mods: ').Count -eq 1 -and (& $no2nd) -and -not (Test-Path "$r\$bak"))
}
Assert-Run 'mod loader: in use in one folder, the rest is installed' 1 'second\\mods: replaced' ((& $is 'second\mods\vicerpf_mods.dll' $zipHash) -and (& $is $vh $mine))
# The new file can't be written: a folder has its temporary name. Then one that can be written, but not swapped in.
$r = New-Tree @{ $ml = $old; "$ml.new\keep.txt" = $dummy }
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: the new file could not be written: the old one is whole' 1 'victory\\mods: NOT replaced ' ((& $is $ml $oldHash) -and (& $is "$ml.new\keep.txt" $dummyHash))
$r = New-Tree @{ $ml = $old }
$swap = "$t\swap.ps1"
[IO.File]::WriteAllText($swap, [IO.File]::ReadAllText($ps1).Replace('[IO.File]::Replace($temp,', 'if ((Read-Bytes $temp).Length) { throw "cut off here" }; [IO.File]::Replace($temp,'))
Invoke-Install $r @() $swap
Assert-Run 'mod loader: stopped between the write and the swap: the old one is whole, nothing left beside it' 1 'victory\\mods: NOT replaced ' ((& $is $ml $oldHash) -and (& $no2nd))
$r = New-Tree @{ $ml = $old }
[IO.File]::WriteAllText($swap, [IO.File]::ReadAllText($ps1).Replace('[IO.File]::Replace($temp,', 'if ((Read-Bytes $temp).Length) { [IO.File]::Delete($to); throw "half done" }; [IO.File]::Replace($temp,'))
Invoke-Install $r @() $swap
Assert-Run 'mod loader: the swap took the old one and then failed: the new one is there' 0 'victory\\mods: replaced ' ((& $is $ml $zipHash) -and (& $no2nd))
$r = New-Tree @{ $ml = $old; "$ml.new" = $dummy }  # .new: left from a run that was killed
$lock = [IO.File]::Open("$r\$ml", 'Open', 'Read', 'Read')
try { Invoke-Install $r @('-DryRun') $ps1 } finally { $lock.Dispose() }
Assert-Run 'mod loader: a dry run deletes nothing' 1 'victory\\mods: NOT replaced ' ((& $is $ml $oldHash) -and (& $is "$ml.new" $dummyHash))
# -Update from this script on a later zip: the loader it is pinned to is the older one then
$r = New-Tree @{ $ml = $dummy }
[IO.File]::WriteAllText($swap, ([IO.File]::ReadAllText($ps1) -replace "(?m)^(\`$loaderPin = .* Sha256 = ')[0-9a-f]{64}'", "`${1}$($dummyHash.Replace('-', ''))'"))
Invoke-Install $r @() $swap
Assert-Run "mod loader: the script's own loader is older than another one in the zip" 0 'victory\\mods: replaced \(was \d' (& $is $ml $zipHash)
$r = New-Tree @{ $ml = $old; $bak = $dummy }  # a file where the backup folder goes
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: no backup, no replacing' 1 'victory\\mods: NOT replaced: it could not be backed up to ' (& $is $ml $oldHash)

$r = New-Tree @{ "$ml.new" = $zipped; 'second\mods\vicerpf_mods.dll.new' = $dummy }  # a swap that stopped halfway, and a .new that isn't the zip's
Invoke-Install $r @('-DryRun', '-ModsFolder', "$r\second\mods") $ps1
Assert-Run 'mod loader: a dry run does not finish a half-done swap' 0 'victory\\mods: would be put in place' ((& $is "$ml.new" $zipHash) -and -not (Test-Path "$r\$ml"))
Invoke-Install $r @('-ModsFolder', "$r\second\mods") $ps1
Assert-Run 'mod loader: a half-done swap is finished' 0 'victory\\mods: put in place, an earlier run stopped halfway' ((& $is $ml $zipHash) -and (& $no2nd))
Assert-Run "mod loader: another .new is left alone, and said" 0 "second\\mods: kept, it is a build this installer doesn't know" ((& $is 'second\mods\vicerpf_mods.dll.new' $dummyHash) -and -not (Test-Path "$r\second\mods\vicerpf_mods.dll"))

$r = New-Tree @{ "$ml.new" = $old }  # the same from an older zip
Invoke-Install $r @('-DryRun') $ps1
Assert-Run 'mod loader: a dry run leaves an older .new as it is' 0 'victory\\mods: would be put in place' ((& $is "$ml.new" $oldHash) -and -not (Test-Path "$r\$ml"))
Invoke-Install $r @() $ps1
Assert-Run "mod loader: only an older .new of ours is there: the zip's loader goes in" 0 'victory\\mods: replaced \(was ' ((& $is $ml $zipHash) -and (& $no2nd))

$r = New-Tree @{ $ml = $dummy }  # and an old zip: its loader is one of the older ones
Put $old $zipped
[IO.File]::WriteAllText($swap, [IO.File]::ReadAllText($ps1).Replace($row, "$row`n    '$($dummyHash.Replace('-', ''))' = '0.0.2'"))
Invoke-Install $r @() $swap
Assert-Run "mod loader: an old zip's loader replaces nothing" 0 '^  ViceHook\.dll +added' ((& $quiet) -and (& $is $ml $dummyHash))
$r = New-Tree @{ $ml = $old }
Remove-Item -LiteralPath $zipped
Invoke-Install $r @() $ps1
Assert-Run 'mod loader: a zip without the loader changes nothing' 0 '^vicerpf copied to ' ((& $quiet) -and (& $is $ml $oldHash) -and -not (Test-Path "$r\$bak"))
}

if ($Part -eq 'runners') {
# B70 and B62: every runner's own folders. Its program is an empty file. $list: a path in the tree, a folder when it ends in \
function New-Runner([string[]]$list) {
    $r = New-Tree
    Remove-Item -LiteralPath "$r\LocalAppData\victory" -Recurse -Force  # no VIctory: only the runner is there
    foreach ($p in $list) {
        if ($p.EndsWith('\')) { New-Item -ItemType Directory -Force -Path "$r\$p" | Out-Null } else { Put $dummy "$r\$p" }
    }
    $r
}
function Set-Text([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force -Path (Split-Path $path) | Out-Null
    [IO.File]::WriteAllText($path, $text)
}
# The mods folders the last run named, without the tree's own path
function Get-Targets([string]$r) {
    @($script:out | Where-Object { $_ -match '^\S.*: ([A-Za-z]:\\.*)$' } | ForEach-Object { if ($_ -match ': ([A-Za-z]:\\.*)$') { $Matches[1].Replace("$r\", '') } } |
        Where-Object { $_ -match '\\mods$' } | Sort-Object)
}
$la = 'LocalAppData'
$al = "$la\AmericasLauncher\sources\vodka\target\release"
$make = 'make a `mods` folder'

# Each runner that loads mods: its tree, and the only folders a dry run may name
foreach ($c in @(
    @{ what = 'larp-more-better, unzipped'; tree = 'Games\LMB\bin\larp.exe', 'Games\LMB\mods\'; want = 'Games\LMB\mods' },
    @{ what = 'larp-more-better from AmericasLauncher'; tree = "$la\larp-more-better\bin\larp.exe", "$la\larp-more-better\mods\"; want = "$la\larp-more-better\mods" },
    @{ what = 'larp-more-better with no mods folder yet'; tree = , "$la\larp-more-better\bin\larp.exe"; want = "$la\larp-more-better\mods" },
    @{ what = 'LarpCity from AmericasLauncher'; tree = "$la\CNF-Larp-Community\bin\larp.exe", "$la\CNF-Larp-Community\mods\"; want = "$la\CNF-Larp-Community\mods" },
    @{ what = 'a larp not in bin, with its launcher above'; tree = 'Games\L\app\larp.exe', 'Games\L\larp-launcher.exe', 'Games\L\mods\'; want = 'Games\L\mods' },
    @{ what = 'Larp-AMD'; tree = "$la\CNF-Larp-AMD\bin\larp.exe", "$la\CNF-Larp-AMD\mods\"; want = "$la\CNF-Larp-AMD\mods" },
    @{ what = 'MiniXS'; tree = "$la\minixs\MiniXS.exe", "$la\minixs\mods\"; want = "$la\minixs\mods" },
    @{ what = 'EngineHook that was started before, no mods folder yet'; tree = 'Games\EngineHook-3.5.1\enginehook.exe', 'Games\EngineHook-3.5.1\data\'; want = 'Games\EngineHook-3.5.1\mods'; say = '^\W*EngineHook keeps all mods off after' },
    @{ what = 'EngineHook with its settings file'; tree = 'Games\EH\enginehook.exe', 'Games\EH\enginehook.toml'; want = 'Games\EH\mods' },
    @{ what = 'Kovak and Vodka-RDNA'; tree = 'AppData\app.kovak\mods\', 'AppData\app.vglalala.vodka-rdna\mods\'; want = 'AppData\app.kovak\mods', 'AppData\app.vglalala.vodka-rdna\mods' },
    @{ what = 'CNF 2.0 with a mods folder beside cnf.exe'; tree = 'Games\CNF\bin\cnf.exe', 'Games\CNF\bin\mods\'; want = 'Games\CNF\bin\mods'; say = '^Found CNF at .*\\cnf\.exe\. If there is no new .*xinput1_4\.dll.* release notes say what we tried on CNF\.' },
    @{ what = 'CNF 2.0 with a mods folder beside bin'; tree = 'Games\CNF\bin\cnf.exe', 'Games\CNF\mods\'; want = 'Games\CNF\mods'; say = '^Found CNF at ' },
    @{ what = 'Nerr'; tree = 'Games\Nerr\larp-nerr.exe', 'Games\Nerr\mods\'; want = 'Games\Nerr\mods'; say = 'LARP_LOAD_MODS=1' },
    @{ what = 'ReVIctory'; tree = , "$la\revictory\"; want = "$la\revictory\mods"; say = 'VICTORY_MODS=1' },
    @{ what = "Bogdy's VIctory, installed and one of its launcher's versions"; tree = "$la\VIctoryBogdy\victory-amd.exe", "$la\VIctoryBogdy\mods\", "$la\VIctoryBogdy\launcher\versions\v2.4.0\victory-nvidia.exe", "$la\VIctoryBogdy\launcher\versions\v2.4.0\mods\"
       want = "$la\VIctoryBogdy\launcher\versions\v2.4.0\mods", "$la\VIctoryBogdy\mods" },
    @{ what = 'a build from VILauncher'; tree = "$la\VILauncher\target\a_b\bin\larp.exe", "$la\VILauncher\target\a_b\mods\"; want = "$la\VILauncher\target\a_b\mods" },
    @{ what = 'a VODKA that AmericasLauncher built, no mods folder yet, not its deps folder'; tree = "$al\vodka.exe", "$al\deps\vodka.exe"; want = "$al\mods" },
    @{ what = 'the same with an AmericasLauncher in a folder of its own'; tree = 'Games\AmericasLauncher\sources\vodka\target\release\vodka.exe', 'Games\AmericasLauncher\sources\vodka\target\release\deps\vodka.exe'
       want = 'Games\AmericasLauncher\sources\vodka\target\release\mods' }
)) {
    $r = New-Runner $c.tree
    Invoke-Install $r '-DryRun'
    $got = Get-Targets $r
    Assert-Run "runners: $($c.what)" 0 $(if ($c.say) { $c.say } else { 'would be ' }) (($got -join '|') -eq ($c.want -join '|') -and
        -not ($out -match $make) -and -not (Get-ChildItem $r -Recurse -Filter 'ViceHook.dll'))
}

# Each one that loads no mods: its message, nothing placed, no folder made. A real run, not a dry one.
$found = 'Found larp at .*, with no mods folder\. Make a `mods` folder beside it and run this again\. If your build loads no mods \(GIMZZY, the original CNF-Larp\)'
foreach ($c in @(
    @{ what = 'the original CNF-Larp'; tree = , "$la\CNF-Larp\bin\larp.exe"; say = "$found.*xinput1_4\.dll" },
    @{ what = 'the original CNF-Larp, built in a folder of its own'; tree = , 'Games\CNF-Larp\target\release\larp.exe'; say = "$found.*xinput1_4\.dll" },
    @{ what = 'GIMZZY'; tree = , "$la\gimzzylarp\bin\larp.exe"; say = $found },
    @{ what = 'GIMZZY with larp''s data folder'; tree = "$la\gimzzylarp\bin\larp.exe", "$la\larp\"; say = $found },
    @{ what = 'CNF 2.0'; tree = , 'Games\CNF\bin\cnf.exe'; say = '^Found CNF at .*\\cnf\.exe, with no mods folder\. To try ViceHook there, make a `mods` folder beside `cnf\.exe`.*xinput1_4\.dll.* release notes say what we tried on CNF\.' },
    @{ what = 'Vesper'; tree = 'Games\Vesper\VesperLauncher.exe', 'Games\Vesper\vesper\vesper.exe'; say = '^Found Vesper at .*\\vesper\.exe\. It has no mod loader' },
    @{ what = 'Kelvaroq'; tree = "$la\Kelvaroq\mods\", 'Games\Kelvaroq\native\kelvaroq-engine.exe'; say = '^Found Kelvaroq\. .*ViceHookKelvaroq\.dll' },
    @{ what = 'Keystone in a game folder'; tree = , 'Games\Game\mods\.keystone\boot\'; say = '^Found Keystone at .*\\Game\\mods\. It only loads mods with a `mod\.json`' },
    @{ what = 'Kovak'; tree = , 'Games\Kovak\kovak.exe'; say = '^Found Kovak at .*Its mods folder is `%APPDATA%\\app\.kovak\\mods`' },
    @{ what = 'EngineHook that was only unzipped'; tree = , 'Games\EH\enginehook.exe'; say = '^Found EngineHook at .*, with no mods folder' },
    @{ what = 'Leonida'; tree = 'Games\Leonida\leonida.exe', 'Games\Leonida\mods\'; say = '^Found Leonida at .*mod\.json' }
)) {
    $r = New-Runner $c.tree
    $before = @(Get-ChildItem $r -Recurse | ForEach-Object FullName) -join '|'
    Invoke-Install $r
    $once = @($out -match $c.say).Count -eq 1
    Assert-Run "runners: $($c.what): a message, nothing installed" 1 $c.say ($once -and @($out -match '^Nothing installed: ').Count -and -not ($out -match 'No layer found|make that folder') -and
        (@(Get-ChildItem $r -Recurse | ForEach-Object FullName) -join '|') -eq $before)
}

# larp's own mods folder is used: the note says that one, not "no mods folder"
foreach ($c in @(
    @{ what = 'a larp'; tree = 'Games\X\larp.exe', "$la\larp\" },
    @{ what = 'GIMZZY'; tree = "$la\gimzzylarp\bin\larp.exe", "$la\larp\mods\" }
)) {
    $r = New-Runner $c.tree
    Invoke-Install $r
    Assert-Run "runners: $($c.what) with no mods folder beside it, and larp's own in AppData" 0 '^\W*Found larp at .*\. It has no `mods` folder beside it, so larp uses its own, .*\\LocalAppData\\larp\\mods\. .*make a `mods` folder beside it.*xinput1_4\.dll' (
        ((Get-Targets $r) -join '|') -eq "$la\larp\mods" -and (Get-Hash "$r\$la\larp\mods\ViceHook.dll") -eq $mine -and -not ($out -match 'with no mods folder'))
}

$r = New-Runner 'Games\Keyed\larp.exe', 'Games\Keyed\mods\.keystone\'
Invoke-Install $r
Assert-Run 'runners: a mods folder beside larp.exe that is Keystone''s is left alone' 1 '^Found Keystone at ' (-not (Test-Path "$r\Games\Keyed\mods\ViceHook.dll"))

# ViceHook already in a folder that is Keystone's now: updated, listed and removed like any other
foreach ($exe in 'Games\Keyed\larp.exe', 'Games\Keyed\other.exe') {
    $r = New-Runner $exe, 'Games\Keyed\mods\.keystone\'
    Put $lean "$r\Games\Keyed\mods\ViceHook.dll"
    Invoke-Install $r '-Replace'
    Assert-Run "runners: an older ViceHook in Keystone's mods folder beside $(Split-Path $exe -Leaf) is updated" 0 '^  ViceHook\.dll +' (
        (Get-Hash "$r\Games\Keyed\mods\ViceHook.dll") -eq $mine -and -not ($out -match 'Found Keystone'))
}
$r = New-Runner 'Games\Keyed\larp.exe', 'Games\Keyed\mods\'
Invoke-Install $r
New-Item -ItemType Directory -Path "$r\Games\Keyed\mods\.keystone" | Out-Null
Invoke-Install $r '-Doctor'
Assert-Run 'runners: -Doctor lists ViceHook in a mods folder that became Keystone''s' $code '\\Games\\Keyed\\mods' (-not ($out -match 'Found Keystone'))
Invoke-Install $r '-Uninstall'
Assert-Run 'runners: -Uninstall takes ViceHook out of it' 0 '^  ViceHook\.dll +removed$' (-not (Test-Path "$r\Games\Keyed\mods\ViceHook.dll"))

# CNF 2.0 with ViceHook's loader beside cnf.exe already: no word about putting it there, and -Uninstall takes ViceHook out
$r = New-Runner 'Games\CNF\bin\cnf.exe', 'Games\CNF\bin\mods\'
[IO.File]::WriteAllBytes("$r\Games\CNF\bin\xinput1_4.dll", [Text.Encoding]::Unicode.GetBytes('ViceHookLoader.log'))
Invoke-Install $r
Assert-Run 'runners: CNF 2.0 with the ViceHook loader there' 0 '\\CNF\\bin has the ViceHook loader' ((Get-Hash "$r\Games\CNF\bin\mods\ViceHook.dll") -eq $mine -and -not ($out -match 'Found CNF'))
Invoke-Install $r '-Uninstall'
Assert-Run 'runners: -Uninstall takes ViceHook out of CNF 2.0' 0 '^  ViceHook\.dll +removed$' (-not (Test-Path "$r\Games\CNF\bin\mods\ViceHook.dll"))

# LARP_MODS_DIR is not for larp-more-better, or for a larp that its own launcher starts
foreach ($c in @(
    @{ what = 'larp-more-better'; tree = "$la\larp-more-better\bin\larp.exe", "$la\larp-more-better\mods\"; want = "$la\larp-more-better\mods" },
    @{ what = 'a larp with its launcher'; tree = 'Games\L\bin\larp.exe', 'Games\L\larp-launcher.exe', 'Games\L\mods\'; want = 'Games\L\mods' }
)) {
    $r = New-Runner $c.tree
    Put $lean "$r\Lmd\mods\ViceHook.dll"
    Invoke-Install $r '-DryRun' "$repo\installer\install.ps1" "$r\Lmd\mods"
    Assert-Run "runners: $($c.what) with ViceHook in LARP_MODS_DIR: only its own mods folder" 0 'would be ' (((Get-Targets $r) -join '|') -eq $c.want)
}

$r = New-Runner "$la\CNF-Larp\bin\larp.exe", 'Games\LMB\bin\larp.exe', 'Games\LMB\mods\'
Invoke-Install $r
Assert-Run 'runners: one that loads no mods beside one that does: only that one gets the files' 0 $found ((Get-Hash "$r\Games\LMB\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\$la\CNF-Larp\mods"))

# Bogdy's own ViceHook.dll: replaced, said, and kept in the backup
$r = New-Runner "$la\VIctoryBogdy\victory-amd.exe"
Put $fork "$r\$la\VIctoryBogdy\mods\ViceHook.dll"
Put $dummy "$r\$la\VIctoryBogdy\mods\BogdyMenu.asi"
$was = Get-Hash $fork
Invoke-Install $r '-Replace'
$kept = @(Get-ChildItem "$r\$la\VIctoryBogdy\ViceHook-backup" -Recurse -File -ErrorAction SilentlyContinue | Where-Object { (Get-Hash $_.FullName) -eq $was })
Assert-Run 'runners: Bogdy''s own ViceHook.dll is replaced, said so, and backed up; its menu stays' 0 '^Bogdy''s VIctory comes with its own ViceHook\.dll' (
    $kept.Count -eq 1 -and (Get-Hash "$r\$la\VIctoryBogdy\mods\ViceHook.dll") -eq $mine -and (Test-Path "$r\$la\VIctoryBogdy\mods\BogdyMenu.asi"))

# VILauncher with a folder of its own choice
$r = New-Runner 'VIL\target\a_b\bin\larp.exe', 'VIL\target\a_b\mods\'
Set-Text "$r\AppData\VILauncher\settings.json" (@{ install_dir = "$r\VIL" } | ConvertTo-Json)
Invoke-Install $r '-DryRun'
Assert-Run 'runners: a build in the folder set in VILauncher' 0 '^larp: .*\\VIL\\target\\a_b\\mods$'

# ReVIctory loads the game folder's mods first, so a ViceHook there is the one updated
$r = New-Runner "$la\revictory\", 'Games\GTA6\victory.exe', 'Games\GTA6\game_scarlett_master.exe'
Put $lean "$r\Games\GTA6\mods\ViceHook.dll"
Invoke-Install $r '-DryRun'
Assert-Run 'runners: ReVIctory with ViceHook in the game folder: that one is updated' 0 '^ReVIctory: .*\\Games\\GTA6\\mods$' ((Get-Targets $r) -join '|' -eq 'Games\GTA6\mods')
$r = New-Runner "$la\revictory\", 'Games\Bogdy\victory.exe'
Put $lean "$r\Games\Bogdy\mods\ViceHook.dll"
Invoke-Install $r '-DryRun'
Assert-Run 'runners: ReVIctory beside an unzipped VIctory of Bogdy''s: no game there, so not the game folder' 0 '^ReVIctory: ' (((Get-Targets $r) -join '|') -eq "$la\revictory\mods")

# B62: AmericasLauncher's config
$config = "$la\AmericasLauncher\config.json"
$built = 'Runners\sources\vodka\target\release'
$r = New-Runner "$built\vodka.exe"
Set-Text "$r\$config" (@{ CustomRunnersDir = "$r\Runners"; VodkaInstallDir = '' } | ConvertTo-Json)
Invoke-Install $r
Assert-Run 'runners: VODKA built under CustomRunnersDir: installed in mods beside it' 0 '^VODKA \(built by AmericasLauncher\): ' ((Get-Hash "$r\$built\mods\ViceHook.dll") -eq $mine -and -not (Test-Path "$r\$built\ViceHook.dll"))

$r = New-Runner "$al\vodka.exe", "$la\vodka\vodka.exe"
Put $lean "$r\$la\vodka\mods\ViceHook.dll"
Invoke-Install $r '-Replace'
Assert-Run 'runners: AmericasLauncher''s VODKA with ViceHook in the installed VODKA too: both updated' 0 '^VODKA \(built by AmericasLauncher\): ' (
    (Get-Hash "$r\$al\mods\ViceHook.dll") -eq $mine -and (Get-Hash "$r\$la\vodka\mods\ViceHook.dll") -eq $mine)

$r = New-Runner "$al\vodka.exe"
Put $lean "$r\$la\vodka\mods\ViceHook.dll"  # the mods folder is left, its vodka.exe is not there
Invoke-Install $r '-Replace'
Assert-Run 'runners: the same with only the mods folder left there' 0 '^VODKA \(built by AmericasLauncher\): ' (
    (Get-Hash "$r\$al\mods\ViceHook.dll") -eq $mine -and (Get-Hash "$r\$la\vodka\mods\ViceHook.dll") -eq $mine)

$r = New-Runner 'My VODKA\vodka.exe'
Set-Text "$r\$config" (@{ VodkaInstallDir = "$r\My VODKA" } | ConvertTo-Json)
Invoke-Install $r '-DryRun'
Assert-Run 'runners: VODKA in VodkaInstallDir' 0 '^VODKA: .*\\My VODKA\\mods$'

$r = New-Runner 'Games\VODKA\vodka.exe'  # the search meets this one before the config that names it
Set-Text "$r\Games\x\AmericasLauncher\config.json" (@{ VodkaInstallDir = "$r\Games\VODKA" } | ConvertTo-Json)
Invoke-Install $r '-DryRun'
Assert-Run 'runners: VODKA met by the search before the AmericasLauncher that names it' 0 '^VODKA: .*\\Games\\VODKA\\mods$' (-not ($out -match 'no mods folder beside it'))

# TRAP: a folder in the tree with a runner for each of the three settings, named in a way that must not be followed
foreach ($bad in '{ not json', '', '[]', 'null', '"text"', '{"CustomRunnersDir":5,"VodkaInstallDir":["C:\\x"]}', '{"CustomRunnersDir":{"a":1},"VodkaInstallDir":true}',
    '{"CustomRunnersDir":"\\\\no-such-host\\share","VodkaInstallDir":"..\\.."}', '{"CustomRunnersDir":"C:\\no such folder","VodkaInstallDir":"C:\\a<b>|?*"}', '{"CustomRunnersDir":"C:\\","VodkaInstallDir":"C:"}',
    '{"CustomRunnersDir":"\\\\?\\TRAP","VodkaInstallDir":"\\\\?\\TRAP"}', '{"CustomRunnersDir":["TRAP"],"VodkaInstallDir":["TRAP"]}') {
    $r = New-Runner "$al\vodka.exe", 'Trap\vodka.exe', 'Trap\mods\', 'Trap\sources\vodka\target\release\vodka.exe', 'Trap\target\a_b\bin\larp.exe', 'Trap\target\a_b\mods\'
    $what = if ($bad) { $bad } else { 'nothing' }
    $bad = $bad.Replace('TRAP', "$r\Trap".Replace('\', '\\'))
    Set-Text "$r\$config" $bad
    Set-Text "$r\AppData\VILauncher\settings.json" $bad.Replace('CustomRunnersDir', 'install_dir')
    Invoke-Install $r '-DryRun'
    Assert-Run "runners: a config with $what is skipped" 0 '^VODKA \(built by AmericasLauncher\): ' (((Get-Targets $r) -join '|') -eq "$al\mods" -and -not ($out -match '\\Trap'))
}
}

if ($fails) { Write-Host "FAIL: $fails (the trees are in $t)"; exit 1 }
Remove-Item -LiteralPath $t -Recurse -Force
Write-Host 'PASS'
