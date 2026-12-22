- **After a game update, more of ViceHook waits until the new build has been checked.** On a game build whose memory layout
  nobody has looked at yet, vehicle handling, number plates, radio stations, time-cycle variables and writes to the engine
  and gearbox fields now stay off, like spawning, giving items, money and anim scenes already did. ViceHook.log says so in
  one line, and `getHookFeature` answers 0 for them. Nothing changes on 1.0.2.1.
