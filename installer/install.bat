@echo off
rem Installs or updates ViceHook in every layer's mods folder: install.ps1 says how. A mod's zip dropped on this file
rem goes there instead.
rem Explorer quotes a dropped path only when it has a space, so cmd cuts C:\a&b.zip at the &. install.ps1 reads the
rem paths from the whole command line, and the exit at the end keeps cmd from running the part after the &.
setlocal EnableExtensions EnableDelayedExpansion
set "VICEHOOK_CMDLINE=!cmdcmdline!"
set "first=%~1"
set "rest=!VICEHOOK_CMDLINE: &=!"
set "cut="
if defined first if not "!first:~0,1!"=="-" if not "!rest:&=!"=="!rest!" set "cut=1"
setlocal DisableDelayedExpansion
if exist "%~dp0install.ps1" goto run
echo install.ps1 is not beside install.bat. Unzip the whole ViceHook zip to a folder, then run install.bat from there.
set "code=1"
goto done
:run
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
set "code=%errorlevel%"
:done
echo.
pause
if defined cut exit %code%
exit /b %code%
