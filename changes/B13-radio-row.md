- **A mod's radio station can be picked on the car's radio row with the pad.** The row shows the playing file's name with the station's name under it.
  The game only keeps a station on the row while it streams music, so ours plays a game station, Symphony FM, turned down by 60 dB under the mod's files.
  A station is ready a minute after it is added. If you pick it on the row sooner, the game switches the radio off. A `radioStationTune` in that minute now waits until the station is ready, and the car keeps its own station until then. It returns TRUE while it waits, so check `radioStationNow` to see what is on.
  The waiting tune is dropped if you leave that car, tune something else, tune 0 or remove the station, and ViceHook.log says so. It isn't dropped if you pick another station in the same car, because the game also changes stations by itself.
  `radioStationAdd` looks through the game's stations once instead of three times, and ViceHook.log gives the time of each of its steps. It still holds the frame until the station is in.
  When the last station is removed, or its plugin is unloaded, the radio wheel's list goes back to the game's own.
  A file that won't play is skipped and named in ViceHook.log. If none of a station's files play, it stays quiet until it is picked again. Each file's memory is freed when it ends.
  Known limit: a very short file that starts and ends inside one long hitch can be taken for one that won't play.
  The `radioStation` functions are now off on a game build ViceHook doesn't know.
