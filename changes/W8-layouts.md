- **After a game update, more of ViceHook waits until the new build has been checked.** On a game build whose memory layout
  nobody has looked at yet, vehicle handling, number plates, radio stations, anim scenes and time-cycle variables now stay off,
  like spawning, giving items, money and script calls already did. `getHookFeature` answers 0 for them, now also for the script
  and weapon wheel calls. `gameFieldSet` refuses to write the engine and gearbox fields there; reading them still works.
  ViceHook.log says what is off in one line. Nothing changes on 1.0.2.1.
