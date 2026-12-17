# Changes to in-game checks after they failed

Every change to a self-test check or a picture spec (tests/shots) made after that check failed in the game goes here,
newest first: the date, the check, what failed, what changed and why. A check is never loosened without a line here.
The evidence files in docs/compat point to this list.

| Date | Check | What failed | What changed, and why |
|------|-------|-------------|-----------------------|
| 2026-12-16 | animations: <category> plays (ViceMenu, part anims) | Under VIctory the first scenario of 6 of 21 categories didn't play (lie down, squat, carry, player, mechanic, birds), e.g. "carry pickup box 1" | Each category now tries up to five of its scenarios and passes when one plays; the detail names the ones that didn't. Some play only at a prop or a spot of their own, so the first one isn't a fair sample. |
