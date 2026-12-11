# Installs or updates ViceHook in the mods folder of every layer on this PC: VIctory (and its forks), darner, larp
# and VODKA. Double-click install.bat, or run: powershell -ExecutionPolicy Bypass -File install.ps1
#
# It copies the .dll and .asi files from the bin folder beside it (ViceHook.dll, ViceMenu.asi) into each mods folder,
# over an older ViceHook there. Nothing else in the folder is touched: ViceMenu.ini (your settings) and other mods
# stay. A layer that isn't installed is skipped. At the end it lists the folders it changed.
#
# Where it looks:
#   VIctory  %LOCALAPPDATA%\victory\mods (once the game has run under VIctory)
#   darner   %DARNER_HOME%\mods, else %LOCALAPPDATA%\darner\mods
#   larp     %LOCALAPPDATA%\larp\mods, %LARP_MODS_DIR%, and the mods folder beside each larp.exe it finds
#   VODKA    %LARP_MODS_DIR%, and the mods folder beside each vodka.exe it finds
# larp.exe and vodka.exe are looked for on every fixed drive and in your user folder, up to -Depth folders deep (it
# can take a minute); a copy with no mods folder beside it (or beside its bin folder) is skipped, and named.
#
# Lua mods: install.bat -Mod <mod.zip> [-Mod <other.zip>] puts each mod (a zip made by a mod's tools\package.ps1:
# every file under scripts/<id>/) into scripts\<id>\ of every mods folder, and nothing else. Files the mod saved
# there (its settings, a garage) stay; the mod's own files are replaced.
#
# Options:
#   -Mod <zips>              install these Lua mods instead of ViceHook
#   -DryRun                  only say what it would do
#   -ModsFolder <folders>    also install into these folders
#   -SearchRoot <folders>    look for larp.exe and vodka.exe here instead
#   -Depth <n>               how deep to look (default 5)
#   -LocalAppData, -DarnerHome, -LarpModsDir   in place of those variables
[CmdletBinding()]
param(
    [string[]]$Mod = @(),
    [switch]$DryRun,
    [string[]]$ModsFolder = @(),
    [string[]]$SearchRoot,
    [int]$Depth = 5,
    [string]$LocalAppData = $env:LOCALAPPDATA,
    [string]$DarnerHome = $env:DARNER_HOME,
    [string]$LarpModsDir = $env:LARP_MODS_DIR,
    [string]$From  # the release's bin folder; default: the one beside this script
)
$ErrorActionPreference = 'Stop'
if (-not $From) { $From = Join-Path $PSScriptRoot 'bin' }  # Windows PowerShell 5.1 has no $PSScriptRoot in param defaults

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$mods = @()
foreach ($z in $Mod) {
    if (-not (Test-Path -LiteralPath $z -PathType Leaf)) { Write-Host "No file $z"; exit 1 }
    $full = (Resolve-Path -LiteralPath $z).Path
    $zip = [IO.Compression.ZipFile]::OpenRead($full)
    try { $names = @($zip.Entries | Where-Object { $_.Name } | ForEach-Object { $_.FullName }) } finally { $zip.Dispose() }
    $ids = @($names | ForEach-Object { if ($_ -match '^scripts/([A-Za-z0-9_-]+)/[^:\\]+$') { $Matches[1] } else { '' } } | Sort-Object -Unique)
    $bad = $ids.Count -ne 1 -or -not $ids[0] -or ($names -notcontains "scripts/$($ids[0])/main.lua") -or
           @($names | Where-Object { $_ -match '(^|/)\.\.(/|$)' }).Count
    if ($bad) { Write-Host "$z is not a Lua mod zip (every file under scripts/<id>/, with scripts/<id>/main.lua)"; exit 1 }
    $mods += [pscustomobject]@{ Path = $full; Id = $ids[0]; Count = $names.Count }
}

$files = @()
if (-not $mods) {
    $files = @(Get-ChildItem -LiteralPath $From -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.dll', '.asi' })
    if (-not ($files | Where-Object { $_.Name -eq 'ViceHook.dll' })) {
        Write-Host "No ViceHook.dll in $From`: run this from the unzipped ViceHook release."
        exit 1
    }
}

$targets = [ordered]@{}  # mods folder -> the layers that use it
function Add-Target([string]$layer, [string]$mods) {
    $full = [IO.Path]::GetFullPath($mods).TrimEnd('\')
    if (-not $targets.Contains($full)) { $targets[$full] = @() }
    if ($targets[$full] -notcontains $layer) { $targets[$full] += $layer }
}

function Test-Dir([string]$path) { $path -and (Test-Path -LiteralPath $path -PathType Container) }

if (Test-Dir $LocalAppData) {
    if (Test-Dir (Join-Path $LocalAppData 'victory')) { Add-Target 'VIctory' (Join-Path $LocalAppData 'victory\mods') }
    if (-not (Test-Dir $DarnerHome) -and (Test-Dir (Join-Path $LocalAppData 'darner'))) {
        Add-Target 'darner' (Join-Path $LocalAppData 'darner\mods')
    }
    if (Test-Dir (Join-Path $LocalAppData 'larp')) { Add-Target 'larp' (Join-Path $LocalAppData 'larp\mods') }
}
if (Test-Dir $DarnerHome) { Add-Target 'darner' (Join-Path $DarnerHome 'mods') }
if (Test-Dir $LarpModsDir) { Add-Target 'larp / VODKA (LARP_MODS_DIR)' $LarpModsDir }

# larp.exe and vodka.exe: a breadth-first walk, skipping system folders and links.
if (-not $SearchRoot) {
    $SearchRoot = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady } |
                    ForEach-Object { $_.RootDirectory.FullName }) + @($env:USERPROFILE)
}
$skip = @('Windows', '$Recycle.Bin', 'System Volume Information', 'ProgramData', 'AppData', 'node_modules', '.git')
Write-Host "Looking for larp.exe and vodka.exe in $($SearchRoot -join ', ') (up to $Depth folders deep; this can take a minute)..."
$skipped = @()
$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
$queue = New-Object 'System.Collections.Generic.Queue[object]'
foreach ($r in $SearchRoot) { if (Test-Dir $r) { $queue.Enqueue(@([IO.Path]::GetFullPath($r), 0)) } }
while ($queue.Count) {
    $dir, $d = $queue.Dequeue()
    if (-not $seen.Add($dir)) { continue }
    foreach ($name in 'larp.exe', 'vodka.exe') {
        $exe = Join-Path $dir $name
        if (-not [IO.File]::Exists($exe)) { continue }
        $layer = if ($name -eq 'vodka.exe') { 'VODKA' } else { 'larp' }
        # The mods folder beside the exe; for an exe in bin\ (larp's layout), the one beside bin\.
        # Only where that mods folder exists: copies of the exe (backups, build folders) have none.
        $base = if ((Split-Path $dir -Leaf) -eq 'bin' -and -not (Test-Dir (Join-Path $dir 'mods'))) { Split-Path $dir } else { $dir }
        if (Test-Dir (Join-Path $base 'mods')) { Add-Target $layer (Join-Path $base 'mods') }
        else { $skipped += "$layer at $exe (no mods folder beside it)" }
    }
    if ($d -ge $Depth) { continue }
    try {
        foreach ($sub in [IO.Directory]::EnumerateDirectories($dir)) {
            $leaf = Split-Path $sub -Leaf
            if ($skip -contains $leaf -or ([IO.File]::GetAttributes($sub) -band [IO.FileAttributes]::ReparsePoint)) { continue }
            $queue.Enqueue(@($sub, ($d + 1)))
        }
    } catch { }  # a folder this user can't read
}
foreach ($m in $ModsFolder) { Add-Target 'given' $m }
foreach ($s in $skipped) { Write-Host "Skipped ${s}: make that folder, or name it with -ModsFolder" }

if (-not $targets.Count) {
    Write-Host ""
    Write-Host "No layer found. Run the game once under your layer, or name the mods folder: install.bat -ModsFolder <folder>"
    exit 1
}

$changed = @()
$failed = 0
foreach ($dir in @($targets.Keys)) {
    Write-Host ""
    Write-Host "$($targets[$dir] -join ', '): $dir"
    $did = $false
    if (-not (Test-Dir $dir) -and -not $DryRun) { New-Item -ItemType Directory -Path $dir | Out-Null }
    foreach ($m in $mods) {
        $to = Join-Path $dir "scripts\$($m.Id)"
        $state = if (Test-Dir $to) { 'updated (its saved files kept)' } else { 'added' }
        if ($DryRun) { $state = "would be $state" }
        else {
            $zip = [IO.Compression.ZipFile]::OpenRead($m.Path)
            try {
                foreach ($e in $zip.Entries) {
                    if (-not $e.Name) { continue }
                    $out = Join-Path $dir ($e.FullName.Replace('/', '\'))
                    New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                    [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $out, $true)
                }
                $did = $true
            } catch { $state = 'NOT installed (a file in use?)'; $failed++ } finally { $zip.Dispose() }
        }
        Write-Host ("  scripts\{0,-18} {1} ({2} files)" -f $m.Id, $state, $m.Count)
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.asi'))) { Write-Host "  No ViceMenu.asi here: install ViceHook too, or the mod won't run" }
    }
    foreach ($f in $files) {
        $to = Join-Path $dir $f.Name
        $state = if (-not (Test-Path -LiteralPath $to)) { 'added' }
                 elseif ((Get-FileHash -LiteralPath $to).Hash -eq (Get-FileHash -LiteralPath $f.FullName).Hash) { 'already this version' }
                 else { 'replaced' }
        if ($state -ne 'already this version') {
            if ($DryRun) { $state = "would be $state" }
            else {
                try { Copy-Item -LiteralPath $f.FullName -Destination $to -Force; $did = $true }
                catch { $state = 'NOT copied (in use? close the game and run this again)'; $failed++ }
            }
        }
        Write-Host ("  {0,-16} {1}" -f $f.Name, $state)
    }
    if (-not $mods -and (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.ini'))) { Write-Host ("  {0,-16} {1}" -f 'ViceMenu.ini', 'kept (your settings)') }
    if ($did) { $changed += $dir }
}

Write-Host ""
if ($DryRun) { Write-Host "Dry run: nothing was changed." }
elseif ($changed) { Write-Host "Changed:"; $changed | ForEach-Object { Write-Host "  $_" } }
else { Write-Host "Nothing changed: every folder already has this version." }
if ($failed) { Write-Host "$failed file(s) could not be copied."; exit 1 }
