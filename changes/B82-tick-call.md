- **ViceHook no longer writes over the first bytes of `PLAYER_PED_ID`.** Every plugin's tick starts there, and another mod that checks or hooks
  those bytes could refuse to start or stop working beside ViceHook. The tick now comes from a call inside the function. If the function or the
  call isn't the one ViceHook knows, it hooks the first bytes as before, and the `tick on PLAYER_PED_ID` line in `ViceHook.log` says why.
  `[debug] tick_entry=1` in `ViceHook.ini` brings the old way back. The new tick was tested beside a jump of our own
  tests, not beside a real mod. A plugin still can't hook `PLAYER_PED_ID` with `hookInstall`, and `ViceHook.log` now says why.
