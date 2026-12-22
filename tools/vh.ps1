# vh: make, test, package and deploy a ViceHook mod from the command line.
#   .\vh.bat new lua|cpp|rust|js|cs NAME [-Dir FOLDER]   a new mod in FOLDER\NAME (default: here), from ViceHook's templates
#   .\vh.bat test [MOD]                                  its tests (Lua), or a build (C++, Rust), or a syntax check (JS)
#   .\vh.bat package [MOD]                               MOD\dist\<id>-<version>.zip, a package install.bat -Mod installs
#   .\vh.bat deploy [MOD|ZIP] [-Mods FOLDER]             into that mods folder, or the one this PC has with ViceHook in it
#   .\vh.bat doctor [-Mods FOLDER]                       install.ps1 -Doctor: what's wrong in each mods folder it finds (and FOLDER)
# MOD is the mod's folder (default: here). -SearchRoot FOLDER looks for the game's layers there, not on every drive.
# The layers' usual folders in AppData are always looked in too.
# -Lua names another Lua 5.4 for the Lua tests (default: the lua.exe beside this file, else lua5.4 or lua on PATH).
# From the release zip, run vh.bat and not vh.ps1, which Windows blocks by default. On Linux, run vh.ps1 with PowerShell 7.

# The arguments are read by hand: PowerShell's own errors for a wrong one don't say what to do. A wrong command, a
# failed test and every other error end in one plain message and exit code 1 (the catch at the end of this file).
$words = $args
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$windows = $env:OS -eq 'Windows_NT'
$Dir = '.'; $Mods = ''; $Lua = ''; $SearchRoot = ''
$told = $false
# What to type for vh. Not .\vh: PowerShell takes that as vh.ps1, which it doesn't run by default.
$vh = if ($windows) { '.\vh.bat' } else { './vh.ps1' }
function Fail([string]$message) { $script:told = $true; throw $message }

# A path from here as a full one, whether or not it exists
function Full([string]$path) { [IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($path)) }

# The templates: templates\ beside this file in the release zip, else the repository's own folders
function Template([string]$kind) {
    $zip = Join-Path $PSScriptRoot "templates/$kind"
    if (Test-Path -LiteralPath $zip) { return $(if ($kind -in 'js', 'cs') { (Get-ChildItem -LiteralPath $zip -File | Select-Object -First 1).FullName } else { $zip }) }
    $repo = Split-Path $PSScriptRoot
    $p = @{ lua = 'template-lua'; cpp = 'template'; rust = 'template-rust'; js = 'examples/js/spawn-car.js'; cs = 'examples/csharp/SpawnCar.cs' }[$kind]
    $at = Join-Path $repo $p
    if (-not (Test-Path -LiteralPath $at)) { Fail "The $kind template is missing: there is no $zip. Unzip the whole ViceHook release again and run vh.bat from that folder." }
    $at
}

function IdOf([string]$name) {
    $id = ($name.Trim().ToLowerInvariant() -replace '[^a-z0-9]+', '-').Trim('-')
    if (-not $id) { Fail "'$name' can't be a mod's name: it needs a letter from a to z or a digit. Try: $vh new lua `"My Mod`"" }
    $id
}

function Edit([string]$file, [string]$pattern, [string]$with) {  # every match
    $text = [IO.File]::ReadAllText($file)
    [IO.File]::WriteAllText($file, ([regex]$pattern).Replace($text, $with.Replace('$', '$$')))
}

# What kind of mod the folder holds
function KindOf([string]$dir) {
    if (-not (Test-Path -LiteralPath $dir -PathType Container)) { Fail "There is no folder $dir. Give the mod's folder, or make a mod first: $vh new lua `"My Mod`"" }
    if (Test-Path -LiteralPath (Join-Path $dir 'mod/manifest.ini')) { return 'lua' }
    if (Test-Path -LiteralPath (Join-Path $dir 'Cargo.toml')) { return 'rust' }
    if (Test-Path -LiteralPath (Join-Path $dir 'CMakeLists.txt')) { return 'cpp' }
    if (Get-ChildItem -LiteralPath $dir -Filter *.cs -File -ErrorAction SilentlyContinue) { return 'cs' }
    if (Get-ChildItem -LiteralPath $dir -Filter *.js -File -ErrorAction SilentlyContinue) { return 'js' }
    Fail "$dir is not a mod vh knows: it has no mod\manifest.ini (Lua), Cargo.toml (Rust), CMakeLists.txt (C++), .js or .cs. Give the folder vh new made, or run vh in it."
}

# Runs a tool, with what to do when it's missing ($get) and when it fails ($fix)
function Run([string]$exe, [string]$get, [string]$fix, [string[]]$with) {
    if (-not (Get-Command $exe -ErrorAction SilentlyContinue)) { Fail "vh test needs $exe, and it isn't on PATH. $get Then open a new terminal and run $vh test again." }
    & $exe @with
    if ($LASTEXITCODE) { Fail "$fix ($([IO.Path]::GetFileName($exe)) ended with code $LASTEXITCODE.)" }
}

# The Lua for a Lua mod's tests: -Lua, the release zip's (or this repository's build), else one on PATH
function Find-Lua {
    if ($Lua) {
        if (Test-Path -LiteralPath $Lua -PathType Leaf) { return Full $Lua }  # the tests run in the mod's folder
        if (Get-Command $Lua -ErrorAction SilentlyContinue) { return $Lua }
        Fail "There is no Lua at $Lua. Give -Lua the path of a Lua 5.4 lua.exe, or leave -Lua out to use the one beside vh.bat."
    }
    if ($windows) {
        foreach ($at in (Join-Path $PSScriptRoot 'lua.exe'), (Join-Path (Split-Path $PSScriptRoot) 'build\Release\lua.exe')) {
            if (Test-Path -LiteralPath $at -PathType Leaf) { return $at }
        }
    }
    foreach ($name in 'lua5.4', 'lua') { if (Get-Command $name -ErrorAction SilentlyContinue) { return $name } }
    # No release around this file: the repository, or its test-mod action on a runner
    if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'install.ps1'))) { Fail "There is no Lua 5.4 on PATH. Install one (Debian and Ubuntu: apt install lua5.4), or name one: -Lua PATH, or the lua input of the test-mod action." }
    if ($windows) { Fail "lua.exe is missing: it belongs beside vh.bat, in $PSScriptRoot. Unzip the whole ViceHook release again, or name a Lua 5.4: $vh test -Lua C:\path\to\lua.exe" }
    Fail "There is no Lua 5.4 on PATH. Install it (Debian and Ubuntu: apt install lua5.4), or name one: $vh test -Lua /path/to/lua"
}

function New-Mod([string]$kind, [string]$name) {
    if ($kind -notin 'lua', 'cpp', 'rust', 'js', 'cs') { Fail "vh new needs the kind of mod first: lua, cpp, rust, js or cs. Try: $vh new lua `"My Mod`"" }
    if (-not $name) { Fail "vh new needs the mod's name. Try: $vh new $kind `"My Mod`"" }
    if ($name -match '[\\"]') { Fail "A mod's name can't have \ or a quote mark in it, and this one is: $name. Give only the name, and the folder with -Dir. Try: $vh new $kind `"My Mod`" -Dir `"C:\my mods`"" }
    $id = IdOf $name
    $to = Join-Path $Dir $id
    if (Test-Path -LiteralPath $to) { Fail "$to is already there. Give the mod another name, put it somewhere else with -Dir FOLDER, or delete that folder first." }
    $from = Template $kind
    New-Item -ItemType Directory -Force $Dir | Out-Null
    if ($kind -in 'js', 'cs') {
        New-Item -ItemType Directory -Force $to | Out-Null
        $file = if ($kind -eq 'js') { "$id.js" } else { (Get-Culture).TextInfo.ToTitleCase($id) -replace '-', '' }
        if ($kind -eq 'cs') { $file += '.cs' }
        Copy-Item -LiteralPath $from (Join-Path $to $file)
    } else {
        Copy-Item -LiteralPath $from $to -Recurse
        foreach ($gone in 'build', 'dist', 'target') { Remove-Item -LiteralPath (Join-Path $to $gone) -Recurse -Force -ErrorAction SilentlyContinue }
        switch ($kind) {
            'lua' {
                $ini = Join-Path $to 'mod/manifest.ini'
                Edit $ini '(?m)^id\s*=.*$' "id = $id"
                Edit $ini '(?m)^name\s*=.*$' "name = $($name.Trim())"
                # the template's tests name it too
                foreach ($t in Get-ChildItem -LiteralPath (Join-Path $to 'tests') -Filter *.lua -File) { Edit $t.FullName '\bMy mod\b' $name.Trim() }
            }
            'rust' {
                Edit (Join-Path $to 'Cargo.toml') '(?m)^name\s*=\s*"my-plugin"' "name = `"$id`""
                $crate = $id -replace '-', '_'
                Edit (Join-Path $to 'build.ps1') 'my_plugin\.dll' "$crate.dll"
                Edit (Join-Path $to 'build.ps1') 'my-plugin\.asi' "$id.asi"
            }
            'cpp' {
                $target = ((Get-Culture).TextInfo.ToTitleCase($id) -replace '-', '')
                Edit (Join-Path $to 'CMakeLists.txt') '\bMyPlugin\b' $target
            }
        }
    }
    Write-Host "made $to ($kind)"
    $to
}

function Test-Mod([string]$dir) {
    $kind = KindOf $dir
    $exe = if ($kind -eq 'lua') { Find-Lua }
    Push-Location -LiteralPath $dir
    try {
        switch ($kind) {
            'lua' { Run $exe '' "The mod's tests failed. Read the FAIL lines above, fix main.lua or the test, and run $vh test again." 'tools/test.lua' }
            'cpp' {
                $get = 'Install Visual Studio 2022 with "Desktop development with C++" (it has CMake), or CMake from cmake.org.'
                $fix = "The build failed. Fix the first error above and run $vh test again."
                Run cmake $get $fix '-S', '.', '-B', 'build', '-A', 'x64'
                Run cmake $get $fix '--build', 'build', '--config', 'Release'
            }
            'rust' { Run cargo 'Install Rust from rustup.rs.' "The build failed. Fix the first error above and run $vh test again." 'build', '--release' }
            'js' { foreach ($f in Get-ChildItem -Filter *.js -File) { Run node 'Install Node.js from nodejs.org.' "$($f.Name) has a syntax error. Fix the line named above and run $vh test again." '--check', $f.FullName } }
            'cs' { Write-Host "C# scripts are compiled by ViceHook.NET when the game starts: nothing to check offline" }
        }
    } finally { Pop-Location }
    Write-Host "tests passed ($kind)"
}

# id, name and version: from the Lua mod's manifest, else the folder's name and 1.0.0
function MetaOf([string]$dir, [string]$kind) {
    $m = @{ id = IdOf (Split-Path $dir -Leaf); version = '1.0.0' }
    $m.name = $m.id
    if ($kind -eq 'lua') {
        foreach ($line in Get-Content -LiteralPath (Join-Path $dir 'mod/manifest.ini') -Encoding UTF8) {
            if ($line -match '^\s*(id|name|version)\s*=\s*(.*?)\s*$') { $m[$Matches[1]] = $Matches[2] }
        }
        if ($m.id -notmatch '^[A-Za-z0-9_-]{1,64}$') { Fail "The id in $(Join-Path $dir 'mod\manifest.ini') is '$($m.id)'. Use 1 to 64 letters, digits, - and _, for example: id = my-mod" }
    }
    $m
}

function Package-Mod([string]$dir) {
    $kind = KindOf $dir
    if ($kind -in 'js', 'cs') { Fail "A $kind script isn't packaged. Run $vh deploy, which copies it into the mods folder." }
    $m = MetaOf $dir $kind
    $files = @{}  # path in the zip -> file
    switch ($kind) {
        'lua' {
            $from = Join-Path $dir 'mod'
            foreach ($f in Get-ChildItem -LiteralPath $from -Recurse -File) {
                $rel = $f.FullName.Substring($from.Length + 1).Replace('\', '/')
                if ($rel -in 'store.json', 'store.json.bad', 'mod.log', 'mod.old.log') { continue }  # vh.store's file and the logs: yours, not the mod's
                $files["scripts/$($m.id)/$rel"] = $f.FullName
            }
        }
        'cpp' {
            $asi = @(Get-ChildItem -LiteralPath (Join-Path $dir 'build/Release') -Filter *.asi -File -ErrorAction SilentlyContinue)
            if ($asi.Count -ne 1) { Fail "$(Join-Path $dir 'build\Release') has $($asi.Count) .asi files, and a package takes one. Run $vh test to build it, and delete any old .asi there." }
            $files["asi/$($asi[0].Name)"] = $asi[0].FullName
        }
        'rust' {
            $line = Select-String -LiteralPath (Join-Path $dir 'Cargo.toml') -Pattern '^name\s*=\s*"([^"]+)"' | Select-Object -First 1
            if (-not $line) { Fail "$(Join-Path $dir 'Cargo.toml') has no name. Add one under [package], for example: name = `"my-mod`"" }
            $crate = $line.Matches[0].Groups[1].Value -replace '-', '_'
            $dll = Join-Path $dir "target/release/$crate.dll"
            if (-not (Test-Path -LiteralPath $dll)) { Fail "There is no $dll yet. Run $vh test to build it, then try again." }
            $files["asi/$($m.id).asi"] = $dll
        }
    }
    if ("$($m.version)" -match '/' -or -not (Test-PartName "$($m.id)-$($m.version).zip")) {
        Fail "The mod's version is $($m.version), and it goes in the zip's file name. Use letters, digits, dots and dashes, for example 1.2.0."
    }
    $dist = Join-Path $dir 'dist'
    New-Item -ItemType Directory -Force $dist | Out-Null
    $zip = Join-Path $dist "$($m.id)-$($m.version).zip"
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
    $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
    try {
        $e = $z.CreateEntry('vicemod.json')
        $w = New-Object IO.StreamWriter($e.Open())
        $w.Write((@{ id = $m.id; name = $m.name; version = $m.version } | ConvertTo-Json -Compress))
        $w.Dispose()
        foreach ($k in $files.Keys | Sort-Object) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $files[$k], $k) }
    } finally { $z.Dispose() }
    Write-Host "packaged $zip ($($files.Count) file(s))"
    $zip
}

# ViceHook's own files and the names loaders go by: a package never carries one (the list in installer/install.ps1).
$NotInPackage = 'ViceHook.dll', 'ViceMenu.asi', 'ViceLua.asi', 'ViceLuau.asi', 'ViceModSdk.asi', 'ViceJS.asi',
    'vicerpf_mods.dll', 'xinput1_1.dll', 'xinput1_2.dll', 'xinput1_3.dll', 'xinput1_4.dll', 'xinput9_1_0.dll',
    'version.dll', 'winmm.dll', 'dinput8.dll', 'dxgi.dll', 'dsound.dll', 'winhttp.dll', 'wininet.dll', 'd3d9.dll',
    'd3d10.dll', 'd3d11.dll', 'd3d12.dll', 'bink2w64.dll'
# One part of a path in a zip: true when Windows keeps the name as it is written (Get-BadName in installer/install.ps1).
function Test-PartName([string]$part) {
    $part -notmatch '^\z|[. ]\z|[\x00-\x1f\\:*?"<>|]|^(con|prn|aux|nul|conin\$|conout\$|(com|lpt)[0-9\u00b9\u00b2\u00b3]) *(\.|\z)|^[^.~]{1,6}~[0-9]{1,6}(\.[^.]{0,3})?\z'
}
# Where each file of the open package $zip (its id $id) goes in the mods folder: a list of entry and out. Fails when one
# doesn't belong there. It writes nothing, so call it before the first file is written. $Mods is the caller's: Deploy-Mod
# sets its own from Find-Mods, so this never sees an empty -Mods.
function Get-PackageFiles($zip, [string]$id, [string]$what) {
    $sep = [IO.Path]::DirectorySeparatorChar
    $root = (Full $Mods).TrimEnd('\', '/') + $sep
    foreach ($e in $zip.Entries) {
        $n = $e.FullName
        $shown = $n -replace '[\x00-\x1f]', '?'
        if (@(($n -replace '/\z').Split('/') | Where-Object { -not (Test-PartName $_) }).Count) { Fail "$what has a file name that doesn't belong in a mod: $shown. Nothing was deployed. Ask the mod's author for a fixed zip, or rename the file and make the zip with $vh package." }
        if ($n -match '/\z' -or $n -eq 'vicemod.json') { continue }
        if ($n -like 'data/*') { Fail "$what has data\ files, which vh can't deploy. Install it with install.bat -Mod, which has vicerpf rebuild them." }
        $rel = if ($n -match '^asi/([^/]+)\z') { $Matches[1] }
               elseif ($n -like "scripts/$id/*") { $n.Replace('/', $sep) }
               else { Fail "$what has $n, and a package only holds asi\ and scripts\$id\. Move that file there, or make the zip with $vh package." }
        if ($n -like 'asi/*' -and ($rel -in $NotInPackage -or [IO.Path]::GetExtension($rel) -notin '.asi', '.dll')) {
            Fail "$what has $n, and asi\ only holds the mod's own .asi and .dll files. Take that file out and make the zip again."
        }
        $out = [IO.Path]::GetFullPath([IO.Path]::Combine($root, $rel))
        if (-not $out.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { Fail "$what has a file name that doesn't belong in a mod: $shown. Nothing was deployed. Ask the mod's author for a fixed zip, or rename the file and make the zip with $vh package." }
        [pscustomobject]@{ entry = $e; out = $out }
    }
}

# Unpacks every file of the open zip $zip into nothing: throws InvalidDataException when one comes out with another length
# or CRC-32 than the zip has for it. Windows PowerShell checks neither, and puts a broken file in without a word.
function Test-Unpack($zip) {
    $field = [IO.Compression.ZipArchiveEntry].GetField('_crc32', 'NonPublic,Instance')
    $buf = New-Object byte[] 1048576
    foreach ($e in $zip.Entries) {
        $out = New-Object IO.MemoryStream  # a gzip stream ends with the CRC-32 of what went in
        $gz = New-Object IO.Compression.GZipStream($out, [IO.Compression.CompressionLevel]::NoCompression, $true)
        $size = [long]0
        $st = $e.Open()
        try { while (($n = $st.Read($buf, 0, $buf.Length)) -gt 0) { $out.SetLength(0); $gz.Write($buf, 0, $n); $size += $n } }
        finally { $st.Dispose(); $gz.Dispose() }
        $crc = if ($size) { [BitConverter]::ToUInt32($out.ToArray(), $out.Length - 8) } else { 0 }
        if ($size -ne $e.Length -or ($field -and $crc -ne $field.GetValue($e))) { throw (New-Object IO.InvalidDataException $e.FullName) }
    }
}

function Find-Installer {
    foreach ($at in (Join-Path $PSScriptRoot 'install.ps1'), (Join-Path (Split-Path $PSScriptRoot) 'installer/install.ps1')) {
        if (Test-Path -LiteralPath $at) { return $at }
    }
    Fail "install.ps1 is missing: it belongs beside vh.bat, in $PSScriptRoot. Unzip the whole ViceHook release again."
}

# The mods folder to deploy to: -Mods, or the one with ViceHook in it of those the installer finds (install.ps1
# -ListFolders, so both always look in the same places). With more than one, nothing is written until -Mods picks.
function Find-Mods {
    if ($Mods) {
        if (-not (Test-Path -LiteralPath $Mods -PathType Container)) { Fail "There is no folder $Mods. Give -Mods your game's mods folder, or leave it out and vh looks for it." }
        if (-not (Test-Path -LiteralPath (Join-Path $Mods 'ViceHook.dll'))) { Fail "$Mods has no ViceHook.dll. If it's your mods folder, run install.bat first to install ViceHook. If not, leave -Mods out and vh looks for the right one." }
        return $Mods
    }
    if (-not $windows) { Fail "vh looks for the mods folder on Windows only. Name it: $vh deploy -Mods FOLDER (the folder with ViceHook.dll)." }
    $where = @{}
    if ($SearchRoot) {
        if (-not (Test-Path -LiteralPath $SearchRoot -PathType Container)) { Fail "There is no folder $SearchRoot. Give -SearchRoot a folder your game's layer is under, or leave it out to look on every drive." }
        $where.SearchRoot = $SearchRoot
    }
    $inst = Find-Installer
    Write-Host 'Looking for your mods folder (this can take a minute; -Mods FOLDER skips it)...'
    $found = @(& $inst -ListFolders @where 6>$null)
    $ready = @($found | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'ViceHook.dll') })
    if ($ready.Count -eq 1) { return $ready[0] }
    $list = $ready | ForEach-Object { '  -Mods "' + $_ + '"' }
    if ($ready.Count) { Fail "ViceHook is in $($ready.Count) mods folders, so nothing was deployed. Pick one and run it again with:`n$($list -join "`n")" }
    if ($found.Count) { Fail "ViceHook isn't installed yet. Run install.bat first, then $vh deploy again. It goes into:`n  $($found -join "`n  ")" }
    Fail "No mods folder was found. Run the game once under your layer, then install.bat, then $vh deploy again. Or name the folder: $vh deploy -Mods `"C:\path\to\mods`""
}

# Into one mods folder: a package's asi\ beside ViceHook.dll and its scripts\ID\; a JS or C# script where its host reads it
function Deploy-Mod([string]$what) {
    if (-not (Test-Path -LiteralPath $what)) { Fail "There is no $what. Give the mod's folder or its zip, or make a mod first: $vh new lua `"My Mod`"" }
    $folder = Test-Path -LiteralPath $what -PathType Container
    if ($folder) { $kind = KindOf $what }  # before the search, which can take a minute
    $Mods = Find-Mods
    if ($folder) {
        if ($kind -in 'js', 'cs') {
            $to = if ($kind -eq 'js') { Join-Path $Mods 'js' } else { Join-Path $Mods 'dotnet/scripts' }
            New-Item -ItemType Directory -Force $to | Out-Null
            foreach ($f in Get-ChildItem -LiteralPath $what -Filter "*.$kind" -File) { Copy-Item -LiteralPath $f.FullName $to; Write-Host "deployed $($f.Name) to $to" }
            return
        }
        $what = Package-Mod $what
    }
    $z = try { [IO.Compression.ZipFile]::OpenRead($what) } catch [IO.InvalidDataException] { Fail "$what is not a zip. Give the mod's folder, or the zip vh package made in its dist folder." }
    try {
        $m = $null
        $e = $z.GetEntry('vicemod.json')
        if ($e) { $r = New-Object IO.StreamReader($e.Open()); $m = $r.ReadToEnd() | ConvertFrom-Json; $r.Dispose() }
        if (-not $m -or $m.id -notmatch '^[A-Za-z0-9_-]{1,64}$') { Fail "$what is not a mod package: it has no vicemod.json with an id. Make one with $vh package, or install another kind of mod zip with install.bat -Mod." }
        $files = @(Get-PackageFiles $z $m.id $what)  # all of them checked before the first is written
        try { Test-Unpack $z } catch { Fail "$what is damaged, so nothing was deployed. Download it again, or make it again with $vh package." }
        foreach ($f in $files) {
            if ($f.entry.FullName -in "scripts/$($m.id)/store.json", "scripts/$($m.id)/config.ini" -and (Test-Path -LiteralPath $f.out)) { Write-Host "kept the $($f.entry.Name) that is there"; continue }  # the mod's saved values and settings
            New-Item -ItemType Directory -Force (Split-Path $f.out) | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($f.entry, $f.out, $true)
        }
    } finally { $z.Dispose() }
    Write-Host "deployed $($m.id) $($m.version) to $Mods"
}

function Show-Help {
    foreach ($line in Get-Content -LiteralPath $PSCommandPath) { if ($line -notlike '#*') { break }; $line -replace '^# ?', '' }
}

# "C:\my mods\" can reach vh with its closing quote and the words after it: the \ keeps the quote
function No-Quote([string]$value) {
    if ($value.Contains('"')) { Fail "There is a quote mark inside this: $value. A \ before a closing quote does that, so drop the last \ of the folder, for example: `"C:\my mods`"" }
}

try {
    # vh.bat's current folder: Windows PowerShell starts in System32 when the folder has [ ] in its name
    $from = $env:VH_FROM
    $env:VH_FROM = $null
    if ($from) {
        if (-not (Test-Path -LiteralPath $from -PathType Container)) { Fail "This terminal's folder is gone: $from. Go to a folder that is there and run it again." }
        Set-Location -LiteralPath $from
    }
    $given = @()
    for ($i = 0; $i -lt $words.Count; $i++) {
        $w = "$($words[$i])"
        if ($w -notmatch '^-') { $given += $w; continue }
        if ($w -in '-h', '-help', '--help', '-?') { $given = @('help'); break }
        $name = @('Dir', 'Mods', 'Lua', 'SearchRoot') | Where-Object { "-$_" -eq $w }
        if (-not $name) { Fail "vh has no option $w. It has -Dir, -Mods, -Lua and -SearchRoot: run $vh help to see them." }
        # "C:\my mods\" reaches PowerShell as C:\my mods" (the \ before the quote keeps it)
        $value = if ($i + 1 -lt $words.Count) { "$($words[++$i])".TrimEnd('"') }
        if (-not $value -or $value -match '^-') { Fail "$w needs a value after it, for example: $w $(if ($name -eq 'Lua') { 'C:\path\to\lua.exe' } else { '"C:\path\to\folder"' })" }
        No-Quote $value
        Set-Variable $name $value
    }
    $command = if ($given.Count) { $given[0] } else { 'help' }
    $most = @{ new = 3; test = 2; package = 2; deploy = 2; doctor = 1; help = 99 }[$command]
    if (-not $most) { Fail "vh has no command '$command'. It has new, test, package, deploy and doctor: run $vh help to see them." }
    if ($command -ne 'new') { foreach ($w in $given) { No-Quote $w.TrimEnd('"') } }  # vh new checks its name itself
    if ($given.Count -gt $most) { Fail "vh $command got more than it takes: $($given[$most..($given.Count - 1)] -join ' '). Put quotes around a name or a folder with spaces, for example: $vh $command $(if ($command -eq 'new') { 'lua ' })`"My Mod`"" }
    $Dir = Full $Dir
    if ($Mods) { $Mods = Full $Mods }
    if ($SearchRoot) { $SearchRoot = Full $SearchRoot }
    $mod = Full $(if ($given.Count -gt 1 -and $command -ne 'new') { $given[1].TrimEnd('"') } else { '.' })
    switch ($command) {
        'new' { [void](New-Mod $given[1] $given[2]) }
        'test' { Test-Mod $mod }
        'package' { [void](Package-Mod $mod) }
        'deploy' { Deploy-Mod $mod }
        'doctor' {
            if (-not $windows) { Fail 'vh doctor runs on Windows only. On Linux, read ViceHook.log in the mods folder.' }
            $more = @()
            if ($Mods) { $more += '-ModsFolder', $Mods }
            if ($SearchRoot) { $more += '-SearchRoot', $SearchRoot }
            & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Find-Installer) -Doctor @more
            exit $LASTEXITCODE
        }
        'help' { Show-Help }
    }
} catch {
    $e = $_.Exception.GetBaseException()
    $say = if ($told) { $_.Exception.Message }
           elseif ($e -is [UnauthorizedAccessException] -or $e -is [IO.IOException]) { "vh couldn't read or write a file: $($e.Message) Close the game and any program that has the file open, check that you can write there, and run it again." }
           else { "vh stopped: $($e.Message) Run $vh doctor to check the install. If it still fails, open an issue on ViceHook's GitHub page with this text and the command." }
    Write-Host "vh: $say" -ForegroundColor Red
    exit 1
}
exit 0
