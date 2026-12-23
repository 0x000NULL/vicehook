- **A sound with a bad number is silent.** A volume that was NaN (the result of 0 divided by 0) went on to Windows. It counts as 0 now,
  and a sound at a place that is NaN isn't heard. This is for `audioPlay`, `audioPlayAt`, `audioVolume` and `audioMove`, and for `vh.audio`.
  Not checked in the game yet.
