# Vehicle performance parts: research notes

Status (2026-12-27): **what each part changes is read from the game's data.** ViceMenu has had a Vehicle → Performance
parts page for them since 0.8.0. What each part does when you drive has not been tried in the game yet.

## How the Looks slots were found

The Looks page (paint, window tint, neon, wheels, rims) uses the game's vehicle part catalogue, as the save editor
decoded it: `gta6-save-editor/vehparts.json`, built by `gta6-save-editor/schema/vehparts.py` from
`data.rpf/4709429e5ea758d5`. That file maps a **slot hash** to its part ids. A slot hash is `joaat` of the slot's name,
for example rims is `joaat("rims")` = `5fbd8e4d` (`tools/spawnlist.py` line 80, `LOOKS`). A part is put on with
`VI_ADD_VEHICLE_PART(vehicle, part id)` (`_0xF8D9720AB9633C40`), and adding one replaces the slot's current part.

## The same check for performance parts

`joaat` of each candidate name, looked up in `vehparts.json` `slots` (the file is one line: `vehparts.json:1`):

| Name | joaat | Slot in the catalogue | Parts | Name evidence |
|---|---|---|---|---|
| engine | `1324c9da` | yes | 44 | `schema/vehparts.py:16` lists `engine` among the names confirmed against the catalogue |
| transmission | `03bc4fb4` | yes | 3 | `schema/vehparts.py:16` (`transmission`) |
| brakes | `3a25339a` | yes | 8 | joaat of the plain word hits a slot (a chance hit among 626 slots is about 1 in 7 million) |
| suspension | `e6de018f` | yes | 60 | the same |
| exhaust | `80116e55` | yes | 7 | the same (not offered: in GTA V it is a visual part) |
| turbo, armour, armor, nitrous, nos, gearbox, engine_upgrade, brakediscs | - | no | - | - |

So engine, transmission, brakes and suspension are slots in the same catalogue as the Looks slots. `tools/perflist.py`
writes them to `menu/perflist.h` (`kPerf`, line 9) in catalogue order.

## What each part changes

Read on 2026-12-27 from the game's own data (1.0.2.1), not tried in the game. A part in the catalogue names a record in
`data.rpf/data/vehiclehandling.zmt`, and that record is a list of changes to the vehicle's handling. The file names its
fields by hash only. "Power", "revs", "shift time", "brake" and "height" below are our reading of the numbers.

**Engine: 44 parts, 4 effects.** They are eleven sets of the same four steps, in the page's order:

| Step | Engine numbers on the page | Power (`81B322E1`) | Revs (`17C18A65`, `3DD36F76`) | Speed AI drivers aim for (`B52D7A76`) |
|---|---|---|---|---|
| 1 | 1, 5, 9 ... 41 | +40 | +5% | +4% |
| 2 | 2, 6, 10 ... 42 | +80 | +10% | +8% |
| 3 | 3, 7, 11 ... 43 | +120 | +15% | +12% |
| 4 | 4, 8, 12 ... 44 | +160 | +20% | +16% |

A percentage is a share of the model's stock value. A banshee has 484 power stock.
The eleven sets are the same in these numbers. We haven't compared the rest of what an engine part holds, such as its sound.

These are the general numbers. 219 of the 328 vehicles with engine data have a table that swaps some parts' records for
others, so the numbers differ by vehicle. Step 4 in each case:

| Vehicle | Stock power | Power | Speed AI drivers aim for |
|---|---|---|---|
| banshee | 484 | +160 | +6% |
| buffalo | 426 | +200 | +8% |
| sultan | 301 | +200 | +8% |
| buccaneer | 445 | +240 | +10% |
| bison | 400 | +240 | +10% |
| sanchez | 36 | +20 | +16% |

Over all 328, step 4 adds 9 to 240 power, and each step adds more than the one before.

`B52D7A76` is `VH_HANDLING_TOP_SPEED` in `sdk/inc/main.h`. It doesn't cap the car, so a higher number there doesn't mean
a higher top speed.

**Transmission: 3 parts.** They cut two shift times, by 25, 50 and 75% (`70AC2122`) and by 15, 30 and 45% (`2247B8D5`).
Parts 2 and 3 also add 2 and 4% to `B52D7A76`. On 79 vehicles part 3 brings its own gear ratios and shift points in place
of that 4%.

**Brakes: 8 parts, no change.** Parts 1 and 2 are empty, 3 and 4 add 0 to one brake field, and 5 to 8 add 0% to another.
No vehicle's table changes that.

**Suspension: 60 parts.** Parts 1 to 30 change the height by -0.01 to -0.30 in steps of 0.01, and also raise values
that look like damping. Parts 31 to 60 change it by +0.01 to +0.30. We think minus is lower, but that is a guess.

**Nitrous is a part too:** `587b20f4`, in slot `cf237743`. ViceMenu doesn't offer it. It sets a 1, a 3 and a 30 that are
0 on a stock car. They look like a full tank, 3 seconds of use and 30 seconds to refill.

## What is still unknown

- **What you feel when you drive.** ViceHook's own tests found that the game reads many of these fields only for its speed
  estimate and its AI drivers. The upshift point does change how a car drives. The power, rev and shift time fields have
  not been tried.
- **What the parts are called.** The catalogue stores a label hash per part, and no name for these hashes is known. The
  page shows the parts by number for that reason.
- **Whether a part fits every vehicle.** Rims and paint from the same catalogue went on other models in game. Suspension
  parts have not been tried.
- **Read-back.** The page shows the last part set through it, not the vehicle's own. `0x5F92584040AFFA8B` (answered -1)
  is not a parts native. The vehicle's own parts can be read since ViceHook 0.9.0 (docs/research/vehicle-parts.md);
  the page doesn't use that yet.

## Trying it in game

In a vehicle: Vehicle → Performance parts, pick Engine 1, 2, 3 and 4 and drive between them. The other 40 repeat those
four. The in-game self-test
(`ViceMenu.selftest`) adds engine part 2 and logs it ("performance part added without a fault"). It passed under VIctory and larp on 2026-12-11: the part went on with no fault. What it changed in the car was not
looked at.
