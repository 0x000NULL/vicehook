# How Packed City is made

This page builds a small version of [Packed City](README.md): it counts the people round you, fills the street with more
of them, or stops the game from adding any. It takes six steps, and the mod works after each one.

## What the game has

The game has natives that say how many people and cars it adds, as a number to multiply with. It takes a lower number from
a mod, so 0 gives an empty city. It doesn't take a higher one: with 3 you get the same street as with 1.

So a mod that wants more people has to add them itself. That is what this page does.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer. For step 6 you also need vicerpf 0.12.0 or newer.
   If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
   close the window.
3. In `scripts`, make a folder named `my-crowd` with an empty `main.lua` in it.
4. Stand on a street with a pavement.

Each block of code goes under the one before, at the end of `main.lua`. Take `scripts\packed-city` out while you try this one.

## 1. Count the people

```lua
local people = 0

local function here()
  return vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
end

vh.every(500, function()
  local found = vh.nearby("ped", here(), 60)
  if found then people = math.max(#found - 1, 0) end
end)

vh.on_frame(function()
  vh.draw.rect(0.015, 0.03, 0.12, 0.05, 0x101418C0)
  vh.draw.text(people .. " people", 0.025, 0.043, 0.022, 0xFFFFFFFF)
end)
```

Save and pick **Reload Lua mods**. The number of people within 60 m is in the corner.

What the lines do:

- `vh.nearby("ped", place, 60)` gives a list of everybody within 60 m. The game calls a person a ped.
- `#found - 1` leaves you out.
- Counting twice a second is enough. The text is drawn on every frame, because a drawing only lasts one frame.

## 2. Add one person

```lua
local MODEL = "a_m_y_aa_tourist_casual_mixed_mid_00"
local mine = {}

local function pavement(place)
  local out = vh.buffer(16)
  if vh.native("PATHFIND::GET_SAFE_COORD_FOR_PED", place, true, out, 0) then
    return {x = out:f32(0), y = out:f32(4), z = out:f32(8)}
  end
end

local function add_person()
  local you, angle, far = here(), math.random() * 2 * math.pi, 10 + math.random() * 30
  local place = pavement({x = you.x + math.sin(angle) * far, y = you.y + math.cos(angle) * far, z = you.z})
  local model = vh.find_model(MODEL)
  if not place or not model then return end
  local list = mine
  local ped = vh.spawn_ped(model, place, math.random() * 2 * math.pi)
  if not ped then return end
  if list ~= mine then return vh.delete_entity(ped) end
  vh.entity_owner(ped, "my-crowd")
  mine[#mine + 1] = ped
  vh.native("TASK::TASK_WANDER_STANDARD", ped, 10.0, 10)
end

local function clear()
  for _, ped in ipairs(mine) do
    if vh.native("ENTITY::DOES_ENTITY_EXIST", ped) then vh.delete_entity(ped) end
  end
  mine = {}
end

local page = vh.page("My Crowd")
page:action("One more person", function() vh.after(0, add_person) end)
page:action("Take mine away", clear)
vh.on_unload(clear)
```

Pick **One more person** a few times. Tourists show up 10 to 40 m from you and walk off. Sometimes nobody comes. Then there was no
pavement at the place it picked.

What the lines do:

- `GET_SAFE_COORD_FOR_PED` looks for a pavement near a place. It writes the answer into memory, so you give it a buffer of 16
  bytes and read three numbers out of it, 4 bytes apart.
- `vh.spawn_ped` waits while the game loads the person. That only works in a timer, so the button uses `vh.after(0, ...)`.
- You can empty the street while a person is still loading. Then `mine` is a new list, and the late one goes away at once.
- `vh.entity_owner` tags the person as yours. Other mods can see the tag and leave them alone.
- `TASK_WANDER_STANDARD` makes them walk around like everybody else. Without it they stand still.
- `clear` only takes away the people in `mine`. It never touches the game's own.

## 3. Fill the street

```lua
local want, busy, wait_until = 0, false, 0

vh.every(50, function()
  if busy or #mine >= want or vh.ticks() < wait_until then return end
  busy = true
  local before = #mine
  local good, why = pcall(add_person)
  if not good then vh.log("My Crowd: " .. tostring(why)) end
  if #mine == before then wait_until = vh.ticks() + 250 end
  busy = false
end)

page:choice("People to add", {"none", "30", "80"}, 1, function(i)
  want = ({0, 30, 80})[i]
  if want == 0 then clear() end
end)
```

Pick 30. It takes a few seconds until all of them are there.

What the lines do:

- `busy` keeps it to one person at a time. A spawn takes a few frames, and the timer runs again in that time.
- After a miss it waits a quarter of a second, so it doesn't ask the game 20 times a second for nothing.
- The game has room for about 120 people from all mods and missions together. Stay under that.

Pick "none" and not **Take mine away** to empty the street now. With 30 picked, the timer fills it again.

## 4. Take away who is far off

When you walk away, your people stay where they were and still take up room. Take them away at 120 m.

```lua
vh.every(1000, function()
  local you = here()
  for i = #mine, 1, -1 do
    local gone = not vh.native("ENTITY::DOES_ENTITY_EXIST", mine[i])
    if not gone then
      local at = vh.native("ENTITY::GET_ENTITY_COORDS", mine[i], true)
      if math.sqrt((at.x - you.x) ^ 2 + (at.y - you.y) ^ 2) > 120 then
        vh.delete_entity(mine[i])
        gone = true
      end
    end
    if gone then table.remove(mine, i) end
  end
end)
```

The loop goes from the last to the first. If you take something out of a list while you go forward, you skip the next one.

<!-- picture: guide-my-crowd-80 | A pavement full of tourists with the count in the corner. Setup: step 4 of this page with 80 picked, one minute later -->

## 5. The empty city

```lua
local empty = false
local NOBODY = {
  "PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", "PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME",
  "PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME", "VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME",
  "VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", "VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME",
}

vh.on_frame(function()
  if not empty then return end
  for _, name in ipairs(NOBODY) do vh.native(name, 0.0) end
end)

page:toggle("Nobody new", empty, function(on) empty = on end)
```

These natives hold for one frame, as the end of their names says. So the mod calls them on every frame, and the game is normal again as
soon as it stops. The people who are already there stay until you walk away.

## 6. Let them appear further away

The game fills the streets in a circle round you. This step makes that circle larger, in the game file
`levels.rpf/levels/americas/ai/shapespawnerinfo.zmt`.

| Tag | What it is | Stock | Edited |
| --- | --- | --- | --- |
| `_0x9817394B` | How far round you the game fills the streets, in metres | 112 | 144 |
| `_0xC1C561AF` | The most it can be when you are high up | 160 | 192 |

[files.json](files.json) has these two. The file is in `levels.rpf`, and installing the edit rebuilds that archive. You need
about 76 GB of free space for it. The mod works without it.

Close the game. From the folder with `make-files.ps1`, run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods packed-city -Out packed-city-files
vicerpf mod install "D:\Games\GTA VI" packed-city-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

The script makes the edit from your own copy of the game. If a value is not the stock one, it stops and makes nothing.

To take it out: `vicerpf mod uninstall "D:\Games\GTA VI" packed-city`.

## What the full mod adds

- Cars with drivers. It finds a road with `PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING`.
- It copies the models of the people who walk there, so a beach gets beach people.
- Nobody appears where you can see it from close by. `vh.world_to_screen(place)` gives `nil` for a place that is not on your screen.
- The empty city also takes away the people who are there, when you don't look at them.
- It can make all of them out of sight and show them at once, for a video.

## Try next

- Give `MODEL` another name, or pick one at random from a list.
- [Spawning](../../docs/wiki/lua-spawning.md) has more on people and cars.

## What we tried

- The full mod ran in the game with ViceHook 0.32.0, on one street. With Packed, the people within 60 m went from 60 to 128 at the most.
- While it fills, text that mods draw blinks, because ViceHook waits for the game at each new person.
- The numbers in the table are from the game's file, and what they do is what we read in the game's code.
- The file edit was tried on larp with ViceHook 0.35.0, on one street and one PC, together with four rain values that are out now.
  The new file, with only the two distances, has not been in the game yet.
- With the edit about 58 people stood 144 to 192 m away, and without it 1. The total was about the same (about 265 and 245), so fewer
  were close to you: about 145 within 112 m, not 215.
- The first version of the file edit had four more values, to keep the streets full in rain. They didn't do that, so they are out.
  In heavy rain, after about a minute, about a quarter of the people were left. Without the edit it was about a sixth.
- The small version on this page was only run in the offline test, not in the game.
