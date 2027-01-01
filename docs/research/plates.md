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

A text written after the setup has run changes the 8 bytes and not the plate, until the bit below is set. Sending the camera far away and back
doesn't draw the plate again.

## Changing a plate that is already drawn

Read in the game's code and data on 2026-12-27, build 1.0.2.1. `vehiclePlateSet` does it since next. We
haven't seen it in the game ourselves yet. kumode tried the bit in the game on the same build (#134).

- Next to the text, bit 0 of the byte at object + 0x510 says "draw this plate again". When it is set, the game takes the
  text again the next time the car is drawn, draws the plate and clears the bit. `vehiclePlateSet` writes the text and
  then sets the bit.
- The plate setup clears the bit too, at its end (setup + 0x22D). ViceHook checks that this code is there. On a build
  where it isn't, a drawn plate stays as it is and the answer is FALSE.
- The unnamed native `0x627BE048D91DF1C7` (one argument, the vehicle, returns nothing) uses it to give a car a new
  random plate.
- A plate text can also be a car part, in slot `0xA622A940`. The fleet numbers on police and other service cars are
  parts in slot `0x0DE015EA`. When a car has one of these, the game draws that text and not the 8 bytes. So
  `vehiclePlateSet` writes the text and takes the part off, and doesn't set the bit: the game sets it when the part is
  gone. `tools/gen_platetexts.py` makes the list of the 872 parts.

What kumode saw in the game (#134):

- With several new texts one after another on the same car, the game drew the plate each time and cleared the bit in
  between.
- Some cars read `BOB  RU ` after a save was loaded. A new text shows on them too, but the save doesn't keep it.

## The plate's style

Read in the game's data on the same day, not seen in the game yet. The style (the state, the colours) is a car part too,
in slot `0xA239AC32`. There are 94 designs. Cars and bikes have separate lists, no model uses parts from both, and a few
models have a small list of their own. `addVehiclePart` puts another part from the car's own list in that slot.

The parts most car models can have. The game's text has no names for the designs:

| Part | Car models that can have it |
|---|---|
| `0xF6F10845` | 184 |
| `0x65BFE5E1` | 139 |
| `0x6FC679EE` | 105 |
| `0x362A596F` | 72 |
| `0x2D08D0F8` | 61 |
| `0x51E510E0` | 36 |

## What isn't known

- If a changed plate stays in a save on other cars, and if a part that was taken off stays off there.
- What the 32-bit value at object + 0x514 is for. It is the same for every car of one model. Changing it was not tried.

## How it was found

Python read the game's memory for the text of a plate seen in a picture, which gave one place. Hardware watchpoints
(the debug registers on every thread, set from a debugger) then showed that nothing reads that text again after the
plate is drawn, and which code writes it. The pool's allocator is game + 0x32F990 and its constructor
game + 0x32FC90 (which clears the text); the text is made in the plate setup.
