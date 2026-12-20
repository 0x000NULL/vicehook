# earlyhost on an older release that must fail it: pwsh tests/earlyold.ps1 0.26.0 build\Release\earlyhost.exe
# Downloads that release's zip from this repo's releases, checks its bin/ViceHook.dll against the SHA-256 that
# installer/install.ps1 lists for it, and runs earlyhost on it. 0.25.0 to 0.27.0 crashed when loaded before the game
# (#87), so the run must fail on "still running" or on a crash file; a pass means earlyhost no longer catches it.
param([Parameter(Mandatory)][string]$Version, [Parameter(Mandatory)][string]$EarlyHost)
$ErrorActionPreference = 'Stop'
$dir = Join-Path ([IO.Path]::GetTempPath()) "vh-earlyold-$Version"
New-Item -ItemType Directory -Force $dir | Out-Null
$zip = "ViceHook-$Version-windows-x64.zip"
gh release download "v$Version" -R 0x000NULL/vicehook -p $zip -D $dir --clobber
if ($LASTEXITCODE) { throw "could not download $zip" }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $dir $zip))
try { [IO.Compression.ZipFileExtensions]::ExtractToFile($archive.GetEntry('bin/ViceHook.dll'), (Join-Path $dir 'ViceHook.dll'), $true) }
finally { $archive.Dispose() }
$hash = (Get-FileHash (Join-Path $dir 'ViceHook.dll') -Algorithm SHA256).Hash.ToLower()
if (-not (Select-String -Path installer/install.ps1 -SimpleMatch -Quiet "'$hash' = 'ViceHook.dll $Version'")) {
    throw "bin/ViceHook.dll of $zip is $hash, not the one installer/install.ps1 lists for $Version"
}
Write-Host "ViceHook.dll $Version, SHA-256 $hash (as installer/install.ps1 lists it)"
$out = & $EarlyHost (Join-Path $dir 'ViceHook.dll') | Out-String
Write-Host $out
if ($LASTEXITCODE -eq 0) { throw "earlyhost passed on $Version, which crashed when loaded before the game: it no longer catches #87" }
if ($out -notmatch 'FAIL the process is still running' -and $out -notmatch 'FAIL no ViceHook-crash.txt') {
    throw "earlyhost failed on $Version, but not on the crash it was made for"
}
Write-Host "earlyhost failed on $Version, as it must"
