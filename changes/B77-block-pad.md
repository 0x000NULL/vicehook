- **A plugin can keep chosen gamepad buttons, triggers and sticks from the game.** `blockGamePad(module, owner, mask)`
  holds them for one frame, so call it every frame. The rest of the pad still reaches the game, and `getPadState` sees
  all of it. A plugin that unloads, faults or stops asking lets go by the next frame. A button that is still down then
  stays held back until it is let go. START can't be held, so the pause menu always opens. On the control pipe,
  `pad HOLDS` lists who keeps what and `pad FREE` gives the game the whole pad. `[input] pad_holds=0` in `ViceHook.ini`
  turns it off. The pipe's `pad` line also takes `LS` and `RS`, the stick clicks. Pads that the game reads itself, not
  through xinput1_4.dll or SDL, aren't held.
