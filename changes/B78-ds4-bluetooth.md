- **ViceHook now reads a DualShock 4 over Bluetooth.** Its reads were too short for the pad's Bluetooth reports, so the
  buttons never arrived. A DualSense's short Bluetooth reports can't be mistaken for USB ones now either. This was tested
  with made-up reports. No real pad has tried it yet. If a pad doesn't work, `ViceHook.log` has the longest report length
  it gives, the error if its reads stop, and the ID and length of the first report ViceHook doesn't take.
