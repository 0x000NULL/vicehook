- **The overlay is drawn in the game's frame when the game is in HDR.** With `[overlay] in_frame=1` and a game in HDR10, the
  back buffer is 10-bit (`frame: Direct2D can't draw on the back buffer (format 24)` in ViceHook.log), and the overlay went
  back to its window. ViceHook now draws its picture there with a Direct3D 12 pass of its own, in BT.2020 PQ when the screen
  is in HDR. `[overlay] hdr_nits` sets how bright the picture's white is (200 nits when it isn't set, 40 to 1000). Blurs
  behind widgets are not drawn on such a back buffer: a widget shows its tint alone. `presenttest` has the check.
  The author played with HDR10 on, before our last fixes to it. We have no HDR screen, so we did not try that part
  ourselves.
