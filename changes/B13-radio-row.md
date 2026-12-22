- **A mod's radio station can be picked on the car's radio row with the pad.** The row shows the playing file's name with the station's name under it.
  The game only keeps a station on the row while it streams music, so ours plays a game station, Symphony FM, turned down by 60 dB under the mod's files.
  A station is ready a minute after it is added. If you pick it on the row sooner, the game switches the radio off. A `radioStationTune` in that minute now waits until the station is ready, and the car keeps its own station until then.
  When the last station is removed, or its plugin is unloaded, the radio wheel's list goes back to the game's own.
  A file that won't play is skipped and named in ViceHook.log. If none of a station's files play, it stays quiet until it is picked again. Each file's memory is freed when it ends.
  The `radioStation` functions are now off on a game build ViceHook doesn't know.
