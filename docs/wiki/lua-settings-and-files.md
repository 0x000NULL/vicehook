# Save settings and files in a Lua mod

Make a settings page the menu shows for your mod, keep values between game sessions, and read and write files.

This whole mod has a settings page and shows a text the way the player set it:

```lua
local cfg = vh.settings({
  {key = "show", label = "Show the text", default = true},
  {key = "size", label = "Size", default = 0.05, min = 0.03, max = 0.09, step = 0.01},
  {key = "colour", label = "Colour", default = "Orange", options = {"Orange", "White", "Teal"}},
  {key = "text", label = "Text", default = "Vice City"},
}, function(key, value) vh.log(key .. " is now " .. tostring(value)) end)

local COLOURS = {Orange = 0xFF8000FF, White = 0xFFFFFFFF, Teal = 0x2EE6D6FF}
vh.on_frame(function()
  if cfg.show then vh.draw.text(cfg.text, 0.5, 0.05, cfg.size, COLOURS[cfg.colour], 1) end
end)
```

Open Main > Lua mods and pick the mod to change them. The values are still there after a restart of the game.

## Settings

| Function | What it does |
|---|---|
| `vh.settings(list [, on_change]) -> values` | Since 0.12.0. Makes the settings page from a list and gives a table with the values. |

Each entry in the list has a `key` (its name in the table), a `label` (what the page shows) and a `default`. The default decides what the player gets:

| Default | Also needed | On the page |
|---|---|---|
| true or false | | ON or OFF |
| a number | `min` and `max`, and `step` if you like. A step is a tenth of the range when left out. Since 0.31.0, a step of 0 or less is an error. | a choice of every step. Since 0.31.0, with more than 10000 steps, it shows every second one, every third one and so on. |
| a text | | an item that asks for a new text |
| any of these | `options`, a list the player picks from | a choice of the options |

- The table always has the current values. Read `cfg.size` when you need it, and don't copy it to a local at the start.
- `on_change(key, value)` runs after each change, if you gave one.
- A saved value that doesn't fit any more, like one out of range or a removed option, goes back to the default.
- A bad entry is an error, and then there is no page.
- When the mod has other pages too, the menu shows this one as `<mod>: settings`.

The values are in `vh.store` under the key `settings`. So call `vh.settings` once in a mod.

To make the page yourself, use [`vh.page`](lua-menu.md) with `"settings"`. For a tab in the game's own Settings screen, see [the HUD and the phone](lua-hud-and-phone.md).

## Store

`vh.store` keeps anything else: a best time, saved places, a list of cars. It writes `store.json` in the mod's folder.

```lua
local places = vh.store.get("places", {})
local page = vh.page("Places")

local function build()
  page:clear()
  page:action("Save where I am", function()
    local me = vh.native("PLAYER::PLAYER_PED_ID")
    local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
    places[#places + 1] = {x = at.x, y = at.y, z = at.z}
    vh.store.set("places", places)
    build()
  end)
  for i, p in ipairs(places) do
    page:action(("Place %d: %.0f, %.0f"):format(i, p.x, p.y), function()
      table.remove(places, i)
      vh.store.set("places", places)
      build()
    end)
  end
end
build()
```

| Function | What it does |
|---|---|
| `vh.store.get(key [, default]) -> value` | Since 0.12.0. The value kept under `key`, or `default` when there is none. |
| `vh.store.set(key, value)` | Since 0.12.0. Keeps a value and writes the file. The value is anything JSON can hold. |
| `vh.store.delete(key)` | Since 0.12.0. Removes a key and writes the file. |
| `vh.store.keys() -> list` | Since 0.16.0. All keys, sorted. |
| `vh.store.clear()` | Since 0.16.0. Removes all keys and writes the file. That includes the values of `vh.settings`. |

- `set` keeps a copy. If you change the table later, call `set` again.
- Since 0.31.0, `get` gives a copy too. If you change the table, call `set`, or the change is lost. Up to 0.30.0 it's the store's own table, so what you change in it is written by the next `set`, whatever key that is for. Calling `set` after a change works in every version.
- Every `set`, `delete` and `clear` writes the file, so don't call them every frame.
- A key is 1 to 256 bytes long. The whole store can be 4 MB.
- A new version of your mod that is installed over the old one leaves `store.json` alone. Since 0.30.0 that's true even when the mod's zip has a `store.json` in it. In older versions that one replaced the player's.
- A `store.json` that isn't JSON any more is renamed to `store.json.bad`, and the mod starts with an empty store. `ViceHook.log` says why.
- Since 0.31.0, a `store.json` that another program has open is left as it is. Each `vh.store` call is an error until the file can be read, and the next call tries again. A mod that fails to load for this reason loads by itself when the file can be read within 5 seconds. After that, use **Reload Lua mods**.

To keep values only until the game closes, use [`vh.keep`](lua-modules.md#keep-values-over-a-reload). It writes no file.

## Files

| Function | What it does |
|---|---|
| `vh.read_file(name) -> text or nil` | Since 0.9.0. The whole file as text. nil when it isn't there or is over 4 MB. |
| `vh.write_file(name, text)` | Since 0.9.0. Writes the file. What was in it before is gone. An error when it can't be written. |

```lua
local text = vh.read_file("notes.txt") or ""
local page = vh.page("Notes")
page:action("Add a note", function()
  vh.ask_text("Note", "", function(note)
    text = text .. os.date("%Y-%m-%d %H:%M ") .. note .. "\n"
    vh.write_file("notes.txt", text)
    vh.notify("Written to notes.txt")
  end)
end)
```

A mod reads and writes only in its own folder. The name is a plain file name:

- 1 to 64 letters, digits, `-`, `_` and `.`, with no folders in it;
- no dot at the start or the end, and no `..`;
- not a name Windows keeps for itself, like `CON` or `NUL`.

Any other name is an error. So is a file over 4 MB when you write it.

The text goes to a temporary file first, which then takes the old one's place. If the game crashes in between, you still have the old file. An update of your mod replaces the files that came with it and keeps the ones it wrote.

## JSON

| Function | What it does |
|---|---|
| `vh.json.encode(value) -> text` | Since 0.12.0. A Lua value as JSON. |
| `vh.json.decode(text) -> value, or nil and why` | Since 0.12.0. JSON as a Lua value. Bad JSON gives nil and the reason, not an error. |

```lua part
local route = {name = "Beach run", points = {{x = 1.5, y = 2.0}, {x = 8.0, y = 4.5}}}
vh.write_file("route.json", vh.json.encode(route))

local back, why = vh.json.decode(vh.read_file("route.json") or "")
if back then vh.log(back.name, #back.points) else vh.log("route.json: " .. why) end
```

- A table with the keys 1 to n is a list, one with only text keys is an object, and an empty table is `[]`.
- Whole numbers stay whole, and other numbers keep their decimal point.
- `null` becomes nil, so a list with a `null` in it has a hole.
- A function, a table with holes or mixed keys, `nan`, infinity and tables more than 64 deep are errors when you encode them.

Next: [timers and events](lua-timers-and-events.md).
