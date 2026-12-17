# Changes to in-game checks after they failed

Every change to a self-test check or a picture spec (tests/shots) made after that check failed in the game goes here,
newest first: the date, the check, what failed, what changed and why. A check is never loosened without a line here.
The evidence files in docs/compat point to this list.

| Date | Check | What failed | What changed, and why |
|------|-------|-------------|-----------------------|
| 2026-12-16 | animations: <category> plays (ViceMenu, part anims) | Under VIctory the first scenario of 6 of 21 categories didn't play (lie down, squat, carry, player, mechanic, birds), e.g. "carry pickup box 1" | Each category now tries up to five of its scenarios and passes when one plays; the detail names the ones that didn't. Some play only at a prop or a spot of their own, so the first one isn't a fair sample. |
| 2026-12-17 | garage: keep my last car records it when the player gets out (and the two last-car checks after it) | Failed in every T1 run under VIctory: garage.txt still said keep_last=0, so Garage never recorded the car. The step looked for the "Keep my last car" toggle on Garage's page 0 only and skipped it silently when it wasn't there. Since 1.2.0 the toggle is on Garage's settings page. | The step now looks on every page of the mod, logs when the toggle is missing, and logs whether garage.txt says keep_last=1 after turning it on. The check itself is unchanged and stays strict. |
| 2026-12-17 | picture trim-made-same (a scene in the middle) | Black in every T1 run under VIctory, with the screen faded in; saved-and-copy, taken the same way, showed the inside of a tree. The camera sat 5 m beside and 2 m above the car, near the start point, inside a wall or a tree. | Garage's pictures put the camera 7 m higher, looking down at the car. The spec is unchanged (still accepted: a window picture shows only that the game drew a scene). |
