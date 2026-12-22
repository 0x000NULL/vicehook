@echo off
rem Installs or updates ViceHook in every layer's mods folder: install.ps1 says how. A mod's zip dropped on this file
rem goes there instead.
rem Explorer quotes a dropped path only when it has a space, so cmd cuts C:\a&b.zip at the & and would run b.zip.
rem With an & in the paths nothing here may use %*: install.ps1 reads them from the whole command line, and the exit
rem at the end keeps cmd from running the part after the &.
setlocal EnableExtensions DisableDelayedExpansion
set "VICEHOOK_BAT=%~f0"
setlocal EnableDelayedExpansion
set "VICEHOOK_CMDLINE=!cmdcmdline!"
set "first=%~1"
set "rest=!VICEHOOK_CMDLINE: &=!"
set "cut="
if defined first if not "!first:~0,1!"=="-" if not "!rest:&=!"=="!rest!" set "cut=1"
set "VICEHOOK_CUT=!cut!"
setlocal DisableDelayedExpansion
if exist "%~dp0install.ps1" goto run
echo install.ps1 is not beside install.bat. Unzip the whole ViceHook zip to a folder, then run install.bat from there.
set "code=1"
goto done
:run
if defined cut goto cut
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
set "code=%errorlevel%"
goto done
:cut
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
set "code=%errorlevel%"
:done
echo.
pause
if defined cut exit %code%
exit /b %code%
