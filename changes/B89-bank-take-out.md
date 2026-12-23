- **Take money out of the bank.** `moneyAdd(VH_MONEY_CHECKING, -500)` takes $500 out of BuckMe checking the way the game does.
  It always leaves $1, and it is refused during a mission and when the money is in more than one cash stack. ViceHook.log says
  how each bank transaction ended. Lua mods get `vh.money(kind)` and `vh.money_add(kind, amount)`.
  Not checked in the game yet.
