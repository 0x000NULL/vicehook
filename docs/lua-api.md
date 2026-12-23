# ViceMenu Lua API

ViceMenu (0.9.0 and newer) runs Lua mods, and since 0.16.0 `ViceLua.asi` runs them without ViceMenu
([below](#without-vicemenu)). Each mod is a folder `scripts\<mod>\` in the mods folder, next to `ViceMenu.asi`, with a
`main.lua` and an optional `manifest.ini`. To start one, use the template repo
[vicehook-lua-template](https://github.com/0x000NULL/vicehook-lua-template). Its README has the steps. Or copy
`template-lua/` from ViceHook's repo. [cookbook.md](cookbook.md) has 74 short mods to copy from. For a complete mod,
look at `examples/garage/` in [ViceHook's repo](https://github.com/0x000NULL/vicehook/tree/main/examples/garage).

For editors, `tools/vh.d.lua` in the template has the whole `vh` API and every native name as type stubs for the
Lua language server (LuaLS). ViceHook's `tools/luanatives.py` makes it.

The Lua is 5.4.7. It's built into ViceMenu.asi and ViceLua.asi, so there's nothing else to install. I went with Lua 5.4 over LuaJIT
because model keys and entity references are 64-bit, and Lua 5.4 has 64-bit integers. LuaJIT numbers are doubles,
and a double can't hold every 64-bit key. Lua 5.4 also builds from its C source with the project's own compiler. A
menu mod doesn't need the speed.

When the game starts, ViceMenu loads every `scripts\<mod>\main.lua` in folder-name order. ViceMenu > Lua mods >
Reload Lua mods closes every mod and loads them all again. The game doesn't restart. You give it a hotkey the same
way as any other item, with the hotkey key.

Each mod runs in its own Lua state. `main.lua` runs once, when the mod loads. It sets up pages, hotkeys and frame
functions, and those run later.

An error only turns off the mod that had it. Its pages leave the menu, and its hotkeys and frame functions stop.
`ViceHook.log` gets the message with its file and line (`garage/main.lua:12: ...`) and a traceback. The player sees
the first line. ViceMenu > Lua mods shows the mod as off, with the reason.

The limits:

- Each call into a mod can run 50 million Lua instructions. Past that it's stopped as an endless loop, and the mod is
  turned off.
- A mod can use 64 MB of memory. `memory_mb = 128` under `[lua]` in ViceMenu.ini changes that for every mod (8 to
  1024), from the next load.
- A value that is copied as JSON can be at most as long as that memory limit. This covers what goes into and comes out
  of an export, `vh.json.encode`, `vh.emit`, `vh.store` and `vh.keep`. Past it is an error your mod can catch with
  `pcall`. A table is written out each time it is met, so one table used in many places counts each time. Events and saved data
  have smaller limits of their own: 32 KiB for `vh.emit` and 4 MB for `vh.store`. Since 0.31.0.
- Since 0.12.0 ViceMenu times each mod. One that takes more than 5 ms a frame, on average, is named once in
  ViceHook.log and in a notification. ViceMenu > Lua mods > Time per frame shows each mod's time.
  `vh.perf() -> avg, most` gives a mod its own (`vh.perf("reset")` starts both again, since 0.16.0): the average in ms per frame over about a second, and the most in one
  frame in the last 2 seconds.
- A mod can have 100 pages, and a page can have 2,000 items.

## Without ViceMenu

Since 0.16.0 the zip also has `ViceLua.asi`. It runs the same mods from the same `scripts\` folder, with the same Lua
and the same `vh` functions, when ViceMenu isn't loaded. That's for Kerosene, or for no menu at all. When ViceMenu is
loaded, ViceLua stands aside and ViceMenu runs the mods, so a mod never runs twice. `ViceHook.log` says which one runs
them: `ViceLua: Lua mods: 3 of 3 running`, or `ViceLua: ViceMenu is loaded and runs the Lua mods; ViceLua stands
aside`.

Without ViceMenu some things have nowhere to go:

- Pages (`vh.page`, `vh.settings`) aren't shown. A settings page's values stay at what was saved last, or the
  defaults.
- `vh.ask_text` never calls back, and `vh.asking` is always false. Since 0.31.0, `vh.ask_text` returns `false` and
  `"there is no menu to ask with"`.
- `vh.change_model` and `vh.back_to_own` return false. That's ViceMenu's Change model.
- There's no Reload Lua mods item. A mod still reloads by itself when you save one of its `.lua` files.

Mods you switched off on ViceMenu's Lua mods page stay off, and `[lua] memory_mb` in `ViceMenu.ini` still counts.

## The sandbox

A mod has: the base functions, `string`, `table`, `math`, `utf8`, `coroutine`, and `os.time`, `os.clock`, `os.date`
and `os.difftime`.

It does not have:

- `io`, the rest of `os` (`os.execute`, `os.remove`, `os.getenv`...), `package`, `debug`, `dofile` or `loadfile`;
- `load` with Lua bytecode. A text chunk loads. Bytecode can break a sandbox.

Files are only reached through `vh.read_file` and `vh.write_file`, and only in the mod's own folder.

`print(...)` writes to `ViceHook.log`, as `vh.log` does.

## manifest.ini

```ini
# The folder it installs to (tools/package.ps1 reads it, ViceMenu doesn't); letters, digits, - and _
id = garage
# Shown in ViceMenu > Lua mods. Default: the folder name
name = Garage
version = 1.0.0
author = Your name
# An older ViceHook does not run the mod, and says why
min_vicehook = 0.9.0
# The vh.api level the mod needs (since 0.12.0). A ViceMenu with less does not run it
min_api = 2
# Since 0.12.0: its GitHub repo. Mods > Check for newer versions compares its latest release
repo = you/my-mod
```

A comment is a whole line that starts with `#` or `;`. Text after a value on the same line is part of the value, so
keep notes on their own lines. A mod without `min_api` loads everywhere, as before.

## Values

| Lua | What it is |
|---|---|
| entity | A ped, vehicle or object, as natives return it. Compare entities with `==`. `tostring` shows one. There is no "none" entity: natives return `nil`, and `nil` passes "none". |
| vector | A table `{x = , y = , z = }`. Numbers, in metres. |
| model key | An integer: the game's 64-bit model key, as `vh.model_key` returns it and the spawn lists use. Keys above 2^63 are negative in Lua. Write them with `string.format("0x%X", key)` and read them back with `math.tointeger(tonumber(text))`. |
| angles | Headings and rotations are in radians, as the game uses them. |

## Natives

### `vh.native(name, ...) -> result`

Calls a game native by its name in ViceHook's `natives.h`, as `NAMESPACE::NAME`. For example:

```lua
local me = vh.native("PLAYER::PLAYER_PED_ID")
local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
vh.native("ENTITY::SET_ENTITY_HEADING", me, 1.57)
```

- **Natives a mod can call:** only the 6,829 natives in natives.h. A name that is not there is an error. The list,
  with each native's types, is `tools/natives.lua` in the template.
- **Argument types:**
  - `Entity` takes an entity or nil;
  - `Vector3` takes a vector;
  - `float` takes a number;
  - `int` and `Hash` take an integer;
  - `BOOL` takes a boolean, or an integer where 0 is false;
  - `Any` takes an integer (a raw 64-bit cell) or a boolean.
- **Argument count:** it must be exact.
- **Results:**
  - an entity, or nil for none;
  - a vector;
  - a number;
  - an integer: `int`, an unsigned 32-bit `Hash`, or the raw cell for `Any`;
  - a boolean;
  - nothing for `void`.
- **When it is an error:** when the running game has no handler for the native.
- **Pointer arguments:** a native that takes a pointer, typed `Any`, gets a `vh.buffer` (below). The game writes into
  it, and the mod reads it back.

### `vh.native(id, ...)`

Since 0.12.0. The same call by the native's 64-bit id, as in natives.h (`vh.native(0x6471F11FF69D8A77)` is
`PLAYER::PLAYER_PED_ID`). An id natives.h has gets its types from there. Any other id gets each argument as it is: an
integer, a number as a float, a boolean as 0 or 1, an entity, a vector, a buffer's address, nil as 0. Its result is
the raw first cell, an integer.

#### Example: Jason's and Lucia's body

The game keeps each lead's ranks (health, stamina, weight, muscle) by character, and two natives it has no name for read them. Both work through `vh.native(id, ...)`:

```lua
local jason = vh.joaat("jason")
local muscle = vh.native(0x5BEA2E0B99571F5A, jason, 29)  -- 80 on the save this was tested on
local weight = vh.native(0x5BEA2E0B99571F5A, jason, 14)  -- 40
```

`0x5BEA2E0B99571F5A` (`VI_GET_CHARACTER_ATTRIBUTE_BASE_RANK`) gets a character's base rank of an attribute: 0 health, 1 stamina, 14 weight (40, 60, 80 or 100), 29 muscle (40 to 100), 30 max health, 31 max stamina. With `vh.joaat("lucia")` it gives Lucia's. `0x0CDE8ACB5D22736D` (`VI_GET_CHARACTER_ID_FROM_RECORD_HASH`) turns the character's record hash (`0x072B3FF4` Jason, `0xD058819F` Lucia) into an id, and the get native takes that id too. For the lead you are playing, `ATTRIBUTE::GET_ATTRIBUTE_RANK(ped, attribute)` gives the same numbers. These are reads only. The training levels, the points and the body type are in the story's own data, and no native reaches them: Kerosene's Training Levels finds them by search. The three native ids and the attribute numbers are from Gamen0ut's notes for Kerosene; its set native (`0xC9441974E6FA0BD7`) is left out here because no run of ours has shown it work.

### `vh.buffer(size) -> buffer`

Since 0.12.0. Memory of `size` bytes (1 to 65,536), zeroed, for a native's pointer argument.

| Method | What it does |
|---|---|
| `buf:i32(offset)`, `buf:u32(offset)`, `buf:i64(offset)`, `buf:f32(offset)`, `buf:u8(offset)` | Reads a number at the byte offset. |
| `buf:set_i32(offset, v)`, `set_u32`, `set_i64`, `set_f32`, `set_u8` | Writes one. |
| `buf:entity(offset)`, `buf:vector(offset)` | Reads an entity (16 bytes) or a vector (three floats). |
| `buf:set_entity(offset, entity)` | Since 0.31.0. Writes an entity's 16-byte handle, for a native that takes a pointer to one, like `ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED`. nil writes the empty handle. |
| `buf:string(offset)` | The text from the offset up to a 0 byte. |
| `buf:size()` | Its size. |

An offset past the end is an error. Since 0.31.0, a buffer starts on a 16-byte boundary. Put vectors at offsets that divide
by 16: some natives crash the game when one sits anywhere else. Natives that write more than the buffer holds overwrite memory and can crash the
game: make it as big as the native needs. For a ray or a point on the screen you need no buffer: use `vh.raycast` and
`vh.world_to_screen`.

### The API level and hashes

| Value or function | What it is |
|---|---|
| `vh.api` | The Lua API's level: 1 for ViceMenu 0.9.0 to 0.11.x, 2 since 0.12.0. It only grows. |
| `vh.has(name) -> bool` | The function or value is there: `vh.has("draw.rect")`, `vh.has("store")`. For a mod that runs on older versions too. |
| `vh.joaat(text, exact) -> hash` | The game's hash of a text (lowercased first), as natives take it: `vh.joaat("banshee")` is `0xC1E908D2`. With `exact` true (since 0.16.0) the case is kept, for the few names the game hashes as written. |
| `vh.native_id(name) -> id or nil` | Since 0.16.0. A native's id by its name, for `vh.native(id, ...)`. nil when natives.h has no such name. |
| `vh.model_hash(name) -> hash` | The same, for a model name. |

How much each native was checked is in natives.h, on the comment above it: verified in game, inferred, or a guide
name. Natives that crash the game crash it from Lua too.

## Menu

### `vh.page(title, kind) -> page`

A new page. The mod's first page is linked from **ViceMenu > Lua mods**, and its other pages are reached through links.
Item labels are shown as they are. With `kind` `"settings"` (since 0.12.0) the page is also linked on the Lua mods
page, as `<mod>: settings`; `vh.settings` makes such a page.

| Method | What it adds or does |
|---|---|
| `page:action(label, fn)` | An item. Enter runs `fn()`. A hotkey can be set on it, by the item's name `<mod name>: <label>`. |
| `page:toggle(label, on, fn)` | An ON/OFF item that starts at `on`. Each change calls `fn(on)`; `fn` may be nil. It can have a hotkey, like an action. |
| `page:choice(label, options, index, fn)` | An item with options (`{"Low", "High"}`) that starts at `index` (from 1). Left and Right change it and call `fn(index)`. |
| `page:link(label, other)` | Opens another page of this mod. |
| `page:info(text)` | A line to read. Enter does nothing. |
| `page:clear()` | Removes every item, to build the page again. |
| `page:title(text)` | Gives the page a new title. |
| `page:open()` | Shows the page. It opens the menu if it is closed. |

The menu shows changes from the next frame.

### `vh.back()`

Goes back one page, as Backspace does.

### `vh.ask_text(title, start, fn)`

Shows ViceMenu's name page with `title`, and with `start` already typed. When the player picks Save, `fn(text)` gets
what they typed.

- The page opens over a closed menu too. Since 0.31.0, the menu closes again with it, unless it was open before.
- Since 0.31.0 it also works while a mod's window has the keys to itself with `vh.input_owner`.
- Since 0.31.0 it returns `true`, or `false` and a reason while another mod's name page is open. That mod keeps its page
  and gets its answer, so ask again later. If the player closed the menu over the page, it is gone and you can ask. Before, the second mod took the page over and the first never heard back. A
  mod can ask again over its own page.
- The name page takes letters, digits, space, `-` and `_` (Shift gives capitals), up to 40 characters.
- Backing out calls nothing.

### `vh.asking() -> true/false`

Since 0.31.0. True while the name page a mod asked for is open, and in the frame it closes. It is the same for every
mod. The keys and the pad are for that page then, so a mod that reads them itself skips the frame:
`if vh.asking() then return end`. Always false where nothing shows the page (ViceLua without ViceMenu).

## Hotkeys and frames

### `vh.hotkey(key, fn)`

Runs `fn()` when `key` is pressed while the menu is closed.

- `key` is a name as in ViceMenu.ini: `F11`, `K`, `5`, `NUMPAD7`, `HOME`, `PAGEUP`, `MULTIPLY`, and so on.
- Some keys are taken. F1 to F3 and F7 to F9 are VIctory's. F5 to F10 are larp's and VODKA's (larp's F10 is its
  Controls menu). F11 is the Garage mod's and F12 is both templates'. F4 opens ViceMenu. Insert reloads plugins.
  That's ViceHook's key, and `ViceHook.ini` can move it (README, "ViceHook.ini").
- Free keys are `PAGEUP`, `PAGEDOWN`, or `F13` to `F24` on a keyboard that has them.
- An unknown name is an error.
- ViceMenu's own keys and hotkeys come first.
- `fn = nil` removes the key.

### `vh.on_frame(fn)`

Calls `fn()` every frame, after the menu's input. Keep it short. For work that need not run each frame, check
`vh.ticks()` and return early.

### `vh.on_unload(fn)`

Since 0.16.0. Calls `fn(reason)` just before the mod closes: `"reload"` when its files changed or Reload Lua mods runs,
`"shutdown"` when ViceLua stands aside for ViceMenu. Since 0.31.0, `"reload"` also when Insert reloads the plugins. On an
edit it runs before the new `main.lua` does, unless the edit has a syntax mistake: then nothing changes. Natives work in
it. On Insert a call that waits for the game, like a spawn or an outfit, is refused and logged. Several run newest
first. Use it to put back what the mod changed in the game, like a weather it set. Nothing runs when the game itself
closes.

## Drawing

Since 0.12.0. A mod draws on ViceHook's overlay, the layer the menu is drawn on. Coordinates are 0 to 1 of the
game window, from the top left. Draw in a `vh.on_frame` function: what is drawn shows for one frame. Colours are
integers `0xRRGGBBAA`, and alpha 0 draws nothing.

| Function | What it draws |
|---|---|
| `vh.draw.rect(x, y, w, h, color)` | A filled box. |
| `vh.draw.line(x1, y1, x2, y2, width, color)` | A line with flat ends. `width` is a fraction of the window's height. 0 is the thinnest line. |
| `vh.draw.poly(points, color)` | A filled shape. `points` is a list `{x1, y1, x2, y2, ...}` of 3 to 64 points. |
| `vh.draw.text(text, x, y, size, color, align, font)` | Text. `size` is its height as a fraction of the window's height. `align` is 0 left (the default), 1 centre or 2 right of `x`. `font` is 0 Segoe UI SemiBold (the default), 1 Impact, 2 to 4 Bahnschrift (bold condensed, semibold semicondensed, light) or 5 Georgia, or a number from `vh.font`. |
| `vh.text_style(fields) -> style` or nil, why | Since 0.21.0. A style for `vh.draw.text_styled` and `vh.draw.game_text`, made once and kept: `size` (0.025), `font`, `color` (white), `gradient` (the bottom colour of a top to bottom gradient), `outline` and `outline_color`, `shadow_x`, `shadow_y`, `shadow_blur` and `shadow_color`, `tracking` (extra space after each letter, a fraction of the size), `kerning` (false turns it off), `align` (0, 1, 2), `fit` (`"line"`, `"wrap"` at the box's width, or `"shrink"` to fit the box) and `line_spacing`. Sizes and offsets are fractions of the window's height, colours `0xRRGGBBAA`. A field it doesn't know is an error. The same fields give the same number. nil and why after 256 styles. |
| `vh.draw.text_styled(text, x, y, w, h, style)`, `vh.draw.game_text(font, text, x, y, w, h, style)` | Since 0.21.0. Text in a style, in the box `x, y, w, h`: from its top, aligned in its width. `w` 0: no box, so `x` is where it starts, its middle or its end, as for `vh.draw.text`. `h` 0: no limit on its height. `vh.draw.game_text` draws it in one of the game's own fonts by name (`"pricedown"`) from `vh.game_atlas_sdf(font)`, so nothing shows until that atlas is made. Each text is made into a picture once and kept, so the same text costs little after the first frame; text that changes every frame is cheaper with `vh.draw.text`. |
| `vh.layer_begin([layer]) -> layer` or nil, why, `vh.layer_end()`, `vh.draw.layer(layer, dx, dy)`, `vh.layer_free(layer) -> bool` | Since 0.21.0. A layer keeps a group of drawing calls: between `vh.layer_begin()` and `vh.layer_end()` the mod's drawing goes into the layer, and `vh.draw.layer` adds all of it to the frame in one call, moved `dx, dy`. Record a panel when it changes, not every frame: drawing it from the layer costs the mod much less. `vh.layer_begin(layer)` records one of the mod's own again. A layer left recording ends when the function that began it returns. `vh.layer_free` lets one go; the mod's layers go when it closes or reloads. |
| `vh.draw.blur(x, y, w, h, strength [, tint])` | Since 0.21.0. The game's picture blurred in the rectangle, `strength` a fraction of the window's height (0 to 1), then `tint` (`0xRRGGBBAA`) over it. Draw your panel after it. Only the game's picture is blurred, not other drawing. It needs the overlay drawn in the game's frame (`ViceHook.ini` `[overlay]` `in_frame=1`); in the overlay's own window only the tint shows. |
| `vh.draw.image(texture, x, y, w, h, opacity)` | A picture from `vh.texture`. `h` 0 or left out keeps the picture's shape. `opacity` is 0 to 1, 1 by default. |
| `vh.draw.image_part(texture, sx, sy, sw, sh, x, y, w, h, opacity)` | Since 0.20.0. Part of a picture: the rectangle `sx, sy, sw, sh` in its own pixels (from its top left, kept inside the picture), drawn into `x, y, w, h` as `vh.draw.image` draws. Nothing for a part of no size. For the game atlas's glyphs and icons. |
| `vh.draw.outline(x, y, w, h, thick, color)` | Since 0.16.0. A box's outline. `thick` is a fraction of the window's height; the sides are as thick in pixels. |
| `vh.draw.clip(x, y, w, h)` | Since 0.16.0. What is drawn after it shows only inside that box. `vh.draw.clip()` ends it. Boxes nest, and one the function leaves open is ended when it returns, so it never clips another mod. Since 0.24.0 the edge is exact (ViceHook's `clipBegin`); before, it was soft by about a 512th of the window. |
| `vh.draw.gradient(x, y, w, h, from, to [, across [, radius [, line]]])` | Since 0.24.0. A rectangle filled with a fade from `from` to `to` (`0xRRGGBBAA`), top to bottom, or left to right when `across` is true. `radius` rounds its corners and `line`, when over 0, draws only its outline that wide (both fractions of the window's height). |

| Function | What it does |
|---|---|
| `vh.texture(name) -> id or nil` | Loads a PNG, JPEG, BMP or GIF from the mod's folder. The name follows the same rules as `vh.read_file`. Call it once, when the mod loads, and keep the id. nil when the file isn't there. Since 0.17.0: `vh.texture("game-picture:<name>")` loads a picture of the game's UI store by its texture name instead (`game-picture:#<key>` by its 16-digit key), at its own size: nil and `"pending"` while the store opens (ask again on a later frame), nil and `"no such picture"` when it isn't there. |
| `vh.thumb(kind, key, size) -> id, or nil and a reason` | Since 0.22.0. A small square picture of a vehicle, a weapon or an animal, for a menu or a shop. `kind` is `"vehicle"`, `"weapon"` or `"ped"` (animals only: for a person it gives nil and the reason), `key` is the one `catalogGet` gives (8 or 16 lower-case hex digits), `size` is 16 to 1024 pixels and 256 if left out. vicerpf writes the model from the player's own game files and ViceHook draws it, so the first call for a picture starts it and gives nil and `"pending"`: call again on a later frame (it takes a few seconds the first time; the picture is then kept on disk). The id goes to `vh.draw.image`, and 0 is a real id. nil and the reason for another kind, a bad key or a size out of range, or when making it failed; nil and `"needs a newer ViceHook"` on an older one. Needs vicerpf 0.8.0 or newer (`[vicerpf] exe=` in ViceHook.ini). |
| `vh.phone.show(layer) -> true, or nil and a reason` | Since 0.24.0. Puts a layer of the mod's own (from `vh.layer_begin`) on the in-game phone's own screen. It is drawn while the phone is open, over what the game draws there, in the game's frame. The screen is 512 x 1024 pixels: the layer's `x` and `y` run 0 to 1 across and down it, and a text size of 0.03 is 30 pixels. A colour that isn't opaque lets the game's screen show through. Record the layer again and the screen changes a few milliseconds later. One at a time: the last mod to show wins, and the mod that lost it gets `false` from its own `vh.phone.hide()`. nil and a reason for a layer that isn't the mod's own, when the game's phone can't be drawn on here, or `"needs a newer ViceHook"`. |
| `vh.phone.hide() -> bool` | Since 0.24.0. Gives the game's own screen back. `false` when this mod's layer isn't the phone's screen. A layer freed with `vh.layer_free`, or a mod that closes, reloads or is turned off, comes off the phone first. |
| `vh.phone.is_open() -> bool` | Since 0.24.0. Whether the phone is open now (its screen was drawn in the last moments). The first call, or `vh.phone.show`, starts the looking, so it says `false` until the phone has been seen. `false` on a ViceHook without it. |
| `vh.phone.home_apps() -> {ids}` | Since 0.26.0. The ids of the game's own tiles on the phone's home screen, as the list was last seen (the game builds it each time the phone opens): the joaat of names such as `"camera"` and `"settings"`. Tiles a mod added with `vh.phone_app_add` are left out. `{}` until the phone has been opened, and in a game build whose phone ViceHook doesn't know. The first call starts the looking. The first call puts two watchers on the game's UI natives (the one that tells the UI a field changed, and the UI's event poll). They run until the mods reload; each look costs a few reads of the game's memory, and most calls of those natives cost one read. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.home_status() -> {{id, badge}}` | Since 0.27.0. The game's tiles on the phone's home screen as last seen, in the order of `home_apps`, each `{id = n, badge = bool}`. `badge` is the red notification dot on the tile (a new text, fitness or social media notice); it is bit 0 of the tile's flags word, and the other bits are not named, so `badge` is all Lua sees. `{}` until the phone has been opened. The first call starts the looking, with the cost `home_apps` says. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.wallpaper_set(dictionary, texture) -> true, or nil and a reason` | Since 0.27.0. Answers the phone's wallpaper with a picture of the mod's, as `vh.ui_picture_swap` does for the UI picture with key `c58e8a5d46542b25` (build 1.0.2.1; the home screen asks for it each time the phone opens, so set it before the phone is opened). `false` when the picture can't be found. One mod holds it at a time, and a mod's close, reload or turn-off gives it back. How the picture is sized on the screen was not measured: with a small test texture it showed in the middle of a plain grey wallpaper. |
| `vh.phone.wallpaper_restore() -> bool` | Since 0.27.0. Gives the phone's own wallpaper back. `false` when this mod doesn't hold the swap (another mod swapped it since, or it never did). |
| `vh.phone.threads() -> {{thread, messages, newest, unread}}` | Since 0.29.2. The player's text message threads from the game's own store, each `{thread = hash, messages = n, newest = key, unread = n}`. `newest` is 0 for an empty thread. `unread` counts the thread's messages the player hasn't read, nil when the read state can't be read. They come newest first, the order the Messages app lists them in. The list holds both leads' phones, and the app shows the threads of the lead you play. `{}` when the store can't be read: a game build other than 1.0.2.1, or before the story has loaded it. The first call looks through the game's memory for the store, which took under 0.1 s on the test save. Later calls read it where it was found and look again only when it has moved, as after a save loads. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.contacts() -> {{contact, sims, sim_count}}` | Since 0.29.2. The phone's contacts from the game's own table, each `{contact = hash, sims = {sim, ...}, sim_count = n}`. `contact` is the joaat of the contact's name (`vh.joaat("brian")`). `sims` holds the SIMs the contact is on, the first 4 of them, and `sim_count` how many there are (the game keeps up to 8). `{}` when they can't be read, as `vh.phone.threads`. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.sims() -> {{sim, lead, newest}}` | Since 0.29.2. The phone's SIMs, one per character's phone: `sim` its id, `lead` the joaat of the character whose phone it is (`"player_jason"`, `"player_lucia"`; the test save has a third SIM with no threads, whose name isn't known) (nil when that can't be read), `newest` the newest thread on it. `{}` when they can't be read. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.sim_threads(sim) -> {thread}` | Since 0.29.2. The threads on that SIM's phone, newest first, the order its Messages app lists them in. A thread can be on both leads' phones. nil and `"no such SIM"` when the SIM isn't one of the phone's or none can be read, nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.reminders() -> {{source, title, action, kind}}` | Since 0.30.0. The reminders card on the phone's home screen ("Reminders, 6 Notifications") as the phone last showed it, each `{source = id, title = text, action = text, kind, title_key, action_key}`. `source` is a message thread's hash, a social media account's id or a news item's id; `title` is "Vinny, Jason, Lucia", "@Cal_zone" or "Breaking News!"; `action` is "View recent posts" or "View article" (nil for a thread's); `kind` is `"text"`, `"social"` or `"news"` (nil when not known). The game builds the card each time the phone opens, so this is a copy ViceHook takes while the home screen is up: `{}` until the phone has been opened, then the copy from the last time it was open. The first call starts the looking, with the cost `home_apps` says. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.message_state(key) -> {read, reply, choice, flags}` | Since 0.29.2. A message's state as the game keeps it: `read` (false until the player has seen it), `reply` (`"waiting"` while the message asks for an answer the player hasn't given, `"replied"` once given, else `"none"`), `choice` (which answer was picked, 1 to 3, nil for none) and `flags`, the game's own word (`phoneMessageState` in docs/PLUGINS.md has its bits). nil and `"no such message"` for a key that isn't one of the player's messages or when the state can't be read, nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.messages(thread) -> {key}` | Since 0.29.2. A thread's message keys, oldest first. A key is the message's text label, so `vh.text_label_get(key)` gives its text. nil and `"no such thread"` when the thread isn't there, nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.state() -> {open, focused_app, focused_slot, focused_kind, generation}` | Since 0.28.1. A snapshot of the phone, read from the same places as the other `vh.phone` calls. `open`: the phone's screen was drawn in the last moments. `focused_app`: the tile that last had focus on the home screen (nil for none). `focused_slot`: its place in `home_apps`, counting from 1 (nil when it isn't one of the game's tiles). `focused_kind`: `"stock_app"` for one of the game's tiles, `"mod_app"` for a tile a mod added with `vh.phone_app_add` (told from the list of added tiles, which holds every mod's), `"none"`. `generation`: a number that changes when the home grid is rebuilt (the phone was opened again) or a tile's badge comes or goes, so a mod can tell a new grid from the same one. Before the phone has been opened: `open` false, nothing focused. The first call starts the looking, with the cost `home_apps` says. nil and `"needs a newer ViceHook"` without it. |
| `vh.phone.selected_app() -> id or nil` | Since 0.26.0. The app id of the tile that last had focus on the phone's home screen (it stays on that tile while the phone is in one of its apps), nil when none has been seen. The first call starts the looking (the same as `vh.phone.home_apps`, and the same cost: it puts two watchers on the game's UI natives (the one that tells the UI a field changed, and the UI's event poll). They run until the mods reload; each look costs a few reads of the game's memory, and most calls of those natives cost one read), and from then on `vh.on("phone_select", fn)` gets `{focused = id, item = n, home = bool}` each time the player chooses an item of the phone (`home` is true when the last item focused was a home tile). nil and `"needs a newer ViceHook"` without it. |
| `vh.pause.row_add(label, text, fn) -> id` | Since 0.28.1. A row of the mod's own in the game's pause menu, below Settings. When the player picks it, the game's own alert page opens with `label` as its heading, `text` (nil for none, up to 511 bytes) as its body and a Back button, and `fn(id)` runs. `label` is 1 to 127 bytes. `fn` may be nil. A mod has at most 2 rows (4 in the pause menu from every plugin). The game runs a row's function on its UI thread, so `fn` runs on the host's next tick: after the pause menu closes, not while it is open. A row shows the next time the game reads the pause menu's layout, which is when the pause menu first opens in a run, so add it when the mod loads. It returns nil and a reason when the label or text is too long, the mod has its 2 rows, the menu has no room, or this ViceHook is too old (`"needs a newer ViceHook"`). The mod's rows go when it unloads or reloads. |
| `vh.pause.row_remove(id) -> boolean` | Since 0.28.1. Takes one of the mod's pause rows out. True when it did, false for an id that isn't one of this mod's rows or already gone. A pick that came before it is dropped. |
| `vh.pause.row_state(id) -> {ready, in_list, focused, opened, page_open}` | Since 0.28.1. Where one of the mod's rows is: `ready` (the hooks are in), `in_list` (it is in the list the game built last), `focused` (it has the focus now), `opened` (how often it was picked, a number) and `page_open` (its page is open). nil and `"no such row"` for any other id, nil and `"needs a newer ViceHook"` without the export. |
| `vh.pause.row_pass(id, on) -> boolean` | Since 0.29.2. When `on` is true, a pick of the mod's row goes on to the game instead of opening the row's page: the row is a copy of Settings, so the game opens Settings. False (the start) opens the page again. `fn` still runs. It runs on the host's tick, after the pick, so this is a switch that holds from the next pick on, not an answer for the pick that ran `fn`. True, or nil and `"no such row"` for any other id, nil and `"needs a newer ViceHook"` without the export. |
| `vh.settings_tab_add(label) -> id` | Since 0.29.2. A tab of the mod's own in the game's Settings screen, after the stock tabs, with `label` (1 to 63 bytes) on it. It shows the next time the Settings screen opens, so add it when the mod loads. Its rows come from `vh.settings_row_add`. At most 2 tabs per mod and 4 from every plugin. Its id, or nil and a reason. The mod's tabs go when it unloads or reloads. This is not `vh.settings`, which makes the mod's own page in ViceMenu. |
| `vh.settings_tab_remove(id) -> boolean` | Since 0.29.2. Takes one of the mod's Settings tabs out, with its rows. True when it did, false for an id that isn't one of this mod's tabs or already gone. |
| `vh.settings_row_add(tab, label, fn) -> id` | Since 0.29.2. A row on one of the mod's Settings tabs, under a heading with the tab's label, with `label` (1 to 63 bytes) on it. When the player picks it, `fn(id)` runs on the mod's next tick, and nothing else happens in the game. `fn` may be nil. It shows the next time the tab is shown. At most 8 rows per mod and 16 from every plugin. Its id, or nil and a reason (`"no such tab"` for a tab that isn't the mod's). The mod's rows go when it unloads or reloads, and a tab's rows go with the tab. |
| `vh.settings_row_remove(id) -> boolean` | Since 0.29.2. Takes one of the mod's Settings rows out. True when it did, false for an id that isn't one of this mod's rows or already gone. |
| `vh.alert.open(heading, body, buttons) -> id` | Since 0.29.2. The game's alert page, with text of the mod's own, over the game or the pause menu. `heading` is 1 to 127 bytes, `body` 1 to 4095 bytes (line breaks are fine, other control characters are not) and `buttons` a table of 1 to 4 strings of 1 to 63 bytes, with no line break in one. `buttons` may be nil, which gives one Back button. A mod can have 4 pages open or unread at once (a page a press closed and `vh.alert.poll` read does not count), and 8 are open at once from every plugin. A press on a button closes the page. It returns nil and a reason when a text is out of range, the mod has its 4, the game has no room, or this ViceHook is too old (`"needs a newer ViceHook"`). The mod's pages go when it unloads or reloads. |
| `vh.alert.update(id, heading, body, buttons) -> true` | Since 0.29.2. Changes a page of the mod's. A nil `heading` or `buttons` keeps what the page has. If a press closed the page, this shows it again. Returns nil and a reason for an empty text, a text out of range or an id that isn't this mod's. |
| `vh.alert.poll(id) -> slot` | Since 0.29.2. The slot of the last press, 1 to 4 in the order of the buttons (they are pad A, B, X and Y), or 0 for none. Reading it clears it. A press is only seen here, on the mod's next call after the player pressed, and nothing runs when the player presses, so poll on the tick. nil and `"no such page"` for an id that is closed, taken by the game or not this mod's. |
| `vh.alert.state(id) -> {open, pressed}` | Since 0.29.2. `open`: the game still shows the page. `pressed`: a press waits for `vh.alert.poll`. nil and `"no such page"` for any other id, and for a page that another open took over (a page that a press closed and `vh.alert.poll` read can be taken over when all 8 are in use): it reads as gone. |
| `vh.alert.close(id) -> boolean` | Since 0.29.2. Takes a page away. True when it did, false and a reason for an id that isn't one of this mod's pages. A page a press closed keeps its id until the mod closes it, and when all 8 are in use the game takes over the oldest page that a press closed and `vh.alert.poll` read. |
| `vh.anim_scene.make(scene, origin) -> id` | Since 0.30.0. An anim scene: the game's .zas state machine (a stock one, or a loose one through vicerpf) with states, transitions on its own variables, and the peds and props it plays. `scene` is its name or hash (`"scripted@activities@gym@squat"`). `origin` `{x, y, z, heading}` places it; nil keeps the file's own origin. The mod holds it until `vh.anim_scene.release` or until it unloads or reloads: 4 per mod and 16 from every plugin. Its id, or nil and a reason. Call it from the mod's tick (the game's script thread). |
| `vh.anim_scene.release(id) -> boolean` | Since 0.30.0. Lets one of the mod's scenes go. True once, false for an id that isn't the mod's or is gone already. |
| `vh.anim_scene.start(id) -> boolean` | Since 0.30.0. Starts the scene. |
| `vh.anim_scene.enter(id, ped, entry) -> boolean` | Since 0.30.0. The way to play a ped in a scene: call `vh.anim_scene.start`, wait until `vh.anim_scene.state` says playing, then call this. It walks `ped` into the playing scene under `entry`, its name or hash (usually `"ped"`), with the game's TASK_ENTER_ANIM_SCENE. True when the game gave the ped the task. |
| `vh.anim_scene.bind(id, entry, entity) -> boolean` | Since 0.30.0. Puts `entity` in the scene under `entry`, its name or hash (a ped's entry is usually `"ped"`), before `vh.anim_scene.start`, as the game's own scripts do. True when the scene took it. We have not seen a bound ped play the scene, so use `vh.anim_scene.enter` for a ped. |
| `vh.anim_scene.state(id) -> {loaded, started, playing, state}` | Since 0.30.0. Whether the scene is loaded, started and playing, and `state`, the hash of the state it is in now. nil and `"no such scene"` for an id that isn't the mod's or is gone. |
| `vh.anim_scene.list() -> {id, ...}` | Since 0.30.0. The ids of the mod's scenes. |
| `vh.anim_scene.has(id) -> boolean` | Since 0.30.0. True when `id` is one of the mod's scenes and the game still has it. |
| `vh.anim_scene.set_bool(id, var, value) -> boolean` | Since 0.30.0. Sets one of the scene's variables, by name or hash, to true or false. A scene moves from one state to the next when its variables meet a transition's conditions. True when it was set, false for a scene that isn't the mod's. |
| `vh.anim_scene.set_int(id, var, value) -> boolean` | Since 0.30.0. The same for a whole number (an error for 1.5). |
| `vh.anim_scene.set_float(id, var, value) -> boolean` | Since 0.30.0. The same for a number. |
| `vh.anim_scene.set_hash(id, var, value) -> boolean` | Since 0.30.0. The same for a hash: `value` is a name or a hash. |
| `vh.anim_scene.get_bool(id, var) -> boolean` | Since 0.30.0. Reads one of the scene's variables, by name or hash. A variable never set reads false. nil and `"no such scene"` for a scene that isn't the mod's. |
| `vh.anim_scene.get_int(id, var) -> integer` | Since 0.30.0. The same for a whole number (0 when never set). |
| `vh.anim_scene.get_float(id, var) -> number` | Since 0.30.0. The same for a number (0 when never set). |
| `vh.anim_scene.get_hash(id, var) -> integer` | Since 0.30.0. The same for a hash (0 when never set). |
| `vh.radio.add(id, name[, folder]) -> station` | Since 0.31.0. Adds a radio station that plays the music in one folder of the mod: `vh.radio.add("my_station", "My Station FM", "music")`. Without `folder` it is the mod's own folder. The files are `.wav`, `.mp3`, `.flac`, `.wma`, `.m4a` or `.aac`, and folders inside it are not read. A station plays when `vh.radio.tune` tunes to it. It can't be picked on the car's radio row yet. `id` is one word that no other mod uses, and `name` is what the game calls the station. nil and a reason when the folder is missing or has no music, when the mod has the id already, or when ViceHook refuses it. `ViceHook.log` says why: the id is taken, the game's radio isn't ready yet, there is no room for one more, or ViceHook doesn't know this game build's radio. The radio may not be ready while the game starts, so try again a few seconds later. On a game build it doesn't know, trying again doesn't help. A folder outside the mod's own is an error. The mod's stations go away when it closes, reloads or is turned off. nil and `"needs a newer ViceHook"` before ViceHook 0.24.0, as for the four below. |
| `vh.radio.remove(station) -> boolean` | Since 0.31.0. Takes one of the mod's stations away. `station` is the number `vh.radio.add` gave, or the id. A car that plays it goes back to its own station. True once, false for a station that isn't the mod's or is gone already. |
| `vh.radio.icon(station, key) -> boolean` | Since 0.31.0. Gives one of the mod's stations a picture of the game's UI store as its icon. `key` is the picture's name or number, as for `vh.ui_picture_swap`. Without it the station has Symphony FM's. False for a station that isn't the mod's. |
| `vh.radio.tune(station) -> boolean` | Since 0.31.0. Tunes the player's car to a station: the mod's, another mod's or one of the game's, by number or id. `vh.radio.tune(0)` gives the car its own station back, and so does the mod's close, reload or switch-off. After an edit to `main.lua` the music stops until the new version tunes again. When another mod had tuned the car to this mod's station, it is tuned again for that mod once the new version has added the station, unless the new version calls `vh.radio.tune` itself. From ViceHook 0.27.0 the music plays only while the car's radio is on. False when there is no such station, when the player isn't in a car, or when the car's radio can't be tuned. A tune that fails has already ended the one before it, so the car is back on its own station. |
| `vh.radio.now() -> station` | Since 0.31.0. The number of the station the radio is on, whether the radio is playing or not. nil when there is none. |
| `vh.phone.screen() -> {w, h}` | Since 0.24.0. The screen's size in pixels: `{w = 512, h = 1024}`. |
| `vh.text_width(text, size, font) -> w` | How wide `vh.draw.text` draws that text, as a fraction of the window's width. `font` is the one `vh.draw.text` takes, 0 if left out (since next; before that, and in an older ViceHook, it always measured font 0). 0 until ViceHook has found the game window. Measure again after the window changes size. |
| `vh.text_height(text, size, font) -> h, or nil and a reason` | Since next. How high `vh.draw.text` draws that text, as a fraction of the window's height: from the text's `y` to the end of its last line. A line keeps room above and below its letters, so it is more than `size`. `"\n"` starts a line, but where ViceHook draws in software (Wine) a text is one line and is measured as one. 0 for an empty text, and until ViceHook has found the game window. Measure again after the window changes size. nil and `"needs a newer ViceHook"` on an older one. |
| `vh.font(name, weight, italic) -> font or nil` | Since 0.16.0. A font for `vh.draw.text`: a `.ttf`, `.otf` or `.ttc` file from the mod's folder, or a font installed in Windows by its name (`"Arial Black"`). `weight` 1 to 999 (400 regular, 700 bold; 0 or left out: the font's own). The same name gives the same number again. nil when there is no such font. |
| `vh.pixels(data, w, h, texture) -> texture or nil` | Since 0.16.0. A picture from pixels for `vh.draw.image`: `w` x `h` of them in a string or a `vh.buffer` of `w * h * 4` bytes, each a premultiplied `0xAARRGGBB` stored little-endian (`string.pack("<I4", c)`). Give it the texture it gave you to change that picture's pixels. A mod makes at most 64; reuse them. |
| `vh.screen() -> w, h` | Since 0.16.0. The game window's size in pixels. nil when ViceHook can't find it. |

- A wrong argument is an error: a colour that isn't an integer, a shape with fewer than 3 or more than 64 points, an
  `align` or `font` out of range.
- Lines, shapes and fonts 1 to 5 need ViceHook 0.11.0 or newer. Under an older `ViceHook.dll` they draw nothing.
- [examples/hud](../examples/hud) draws a small HUD with a picture.

## Input

Since 0.12.0. Key names are the ones `vh.hotkey` takes (as in ViceMenu.ini): `W`, `F7`, `NUMPAD5`, `SPACE`, `0x10`
for Shift, and so on. Since next also `SHIFT`, `CTRL`, `ALT`, `LBUTTON`, `RBUTTON` and `MBUTTON` (the mouse buttons).
An unknown name is an error.

| Function | What it does |
|---|---|
| `vh.key_down(key) -> bool` | The key is held now. It sees every key, also while the menu is open. Since next it is false once ViceHook's console opens, and a key still held when the console closes stays false until it is pressed again. Before, a key let go in the console stayed true until its next press. |
| `vh.key_pressed(key) -> bool` | The key went down since the frame before. True in one frame for each press. |
| `vh.on_key(fn)` | `fn(key, down)` for every key that goes down (`down` true) or up, by its name, at the start of the next frame. Keys the menu is using (while it is open, or while the player types) are not passed on. Shift still comes as `0x10`, and Ctrl, Alt and the mouse buttons by their numbers too. Pad buttons come too, as `0xC3` and so on (winuser.h's `VK_GAMEPAD_*`). |
| `vh.pad() -> table or nil` | The pad: `a`, `b`, `x`, `y`, `lb`, `rb`, `up`, `down`, `left`, `right`, `start`, `back`, `ls`, `rs` as booleans, the sticks `lx`, `ly`, `rx`, `ry` from -1 to 1 (up and right positive), the triggers `lt`, `rt` from 0 to 1, and `buttons`, the raw bits. Since 0.16.0 also `kind`: `"xbox"`, `"playstation"` or `"other"`, the pad used last, for button prompts. Xbox pads, and PlayStation pads under larp. nil without a pad. |
| `vh.mouse() -> table or nil` | The cursor: `x`, `y` in 0 to 1 of the game window (outside it they go past), `inside`, and `left`, `right`, `middle` held. nil while the game window is not in front. |
| `vh.block_input(what)` | Keeps input from the game for this frame: `"keyboard"` (every key), `"pad"` (the d-pad, A and B), `"mouse"` (clicks and the wheel over the game's window; since 0.12.0) or one key by name. Call it every frame you need it. |
| `vh.block_pad(name, ...) -> true, or nil and why` | Since next. Keeps single parts of the pad from the game for this frame, and the rest still reaches it: `vh.block_pad("rs", "lb")`. The names are the button and trigger names in `vh.pad()`, plus `"lstick"` and `"rstick"` for the sticks. Call it every frame you need it. An unknown name is an error, and so is `"start"`, so the pause menu always opens. nil and `"needs a newer ViceHook"` on a ViceHook without it. |

- The game still gets a key a mod reads, unless the mod blocks it.
- `vh.pad()` still sees what `vh.block_pad` keeps from the game. When a mod stops calling it, a stick reaches the game
  again at once. A button or trigger that is still down reaches it with its next press.
- All Lua mods run in one script. While a call in any of them waits for the game (`vh.spawn_vehicle` takes a few frames),
  no mod's `vh.on_frame` runs, so the game gets what the mods were keeping from it until the call is done.
- `pad HOLDS` in the console lists which mod keeps what, and `pad FREE` gives the game the whole pad. After that, and with
  `pad_holds=0` under `[input]` in ViceHook.ini, `vh.block_pad` still gives true but keeps nothing. Pads that the game
  reads itself, not through xinput1_4.dll or SDL, aren't held.
- `vh.mouse()` still sees clicks kept from the game with `"mouse"`. A `vh.ui` window keeps clicks over it from the
  game by itself.

## Widgets

Since 0.12.0. `vh.ui` draws a window of widgets with `vh.draw` and reads the mouse, the keys and the pad for it. Call
`vh.ui.window` from `vh.on_frame`, every frame the window is shown, and the widgets inside its function. Each widget
takes its value and returns the new one, so a mod keeps the values itself.

```lua
local s = {hud = true, speed = 1.0, name = "Player", weather = 1}
vh.on_frame(function()
  vh.ui.window("Settings", 0.05, 0.15, 0.30, function()
    s.hud = vh.ui.checkbox("Show the HUD", s.hud)
    s.speed = vh.ui.slider("Speed", s.speed, 0.5, 2.0, 0.1)
    s.name = vh.ui.text_input("Name", s.name)
    s.weather = vh.ui.list("Weather", {"Sunny", "Rain"}, s.weather)
    if vh.ui.button("Reset") then s.speed = 1.0 end
  end)
end)
```

| Function | What it does |
|---|---|
| `vh.ui.window(title, x, y, width, fn) -> open` | A window with its top left at `x`, `y` (0 to 1 of the screen); `fn` draws its widgets. Dragging the title bar moves it. Returns false in the frame the player backs out (Escape, Backspace or B). |
| `vh.ui.focus(title)` | Which window the keys and the pad steer; nil gives them back to the game. A click on a window gives it them too. The first window shown takes them when no window has them. |
| `vh.ui.label(text, color)` | A line of text. It can't be highlighted. |
| `vh.ui.button(text) -> used` | True in the frame it is used. |
| `vh.ui.checkbox(text, on) -> on` | On and off. |
| `vh.ui.slider(text, value, min, max, step) -> value` | A number from `min` to `max` in steps of `step` (a twentieth of the range when left out). Left and right move it a step; the mouse drags its bar. |
| `vh.ui.text_input(text, value) -> value` | Opens ViceMenu's name page (`vh.ask_text`) to type a new value. The new value comes back a frame after the player saves it. Since 0.31.0, no mod's window reads the keys, the pad or the mouse while the page is open. |
| `vh.ui.list(text, options, index) -> index` | `options` as rows under `text`; returns the index of the one picked. |
| `vh.ui.separator()` | Since 0.16.0. A line across the window, in a row of its own. |
| `vh.ui.same_line()` | Since 0.16.0. The next widget goes in the right half of the row before it, and the one before keeps the left half. A row holds two widgets, so a third one starts a new row. Best after a short label or a button. |
| `vh.ui.push_color(name, color)`, `vh.ui.pop_color(count)` | Since 0.16.0. Changes one of the colours (`bg`, `bar`, `hot`, `accent`, `text`, `dim`, `box`) for what is drawn after it, until `pop_color` puts back the last `count` (1 by default). |

- Keys: Up and Down move the highlight, Enter uses it, Left and Right move a slider, Escape or Backspace backs out.
  The pad: the d-pad, A and B. The mouse: a widget under it is highlighted and a click uses it.
- Since 0.31.0, a key or pad press that gives a window of a mod the keys isn't a press in that window too. A click on a
  widget still uses it. Where two windows of a mod overlap, only the one drawn last takes the mouse. Windows of two mods
  don't know of each other: one press can work in both.
- While a window has the keys, the arrow keys, Enter, Escape, Backspace and the pad's d-pad, A and B don't reach the
  game. Call `vh.ui.focus(nil)` when you hide it, so they do again.
- [examples/settings-window](../examples/settings-window) is a whole settings window, with offline tests for all three
  ways to use it. The Lua template's stand-in game draws the widgets into `fake.draws`.

## Settings

Since 0.12.0. `vh.settings(list, on_change)` makes the mod's settings page from one table, keeps the values with
`vh.store` (its `settings` key) and returns them by key. ViceMenu lists the page on the Lua mods page as
`<mod>: settings`.

```lua
local cfg = vh.settings({
  {key = "hud", label = "Show the HUD", default = true},
  {key = "speed", label = "Speed", default = 1.0, min = 0.5, max = 2.0, step = 0.5},
  {key = "colour", label = "Colour", default = "Blue", options = {"Red", "Blue", "Green"}},
  {key = "name", label = "Name", default = "Player"},
}, function(key, value) vh.log(key .. " is now " .. tostring(value)) end)
if cfg.hud then ... end
```

| Default | Item on the page |
|---|---|
| a boolean | ON/OFF |
| a number, with `min`, `max` and `step` (over 0; a tenth of the range when left out). Over 10000 steps, the page shows every second one, every third one and so on | a choice of every step |
| any value, with `options` | a choice of the options |
| a string | an item that opens the name page to type it |

- A saved value that no longer fits (the wrong type, out of range, not an option) gives way to the default.
- `on_change(key, value)` is called after each change, and the table returned has the new value by then.
- A bad entry is an error, and no page is made.

## Timers and waiting

Since 0.12.0. Times are in milliseconds of real time (`vh.ticks()`), checked once a frame, so a timer runs in the
first frame after it is due.

| Function | What it does |
|---|---|
| `vh.after(ms, fn) -> id` | Runs `fn()` once, `ms` from now. 0 runs it in the next frame. One made while the mod loads runs after the first `vh.on_frame`. |
| `vh.every(ms, fn) -> id` | Runs `fn()` every `ms` (more than 0) until it is cancelled. A frame that comes late runs it once, not once for each time it missed. |
| `vh.cancel(id) -> bool` | Stops a timer. false when there is no such timer, or it already ran. |
| `vh.cancel_all() -> n` | Since 0.16.0. Stops every timer of the mod; gives how many. |
| `vh.wait(ms)` | Pauses the function a timer runs, and goes on `ms` later (0 or left out: in the next frame). The rest of the mod and the game run meanwhile. Only inside a function `vh.after` or `vh.every` runs; anywhere else it is an error. A mod's code holds up the whole frame until it returns or waits, so do long work (a loop over thousands of items) in a `vh.after` function with a `vh.wait(0)` every few hundred items. The game ends itself 30 s after its last frame, and ViceHook can't hold that off. ViceHook.log names ViceLua.asi (or ViceMenu.asi) when its script hasn't waited at 2 s, 15 s and 25 s, with the time left. |
| `vh.game_time() -> ms` | The game's own clock (`GET_GAME_TIMER`), which stops while the game is paused. |
| `vh.game_state() -> state or nil, why` | Since next. Whether the player is free. `state.free` is true when none of the states is on, and `state.reason` is the first one that is, by name. Each state is also a field, true or false: `loading`, `faded_out`, `fading`, `map`, `pause_menu`, `paused`, `switching`, `cutscene`, `dead`, `shop_menu`, `phone`, `menu` and `not_ready`. A state that can't be told has no field, such as `phone` until the phone has been opened once after the first `vh.phone.is_open()`. No test run has seen `map`, `pause_menu`, `paused`, `switching`, `cutscene` and `shop_menu` on yet: they come from reading the game's code. `menu` is a mod's menu that holds the input, such as ViceMenu. No Lua runs with the pause menu up. It can't tell that a mission took the controls away, or that the player stands in a shop with no menu open. nil and why in an older ViceHook. |

A step-by-step job with `vh.wait`:

```lua
vh.page("Show"):action("Count down", function()
  vh.after(0, function()
    for i = 3, 1, -1 do
      vh.notify(tostring(i))
      vh.wait(1000)
    end
    vh.notify("Go!")
  end)
end)
```

- A mod has at most 1,000 timers.
- An error in a timer's function turns the mod off, as an error anywhere else does. So does an endless loop: each
  stretch between two waits counts as one call.
- Reload Lua mods drops every timer and every waiting function.

## Events

Since 0.12.0. Mods, plugins and ViceHook share one event bus. An event has a name and a value.

| Function | What it does |
|---|---|
| `vh.on(name, fn) -> id` | Calls `fn(name, value)` for each event of that name, or for every event with `"*"`. Events come at the start of the next frame. |
| `vh.off(id) -> bool` | Stops one `vh.on`. false when there is no such id. |
| `vh.emit(name, value) -> bool` | Sends an event to every mod and plugin. `value` goes as JSON (see `vh.json`), at most 32 KiB. A name is 1 to 128 letters, digits and `_ : . -`. |

The game's events, from ViceHook:

| Event | When | Value |
|---|---|---|
| `player_spawned` | a new player ped, or the player alive again | `{}` |
| `player_died` | the player dies | `{}` |
| `entered_vehicle`, `left_vehicle` | the player gets in or out of a vehicle | `{}` |
| `wanted_changed` | the wanted level changes | `{level = 2, was = 0}` |
| `mission_started`, `mission_ended` | a story mission starts or ends (the story flow is held while one runs). Game build 1.0.2.1 only | `{}` |
| `save_started`, `save_done` | the free-roam autosave is written. A save from the pause menu is not seen | `{}` |
| `menu_opened`, `menu_closed` | ViceMenu opens or closes | `{}` |
| `mod_loaded` | a Lua mod loaded | `{mod = "<folder>"}` |
| `mods_reloading` | Reload Lua mods starts. The mods that get it are plugins and the mods loaded after it | `{}` |
| `phone_select` | the player chooses an item of the phone. Since 0.26.0. It comes once a call has started the looking: the first `vh.phone.selected_app()`, or `phoneHomeApps` or `phoneFocusedApp` in a plugin | `{focused = id, item = n, home = true}` |
| `wheel_item_chosen` | the player takes an item of `vh.wheel_item_add`'s (any mod's or plugin's) in hand, from the weapon wheel or otherwise. Not when ViceHook's own give puts it there. Since 0.29.2 | `{key = n}` |
| `ped_dressed` | the game dressed some peds itself in the last frame, as it made them, streamed them in or changed them. Since 0.23.0. It comes once a plugin has called `pedsDressed`, each frame that has some | `{count = n}` |

- Events whose names start with `vicehook.` are ViceHook's own. The console's `lua` and `menu` lines use them. Don't send them.
- `ped_spawned` and `vehicle_spawned` are not there yet. They need a reliable way to see the game make a ped or a
  vehicle.
- A value that isn't JSON (a plugin may send any text) comes as the text.
- An error in a handler turns the mod off, as anywhere else.

```lua
vh.on("wanted_changed", function(_, v)
  if v.level > v.was then vh.notify("Wanted level " .. v.level) end
end)
vh.emit("mymod:ready", {version = 2})
```

## JSON

Since 0.12.0.

| Function | What it does |
|---|---|
| `vh.json.encode(value) -> text` | A Lua value as JSON. A table with keys 1 to n is a list, one with only string keys an object, and an empty table `[]`. Integers stay integers and other numbers keep a decimal point. It is an error for a function, a table with other keys or holes, nan or inf, or tables nested deeper than 64. |
| `vh.json.decode(text) -> value` or `nil, why` | JSON as a Lua value. `null` becomes nil, so a list with a null in it has a hole. Bad JSON gives nil and the reason, never an error. |

## Storage

Since 0.12.0. `vh.store` keeps values for a mod between game sessions, in `store.json` in its folder.

| Function | What it does |
|---|---|
| `vh.store.get(key, default) -> value` | The value kept under `key`, or `default` (nil if left out) when there is none. A table is a copy, so call `vh.store.set` after you change it. If another part of the mod sets the same key, get it again first. |
| `vh.store.set(key, value)` | Keeps `value` (anything `vh.json.encode` takes) under `key` and writes the file. A copy is kept, so changing the table later doesn't change what is kept. |
| `vh.store.delete(key)` | Removes the key and writes the file. |
| `vh.store.keys() -> {keys}` | Since 0.16.0. Every key, sorted. |
| `vh.store.clear()` | Since 0.16.0. Removes every key and writes the file. |

- A key is a string of 1 to 256 bytes. The whole store is at most 4 MB as JSON.
- Each `set` and `delete` writes the file, through a temp file, so a crash leaves the old one. Don't call them every
  frame.
- A `store.json` that isn't a JSON object is renamed to `store.json.bad`, ViceHook.log says why, and the store starts
  empty. The mod still loads.
- Since 0.31.0. A `store.json` that is there but can't be read (another program has it open, or Windows denies access) is left as
  it is. Every `vh.store` call is then an error that says why, and the next call tries to read it again. When that error
  stops `main.lua` as the mod loads, the mod is turned off, and ViceHook loads it again if the file can be read within 5
  seconds. After that the mod needs Reload Lua mods. An edit that fails this way is not tried again: the version that was
  running stays, so save the file once more.
- Installing a newer version of the mod keeps `store.json`, and since next also a `config.ini` at the top of the mod's folder. A file the
  zip doesn't have stays too. Every other file in the zip replaces the one that is there. So a key you add in a newer version is
  not in the `config.ini` a player already has: give it a default in your code for when it is missing.

## Settings file

Since next. `vh.config` reads and changes `config.ini` in the mod's folder, a text file the player can edit. Use it for
what a player sets, and `vh.store` for what the mod itself keeps.

| Function | What it does |
|---|---|
| `vh.config.get(section, key, default) -> value` | The key's value. The default's type says how it is read: a number, a boolean (`1`/`0`, `true`/`false`, `on`/`off`) or text. A missing file or key, or text that doesn't fit, gives `default`. Without a default it gives the text, or nil. |
| `vh.config.set(section, key, value) -> true or nil, why` | Changes that key only: comments, order and the other lines stay. `value` is a string, a number or a boolean (written as `1` or `0`); `nil` takes the key out. |

```ini
; config.ini
[car]
speed = 60   ; km/h
siren = on
```

```lua
local speed = vh.config.get("car", "speed", 50)
local siren = vh.config.get("car", "siren", false)

vh.on_key("F7", function()
  speed = speed + 10
  local ok, why = vh.config.set("car", "speed", speed)
  if not ok then vh.log("not saved: " .. why) end
  vh.log_file("speed is now", speed)
end)
```

- The file is UTF-8 text, up to 4 MB. A section `""` is the part before the first `[section]`. Section and key names
  ignore case, and the last of a doubled key counts. A `;` after a space starts a comment. A `#` does so only at the
  start of a line.
- `set` counts at once and is saved within about half a second, without holding up the game. A key set just before the
  game closes can be lost.
- An edit the player makes while the game runs is read about a second later. A key the mod sets at that moment is put on
  the edited text. A very small gap is left: an edit saved in the instant ViceHook replaces the file is lost.
- `vh.write_file("config.ini", ...)` counts as such an edit too.
- `set` gives nil and the reason for a name or a value an .ini can't hold, such as a line break.
- With an older ViceHook.dll `get` gives the default, and `set` and `vh.log_file` give nil and "needs a newer ViceHook".

## Game features

Since 0.12.0. Each one is ViceHook's plugin function of the same idea (docs/PLUGINS.md says more about each).

| Function | What it does |
|---|---|
| `vh.marker_add(pos, style) -> id or nil` | A marker of the mod's own on the map and minimap. `style` is `"waypoint"` (the default), `"friendly"`, `"objective"`, `"safehouse"` or a style hash. `nil` for a place that is nan or infinite. |
| `vh.marker_add_for(entity, style) -> id or nil` | One that follows an entity. |
| `vh.marker_move(id, pos)`, `vh.marker_remove(id)`, `vh.marker_name(id, label)` | Move, remove, or name one with a text label (its key, or its hash). A move to a place that is nan or infinite is `false` and changes nothing. A mod's markers go when it reloads or is turned off. |
| `vh.marker_sprite(id, sprite)`, `vh.marker_colour(id, colour)`, `vh.marker_scale(id, scale)` | A marker's icon (a sprite hash, or its name such as `"BLIP_BANK"`), its colour (`"red"`, `"green"`, `"light_blue"`, `"yellow"`, `"gold"`, `"orange"`, `"purple"`, `"pink"`, `"white"`, `"grey"`, a blip modifier hash, or `nil` for the style's own) and its size: a multiple of the icon's own, above 0, up to 10 (`vh.marker_scale(id, 1.5)`). The size works since next and stays when the icon changes; before that the call gave `true` and changed nothing. Each gives `false` for an id it doesn't know, and `vh.marker_scale` also on a game version ViceHook doesn't know. |
| `vh.marker_info(id) -> {style, sprite, category, scale} or nil` | What the game holds for a marker now. `category` is the pause map filter row it shows under. `nil` when it can't read it. |
| `vh.phone_app_add(id, icon)`, `vh.phone_app_remove(id)`, `vh.phone_app_shown(id)` | A tile on the phone's home screen (up to 14, since 0.29.2, six before that), as `phoneAppAdd`. A 15th returns `false`, and so does every one with `[phone] tiles=0` in ViceHook.ini (since next). A mod's tiles go when it reloads or is turned off. Since 0.31.0, `vh.phone_app_remove` takes out only the mod's own tile and returns `false` for any other. |
| `vh.flow_state() -> table or nil` | The story flow: `running`, `ticking` (false while a mission holds it), `busy`, `active` (how many nodes). nil when it can't be read. Game build 1.0.2.1. |
| `vh.flow_active() -> {ids} or nil` | The active nodes' ids. |
| `vh.flow(line) -> ok, text` | The console's `flow` command: `""` for the status, `"pass 0x1234ABCD"`, `"arm 0x1234ABCD"`, `"active 300"`. Build 1.0.2.1 only. |
| `vh.missions() -> {missions}` | Since 0.16.0. The story's missions in story order: `node` (its flow node, for `vh.flow`), `title` (empty where it isn't known), `id`, `kind`, `chapter`, `order`, and `self_start` (it starts by itself once its node comes on). |
| `vh.hold_saves(ms) -> bits or nil` | Holds the game's own saves `ms` longer (call it every frame while they must wait). The bits say which saves wait. nil when ViceHook can't hold them. |
| `vh.autosave_running() -> bool or nil` | The free-roam autosave is being written. nil when ViceHook can't tell. |
| `vh.ped_worn(ped) -> {{item, category}, ...} or nil, why` | Since 0.28.1. What a ped wears, piece by piece: each piece is `{item = hash, category = hash}`, the item being what `vh.item_count` and `vh.give_weapon` take and the category the slot it is worn in. nil and the reason when ViceHook can't tell for this ped or game build, or is too old. |
| `vh.ped_worn_keys(ped) -> {{item, category, key}, ...} or nil, why` | Since 0.29.2. The pieces of `vh.ped_worn`, in the same order, each with `key`: the 12 bytes the game's own key builder makes for the piece on this ped's body, as a string (unpack it with `string.unpack`). The high nibble of byte 8 (counting from 0) is the gender. `key` is absent for a piece the builder has no version of for that body. |
| `vh.ped_worn_equip(ped, key) -> bool or nil, why` | Since 0.29.2. Puts a piece on a ped by its key, the 12-byte string of `vh.ped_worn_keys`: it asks the game to load the piece, waits up to 6 s, then equips it. true when the ped wears the piece afterwards (also when it already did), false for a piece the game doesn't load or put on or a key that isn't one (a string of another length is an error). Call it from a script fiber (it waits). |
| `vh.ped_worn_remove(ped, item) -> bool or nil, why` | Since 0.28.1. Takes one piece off a ped by its item (a hash or a name), through the game's own removal. true when it is gone within a second, false when the ped doesn't wear it or the game kept it. |
| `vh.ped_worn_remove_categories(ped, categories) -> bool or nil, why` | Since 0.28.1. Takes every piece of 1 to 64 categories (a list of hashes or names) off a ped. true when they are gone, false when the ped wears none of them or the game kept them. |
| `vh.ped_body(ped) -> {{id, value}, ...} or nil, why` | Since 0.28.1. A ped's body controls, the named values the game shapes a body with: each is `{id = hash, value = number}`, the id being the joaat of the control's name. nil and the reason when ViceHook can't tell for this ped or game build, or is too old. |
| `vh.ped_body_set(ped, id, value) -> bool or nil, why` | Since 0.28.1. Sets one body control by its id (a hash or a name) through the game's own setter. true when it reads back as set, false when the ped has no such control or the game kept another value. The value is a number from -10 to 10. The game puts back a control its animation drives. |
| `vh.wheel_item_add(item) -> bool or nil, why` | Since 0.29.2. Puts an item of the mod's own in the player's weapon wheel, by name or hash: a weapon copy the mod's catalogue adds (research/weapon-wheel.md). From then on ViceHook gives it again whenever the game takes it away, as it does at the session start. `true` when the wheel has it. |
| `vh.wheel_item_remove(item) -> bool or nil, why` | Since 0.29.2. Takes it out again, and so does the mod's stop or reload. An item the player had before `vh.wheel_item_add` stays. `false` when it wasn't added. Since 0.31.0 also `false` for an item another mod added after this one: it stays. |
| `vh.wheel_item_has(item) -> bool or nil, why` | Since 0.29.2. Whether the player's weapon wheel has the item now. |
| `vh.weapons() -> list, or nil and a reason` | Since next. The game's weapons, each `{kind, key, hash, id, label, name}`. `kind` is always `"weapon"`. `hash` is the number `vh.give_weapon` takes. `key` is the same as 8 hex digits, for `vh.thumb`. `name` is what the game calls it, in the language it shows now, and `""` for one without a name. `id` is the name in the game's files, `""` when it isn't known. vicerpf reads the list from the player's own game files. That takes a few seconds the first time, and until then this gives nil and `"pending"`: ask again later. The list is read again on each call, so call it once and keep it. nil and the reason when it failed, or `"needs a newer ViceHook"`. Needs vicerpf 0.7.0 or newer. Ammo types are not in it. |
| `vh.find_weapon(name) -> weapon, or nil and a reason` | Since next. One weapon of that list, which is read again on each call. By its `name`, else its `id`, else its hash or the name `vh.give_weapon` takes (`"WEAPONSPEC_PISTOL_SERVICE_DEFAULT"`). Upper and lower case are the same. nil and `"no such weapon"` when the game has none, or `vh.weapons`' own reason. |
| `vh.give_weapon(ped, weapon)` | Gives a weapon by name (`"WEAPONSPEC_PISTOL_SERVICE_DEFAULT"`) or hash. GTA V's names, such as `"weapon_pistol"`, don't exist here. true when the ped has the weapon after the give, false when the game refused it or made no item of that key (through 0.27.1 that case was true). Since next, ViceHook.log says it once for each name that gave nothing and isn't in ViceHook's own weapon list, up to 32 names for each mod. `vh.weapons()` gives the `hash` of each of the game's weapons. |
| `vh.mem_read(address, size) -> bytes or nil` | Up to 4,096 bytes of the game's memory as a string (unpack it with `string.unpack`). nil, never a crash, for an address that can't be read. |
| `vh.text_label(label, text) -> bool` | Since 0.16.0. The text the game shows for a label, given by its hash or name (`vh.joaat`'d), up to 511 bytes. The game's own labels too, and it changes while it shows. `false` when it wasn't set: all mods and plugins together have room for 896 labels (since next; about 256 before), and `[text] labels=0` in ViceHook.ini turns them off (since next). Given back when the mod closes or reloads. |
| `vh.timecycle_var(var) -> number or nil` | Since 0.19.0. One of the game's time-cycle values this frame, by name (`"postfx_exposure"`, as in the game's timecycle files) or its hash. nil for a name the game doesn't have. While the mod holds it, this reads the held value. |
| `vh.timecycle_var_set(var, value) -> bool`, `vh.timecycle_var_clear(var) -> bool` | Since 0.19.0. Holds a time-cycle value every frame, over the weather and the game's modifiers, until you clear it. `false` for a name the game doesn't have, or a value that is nan or infinite. `vh.timecycle_var_clear` gives back only the mod's own: `false` for one it doesn't hold. With no name it gives back all of them. Given back when the mod closes or reloads. The game eases exposure in over 1 to 2 s. |
| `vh.game_field(entity, name) -> value or nil, why` | Since 0.20.0. A field of the game's by name (`"vehicle.top_speed_modifier"`), read out of this build's code, so it keeps working when offsets move. nil and the reason when this build's code differs, the name isn't a field, or the entity isn't the kind the field belongs to. A field of the world (`weather.snow_level`) belongs to no entity: pass nil. The list is in docs/PLUGINS.md, "Game functions and fields by name". |
| `vh.game_field_set(entity, name, value) -> bool` | Since 0.20.0. Writes the field. It's the raw value, so the game's own checks for it don't run. `false` for nan or infinity. |
| `vh.game_field_info(name) -> confirmed, text` | Since 0.20.0. true and what the field is, or false and why it's unavailable on this build. |
| `vh.input_claim(keys, label) -> id or nil, conflicts` | Since 0.20.0. Says the mod uses `keys`, 1 to 3 virtual-key codes held together (`{0x12, 0x50}` is Alt+P, `{0x76}` is F7). `conflicts` names whatever else has the same keys: another mod, a plugin, ViceMenu, ViceHook or the runner ("" when nothing does). It takes no key from anyone. The mod's claims go when it reloads or closes. |
| `vh.input_release(id) -> bool` | Since 0.20.0. Takes back one of the mod's own claims. |
| `vh.input_claims() -> text` | Since 0.20.0. Every claim, then ViceHook's and this runner's keys, then the other runners', one a line, with a `--` line between them. ViceMenu's Keys in use page shows the same. |
| `vh.input_owner(name [, block]) -> owner` or nil, why, `vh.input_owner_close(owner) -> bool`, `vh.input_is_top(owner) -> bool` | Since 0.21.0. One stack of who has input, so two menus or windows open at once don't both take a key. Push an owner when your window opens and close it when it closes: only the owner on top gets input. While a mod's owners are all under another, its `vh.on_key` gets no presses (releases still come), and `vh.key_down`, `vh.key_pressed`, `vh.pad` and `vh.mouse` read nothing pressed. A mod with no owner is left alone. `block` is what the game loses while it is on top: `"keyboard"`, `"pad"` and `"mouse"` with commas between. `vh.input_owner_close` takes out only the mod's own; the mod's owners go when it closes or reloads. |
| `vh.entity_owner(entity [, owner]) -> bool` or `-> owner or nil`, `vh.entities_owned([owner]) -> entities` | Since 0.21.0. Tags an entity as yours (a name up to 64 bytes), so cleanup tools and other menus can leave it alone or ask first. With an owner it tags the entity (`""` takes the tag off) and says whether it could: false for an entity that's gone. Without one it reads the tag, nil for none. A tag stays while the entity exists, also after your mod closes. `vh.entities_owned` lists the entities an owner tagged, or every tagged one. Tagging doesn't stop anyone deleting the entity. |
| `vh.item_count(ped, item) -> count or nil` | Since 0.19.0. How many of an inventory item a ped has, by the item's name or its hash (not its text label's). A clothing piece the player owns counts 1 or more. nil when it can't be read. |
| `vh.wardrobe(ped) -> {key, ...} or nil, why` | Since 0.30.0. The keys of the items in the player's wardrobe, as `vh.item_count` takes them, in the game's order, items a mod granted included. `#list` is how many and `list[n]` the n-th, so read it once and index into it. `ped` must be the player's. nil and a reason for another ped, a wardrobe the game hasn't filled yet, or a ViceHook without it. |
| `vh.item_award(award) -> id or nil` | Since 0.19.0. Grants one of the game's awards, by name or hash, the way the game's scripts do: its items come into the player's inventory and its unlocks open. The game's clothing comes this way. It gives the transaction id, or nil when the game refuses it (given already, or closed). It stays with the save, and a reload or uninstall doesn't take it back. |
| `vh.shop_items(shop) -> {{item, category}, ...} or nil` | Since 0.19.0. A shop's item list, as the game answers whether the shop offers an item. `shop` is a shop's name in the game's shop catalogue (`catalog_shop_sp`) or its hash: the gun counter is `0x15812A9B`. nil for no such shop, or while the game's item catalogue is still loading. |
| `vh.shop_item_add(shop, item, category) -> bool`, `vh.shop_item_remove(shop, item, category) -> bool` | Since 0.19.0. Puts an item in a shop's list under one of its categories, or takes it out (no category: under any). Names or hashes. `false` when the shop or the item isn't there, or while the game's item catalogue is still loading. Example: `vh.shop_item_add(0x15812A9B, 0xF591E1D5, 0x11A918CA)` puts a gun of another shop on the gun counter. A mod's own changes are undone when it reloads or closes; a pair another mod changed since is left alone. When the game loads its catalogue again, the changes made before are gone and the mod has to make them again. A session has room for 4096 different lists (all mods and shops together). After that an add that needs a new one is `false` and ViceHook.log says why. Taking out still works, but an item of the game's that a mod took out can then stay out until every plugin reloads. |
| `vh.shop_clear() -> bool` | Since 0.19.0. Undoes this mod's shop changes now. `false` when it had none. |
| `vh.stream_files(type, from, count) -> files, total` or nil | Since 0.19.0. The loose streamed files vicerpf's mod loader registered (its `vicerpf_mods.dll` 0.2.2 or newer), each `{name, hash, type, key, index, replaced, added}`: `replaced` when it took a game file's place, `added` when it's new. `type` is `"clip_dictionary"` (custom animations), a number, or nil for every type. A page at a time: `from` (1 up, 1 by default) and `count` (up to 256, the default); `total` says how many there are. An empty list before the game has registered them; nil without that loader. |
| `vh.game_atlas([font, size]) -> atlas` or nil, why | Since 0.20.0. The game's font glyphs and button icons as one picture, drawn from the player's own game files (ViceHook needs vicerpf.exe and the game folder for it, as for mod packages): `{texture, width, height, em, fonts = {{name, ascent, descent}, ...}, icons = {names}}`. The glyphs are white, `em` pixels to the em. The first call starts making it: nil and `"making"` until it's ready a few seconds later, or nil and the reason it failed. Each call builds the table again: call it until it's ready, then keep the table. With a `size` (a whole number of 8 to 512 pixels to the em) it makes one at that size instead, for text that has to stay sharp large: `vh.game_atlas(nil, 64)` of every font and the icons, or `vh.game_atlas("pricedown", 180)` of one font alone (no icons). Each one is made once and kept. Its table also has `font` (`""` for every font) and `size`, and its `ascent` and `descent` are scaled to it. |
| `vh.game_atlas_sdf([font]) -> atlas` or nil, why | Since 0.20.0. The game's fonts as a distance field picture, which stays sharp at any size and in any colour when drawn with `vh.draw.image_part_sdf`: every font at 32 px to the em (no font, or `""`), or one font alone at 48 (`vh.game_atlas_sdf("pricedown")`). The table is `{texture, width, height, em, font, sdf = true, spread, fonts, icons = {}}`, with no icons; `spread` is the field's reach in pixels and `ascent` and `descent` are scaled to `em`. Made once on the first call, like `vh.game_atlas`: nil and `"making"` until it is ready, or nil and the reason it failed. Each call builds the table again: call it until it's ready, then keep the table. |
| `vh.draw.image_part_sdf(texture, sx, sy, sw, sh, x, y, w, h, rgba, spread)` | Since 0.20.0. Draws part of a distance field picture from `vh.game_atlas_sdf` at `x, y, w, h` (0 to 1 of the window), in the colour `rgba` (`0xRRGGBBAA`). Use the table's own `spread`, and a glyph's place from `vh.game_atlas_glyph(font, char, atlas)`, which includes the reach on every side. The part is kept inside the picture as in `vh.draw.image_part`; `w` and `h` must be above 0 (unlike `vh.draw.image`, 0 does not keep the part's shape): nothing is drawn for a part of no size, a `w` or `h` of 0 or less, or a NaN. A spread over 64 counts as 64. |
| `vh.game_atlas_glyph(font, char [, atlas]) -> place or nil`, `vh.game_atlas_icon(name [, atlas]) -> place or nil` | Since 0.20.0. Where a glyph (by its font's name, such as `"pricedown"`, and a character or its code) or a button icon (`"Main_Button_23"`) sits in the atlas: `{x, y, w, h, origin_x, origin_y, advance}` in the picture's pixels. `origin_x, origin_y` is the pen point on the baseline inside the place, and `advance` how far the pen moves on, both at the atlas's size: scale them by the size you draw at over `em`. nil when the font lacks the character. Pass the table you got from `vh.game_atlas(font, size)` as `atlas` and the place is in that atlas's picture; with none it is in the default one. A table from `vh.game_atlas_sdf` reads in its picture, and has no icons. A table that isn't from one of these is an error. |
| `vh.bone_rotation(ped, bone, x, y, z) -> bool`, `vh.bone_rotation_clear(ped, bone) -> bool` | Since 0.20.0. Turns one of a ped's bones on top of its animation, `x` then `y` then `z` degrees about its own axes, every frame, until you clear it. `bone` is the game's bone tag (0 to 0xFFFF) or its name, like `"SKEL_L_FOREARM"` (tag 0xD1AB). `false` for a bone the ped hasn't; nil and `"needs a newer ViceHook"` on an older one. `vh.bone_rotation_clear` gives back only the mod's own: `false` for one it didn't turn. With no bone it gives back all of its own on that ped. Given back when the mod closes or reloads, unless the ped is gone. |
| `vh.bone_transform(ped, bone, tx, ty, tz, sx, sy, sz) -> bool`, `vh.bone_transform_clear(ped, bone) -> bool` | Since 0.28.1. Moves and scales one of a ped's bones on top of its animation, every frame, until you clear it: `tx, ty, tz` metres are added to its place in its parent's frame and its scale is multiplied by `sx, sy, sz`, and the bones under it follow. An offset is at most 1 m each way and a scale 0.1 to 4. `bone` is a tag or a name, as for `vh.bone_rotation`. `false` for a bone the ped hasn't or a value out of range; nil and `"needs a newer ViceHook"` on an older one. **To lift a whole ped**, set the same offset on `SKEL_PELVIS` (tag 0xDB88, the legs) and `SKEL_SPINE_ROOT` (tag 0x2D31, the upper body), each moves only its own half, and `SKEL_ROOT` (0xF936) is refused; +0.4 m on both raised a foot and the head by about 0.4 m and the ped's own coordinates did not move. A bone's turn and its transform are separate: `vh.bone_transform_clear` gives back only the mod's own transform (the turn stays), `false` for one it never set. Both are given back when the mod closes or reloads. |
| `vh.bones(ped, list) -> done, refused`, or nil, why | Since next. Changes many bones of one ped in one call, all in the same frame. Each entry of `list` is a table with `bone` (a tag or a name) and what the bone gets: `rot = {x, y, z}` turns it as `vh.bone_rotation` does, `pos = {x, y, z}` and `scale = {x, y, z}` move and scale it as `vh.bone_transform` does. With only one of the two, `pos` is 0 and `scale` is 1. `clear = true` alone gives back what this mod set on that bone. A bone is in the list once, and the list has at most 1,024. `done` is how many were done, and `refused` is a list of the bones that weren't, as you named them: a bone the ped hasn't, a number out of range, or no room (512 changed bones for all mods and plugins together). The others are still set. nil and `"needs a newer ViceHook"` on an older one, nil and `"not on this game build"` when ViceHook can't bend bones (`ViceHook.log` says why): then nothing changed. The room a clear gives back is there from the next call. `vh.bone_rotation_clear` and `vh.bone_transform_clear` give these bones back too, and so does closing or reloading the mod. |
| `vh.camera_view_mode() -> 0 or 2`, or nil, why | Since 0.29.2. The on-foot camera's view: 0 third person, 2 first person. nil and `"not yet"` while ViceHook catches the camera component (the first call starts it; ask again in a few frames), nil and a reason when this build isn't known or another mod has changed the game's camera call, or `"needs a newer ViceHook"`. |
| `vh.camera_view_mode_set(mode) -> bool` | Since 0.29.2. Asks for the view every frame until you give it back: 0 third person, 2 first person, -1 gives it back (the view goes to third person first). Anything else is an error. `false` for the refusals above. The mod's request is given back when it closes or reloads. Since 0.31.0, -1 gives back only the mod's own request: with none, or when another mod has asked for a view after it, it returns `false` and the view stays. |
| `vh.vehicle_wheels(vehicle) -> {{radius, rotation_speed, load, drive_share, driven}, ...} or nil, why` | Since 0.29.2. What a car's wheels are doing, one table per wheel in the game's order (the front wheels first on a car), read only: `radius` in metres, `rotation_speed` in radians a second (times the radius it is the car's speed over the ground), `load` in newtons, `drive_share` and `driven`. nil and a reason when it can't tell (not a vehicle, a game build ViceHook doesn't know) or with an older ViceHook. |
| `vh.item_info_add(new_key, clone_key) -> bool or nil, why` | Since 0.29.2. Gives the game an item it didn't have, as a copy of another item's info: `new_key` is a name (hashed with `vh.joaat`) or the hash of the new item's id, `clone_key` the id of an item the game has. The game's own lookup finds the new key afterwards, `vh.give_weapon` does not give the player such an item: the game's give is a weapon give and turns it down. Give it through an award (`vh.award_add`, `vh.item_award`). It only makes the item known: its model, its wardrobe place and its price are not set. `true` when the game's lookup finds it, `false` for a key the game already has, an item to copy it doesn't have, a build ViceHook can't read, or while the game's item catalogue is still loading (then try again a second later). If the game loads its item catalogue again later, what the mod added is gone and it has to add it again. The mod's items are taken out when it closes. The game takes 40 item changes a run from all mods together, and adding or removing one item is one change. Once they are used, it returns `false` until the game restarts. Since 0.31.0, saving an edit uses none for an item that main.lua adds again from the same `clone_key` while it loads. An item the mod adds later (on a frame, a timer or an event) is taken out and added again. Before, each save used one or two for each item. An item copied from one the edited mod no longer adds is refused (`false`), as on a fresh start. An item that another mod copied from it stays when it goes. |
| `vh.item_info_remove(key) -> bool or nil, why` | Since 0.29.2. Takes out an item this mod made with `vh.item_info_add`; `false` for any other key. Since 0.31.0, also `false` while another item of the mod was copied from it: take the copy out first. |
| `vh.item_info_has(key) -> bool or nil, why` | Since 0.29.2. Whether the game's own item lookup finds a key now: its own items and the ones `vh.item_info_add` made. |
| `vh.award_add(new_key, item, like) -> bool or nil, why` | Since 0.29.2. Gives the game an award that puts an item in the player's wardrobe: `new_key` is a name (hashed with `vh.joaat`) or the hash of the new award's id, `item` the id of an item the game's item table has (one of its own or one `vh.item_info_add` made), `like` the id of a clothing piece some award of the game gives, of the kind `item` is. The new award is that piece's award with its list reduced to `item`, placed in the wardrobe where `like` goes and given the flags it sets. Grant it with `vh.item_award(new_key)`. `true` when the game's lookup finds it. When it is refused you get `false` with no reason, and nothing changes in the game except in the rare case where the lookup can't find the new award; ViceHook.log says why: the key is 0 or the game already has it, it doesn't have the item or the like, its awards aren't loaded yet, too many awards were added this session, ViceHook can't read this game build, or the game's item catalogue is still loading (then try again a second later). If the game loads its item catalogue again later, what the mod added is gone and it has to add it again. nil and `"needs a newer ViceHook"` on an older one. **A made item does not survive a save and a load:** the game drops an item it doesn't know when it loads, and in the test a save made with the item held read 0 after the load even with the mod on, so a mod grants it again each session (an example follows the table). The mod's awards are taken out when it closes or reloads. The game takes 40 award changes a run from all mods together, apart from the 40 item changes, and adding or removing one award is one change. A save of the mod's files takes its awards out and adds them again, so it uses up to two for each. Once they are used, it returns `false` until the game restarts. Since 0.31.0, it also returns `false` for an item the mod's last version made and the edited one has not added yet. |
| `vh.award_remove(key) -> bool or nil, why` | Since 0.29.2. Takes out an award this mod made with `vh.award_add`; `false` for any other key. |
| `vh.award_has(key) -> bool or nil, why` | Since 0.29.2. Whether the game's own award lookup finds a key now: its own awards and the ones `vh.award_add` made. |
| `vh.vehicle_pedal(vehicle, pedal, value [, ms]) -> bool or nil, why` | Since 0.29.2. A short gas or brake input for a car, through the game's own driver input path: `pedal` is `"gas"` or `"brake"`, `value` 0 to 1 (anything else is an error), `ms` how long it lasts, 1 to 200 (55 if left out). It replaces what the driver is doing with that pedal for that long, so call it each frame to hold a pedal. `true` when the game took it, `false` for a vehicle with no control component. |
| `vh.ped_ammo(ped) -> {{weapon, magazine_size, rounds, total}, ...} or nil, why` | Since 0.29.2. The weapons a ped has out on it, each with the ammo the game keeps for it: `weapon` is the hash (as `vh.give_weapon` takes it), `rounds` is what is in the magazine and `total` the magazine and the spare rounds (the HUD shows rounds / total - rounds). **Only a weapon the game has an object for is listed**: one the ped carries but not out on the body isn't. nil and a reason when it can't tell (not a ped, a game build ViceHook doesn't know) or with an older ViceHook. |
| `vh.ped_ammo_set(ped, weapon, rounds, total) -> bool` | Since 0.29.2. Sets one weapon's rounds and total, 0 <= rounds <= total <= 100000 (anything else is an error), each only if it is still what was read. `true` when both read back, `false` for a weapon the ped has no object of or a value that changed meanwhile. Nothing is given back when the mod closes: it is the ped's ammo from then on. |
| `vh.money(kind) -> dollars or nil, why` | Since next. A balance in story mode: `"wallet"` (the current character's cash), `"stash"` (Jason's), `"checking"` (BuckMe checking) or `"savings"` (Family Savings). Checking reads 0 until the save has the account. nil and a reason when it can't be read. Another kind is an error. |
| `vh.money_add(kind, amount) -> bool, why` | Since next. Pays `amount` dollars in, or takes them out when it's below 0, as a transaction of the game's own. In works for the wallet, the stash and checking. Out works for the wallet and checking. **The wallet holds $20,000 at most**: a pay-in over that stops there and still returns true, so read `vh.money("wallet")` first. **Out of checking** always leaves $1, because the game drops an empty account and then takes no deposit. It is refused during a mission, while another of ViceHook's bank transactions is on its way, and when the game keeps the money in more than one cash stack. Checking has up to four ($15,000, $85,000, $400,000 and $1,500,000), so expect that with more than $15,000 in it. In some frames the game's story can't be read, which is false too: try again the next frame. The answer takes 0.1 to 0.3 s, so don't ask every frame. `true` means that the game took it: the balance changes a moment later, so read `vh.money` until it does, and don't send a take-out again. false and a reason when it was refused, and ViceHook.log says more. 0, or more than 999,999,999, is an error. |
| `vh.weapon_stat(weapon, stat) -> number` or nil, why | Since 0.29.2. A weapon type's aim number: `weapon` is its hash or name (as `vh.give_weapon` takes it), `stat` is `"accuracy_spread"` (how far the bullets scatter), `"recoil_accuracy_max"` (how wide the aim circle can bloom), `"recoil_error_time"` or `"recoil_recovery_rate"`. nil and a reason for a weapon the game doesn't have, another name, or an older ViceHook. |
| `vh.weapon_stat_set(weapon, stat, value) -> bool` | Since 0.29.2. Changes one of them, 0 to 100 (anything else is an error). **The number belongs to the weapon type: the change is for everyone who holds that weapon, the player and every ped,** until `vh.weapon_stat_clear` or the mod closes or reloads; it takes effect on the next shot. `true` when it reads back, `false` when the game refuses. |
| `vh.weapon_stat_clear(weapon [, stat]) -> bool` | Since 0.29.2. Gives back one of the mod's own changes to a weapon, or with no stat all of its own of that weapon. `false` for one it never made. |
| `vh.item_price_add(item, like) -> bool or nil, why` | Since 0.29.2. Gives the store a price for an item: `item` is a name (hashed with `vh.joaat`) or the hash of an item the game knows (one of its own or one `vh.item_info_add` made), `like` the id of an item the game's acquire-cost table has, such as a clothing piece, and `item` gets `like`'s price record, so it costs what `like` costs. It only makes the price known: the store's list (`vh.shop_item_add`) and the fit check are separate. `true` when the game's lookup finds a price for it, `false` for an item the game already has a price for, a `like` it has none for, a build ViceHook can't read, or while the game's item catalogue is still loading (then try again a second later). If the game loads its item catalogue again later, what the mod added is gone and it has to add it again. The mod's prices are taken out when it closes or reloads. The game takes 40 price changes a run from all mods together, apart from the 40 item changes, and adding or removing one price is one change. A save of the mod's files takes its prices out and adds them again, so it uses up to two for each. Once they are used, it returns `false` until the game restarts. |
| `vh.item_price_remove(item) -> bool or nil, why` | Since 0.29.2. Takes out a price this mod made with `vh.item_price_add`; `false` for any other item. |
| `vh.item_price_has(item) -> bool or nil, why` | Since 0.29.2. Whether the game's own price lookup finds an item now: its own prices and the ones `vh.item_price_add` made. |
| `vh.picture_dictionary(dictionary) -> true` or nil, why | Since 0.21.0. Loads a texture dictionary the mod streams as a loose file (`loose\<mod>\stream\<dictionary>.ztd` in the mods folder, `docs/PACKAGE.md`; it needs vicerpf's mod loader). Call it until it gives `true`, then stop: nil and `"loading"` while the game loads it (ask again on a later frame), nil and `"no such dictionary"` when the game has none by that name, or nil and `"needs a newer ViceHook"`. It stays loaded until the plugins reload. |
| `vh.map_sprite(dictionary, texture) -> sprite` or nil, why | Since 0.21.0. A map sprite of the mod's own from one picture of a loaded dictionary, for `vh.marker_sprite(marker, sprite)`. The map tints a sprite with its marker's colour, so use a white picture. nil and the reason when the dictionary isn't loaded yet or has no such picture. Given back when the mod closes or reloads. |
| `vh.map_sprite_swap(sprite, dictionary, texture) -> bool`, `vh.map_sprite_restore([sprite]) -> bool` | Since 0.21.0. Answers one of the game's map sprites with a picture of the mod's, wherever the game uses it. `sprite` is the game's blip name (`"blip_safehouse"`) or its hash. Some sprites draw the same picture: a swap changes all of those, and the last swap of a picture shows. Since next it works for every sprite with a picture (before, about one in four didn't change), and gives `false` for a sprite the game doesn't have and for the 44 without a picture of their own. For 347 sprites, such as `blip_location_bank`, the pause map draws another sprite in its place. For all but 3 of them it has the same picture, so a swap covers both. The game's files and code say so, a game test hasn't shown it yet. `vh.map_sprite_restore` gives back one of the mod's own, or with no sprite all of its own map sprites (never another mod's). `false` for one it didn't swap, or that another mod swapped after it: that one is theirs now. A whole number only: a fraction or 0 is an error. Given back when the mod closes or reloads. |
| `vh.ui_picture_swap(key, dictionary, texture) -> bool`, `vh.ui_picture_restore([key]) -> bool` | Since 0.21.0. The same for a picture of the game's UI store, such as a stock phone icon or a radio tile: `key` is the picture's name (`"app_icon_default"`) or its 16-digit name64 key as a number. The UI keeps a picture it has made, so one on screen changes when its screen is made again (the phone opened again, the map). |
| `vh.text_label_clear(label)`, `vh.text_label_get(label) -> text or nil` | Since 0.16.0. Gives the game's text back; reads what the game would show now (yours or its own), nil when it has no such label. Since 0.31.0, `vh.text_label_clear` clears only a text the mod set itself. A text another mod set after it stays. |
| `vh.mem_string(address) -> text or nil` | Since 0.16.0. Text in the game's memory up to its first 0 byte, at most 4,096 bytes. nil when it can't be read. |
| `vh.game_base() -> address` | Where the game's image starts in memory. |

A made item lasts one session. Make the item and the award each time the mod starts, and grant the award again if the player has none of the item. Both adds give `false` while the game's item catalogue is still loading, so the mod first waits until the game finds the item to copy. It looks every second, 60 times at most. `vh.item_info_has` writes nothing to the log, so a misspelled item name costs one line at the end, not 60. An add that still fails is tried five more times:

```lua
local function add_jacket(tries)
  if not vh.item_info_has("some_stock_jacket") then
    if tries > 1 then
      vh.after(1000, function() add_jacket(tries - 1) end)
    else
      vh.log("the game has no item some_stock_jacket")
    end
    return
  end
  local ok = (vh.item_info_has("my_jacket") or vh.item_info_add("my_jacket", "some_stock_jacket"))
    and (vh.award_has("my_jacket_award") or vh.award_add("my_jacket_award", "my_jacket", "some_stock_jacket"))
  if not ok then  -- ViceHook.log says why; the catalogue can need a moment more, so a few more tries
    if tries > 1 then vh.after(1000, function() add_jacket(math.min(tries - 1, 5)) end) end
    return
  end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  if (vh.item_count(me, "my_jacket") or 0) == 0 then vh.item_award("my_jacket_award") end
end
vh.after(0, function() add_jacket(60) end)
```

## The phone: its pictures, and opening an app

The phone's home screen asks the UI store for 14 pictures each time it opens. `vh.ui_picture_swap(key, dictionary, texture)` answers
any of them with a picture of your own, so set the swap before the phone is opened. These are the keys on build 1.0.2.1 (found by logging
what the home screen asks for; the app ids are the same ones `vh.phone.home_apps()` gives):

| Key | What it is |
|---|---|
| `c58e8a5d46542b25` | The wallpaper (`vh.phone.wallpaper_set` does this one) |
| `6f2f359f5d2f6df1` | The icon in the Reminders widget |
| `5c0dc10e0ab7fd04` | The weather icon in the corner (by elimination, not seen) |
| `f152f2fbae7e30ce` | The round background of a tile, asked for once for each tile |
| `cd6d915afe40b53a` | Text messenger (app id `DE4C1007`) |
| `904f71e17be02ffc` | Contacts (`DAAF4950`) |
| `c25d6a6b7ca1e49f` | Camera (`25584DB6`) |
| `69daf42e4bec0869` | Fitness (`00945AD8`) |
| `fbc21c2fec307055` | Gallery (`1A7E17BC`) |
| `2f76ee0de2c140a5` | Social media (`590C3B27`) |
| `7b83e24910c3369e` | News (`6EAF6B7D`) |
| `45259314ed0862b0` | Weather (`5E18DE2B`) |
| `f697bdd61881d527` | The tile with app id `C55F9698` (not named yet) |
| `6fc7906f07ce87ba` | Settings (`A4FEB6F7`) |

A picture is answered when the UI asks for it, which for these is as the phone opens. How a picture is sized was measured only for the
wallpaper, where a small texture showed in the middle of a plain grey.

There is no call that opens an app. The game opens the tile that has focus when the player chooses it, so a mod moves the focus and chooses.
This is what the part `phoneread` does with the controls, as a function of your own (the phone has to be open at its home screen):

```lua
local function press(control)
  for _ = 1, 3 do
    for pad = 0, 2 do vh.native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad, vh.joaat(control), 1.0) end
    vh.wait(0)
  end
  vh.wait(400)
end

-- Moves the focus right until the tile with app id ID has it (at most 16 moves), then chooses it. false when it never gets focus.
local function open_app(id)
  for _ = 1, 16 do
    if vh.phone.selected_app() == id then return press("INPUT_GAME_MENU_ACCEPT") or true end
    press("INPUT_GAME_MENU_RIGHT")
  end
  return false
end
```

`vh.on("phone_select", fn)` says when the choice has gone through: `{focused = id, item = n, home = true}`, with `item` `E15DE0A1` on the home
screen. The first call of `vh.phone.selected_app()` starts the looking, so call it before the phone is opened.

## Animations

Since 0.16.0. A clip of one of the game's animation dictionaries, as ViceMenu's Animations > Clips plays it. Names
are hashed with `vh.joaat`, or give the hashes. Animations > Clips in ViceMenu shows the dictionaries and their clips by name.

| Function | What it does |
|---|---|
| `vh.anim.request(dict) -> loaded` | Asks the game to load the dictionary. True once it has. |
| `vh.anim.loaded(dict) -> bool` | It has loaded. |
| `vh.anim.exists(dict) -> bool` | The game has a dictionary of that name. |
| `vh.anim.release(dict)` | Lets the game unload it when you're done. |
| `vh.anim.play(ped, dict, clip, opts) -> ok, why` | Plays the clip on a ped, after clearing its tasks. `opts`: `loop`, `blend_in` and `blend_out` (0.125 by default), `duration` in ms (-1, the default: the whole clip). Until the dictionary has loaded it asks for it and gives false and `"loading"`: call it again in a later frame. A blend that is nan or infinite is false and a reason. |
| `vh.anim.stop(ped, dict, clip, blend_out)` | Stops that clip. False for a `blend_out` that is nan or infinite. With no dictionary, stops every task of the ped. |
| `vh.anim.playing(ped, dict, clip) -> bool` | The ped is playing that clip. |

## Sound

Since 0.14.0. A mod plays sound files from its own folder.

| Function | What it does |
|---|---|
| `vh.audio.play(name, opts) -> id or nil, why` | Plays the file `name`. `opts` is optional: `volume` 0 to 1 (1 by default), `loop` true to play it again and again. |
| `vh.audio.play_at(name, pos, range, opts) -> id or nil, why` | Plays it at a place in the world. Heard from the game camera: full volume there, quieter further away, silent at `range` metres (30 by default) and beyond. |
| `vh.audio.stop(id) -> bool` | Stops it. False when it isn't one of this mod's sounds. |
| `vh.audio.volume(id, volume) -> bool` | Sets its volume, 0 to 1. For a `play_at` sound it is the volume at the spot itself. |
| `vh.audio.playing(id) -> bool` | Since 0.16.0. It is still playing (or still loading). |
| `vh.audio.move(id, pos) -> bool` | Since 0.16.0. Moves a `play_at` sound to `pos`, heard from there from the next frame. Follow a car with it. False for a sound from `play`. |

- **Files:** WAV and MP3, and what else Windows can read (AAC, FLAC, WMA). The name follows the same rule as
  `vh.read_file`. A file plays once it is decoded, which can take a moment for a long one. Up to about 12 minutes.
- **Distance:** the volume falls in a straight line from the spot to `range`. At half the range it is half as loud.
- **Up to 16 sounds** at once per mod. A sound that has finished doesn't count. One more is an error.
- **When the mod stops:** its sounds stop when it reloads, is turned off or fails.
- **nil and why:** a file that isn't there, or a Windows without sound (an N edition needs the Media Feature Pack). A
  file that isn't a sound plays nothing, and `ViceHook.log` says why.
- It is ViceHook's `audioPlay` and `audioPlayAt` (docs/PLUGINS.md), which plugins use too.
- The sound comes through Windows, not the game's own mixer, so the game's volume settings don't change it.

## The game's HUD

Since 0.14.0. The game's own HUD with your words: ViceHook's `hud*` functions (docs/PLUGINS.md).

| Function | What it does |
|---|---|
| `vh.hud.objective(text, seconds) -> bool` | The objective line at the bottom. `seconds` 0 (the default) keeps it up. False when the game shows an objective of its own, which is never replaced. |
| `vh.hud.objective_clear()`, `vh.hud.objective_text() -> text` | Take your words away; what the objective line holds now. |
| `vh.hud.hint(body, title, seconds) -> id or nil` | The hint box. `title` may be nil. 8 s by default. |
| `vh.hud.subtitle(text, seconds) -> id or nil` | A subtitle line, up to 511 bytes. 4 s by default. |
| `vh.hud.tip(text, seconds)`, `vh.hud.toast(text, seconds) -> id or nil` | A tip (7.5 s) or a toast (5 s). |
| `vh.hud.prompt(text) -> id or nil`, `vh.hud.pressed(id) -> bool` | A button prompt (A, or E on the keyboard) with your label, and whether it was pressed this frame. |
| `vh.hud.choices(choices, title) -> id or nil`, `vh.hud.chosen(id) -> n or nil` | Since 0.16.0. Up to 4 prompts at once, the first on A (E on the keyboard), then B, X and Y, with `title` above them as a hint if you give one. `chosen` gives the place in the list of the one pressed this frame. |
| `vh.hud.clear(id, kind)` | Takes one down: `kind` is `"hint"`, `"subtitle"`, `"tip"`, `"toast"`, `"prompt"` or `"choices"`. |

- Texts are UTF-8, 1 to 255 bytes (subtitles 511), with no control characters; times are above 0 and up to 60 s.
  Anything else is an error.
- A mod's prompts are deleted when it reloads, is turned off or fails. The other messages end by themselves.

## Editing a mod while the game runs

Since 0.12.0. ViceMenu looks at each mod's `.lua` files twice a second. When one changes, that mod alone loads again
from its files. The others keep running.

- When the edited files don't load (a syntax error, or an error while `main.lua` runs), the version that was running
  keeps running. ViceHook.log and a notification say why. Nothing is tried again until the files change again.
- Since 0.31.0: what the mod set in the game by name goes before the new `main.lua` runs, so what the new version sets
  stays. That is text labels, item keys, award keys, prices, shop items, weapon stats, wheel items, phone apps, time cycle
  values, the camera view and bones. When the edited files don't load, it is all set again for the version that keeps
  running. What that version's own `vh.on_unload` took down stays down.
- Since 0.31.0: the mod's radio stations go before the new `main.lua` runs too. When the edited files don't load, the
  stations, their icons and the car's tune come back, also what `vh.on_unload` took down. A mod that tunes the car and
  then fails to load gives the car back to the mod that had tuned it before.
- Since 0.31.0: when two mods set the same name (a label, a stat, a bone, the camera view...), the last one to set it has it. The other
  mod's edit or stop leaves it alone, also when its `vh.on_unload` clears the name.
- `vh.keep(name, value)` keeps a value through a reload of the mod, also through Reload Lua mods, but not after the
  game restarts. `vh.kept(name)` gives it back, or nil. The value is copied as `vh.json` would copy it.

```lua
local laps = vh.kept("laps") or 0
vh.page("Laps"):action("Add a lap", function() laps = laps + 1 vh.keep("laps", laps) end)
```

## Modules and other mods

Since 0.12.0.

`require(name)` loads a module, once per mod, and gives what it returned (true when it returned nothing). It looks
for `<name>.lua` in the mod's own folder, then in `scripts\lib\` beside the mods, which every mod can use. Dots
are folders: `require("ui.list")` loads `ui\list.lua`. A name is letters, digits, `_` and `-` in parts joined by
dots, so a module can't be loaded from outside those two folders. The module gets its name as `...`.

Since 0.31.0, a name found in neither folder can be a library built into ViceHook. There are five: `mission`,
`debugdraw`, `nav`, `hudkit` and `npc`, all below.

A mod offers functions to other mods with `vh.exports`, and calls another mod's with `vh.import`:

```lua
-- in scripts\bank\main.lua
vh.exports.deposit = function(amount) balance = balance + amount return balance end

-- in scripts\shop\main.lua
local bank = vh.import("bank")   -- nil when there is no such mod
local now = bank.deposit(500)
```

- A call runs in the other mod's own Lua. Its arguments and results are copied as `vh.json` would copy them: a table
  arrives as a copy, and a function can't be passed (that is an error).
- A nil argument or result is passed and counted, also at the end: `return nil, "why"` gives the caller both.
- An error in the other mod's function comes back as an error to the caller, with its message. The other mod stays
  on.
- Calling a mod that is off, or a name it doesn't export, is an error. `vh.exports.name = nil` takes one back.
- Since 0.31.0, a call runs on what is left of the caller's 50 million instructions, and what it used comes off them. So
  two mods that call each other share one limit.
- Since 0.31.0, at most 32 calls to exports can run inside each other, over all mods. One more is an error.
- The name of an export is a string, and a number counts as its text. Anything else is an error since 0.31.0.
- `vh.imports()` (since 0.16.0) lists every running mod that exports something, by folder, with the names:
  `vh.imports().bank` is `{"deposit"}`.
- [examples/exports](../examples/exports) has two mods that call each other.

## Missions

Since 0.31.0. `require("mission")` gives a mission as a list of steps. It is built into ViceLua and ViceMenu; a
`mission.lua` in the mod's folder or in `scripts\lib` is used instead. One mission runs at a time in a mod. The step's
text is drawn on the left, with the mission's `title` and the seconds left when the step has a limit.

| Function | What it does |
|---|---|
| `mission.start(spec) -> m` | Starts the steps of `spec`, in order. `spec.title`, `spec.on_done()` and `spec.on_fail(why)` are optional. A mission already running is stopped. An entry that isn't a step is an error that names its number. |
| `mission.step(text, done, opts)` | A step. `done(step)` is called every frame, and true moves to the next one. `opts`: `start()`, `stop()` and `limit`, in ms of game time. |
| `mission.reach(text, pos, radius, opts)` | A step that is done when the player is within `radius` metres (3 by default) of `pos` on the map, and at most `opts.height` metres (10 by default) above or below it. The other `opts` are those of `mission.step`. An objective marker is on the map while it runs. |
| `mission.wait(text, ms, opts)` | A step that is done after `ms` of game time. |
| `m:stop()` | Ends it without `on_done` or `on_fail`. false when it isn't running. |
| `m:fail(why)` | Ends it and calls `on_fail(why)`. false when it isn't running. |
| `m:running()`, `mission.current()` | Whether it runs; the running mission or nil. |

A mission fails with `"out of time"` when a step passes its limit, and with `"you died"` when the player dies.

A step's `stop()` is called once when the step is done, fails or is stopped, or when the mod is reloaded or closed (the
library uses `vh.on_unload` for that). Put back there what the step changed. `done()` and `stop()` may stop the mission or
start another one. When `mission.start` stops a mission and that step's `stop()` starts another, `mission.start` is
an error and the other one keeps running. An uncaught error turns the mod off without calling `stop()`.

A mission that a step's `stop()` starts while the mod unloads waits for the mod's next frame, so its `start()` isn't called
when the mod closes. If the edited `main.lua` fails to load, the old version runs on and the mission starts then. Don't start
one in your own `vh.on_unload`: that function usually runs before the library's, which then stops the mission for good.

[examples/delivery](../examples/delivery) is a small one.

## Drawing in the world

Since 0.31.0. `require("debugdraw")` draws lines, boxes, spheres and labels at places in the world, so you can see where your
mod thinks things are. It is built into ViceLua and ViceMenu; a `debugdraw.lua` in the mod's folder or in `scripts\lib` is
used instead. It starts off, and each mod has its own switch. Call the drawing functions every frame, from `vh.on_frame`.

| Function | What it does |
|---|---|
| `debugdraw.show(on) -> on` | Turns the drawing on or off. With no argument it flips. |
| `debugdraw.shown()` | Whether it is on. |
| `debugdraw.line(a, b, color, width)` | A line between two places. `width` is a part of the window's height, 0.002 by default. |
| `debugdraw.box(center, size, color, heading)` | A box, `size` metres on x, y and z. `heading` turns it, in radians. |
| `debugdraw.sphere(center, radius, color)` | A sphere, as three rings. |
| `debugdraw.text(pos, text, color, size)` | A label. `size` is its height, 0.018 by default. |
| `debugdraw.entity(entity, text, opts)` | A label over a ped, a vehicle or an object. With no `text` it shows the kind and the metres from the player. `opts`: `color`, `range` in metres from the player (100 by default) and `box`. |
| `debugdraw.project(pos) -> x, y, metres` | Where a place is in the window, 0 to 1, and how far ahead of the camera. nil when it is behind the camera. Works while the drawing is off. |

Colours are `0xRRGGBBAA`, amber by default. The drawing functions return true when they drew something in the window. While
it is off they return false and check nothing, so call `debugdraw.show(true)` in your mod's offline test to find wrong
arguments. If a label takes work to build, put that inside `if debugdraw.shown() then`.

`box = true` draws a box of a usual size for a ped or a vehicle. It is a guide, not the edge of the model. An object needs its own
size, `box = {x = 1, y = 1, z = 2}`.

The library uses the gameplay camera. In a cutscene, or with a scripted camera, the drawing is in the wrong place. Walls don't
hide it.

[examples/xray](../examples/xray) shows a ped, a car and an area round the player.

## Getting a ped or a car somewhere

Since 0.31.0. `require("nav")` sends a ped on foot, or a ped with its car, to a place, and tells you when it is there or why it
didn't get there. It is built into ViceLua and ViceMenu; a `nav.lua` in the mod's folder or in `scripts\lib` is used instead.

| Function | What it does |
|---|---|
| `nav.walk(ped, pos, opts) -> trip, or nil and why` | Sends a ped on foot to `pos`. |
| `nav.drive(ped, vehicle, pos, opts) -> trip, or nil and why` | Sends a ped in the driver's seat to the road nearest `pos`. With `offroad = true` it goes to `pos` itself. |
| `nav.road(pos, max) -> {pos, heading}, or nil` | The road nearest `pos`, at most `max` metres away on the ground (100 by default). `heading` is in radians, as `vh.spawn_vehicle` takes it. |
| `nav.pavement(pos, max) -> pos, or nil` | A place near `pos` where a ped can stand, at most `max` metres away on the ground (50 by default). |
| `nav.waypoint() -> pos, or nil` | The player's waypoint on the map. Its `z` is not the height of the ground. `nav.drive` finds the road from it. |
| `trip:state() -> state, reason` | How it is going, in the table below. |
| `trip:arrived()` | Whether it got there. |
| `trip:left()` | Metres to go in a straight line. nil when the ped is gone. |
| `trip:stop()` | Ends the trip and clears the ped's task. false when it isn't going. |

| State | Reason | When |
|---|---|---|
| `going` | | On its way. |
| `arrived` | | Within `radius` of the place. |
| `gave_up` | `stuck`, `timeout` | It didn't move for `stuck_ms` and the tries are used up, or `timeout_ms` passed. |
| `lost` | `gone`, `dead`, `left the vehicle` | The ped was deleted or died, or it isn't driving the vehicle now. |
| `stopped` | none, `replaced` | `trip:stop()`, a reload, or a new trip for the same ped. |

`opts` can have these:

| Option | Default | What it does |
|---|---|---|
| `radius` | 2 on foot, 8 by car | How near counts as there, in metres on the ground. |
| `height` | 10 | How far above or below still counts. |
| `stuck_ms` | 6000 on foot, 15000 by car | How long it may stay in one spot. |
| `retries` | 2 | How often it gets the task again when it is stuck. |
| `timeout_ms` | none | The longest the whole trip may take. Without it a trip may never end, for example when a car drives in circles. |
| `run` | false | `nav.walk` only: run. |
| `speed`, `style` | 15, `0x104087` | `nav.drive` only: metres a second, and a [driving style](DRIVING.md). The default drives like the game's traffic. |
| `offroad` | false | `nav.drive` only: go to `pos` itself and not to a road. |
| `marker` | none | true for a marker on the map while it goes, or a style of `vh.marker_add`. |
| `on_stuck(trip, try)` | none | Called when it is stuck, before each new try. The first new try is 2. |
| `on_end(trip, state, reason)` | none | Called once when the trip ends, but not when the mod reloads or closes. |

A trip starts with nil and a reason when it can't: `"no such ped"`, `"the ped is dead"`, `"no such vehicle"`,
`"not driving that vehicle"`, `"no road near there"`, `"another trip is starting"` (an `on_end` started one for a ped that is getting
a new trip) or `"the mod is closing"`. The old trip has ended by then, also when its `on_end` is what deleted the ped. A wrong argument or option is an error.

All times are game time, so they stop while the game is paused. Roads are loaded near the player only, so a far place can give
`"no road near there"`.

The ped ignores noise and fights from its first trip on, and that stays on when the trip ends. Turn it off with
`PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS`. A ped that gave up or was stopped has its task cleared. One that arrived keeps it.
The library never deletes a ped or a car, so your mod removes what it made. When the mod reloads or closes, the trips stop. An
uncaught error turns the mod off without that, and the ped keeps its last task.

[examples/errand](../examples/errand) sends a car to your waypoint.

## Pieces for your HUD

Since 0.31.0. `require("hudkit")` makes the pieces a mod's HUD usually needs: labels, bars, timers, checklists, short messages and
yes/no questions. Make a piece once and change it when something changes. The library draws it every frame. It is built into
ViceLua and ViceMenu; a `hudkit.lua` in the mod's folder or in `scripts\lib` is used instead. For a window with buttons and
sliders, use `vh.ui`.

```lua
local hudkit = require("hudkit")
local heat = hudkit.bar("Heat", 0.2, {at = "top right"})
heat:set(0.5)
hudkit.toast("The alarm is on")
```

| Function | What it makes |
|---|---|
| `hudkit.label(text, opts)` | A line of text. A long one wraps. |
| `hudkit.counter(text, value, opts)` | Text with a value on its right. |
| `hudkit.bar(text, value, opts)` | Text over a bar. `value` is how full it is, 0 to 1. A value outside that is drawn as empty or full. |
| `hudkit.timer(text, seconds, fn, opts)` | A clock that counts down, goes away at 0 and calls `fn`. The last 10 seconds are red. With nil for `seconds` it counts up, and has no `fn`. |
| `hudkit.checklist(text, items, opts)` | A list of things to do, each with a box to tick. `items` is a list of texts. |
| `hudkit.toast(text, seconds, opts)` | A message that fades and goes away, after 4 seconds by default. One place shows 5 at most, and the oldest goes first. |
| `hudkit.ask(text, fn, opts)` | A yes/no question. `fn(true)` or `fn(false)` is called once with the answer. `opts` also takes `yes` and `no`, the words for the two answers. |
| `hudkit.clear()` | Removes every piece this mod made. No `fn` is called. |

Every function but `clear` returns the piece. All pieces have these:

| Method | What it does |
|---|---|
| `piece:show()`, `piece:hide()`, `piece:shown()` | Shows it, hides it, or says whether it is up. A hidden timer still runs. |
| `piece:remove()` | Takes it away for good. |
| `piece:text(text)` | Changes the text. |
| `piece:color(color)` | Changes the colour, `0xRRGGBBAA`. |
| `piece:move(at)` | Moves it to another place. |

Some have more:

| Method | What it does |
|---|---|
| `counter:set(value)`, `bar:set(value)` | Changes the value. |
| `timer:seconds()` | The seconds left, or the seconds counted when it counts up. |
| `timer:add(seconds)` | Adds seconds. A negative number takes them away. |
| `timer:stop()`, `timer:start()` | Holds the clock, and lets it run again. |
| `checklist:check(i, on)` | Ticks item `i`, or clears it when `on` is false. |
| `checklist:ticked(i)` | Whether item `i` is ticked. |
| `checklist:add(text) -> i` | Adds an item and returns its number. |
| `checklist:done()` | Whether every item is ticked. |

`opts` can have `at`, `color` and `width`. `at` is one of nine places: `"top left"`, `"top"`, `"top right"`, `"left"`, `"middle"`,
`"right"`, `"bottom left"`, `"bottom"` and `"bottom right"`. Toasts start at the top, questions at the bottom and the rest on the
right. Pieces at one place stack in the order you made them. At the bottom, the first one is the lowest.

Sizes are parts of the window's height, so a piece has the same shape in a 4:3, 16:9 or 21:9 window. `hudkit.theme` has the
colours and sizes all pieces use, and you can change it at any time:

| Name | What it is |
|---|---|
| `text`, `dim` | Colours of the text, and of finished items and a question's keys. |
| `accent`, `good`, `bad` | Colours of a bar, of a ticked box, and of a timer's last 10 seconds. |
| `box`, `track` | Colours behind a piece, and of the empty part of a bar or a box that isn't ticked. |
| `size`, `bar` | How tall the text and a bar are, 0.022 and 0.012. |
| `width`, `wrap` | How wide a counter, bar, timer or checklist is at least, 0.3, and where text wraps, 0.7. |
| `margin`, `gap`, `pad` | The room to the window's edge, between pieces, and inside a piece. |
| `fade` | How long a toast fades, in seconds, 0.4. |

The value of a counter or a timer stays on one line. A long one leaves less room for the text beside it, and can make the
piece wider than `wrap`, so keep values short.

Timers and toasts use the game's clock, so they stop while the game is paused.

A question takes Enter or A as yes, and Backspace, Esc or B as no. The game doesn't get those keys, or the pad's d-pad, A and B,
while it is up. A key you already hold doesn't count until you let go. With ViceMenu open over it, the question waits. A `vh.ui`
window doesn't make it wait. Hide the window before you ask. Two questions are asked one after the other.

A wrong argument, option or theme name is an error where you wrote it. Everything a mod made goes when the mod is reloaded or
closed. Each mod has its own pieces and theme, so two mods that use the same place draw over each other.

[examples/getaway](../examples/getaway) uses most of it.

## A cast of characters

Since 0.31.0. `require("npc")` spawns peds that take orders, and tells you when one dies, arrives or gets near the player. It removes them
all when the mod reloads or closes. It is built into ViceLua and ViceMenu; an `npc.lua` in the mod's folder or in `scripts\lib` is used
instead.

```lua
local npc = require("npc")
local guard = npc.spawn("s_m_x_aa_privatesecurityhighend_00", pos, {side = "friend", weapon = 0x29EB8AE0})
if guard then guard:follow("player") end
```

`npc.spawn(model, pos, opts) -> character, or nil and why` takes a model name or a model key. It waits a few frames, as `vh.spawn_ped`
does. `opts` can have these:

| Option | Default | What it does |
|---|---|---|
| `name` | `"npc"` | A name for your own use. |
| `heading` | 0 | Which way it looks, in radians. |
| `side` | `"neutral"` | `"friend"`, `"neutral"` or `"enemy"`. |
| `weapon` | none | A weapon it gets, as a name or a hash. |
| `near` | 5 | How near the player counts for `on_near`, in metres. |
| `on_arrive(who)` | none | `go` got there. |
| `on_give_up(who, reason)` | none | `go` didn't get there, with a reason of `nav.walk`. |
| `on_near(who)` | none | It is within `near` of the player. It comes again after they were 1.5 times as far apart. |
| `on_death(who, reason)` | none | `"dead"`, or `"gone"` when the game took the ped. |

You can set the callbacks, `near` and `name` on the character later too: `who.on_near = function(who) end`.

| Function | What it does |
|---|---|
| `who.ped` | The ped, for `vh.native`. |
| `who:alive()` | Whether it lives. |
| `who:pos()` | Where it is. nil when the ped is gone. |
| `who:side(side)` | Changes the side. With no argument it only gives it. |
| `who:order()` | The order it is on: `stay`, `go`, `follow`, `guard`, `fight`, `leave` or `none`. |
| `who:remove()` | Deletes the ped, with no event. false when that was done before. |

A character has one order at a time, and a new one ends the old one:

| Order | What it does |
|---|---|
| `who:stay()` | Stands where it is. |
| `who:go(pos, opts)` | Walks to `pos`, then stays. `opts` are those of [`nav.walk`](#getting-a-ped-or-a-car-somewhere) without `on_end` and `on_stuck`. |
| `who:follow(target)` | Keeps near the target, and stays when the target is gone. It finishes a fight first. |
| `who:guard(pos, radius)` | Runs to `pos` and fights the other side within `radius` metres of it on the ground (15 by default). It lets go at 1.5 times that, or when a side changes, and goes back. |
| `who:fight(target)` | Fights until the target is dead, then stays. |
| `who:leave()` | Wanders off, and is deleted when it is 60 m from the player. `on_death` doesn't come any more. The delete at 60 m has not been tried in the game yet. |

A target is another character, an entity or `"player"`. An order gives true, or nil and why: `"no such ped"`, `"the ped is dead"`,
`"no such target"`, `"the mod is closing"`, or a reason of `nav.walk`. `npc.spawn` gives nil with `"no such model"`,
`"the model is no ped"`, `"the game refused the model"` or `"the mod is closing"`. A wrong argument or option is an error. If you catch
an error about an option of `nav.walk` from `go`, the order is `none`. After any other one the old order goes on.

`npc.group{a, b, c}` makes a group. It has all the orders, and each gives the number of characters that took it. `go` and `guard` spread
them round the place. It also has `alive()` (how many live), `members()`, `side(side)` and `clear()`, which removes them all. A spawn that
gave nil is skipped.

A side only matters to `guard`. An enemy doesn't attack by itself: give it `guard` or `fight`. A guard knows the characters of your mod and
the player, not the game's own peds or another mod's. A friend also gets the player's relationship group.

A guard is at its post within 3 m on the ground and 10 m up or down. Its walk there has no time limit. When it can't get there it rests
10 seconds and tries again, for as long as the order lasts, and no event tells you. It still fights whoever comes within `radius` of the
post. Someone more than 10 m above or below the post is never within `radius`, however large it is, but a guard already in a fight with them lets go at 15 m. Look at `who:pos()` if your mod
needs the guard to be there.

The library looks twice a second of game time, so nothing happens while the game is paused. The peds ignore noise and fights that aren't
their order. A dead one stays until you remove it or the mod reloads. An uncaught error turns the mod off without that, and the peds stay.

[examples/lookout](../examples/lookout) has two enemies on guard and a friend who fights them.

## Messages and time

| Function | What it does |
|---|---|
| `vh.notify(text)` | Shows `text` in the corner of the screen, and writes it to ViceHook.log. |
| `vh.log(...)` | Writes a line to ViceHook.log: `ViceMenu: Lua <folder>: ...`. |
| `vh.log_file(...) -> true or nil, why` | Since next. Writes a line with the date and time to `mod.log` in the mod's folder, without waiting for the disk. A file over 1 MB becomes `mod.old.log`. The values are joined as `vh.log` joins them. The support zip leaves this file out, so ask a player to send it separately. |
| `vh.ticks() -> ms` | Milliseconds since Windows started (an integer). |
| `vh.version() -> "0.9.0"` | ViceHook's version. |
| `vh.platform() -> "windows" or "linux"` | Since 0.16.0. `"linux"` under Wine or Proton. |
| `vh.stats() -> table` | Since 0.16.0. `mods` and `running` (how many mods, how many on), and this mod's `frame_fns` (one of them is ViceMenu's own, for `vh.ui`), `timers`, `handlers` (`vh.on`), `memory` and `memory_cap` in bytes. |
| `vh.mod` | The mod's manifest: `vh.mod.folder`, `.name`, `.version`, `.author`. |

## Files

| Function | What it does |
|---|---|
| `vh.read_file(name) -> text or nil` | The file's text, or nil when it isn't there. |
| `vh.write_file(name, text)` | Writes the file, replacing it. |

- **Allowed names:** `name` must be a plain file name in the mod's folder: letters, digits, `-`, `_` and `.`. No
  folders, no `..`, no leading or trailing dot, and no Windows device names (`CON`, `NUL`...). Any other name is an
  error.
- **Size:** up to 4 MB.
- **How it writes:** to a temp file, then renamed over the old one. A crash midway leaves the old file.
- **Installing a newer version** of the mod replaces its own files and keeps the files it saved.

## Spawning and models

| Function | What it does |
|---|---|
| `vh.spawn_vehicle(model, at, heading) -> entity or nil` | Creates a vehicle at vector `at`, facing `heading` (radians). It waits a few frames for the game. `nil` for a place or heading that is nan or infinite. `vh.spawn_ped` and `vh.spawn_object` do the same. |
| `vh.vehicle_plate(vehicle) -> string or nil` | Since 0.21.0. The 8 characters on a car's license plate, like `"AH3  76Y"`. The two blanks in the middle sit under the plate's logo and are kept. nil and `"no plate yet"` for a car that was made a moment ago; nil and `"needs a newer ViceHook"` on an older one. |
| `vh.vehicle_plate_set(vehicle, text) -> bool` | Since 0.21.0. Gives a car's plate this text: 1 to 8 of A to Z, 0 to 9 and space. Lower case is made upper, and short text is padded with spaces on the right. It only works right after `vh.spawn_vehicle`: the game draws the plate about a second later, and on a plate that is drawn it returns `false` and the plate stays as it was. Also `false` for text that isn't valid. nil and `"needs a newer ViceHook"` on an older one. The style of the plate can't be set. |
| `vh.paint_nearest(slot, rgb) -> part, colour, distance` | Since 0.27.0. The paint part of Paint SLOT (1 to 5) whose colour is nearest to RGB (a number `0xRRGGBB` or `"#rrggbb"`), without touching a car: its part id, the colour it stands for (`0xRRGGBB`) and how far that is from RGB as CIE76 delta E (0 the same colour, about 2 the least an eye tells apart, 100 black against white). The game has no custom RGB, only its palette's named colours (250 in each of slots 1 to 3, 59 in slot 4, 21 in slot 5); `docs/PAINT.md` has the route to a colour of your own. nil and `"slot is 1 to 5 (Paint 1 to Paint 5)"` for another slot, nil and `"needs a newer ViceHook"` without it. |
| `vh.vehicle_paint_nearest(vehicle, slot, rgb) -> part, colour, distance` | Since 0.27.0. As `vh.paint_nearest`, and puts that part on the car, as `vh.add_part` does. Slot 1 colours the body; what the other slots colour is not named. nil and `"the game would not put that part on this vehicle"` when it won't. |
| `vh.spawn_ped(model, at, heading) -> entity or nil` | The same for a ped. |
| `vh.spawn_object(model, at) -> entity or nil` | The same for an object. |
| `vh.delete_entity(entity) -> bool` | Since 0.31.0. Deletes a vehicle, ped or object. True when it was there and the game was told to delete it, false for nil or an entity that's gone. The player's own ped and the car they're using are left alone, also false. It deletes what other mods and the game made too, so check `vh.entity_owner` first for one you didn't spawn. |
| `vh.nearby(kind, pos, radius) -> entities` or `nil, why` | Since next. The `"ped"`, `"vehicle"` or `"object"` entities within `radius` metres of `pos`, nearest first, as a list (empty for none). The distance is in 3D, and the player's own ped is in the ped list. It lists only what the game has given a script handle: what a mod spawns has one, some traffic and nearly all of the world's own objects don't, so "cars near me" can miss some. Objects have the most to go through, up to 27,500: call it once a frame and keep the list, not in a loop. An unknown kind or a radius that isn't above 0 is an error. |
| `vh.world(kind) -> entities` or `nil, why` | Since next. All the `"ped"`, `"vehicle"` or `"object"` entities that have a script handle, in no order. The same gaps as `vh.nearby`. |
| `vh.raycast(from, to, opts) -> hit` | Since next. What is between two points. `hit` is `{pos =, normal =, entity =}`: the point it hit, the direction the surface faces, and the vehicle, ped or object (nil for the ground or a building). nil when nothing is in the way. nil and a reason when the ray could not run. `opts` can be left out. `ignore` is an entity the ray goes through: the player's ped when you leave it out, `false` for none. `options` is 4 (glass stops the ray, the default) or 7 (it goes through glass). `flags` is -1 for everything, the default; what each single bit picks is not measured in this game yet. A far ray can miss a building you see, because the world's collision is loaded only near the player. |
| `vh.world_to_screen(pos) -> x, y` | Since next. Where a point of the world is on the screen, 0 to 1 from the top left, as `vh.draw` takes it. nil when it is off the screen or behind the camera. A point behind a wall still has a place, so use `vh.raycast` to know whether it can be seen. |
| `vh.model_key(entity) -> key` | The entity's 64-bit model key. natives.h types `GET_ENTITY_MODEL` as a 32-bit Hash; this gives the whole key. |
| `vh.model_name(key) -> name, kind` | The name in ViceMenu's spawn lists and `"vehicle"`, `"ped"` or `"object"`. nil when the key is in no list. |
| `vh.find_model(name) -> key, kind` | The reverse: a spawn-list name such as `"banshee"` to its key. |
| `vh.change_model(key) -> ok` | ViceMenu's Change model: the player becomes a new ped of ped model `key` (one of the spawn lists' peds). On foot only. Their own character waits, hidden, where they changed. Since 0.9.1. |
| `vh.back_to_own() -> ok` | The player is their own character again. false when they already are. Since 0.9.1. |

The spawn functions return nil when the game refused the model. ViceHook.log says why. `vh.change_model` and
`vh.back_to_own` return false when they can't. ViceMenu says why in a notification. Save first, because missions
expect the player's own character. While the player is a model, the game's autosave waits. ViceMenu takes them back
to their own character first, then the game saves, then puts them back in the model. That guard covers `vh.change_model` only. A mod that calls
`_UNNAMED::VI_CHANGE_PLAYER_PED` (`_0x0AB768C90340657C`) itself gets no guard. A save made then may load as the other
lead.

To make a spawned ped drive or fly, see [DRIVING.md](DRIVING.md): the driving-style flags and pilot task arguments.

## Vehicle parts

Every look in this game is a part: the paint, window tint, neon, rims, liveries and body parts, and the performance
parts too. Each part is a 32-bit id from the game's part catalogue, and each sits in a slot.

| Function | What it does |
|---|---|
| `vh.vehicle_parts(vehicle) -> {id, ...}, full` | The parts the vehicle has now, read from the game. That covers the parts it came with, the ones bought in the game's shops and the ones added since. `full` is true for a list read from the game. It is false, with only the parts set through ViceMenu, when ViceHook can't read this game build's list. |
| `vh.add_part(vehicle, id) -> ok` | Puts a part on, replacing the part in its slot. `ok` is false when `id` is not a part of the game. |
| `vh.remove_part(vehicle, id) -> ok` | Takes a part off. `ok` is false only for an id of 0 or no vehicle. |
| `vh.session() -> n` | A number for this run of the game. It stays the same through "Reload Lua mods" and changes when the game starts again. Use it to do something once per run. |

- **Presets:** some looks are presets that stand for several parts. The paints, window tints and neon kits from
  ViceMenu's Looks page are presets. Adding one puts on the parts it stands for, and the list shows those parts, not
  the preset's id.
- **Copying a vehicle exactly:** `vh.add_part` takes every id in the list, the parts of presets included. To make a
  new vehicle of the same model match a list, take off the parts the list doesn't have with `vh.remove_part`, then add
  the list. A freshly spawned vehicle starts with its model's own parts, and its paint may be random. Garage
  ([examples/garage](https://github.com/0x000NULL/vicehook/tree/main/examples/garage) in ViceHook's repo) does exactly this.
- **Timing:** a part added shows a frame later. `vh.vehicle_parts` already lists it.
- **How it works:** [docs/research/vehicle-parts.md](https://github.com/0x000NULL/vicehook/blob/main/docs/research/vehicle-parts.md).
