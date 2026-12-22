@setlocal
@set "VH_FROM=%CD%"
@powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0vh.ps1" %*
