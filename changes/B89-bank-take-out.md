- **Take money out of the bank.** `moneyAdd(VH_MONEY_CHECKING, -500)` takes $500 out of BuckMe checking the way the game does.
  It always leaves $1. It is refused during a mission, and when the money is in more than one cash stack, so expect that with
  more than $15,000 in checking. ViceHook.log says how each bank transaction ended. Lua mods get `vh.money(kind)` and `vh.money_add(kind, amount)`.
  Tested with larp, on a copied save with one cash stack, from a C++ plugin. Not tested with VODKA.
  The two Lua calls are not tried in the game yet.
