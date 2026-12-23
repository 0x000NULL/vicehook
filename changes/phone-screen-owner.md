- **Two phone apps no longer wipe each other's screen.** `phoneScreenShow(0)` takes away only the calling plugin's own layer.
  Before, an app that gave the phone back could clear the one opened after it.
