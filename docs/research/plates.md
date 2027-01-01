# License plates

What ViceHook knows about the plate text on a vehicle in build 1.0.2.1, and how `vehiclePlateGet` and
`vehiclePlateSet` use it. The game has no native to set a plate to a text you pick, or to read its text.

`GET_VEHICLE_PLATE_TYPE` does not tell you which plate design a car has. Read in the game's code on 2026-12-27: it
answers 3 for a car with no plate part, else 0 or 2. What decides between 0 and 2 is not worked out.

## What the game keeps

Every entity that is drawn has a render object in one pool: 1000 slots of 0x530 bytes, with a free list. For a vehicle:

| Where | What |
|---|---|
| object + 0x08 | the engine entity that owns it (the low 4 bits are flags) |
| object + 0x504 | a float the game's update writes each frame (a distance used for level of detail) |
| object + 0x508 | the plate text: 8 ASCII bytes, no NUL |
| object + 0x510 | flags byte; bit 0 (`0x01`) marks the plate dirty for redraw and is cleared by the game |
| object + 0x514 | a 32-bit value that is the same for one model |

The game's own plates are random: 3 characters, two spaces, 3 characters, for example `AH3  76Y`. The first
character is A to I, the second A to Z, then a digit, two digits and a letter. The two spaces are where the peach
logo sits on the plate.

To find a vehicle's object, the game looks it up by the id at entity + 0x9C. `vehiclePlateGet` calls that same lookup,
so it needs no pool address.

## When the text is made

The pool hands out the slot and clears it when the vehicle is made. About a second later, on another thread, the
plate setup runs (game + 0x1293F30). It makes a random text only if those 8 bytes are still zero, and draws the
plate from what is there.

So a text written into the object before the setup runs is the plate. We checked it in game: with a text written
into a new car's object, the car wore a Leonida plate reading that text.

A text written after the setup has run changes the 8 bytes and not the plate unless bit 0 of `object + 0x510` is set.
Sending the camera far away and back doesn't draw the plate again. `vehiclePlateSet` sets bit 0 (keeping the other bits)
when overwriting non-zero text, so the game draws the new plate on the next draw.

## Changing a plate that is already drawn

Verified in-game on build 1.0.2.1 (timestamp `1794606036`):

- Next to the text, the game keeps a flags byte at `object + 0x510`. Setting bit `0` (`|= 0x01`, preserving upper bits)
  tells the game to draw the plate again from `object + 0x508` on the next draw and clear bit `0` (`&= ~0x01`).
- In back-to-back live edits on the same vehicle, the game visibly redrew the plate each time and cleared `0x01` back to
  `0x00` between draws; overwriting already-drawn `BOB  RU ` plates worked the same way.
- The unnamed native `0x627BE048D91DF1C7` (one argument, the vehicle, returns nothing; `game + 0x4AA4AB0` ->
  `game + 0x3D45840`) and the render check (`game + 0x306BE55`) use the same flag.
- A plate text can also be a car part, in slot `0xA622A940`. The fleet numbers on police and other service cars are
  parts in slot `0x0DE015EA`. When a car has one of these, the game draws that text and not the 8 bytes.
- This updates the live rendered plate only; it does not persist across saves on vehicles affected by the `BOB  RU`
  save overwrite.

## The plate's style

Read in the game's data on the same day, not tried in the game. The style (the state, the colours) is a car part too,
in slot `0xA239AC32`. There are 94 designs. Cars and bikes have separate lists, no model uses parts from both, and a few
models have a small list of their own. Putting another part from the car's own list in that slot with `addVehiclePart`
should change the style.

## What isn't known

- Whether changing the plate style part in slot `0xA239AC32` works in the game.
- What the 32-bit value at object + 0x514 is for. It is the same for every car of one model. Changing it was not tried.

## How it was found

Python read the game's memory for the text of a plate seen in a picture, which gave one place. Hardware watchpoints
(the debug registers on every thread, set from a debugger) then showed that nothing reads that text again after the
plate is drawn, and which code writes it. The pool's allocator is game + 0x32F990 and its constructor
game + 0x32FC90 (which clears the text); the text is made in the plate setup.
