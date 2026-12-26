- **`install.bat` no longer skips larp by default when VISE is there.** It said two hooks crash the game. ViceHook and VISE
  ran together on larp in our test, one start for each of two setups. Enter now installs there, and N skips. On every
  other launcher Enter still skips and Y installs, because that isn't tested. A run that can't ask still skips.
- **New page: [ViceHook and VISE together](docs/wiki/vise-together.md).** It says which folder a mod goes in, which keys
  do what, and what to do when VISE's menu is gone.
- **Known limit:** while VISE runs, a mod's own pause menu rows and alert pages are off.
