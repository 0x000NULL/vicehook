# VISE's Luau scripts on ViceHook

Since 0.17.0 the zip has `ViceLuau.asi`. It runs the `.luau` scripts written for VISE, unchanged, on ViceHook. Each
script gets its own Luau VM and the same `vise` table it would get under VISE. The host is ViceHook's own code; only
Luau itself comes from outside (Roblox's, MIT, see [NOTICE.md](../NOTICE.md)).

## Installing a script

1. Put the `.luau` file in `scripts\` in the mods folder, next to `ViceLuau.asi`.
2. If it uses modules (`require("ui_kit")`), put them in `scripts\lib\`.
3. Start the game. `ViceHook.log` says `ViceLuau: Luau scripts: 3 of 3 running`, or why one didn't load.

A VISE package (a folder with `vise.mod.json`) goes in `packages\<id>\` in the mods folder, beside `scripts\`.
ViceLuau runs its `entry` after the plain scripts, in `load_order`, then id order. In it, `require("@/core")` reads the
package's own `scripts\lib\core.luau`, a plain `require` still reads `scripts\lib\`, `"@/assets/..."` names a file in
the package, and `vise.mod` gives its id, name, version and entry. A package whose id isn't its folder's name, or whose
entry isn't a `.luau` file inside it, is left out, and the log says why. One under `packages\.disabled\` is off.
`install.bat -Mod` puts both kinds in place ([PACKAGE.md](PACKAGE.md)). Since 0.28.1.

Save the file while the game runs and it reloads by itself. An edit that doesn't load leaves the script off, and the
log says why. Lua mods (`scripts\<mod>\main.lua`) and Luau scripts (`scripts\*.luau`) share the folder and don't get
in each other's way.

## What works

- `vise.log`, `on_tick` with `vise.wait`/`WAIT`, `on_unload`, `joaat`, `joaat_lit`, `mm3_64`, `version`, `platform`,
  `stats`, `vise.time`, `vise.perf`, `vise.hot.keep` and `take` through a reload, `vise.exports` between scripts.
- `vise.native.call` with the signature strings (`"h,b->v3"` and the rest), by name, by `0x...` hash, `resolve`,
  `handle_valid`. Handles are 16-byte strings and a `v3` is three numbers, in and out. Since 0.31.0, a `buf` reaches the
  native on a 16-byte boundary, as a copy that comes back after the call. Put vectors at offsets that divide by 16.
  To delete an entity, make sure it's there, make it a mission entity, then pass its handle as a `buf`. Don't do it to
  the player's own ped or the car they're using.

  ```lua
  if vise.native.call("ENTITY::DOES_ENTITY_EXIST", "h->b", car) then
    vise.native.call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", car, true, true)
    vise.native.call("ENTITY::DELETE_ENTITY", "buf->", buffer.fromstring(car))
  end
  ```
- `vise.memory.read` and `read_string`, checked, so a bad address gives nil.
- `vise.input`: keys by code or name, the pad's buttons by Xbox or PlayStation names, sticks, triggers, pad type.
- `vise.events` (on ViceHook's event bus, so plugins and Lua mods hear them too; an emit with no payload sends `null`),
  `vise.timer`, `vise.storage` (kept in `scripts\.data\<script>.json`).
  Since next, `get` gives a copy of a table: call `set` to store what you changed, and keep a big table in a local instead
  of getting it every frame.
  Since 0.31.0, a file there that isn't a JSON object is kept as `<script>.json.bad` and the store starts empty. One that can't
  be read (another program has it open) is left as it is: each `vise.storage` call is an error until it can be read.
- `vise.ini.read("mymod.ini")`, ViceHook's own, not VISE's. It reads an `.ini` in your mod's folder: the package's
  folder, or `scripts` for a plain script. You get `t.Section.key`, always as text, so use `tonumber` for a number.
  Keys above the first `[Section]` are in `t[""]`. Names match by exact case, and the last of two equal keys wins.
  Lines that start with `;` or `#` are comments, and one can follow a `[Section]` if it
  doesn't end in `]`. A missing file or one over 8 MB gives
  `nil` and why. A path out of the folder or a Windows device name like `con.ini` is an error. Since 0.31.0.
- `vise.audio`: `play`, `play_at`, `move`, `stop`, `playing`. ViceHook hears from the game camera, so `listener`
  does nothing.
- `vise.ui`: drawing in pixels with colours from 0 to 1 (`draw_rect`, `draw_text`, `draw_line`, `draw_image`,
  `draw_rect_outline`, clip boxes, `canvas_*`, `load_font`, `measure_text`, `viewport_size`), and simple windows
  of rows (`window`, `text`, `button`, `checkbox`, `slider_float`, `slider_int`, `separator`, `same_line`, colours) used
  with the mouse. More about both is [below](#windows-and-canvases).
- `vise.gameui`: notices, the HUD message types, prompts, choices (`group` and a message's answers, up to four, on
  the A, B, X and Y buttons), phone tiles, the mission flag, text labels (`text_set`,
  `text_clear`, `text_key`), and the `VISE::_SET_TEXT_LABEL`, `_CLEAR_TEXT_LABEL` and `_GET_TEXT_LABEL` natives.
- `vise.story` (the flow and the mission list), `vise.subtitle`, and `vise.anim`'s clips by dictionary.

## Windows and canvases

Since 0.31.0, for this whole section.

- **A click goes to one widget.** It is the one under the mouse, in the window on top. A button that was already down
  when the window opened is not a click. Widgets are the size they are drawn, so a click beside a button does nothing.
  Buttons are as wide as their text. A window is known by its title or its place, so keep one of them the same from
  frame to frame. One that changes both every frame gets no clicks.
- **A slider follows the mouse** from the press on it until you let go, also past its ends.
- **The game doesn't get the mouse buttons or the wheel** while the mouse is on a window that has a button, checkbox or slider. A window
  with only text lets clicks through.
- **`same_line()`** puts the next widget to the right of the last one, in the same row. If it doesn't fit there, it gets a
  new row. Twice in a row is the same as once, and before the first widget it does nothing.
  If your script skips a widget, `same_line` goes by the last one that was drawn. So put the `same_line` inside the same
  `if` as the widget it belongs to, or the next widget ends up beside an older one.
- **Colours and clip boxes** you leave pushed are put back after each call of your script. What a clip box hides can't be
  clicked.
- **`canvas_update(id, buffer, stride)`** takes RGBA8 rows of the canvas's own size. `stride` is the bytes from one row to
  the next. Leave it out when there is no gap. It gives `false` if the buffer is too small or the canvas isn't yours.
- **`canvas_draw(id, x, y, w, h, r, g, b, a)`** uses only `a`, the opacity. ViceHook has no tint for an image yet.
- **`canvas_destroy(id)`** gives the canvas back. The canvases of a script that stops are given back too.

## What isn't here yet

These are there, so a script loads, but they answer false (or nil) and `"not in ViceHook yet"`: VISE's own menu
bridge (`vise.menu`), alert pages, game UI pictures, phone screens past the
tiles, pause and settings rows, radio stations, map styles, the wardrobe, the gun shop, spawn rules, AnimGraphs, bone
poses, custom animations, and VISE's other built-in `VISE::_...` natives. Most of them come with
ViceHook's own features as those land; a script that checks the answer keeps working. `native.interface_call`
isn't in ViceHook on purpose: a wrong slot crashes the game. Plugins can do that in C.

## Limits

- 16 MB of memory per script, and a call that runs too long (an endless loop) turns that script off alone.
- A value that is copied as JSON (through an export, an event or `vise.storage`) can be at most 16 MB as JSON. Past it
  is an error the script can catch with `pcall`. A table used in many places counts each time. An event has a
  smaller limit of its own, 32 KiB, and so does `vise.storage`. Since 0.31.0.
- A call to an export runs on what is left of the caller's instructions, and at most 32 calls to exports can run inside
  each other. Since 0.31.0.
- `vise.storage` holds up to 64 KiB of JSON for each script. A `set`, `remove` or `clear` that can't be saved gives `false`
  and keeps what was there. Since 0.31.0. Change a copy of the table `vise.storage.get` gives you, not the table itself:
  if the store gets too big that way, a `set` gives `false` while it is still too big. Make it smaller with `remove`,
  `clear` or a smaller value, or reload the script.
- `require` loads only `scripts\lib\<name>.luau`.
- Up to 8 tick handlers, 8 unload handlers, 64 event listeners and 256 timers per script.
