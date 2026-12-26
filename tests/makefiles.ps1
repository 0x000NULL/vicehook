# examples/make-files.ps1 as a new player runs it: vicerpf only where ViceHook's installer puts it, not on PATH, and
# with or without a name list. A stand-in vicerpf and a made-up game folder, so no game file is needed. Every case runs in
# Windows PowerShell and in PowerShell 7. About 25 seconds.
#   pwsh tests/makefiles.ps1
param([string]$Script = (Join-Path (Split-Path $PSScriptRoot) 'examples\make-files.ps1'))
$ErrorActionPreference = 'Stop'
$failed = 0
function Check([string]$what, [bool]$ok, [string]$detail = '') {
    if ($ok) { Write-Host "pass $what" } else { Write-Host "FAIL $what`n$detail"; $script:failed++ }
}
function Put([string]$file, [string]$text) {
    [void](New-Item -ItemType Directory -Force (Split-Path $file))
    [IO.File]::WriteAllText($file, $text)
}
$t = Join-Path ([IO.Path]::GetTempPath()) "make files $PID"
$ps5 = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
$ps7 = (Get-Process -Id $PID).Path
$system = "$env:SystemRoot\System32;$env:SystemRoot\System32\WindowsPowerShell\v1.0"

# As vicerpf does it: "convert" writes one XML file, named after the game file with a name list and after its hash without one.
$standin = @'
using System; using System.IO;
class P {
  static int Main(string[] a) {
    if (a[0] == "--version") { Console.WriteLine("stand-in 1"); return 0; }
    if (a[0] == "convert") {
      if (!File.Exists(a[1])) { Console.Error.WriteLine("no such file: " + a[1]); return 3; }
      bool list = File.Exists(Path.Combine(Environment.GetEnvironmentVariable("LOCALAPPDATA"), @"vicerpf\names.txt"));
      string name = list ? a[1] : Path.Combine(a[1].Split('/')[0], "bf86713974dfa6f2" + Path.GetExtension(a[1]));
      string to = Path.Combine(a[3], name + ".xml");
      Directory.CreateDirectory(Path.GetDirectoryName(to)); File.Copy(a[1], to); return 0;
    }
    if (a[0] == "mod" && a[1] == "init") { File.WriteAllText(Path.Combine(a[2], "vicerpf-mod.json"), a[4]); return 0; }
    Console.Error.WriteLine("what is " + a[0] + "?"); return 2;
  }
}
'@

try {
    Put "$t\standin.cs" $standin
    & $ps5 -NoProfile -Command "Add-Type -Path '$t\standin.cs' -OutputAssembly '$t\vicerpf.exe' -OutputType ConsoleApplication"
    if (-not (Test-Path "$t\vicerpf.exe")) { throw 'no stand-in vicerpf' }

    # Three PCs: ViceHook installed and a name list, ViceHook installed, nothing installed
    foreach ($pc in 'list', 'new', 'none') { [void](New-Item -ItemType Directory "$t\pc $pc") }
    foreach ($pc in 'list', 'new') { [void](New-Item -ItemType Directory "$t\pc $pc\ViceHook\vicerpf"); Copy-Item "$t\vicerpf.exe" "$t\pc $pc\ViceHook\vicerpf" }
    Put "$t\pc list\vicerpf\names.txt" 'names'

    # Two mods that share a game file, and one that is for another game version
    $game = "$t\The Game"
    Put "$game\data.rpf\data\rain.zmt" "<a>1</a>`n<a>1</a>`n<b>1</b>`n"
    Put "$game\common.rpf\cars.zmt" '<c>5</c>'
    $before = (Get-ChildItem $game -Recurse -File | Get-FileHash).Hash -join ' '
    Copy-Item $Script "$t\make-files.ps1"
    Put "$t\wet\files.json" ('{"edits": [{"file": "data.rpf/data/rain.zmt", "what": "more rain", "find": "(<a>)1", "replace": "${1}2", "count": 2},' +
        ' {"file": "common.rpf/cars.zmt", "what": "more cars", "find": "5", "replace": "9", "count": 1}]}')
    Put "$t\loud\files.json" '{"edits": [{"file": "data.rpf/data/rain.zmt", "what": "thunder", "find": "(<b>)1", "replace": "${1}3", "count": 1}]}'
    Put "$t\other\files.json" '{"edits": [{"file": "common.rpf/cars.zmt", "what": "all cars", "find": "5", "replace": "9", "count": 4}]}'
    Put "$t\gone\files.json" '{"edits": [{"file": "common.rpf/boats.zmt", "what": "boats", "find": "5", "replace": "9", "count": 1}]}'

    # Runs lines in a new window of that PC, in an empty folder of its own. $o is what it printed.
    function Use-Pc([string]$shell, [string]$pc, [string]$lines) {
        $script:at = "$t\run $([guid]::NewGuid().ToString('N'))"
        [void](New-Item -ItemType Directory "$at\tmp")
        Put "$at\in.ps1" "Set-Location '$at'`n`$make = '$t\make-files.ps1'; `$game = '$game'`ntry {`n$lines`n} catch { `"ERROR `$_`" }"
        $old = $env:LOCALAPPDATA, $env:PATH, $env:TEMP, $env:TMP
        try {
            $env:LOCALAPPDATA = "$t\pc $pc"; $env:PATH = $system; $env:TEMP = $env:TMP = "$at\tmp"
            $script:o = & $shell -NoProfile -ExecutionPolicy Bypass -File "$at\in.ps1" 2>&1 | Out-String -Width 4000
        } finally { $env:LOCALAPPDATA, $env:PATH, $env:TEMP, $env:TMP = $old }
        $script:left = @(Get-ChildItem "$at\tmp" -Filter 'vh-files-*').Count
    }
    function Made([string]$dir) {
        (Get-ChildItem $dir -Recurse -File | Sort-Object FullName | ForEach-Object {
            $_.FullName.Substring($dir.Length + 1) + '=' + [IO.File]::ReadAllText($_.FullName).Replace("`n", '') }) -join ' '
    }
    $want = 'common.rpf\cars.zmt.xml=<c>9</c> data.rpf\data\rain.zmt.xml=<a>2</a><a>2</a><b>3</b> vicerpf-mod.json=wet-loud'

    foreach ($shell in $ps5, $ps7) {
        $in = if ($shell -eq $ps5) { 'Windows PowerShell' } else { 'PowerShell 7' }
        foreach ($pc in 'list', 'new') {
            $with = if ($pc -eq 'list') { 'with a name list' } else { 'without a name list' }
            Use-Pc $shell $pc '& $make -Game $game -Mods wet,loud -Out both; vicerpf --version'
            $got = if (Test-Path "$at\both") { Made "$at\both" }
            Check "$in, ${with}: both mods' changes are in files with the game's names" ($got -ceq $want -and $left -eq 0) "$got`n$o"
            Check "$in, ${with}: the next vicerpf command in that window works" ($o -match 'stand-in 1') $o
        }
        Use-Pc $shell 'new' '& $make -Game $game -Mods wet; $p = $env:PATH; & $make -Game $game -Mods loud; "same: $($p -ceq $env:PATH)"'
        Check "${in}: a second run adds nothing to PATH, and -Out can be left out" ($o -match 'same: True' -and (Test-Path "$at\wet-files") -and (Test-Path "$at\loud-files")) $o
        Use-Pc $shell 'none' "`$p = `$env:PATH; & `$make -Game `$game -Mods wet -Out o -Vicerpf '$t\vicerpf.exe'; `"same: `$(`$p -ceq `$env:PATH)`""
        Check "${in}: -Vicerpf with a path runs that one and leaves PATH alone" ((Test-Path "$at\o\vicerpf-mod.json") -and $o -match 'same: True') $o

        foreach ($case in @(
            @('no vicerpf: it says what to install', 'none', '-Mods wet', 'Install ViceHook, which brings vicerpf'),
            @('a wrong -Vicerpf is not replaced by the installed one', 'new', '-Mods wet -Vicerpf D:\none.exe', 'No D:\none.exe here'),
            @('another game version: nothing is made', 'new', '-Mods wet,other', 'expected 4 places in common.rpf/cars.zmt, found 0'),
            @('a file the game does not have: vicerpf''s own words', 'new', '-Mods gone', 'no such file: common.rpf/boats.zmt'),
            @('a mod with no file edits', 'new', '-Mods dry', 'dry has no file edits'))) {
            Use-Pc $shell $case[1] "& `$make -Game `$game -Out o $($case[2])"
            Check "${in}: $($case[0])" ($o.Contains('ERROR') -and $o.Contains($case[3]) -and -not (Test-Path "$at\o") -and $left -eq 0) $o
        }
        Use-Pc $shell 'new' '[void](mkdir o); Set-Content o\mine.txt mine; & $make -Game $game -Mods wet -Out o'
        Check "${in}: a folder that is already there is left alone" ($o -match 'is already there' -and (Get-Content "$at\o\mine.txt") -eq 'mine') $o
    }
    Check 'the game folder is as it was' (((Get-ChildItem $game -Recurse -File | Get-FileHash).Hash -join ' ') -ceq $before)
} finally {
    if (Test-Path $t) { Remove-Item -Recurse -Force $t }
}
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'make-files.ps1 works for a new player'
