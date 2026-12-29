# VISE's Luau scripts on ViceHook

How to run a `.luau` script written for VISE on ViceHook, and what such a script can and can't do here.
`ViceLuau.asi` runs it unchanged. It is in the zip since 0.17.0, and `install.bat` puts it in the mods folder.

Each script gets its own Luau VM and the same `vise` table it would get under VISE. The host is ViceHook's own code.
Only Luau itself comes from outside (Roblox's, MIT, see [NOTICE.md](../NOTICE.md)). To write a new mod, start with
[Lua](wiki/first-lua-mod.md) instead: it has more functions, the menu and an offline test.

## Installing a script

1. Put the `.luau` file in `scripts\` in the mods folder, next to `ViceLuau.asi`.
2. If it uses modules (`require("ui_kit")`), put them in `scripts\lib\`.
3. Start the game. `ViceHook.log` says `ViceLuau: Luau scripts: 3 of 3 running`, or why one didn't load.

A VISE package (a folder with `vise.mod.json`) goes in `packages\<id>\` in the mods folder, beside `scripts\`.
ViceLuau runs its `entry` after the plain scripts, in `load_order`, then id order. In it, `require("@/core")` reads the
package's own `scripts\lib\core.luau`, a plain `require` still reads `scripts\lib\`, `"@/assets/..."` names a file in
the package, and `vise.mod` gives its id, name, version and entry. A package needs `"schema": "vise.mod.v1"`, an id that
is its folder's name, and an entry that is a `.luau` file inside it. Without those it's left out, and the log says why. One under `packages\.disabled\` is off.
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
  Since 0.32.0, `get` gives a copy of a table: call `set` to store what you changed, and keep a big table in a local instead
  of getting it every frame.
  Since 0.31.0, a file there that isn't a JSON object is kept as `<script>.json.bad` and the store starts empty. One that
  can't be read, because another program has it open, is left as it is. Each `vise.storage` call is an error until then.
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
  the A, B, X and Y buttons), [phone tiles](#phone-tiles), the mission flag, and text labels (`text_set`,
  `text_clear`, `text_key`).
- VISE's own natives for labels (`VISE::_SET_TEXT_LABEL`, `_CLEAR_TEXT_LABEL`, `_GET_TEXT_LABEL`) and, since 0.19.0,
  for the time cycle (`VISE::_SET_TIMECYCLE_VAR_OVERRIDE`, `_CLEAR_TIMECYCLE_VAR_OVERRIDE`, `_GET_TIMECYCLE_VAR`).
- `vise.story` (the flow and the mission list), `vise.subtitle`, and `vise.anim`'s clips by dictionary.
- Since next: [pages in ViceMenu](#menu-pages) (`vise.menu`) and [your own pictures](#your-own-pictures) in the game's UI.
- Since 0.37.0: the game's [alert pages](#alert-pages), reading [the phone](#reading-the-phone), rows in the
  [pause menu and Settings](#pause-menu-and-settings-rows), [bone poses](#bone-poses), and
  [the wardrobe, the gun shop, weapons and add-on cars](#wardrobe-gun-shop-weapons-and-add-on-cars).

## Every function

These are the functions that do something here. The ones for [events](#events) and [phone tiles](#phone-tiles) have their
own parts below, and `vise.ini.read` is described above. Where a table says "nil and why", the second value is a short
text you can log.

### The script itself

| Function | What it does |
|---|---|
| `vise.log(text)` | Writes a line with your script's name to `ViceHook.log`. Text past 256 bytes is cut. |
| `vise.on_tick(fn)` | Runs `fn` every frame. It may wait. Up to 8 per script. |
| `vise.on_unload(fn)` | Runs `fn` when the script reloads or goes off. Up to 8 per script. |
| `vise.wait(ms)` | Waits 0 to 60000 milliseconds. Works only in an `on_tick` handler. `WAIT(ms)` is the same. |
| `vise.joaat(text)` | The game's hash of a name, as a number. |
| `vise.joaat_lit(text)` | The same, with upper and lower case kept. |
| `vise.mm3_64(text)` | The 64-bit hash (name64) of a name, as hex text. |
| `vise.version()` | A table: `version`, `abi_major`, `abi_minor` and `engine`, which is `"luau (ViceHook)"`. |
| `vise.platform()` | `"windows"`, or `"linux"` when the game runs under Wine or Proton. |
| `vise.stats()` | A table. `uptime_ms`, `scripts_loaded`, `active_listeners` and `active_timers` are real. The rest is always 0. |

### Reloads, exports and speed

| Function | What it does |
|---|---|
| `vise.hot.keep(fn)` | Runs `fn` when a reload replaces the script. What it returns goes to the new one. `nil` takes it off. |
| `vise.hot.take()` | What the script before the reload kept, once. After that, `nil`. |
| `vise.exports.provide(name, fn)` | Lets other scripts call `fn` by that name. An error if another script has the name. |
| `vise.exports.revoke(name)` | Takes one of your own back. False when it isn't yours. |
| `vise.exports.has(name)` | True if a script provides that name. |
| `vise.exports.list()` | A list of all the names. |
| `vise.exports.call(name, ...)` | Calls it and gives its results. Values go over as JSON. An error if no script provides the name. |
| `vise.perf.stats()` | A table. `scripts` lists each script's `name`, `total_ms`, `memory_kb`, `handlers` and `timers`. |
| `vise.perf.reset()` | Sets `total_ms` back to 0 for every script. |
| `vise.perf.now_ms()` | A clock in milliseconds, to time your own code with. |
| `vise.time.now()` | The date and time as one number, in seconds. |
| `vise.time.date(format, t)` | That number as text, with Luau's `os.date` formats. |
| `vise.time.clock()` | A clock in seconds, for measuring. |
| `vise.time.diff(a, b)` | The seconds between two times. |

### Natives and memory

| Function | What it does |
|---|---|
| `vise.native.available()` | Always true. |
| `vise.native.call(name, sig, ...)` | Calls a native, by name or `0x...` hash. `sig` has the types: `"h,b->v3"`. A wrong number of arguments is an error. |
| `vise.native.resolve(name)` | The hash of a native as hex text, or `nil`. |
| `vise.native.handle_valid(handle)` | True for a 16-byte handle that isn't all zeros. It doesn't check that the entity still exists. |
| `vise.memory.read(address, count)` | 1 to 4096 bytes as a buffer, or `nil` for a bad address. |
| `vise.memory.read_string(address)` | The text at that address, up to 4096 bytes, or `nil`. |

The types in a signature, with at most one after the `->`:

| Type | What it is |
|---|---|
| `i32`, `u32`, `f32` | A number. |
| `i64`, `u64` | A 64-bit number. A `u64` result is hex text. |
| `b` or `bool` | True or false. |
| `h` or `handle` | An entity handle. `nil` is no entity. |
| `v3` or `vec3` | Three numbers, not a table. |
| `str` or `string` | Text. A result can be `nil`. |
| `buf`, `buffer` or `sbuf` | A buffer the native reads or fills. |

### Keys and pad

A key is a code from 1 to 255 or a name like `"F7"`. Pad buttons go by either name, in any case: `A` or `CROSS`, `B` or
`CIRCLE`, `X` or `SQUARE`, `Y` or `TRIANGLE`, `LB` or `L1`, `RB` or `R1`, `LT` or `L2`, `RT` or `R2`, `LS` or `L3`, `RS` or `R3`,
`BACK`, `SELECT` or `SHARE`, `START`, `OPTIONS` or `MENU`, and `UP`, `DOWN`, `LEFT`, `RIGHT`, also with `DPAD_` in front.

| Function | What it does |
|---|---|
| `vise.input.is_down(key)` | True while the key is held. `vise.input.is_key_down(key)` is the same. |
| `vise.input.just_pressed(key)` | True in the frame the key goes down. |
| `vise.input.pad_connected()` | True if there is a pad. |
| `vise.input.pad_is_down(button)` | True while the button is held. A trigger counts from about a quarter of the way down. |
| `vise.input.pad_just_pressed(button)` | True in the frame the button goes down. |
| `vise.input.pad_axis(name)` | `LX`, `LY`, `RX` and `RY` go from -1 to 1, `LT` and `RT` from 0 to 1. A stick under 0.15 gives 0. |
| `vise.input.pad_type()` | `"xbox"`, `"dualsense"`, `"generic"` or `"none"`. |
| `vise.input.pad_name()` | A name you can show, or `nil` with no pad. |
| `vise.input.pad_backend()` | `"xinput"`, `"sdl3"` or `"none"`. |
| `vise.input.external_menu_open()` | Always false. |

### Timers, storage and sound

| Function | What it does |
|---|---|
| `vise.timer.after(ms, fn)` | Runs `fn` once, after that time. Returns an id. |
| `vise.timer.every(ms, fn)` | Runs `fn` again and again, `ms` apart. Returns an id. |
| `vise.timer.cancel(id)` | Stops one. False when there is none. |
| `vise.timer.clear()` | Stops all of this script's timers. Returns how many. |
| `vise.storage.get(key)` | The stored value, or `nil`. |
| `vise.storage.set(key, value)` | Stores it and saves. `nil` takes the key out. False if it can't be saved. |
| `vise.storage.remove(key)` | Takes a key out. True if it was there and the change is saved. |
| `vise.storage.clear()` | Takes everything out. |
| `vise.storage.keys()` | A sorted list of the keys. |
| `vise.audio.play(file)` | Plays a sound file at full volume. True or false. |
| `vise.audio.play_at(file, x, y, z, opts)` | Plays it at a place in the world. `opts` can have `volume` (0 to 1, normally 1) and `far` (normally 30). Returns an id or `nil`. |
| `vise.audio.move(id, x, y, z)` | Moves that sound. |
| `vise.audio.stop(id)` | Stops it. |
| `vise.audio.playing(id)` | True while it plays. |

A sound file is under `scripts`, or `"@/..."` in a package. A path with `..`, a drive or a slash in front is refused. A
script can only move and stop its own sounds.

### Drawing and windows

Places and sizes are in pixels, colours are four numbers from 0 to 1.

| Function | What it does |
|---|---|
| `vise.ui.available()` | Always true. |
| `vise.ui.on_hud(fn)` | Runs `fn` every frame, to draw in. |
| `vise.ui.on_menu(fn)` | The same, but only while ViceMenu or another menu that takes the input is open. Put your mod's settings here. |
| `vise.ui.viewport_size()` | The width and height of the picture. |
| `vise.ui.draw_rect(x, y, w, h, r, g, b, a)` | A filled box. |
| `vise.ui.draw_rect_outline(x, y, w, h, r, g, b, a, _, thickness)` | The outline of a box. The ninth value isn't used. |
| `vise.ui.draw_line(x1, y1, x2, y2, r, g, b, a, thickness)` | A line. |
| `vise.ui.draw_text(x, y, text, r, g, b, a, font)` | Text, 16 pixels high. `font` is an id from `load_font`, and you can leave it out. |
| `vise.ui.draw_image(file, x, y, w, h, _, _, _, alpha)` | A picture. Only the opacity is used, not the three colours before it. True or false. |
| `vise.ui.measure_text(text)` | The width and height of a text. |
| `vise.ui.draw_rect_gradient(x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1, direction)` | A box that goes from the first colour to the second. `direction` is 0 for left to right, 1 for top to bottom. True or false. Since 0.37.0. |
| `vise.ui.draw_text_px(x, y, text, size, r, g, b, a, weight, align)` | Text of any size up to 4096 pixels. `weight` is 0 normal, 1 semibold, 2 bold. `align` is 0 to start at `x`, 1 to centre on it, 2 to end there. Since 0.37.0. |
| `vise.ui.measure_text_px(text, size, weight)` | The width and height of that text, or 0 and 0 when it can't be measured. Since 0.37.0. |
| `vise.ui.draw_game_atlas(x, y, w, h, u0, v0, u1, v1, r, g, b, a)` | A part of the picture that `vise.gameui.game_atlas()` describes. An icon takes only the opacity, not the colour. True or false. Since 0.37.0. |
| `vise.ui.load_font(file)` | Loads a font. Returns an id or `nil`. |
| `vise.ui.push_clip_rect(x, y, w, h)` | Hides what is drawn outside this box, until `vise.ui.pop_clip_rect()`. |
| `vise.ui.canvas_create(w, h)` | A picture you fill yourself, 1 to 4096 pixels each way. Returns an id or `nil`. |
| `vise.ui.window(title, fn, opts)` | A window. `fn` puts the widgets in it. `opts` has `x`, `y` and `w`, normally 40, 40 and 320. |
| `vise.ui.text(text)` | A row of text. |
| `vise.ui.button(text)` | A button. True in the frame it is clicked. |
| `vise.ui.checkbox(label, on)` | Returns the new value, and true if it changed. |
| `vise.ui.slider_float(label, value, min, max)` | A slider. Returns the new value, and true if it changed. |
| `vise.ui.slider_int(label, value, min, max)` | The same with whole numbers. |
| `vise.ui.separator()` | A line between rows. |
| `vise.ui.same_line()` | Puts the next widget in the same row. |
| `vise.ui.push_color(target, r, g, b, a)` | Changes the colour of `"window_bg"`, `"text"`, `"button"` or `"title_bg"`. It takes `"button_hover"` and `"border"` too, but nothing is drawn with them. |
| `vise.ui.pop_color(count)` | Takes the last one back, or the last `count`. |

The widgets work only inside a `window`. Outside one they are an error. `vise.ui.push_font` and
`vise.ui.pop_font` do nothing, so give `draw_text` the font. What `vise.ui.canvas_update`, `vise.ui.canvas_draw` and
`vise.ui.canvas_destroy` take is in [Windows and canvases](#windows-and-canvases).

### Notices, prompts and labels

| Function | What it does |
|---|---|
| `vise.gameui.available()` | Always true. `vise.gameui.status()` is always `"ready"`, `vise.gameui.generation()` always 1. |
| `vise.gameui.notice(kind, title, text, _, seconds, answers)` | A message of the game's own. `kind` is `"toast"`, and anything else is a tip. It shows `text`, not `title`, for 5 seconds if you don't say. Returns an id, or false and why. |
| `vise.gameui.hud(kind, title, text, _, seconds, answers)` | The same with a number for the kind: 4 a tip, 7 a hint, which has a title, 11 a toast. Returns an id, or false and why. |
| `vise.gameui.hud_poll(id)` | Which answer was pressed, from 1, or 0. |
| `vise.gameui.cancel(id)` | Takes a tip down, and the answers of any notice. |
| `vise.gameui.prompt(text)` | A button prompt near the bottom. Returns an id, or false and why. |
| `vise.gameui.prompt_pressed(id)` | True when the player presses it. Ask every frame. |
| `vise.gameui.prompt_hide(id)` | Takes it down. |
| `vise.gameui.group(heading, choices)` | Up to four choices on A, B, X and Y. Returns an id, or false and why. |
| `vise.gameui.group_poll(id)` | Which one was pressed, from 1, or 0. A press closes the group. False and why when there is no such group. |
| `vise.gameui.group_close(id)` | Takes the choices down. |
| `vise.gameui.mission_flag()` | True during a mission. `nil` and why if the story can't be read. |
| `vise.gameui.text_key(text)` | Makes a text label for the text and returns its hash. `vise.gameui.text_key_release(hash)` takes it out. |
| `vise.gameui.text_set(hash, text)` | Sets the text of a label. |
| `vise.gameui.text_clear(hash)` | Takes your text off it again. |
| `vise.gameui.text_override(hash, text)` | The same as `text_set`. Since 0.37.0. |
| `vise.gameui.game_atlas()` | The game's own letters and icons as one picture: `width`, `height`, `fonts` and `icons`. `nil` and `"building"` until it is ready, so ask again. Since 0.37.0. |

`answers` is a list of up to four texts, and `hud_poll` tells which one was picked:

```luau
local id = vise.gameui.notice("tip", "", "Call a taxi?", nil, 10, { "Yes", "No" })
vise.on_tick(function()
    if id and vise.gameui.hud_poll(id) == 1 then
        vise.log("yes")
    end
end)
```

### Story, subtitles and animations

| Function | What it does |
|---|---|
| `vise.story.is_mission_active()` | True during a mission. `nil` and why if the story can't be read. |
| `vise.story.list_missions()` | A list of the missions, each with `hash`, `name`, `id` and `chapter`. |
| `vise.story.flow_status()` | A table: `running`, `ticking`, `busy` and `active`, the number of active nodes. |
| `vise.story.flow_is_running()` | True while the story flow runs. |
| `vise.story.flow_active_count()` | How many nodes are active. |
| `vise.story.flow_active_node(i)` | The hash of an active node, counted from 0. `nil` and why past the last one. |
| `vise.story.flow_pass_node(node)` | Passes an active node, as the end of a mission does. This is [`flow pass`](wiki/console-flow.md) of the console. It changes the story, so keep a copy of your save. |
| `vise.story.flow_refresh()` | Always true. There is nothing to refresh here. |
| `vise.story.run_flow(node)` | Starts nothing yet, even when it answers true. |
| `vise.subtitle.show(text, ms)` | A subtitle, 4000 milliseconds if you don't say. Returns an id, or `nil` and why. |
| `vise.subtitle.clear(id)` | Takes it down. |
| `vise.anim.hash(name)` | The hash of a dictionary or clip name. The other functions take the name or the hash. |
| `vise.anim.dict_exists(dict)` | True if the game has that dictionary. |
| `vise.anim.request_dict(dict)` | Asks for it. True once it is loaded, so call it again until then. |
| `vise.anim.has_dict_loaded(dict)` | True if it is loaded. |
| `vise.anim.release_dict(dict)` | Lets the game unload it. |
| `vise.anim.play(ped, dict, clip, opts)` | Plays a clip. `{ loop = true }` repeats it. Returns a table with `ok` and `status`. Call it again while `status` is `"loading"`. |
| `vise.anim.stop(ped)` | Stops everything the ped does. `vise.anim.stop(ped, dict, clip)` stops one clip. |
| `vise.anim.is_playing(entity, dict, clip)` | True while the clip plays. |
| `vise.anim.list_custom()` | The clip dictionaries that mods added or replaced, each with `name`, `path`, `hash32`, `str_index` and `addon`. `clips` is always empty, because ViceHook doesn't read them. Since 0.37.0. |

## Windows and canvases

Since 0.31.0, for this whole section.

- **A click goes to one widget.** It is the one under the mouse, in the window on top. A button that was already down
  when the window opened is not a click. Widgets are the size they are drawn, so a click beside a button does nothing.
  Buttons are as wide as their text. A window is known by its title or its place, so keep one of them the same from
  frame to frame. One that changes both every frame gets no clicks.
- **Buttons need a mouse you can aim.** larp's keyboard and mouse hide the cursor and pin it to the middle of the screen
  while you play. An `on_hud` window gets no clicks then, and takes no shots from the game. With a menu open there is a
  pointer, so put buttons in `on_menu`. A window there with no `x` starts on the right, beside ViceMenu.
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

## Events

`vise.events` is on ViceHook's event bus. So an event a Luau script sends also reaches every plugin and Lua mod, and a
Luau script hears theirs and [ViceHook's own](wiki/lua-timers-and-events.md).

| Function | What it does |
|---|---|
| `vise.events.on(name, fn)` | Runs `fn(payload)` for each event with that name. Returns an id. |
| `vise.events.off(id)` | Stops that one. Returns false when there is none. |
| `vise.events.emit(name, payload)` | Sends an event. Returns how many listeners the Luau scripts have for it. Plugins and Lua mods are not counted. |

This script sends one. Save it as `scripts\score_sender.luau`:

```luau
-- F7 adds a point and tells every mod
local points = 0

vise.on_tick(function()
    if vise.input.just_pressed("F7") then
        points += 1
        local heard = vise.events.emit("mymod:score", { points = points })
        vise.log("sent " .. points .. ", Luau listeners: " .. heard)
    end
end)
```

This one hears it. Save it as `scripts\score_board.luau`:

```luau
vise.events.on("mymod:score", function(v)
    if v then
        vise.gameui.notice("tip", "Score", "Points: " .. v.points)
    end
end)
```

A Lua mod hears the same event with this `main.lua`:

```lua
vh.on("mymod:score", function(_, v) vh.notify("Score: " .. v.points) end)
```

Press F7 in the game. Both messages come up, and `ViceHook.log` has the `sent` line. A plugin listens with
`eventSubscribe` and gets the payload as JSON text, here `{"points":1}`.

- A name is 1 to 128 letters, digits, `_`, `:`, `.` and `-`. Put your mod's name in front, so two mods don't use the
  same one.
- The payload is a table, text, a number or a boolean. It goes over as JSON, up to 32 KiB. With no payload, listeners
  get nil.
- Listeners run in a later frame, not inside `emit`. The script that sent the event hears it too if it listens.
- `on` takes a full name. The `"*"` that Lua mods have for every event doesn't work here.

## Radio stations

Since next. A station with a name and a picture on the radio wheel. It has no sound of its own.

| Function | What it does |
|---|---|
| `vise.gameui.radio.station_add(name, picture)` | Adds the station. Returns its number, or false and why. `picture` is the key of [your own picture](#your-own-pictures) or of one in the game. Without it the station has the picture of Symphony FM. |
| `vise.gameui.radio.tile_set(station, picture)` | Changes the picture of one of your stations. True, or false and why. |
| `vise.gameui.radio.station_remove(station)` | Takes one of your stations off. True, or false and `"not_found"`. |

- The same name again in the same script gives the same station.
- Your stations go when the script stops or reloads.
- For a station that plays your own music, use a Lua mod: [your own radio station](wiki/lua-animation-and-sound.md#your-own-radio-station).
- This is tested without the game, not in it yet.

## The game's texture dictionaries

Since next. `vise.gameui.texture_set(key)` loads one of the game's texture dictionaries and holds it for your script. `key`
is the name64 of its name. Give it as text (`"0x..."`), as `vise.mm3_64` gives it. A number that big gets rounded, and then
the game doesn't find the dictionary.

- It returns true when the dictionary is loaded, and false while it loads. Ask again on a later frame.
- A dictionary the game had loaded already gives true, but your script doesn't hold it. The game can let it go at any time, so
  ask again before you use it. `texture_set_release` gives false and `"not_found"` for it.
- It returns nil and `"not_found"` when the game has no such dictionary, and nil and `"invalid_arg"` for what isn't a key
  or is the key of your own picture.
- All scripts together can hold 32. The next one gives nil and `"out_of_memory"`.
- `vise.gameui.texture_set_release(key)` lets it go. The game gets it back when no script holds it. This also happens when
  the script stops or reloads.
- This is tested without the game, not in it yet.

## Values for a ped's animations

Since next. The game's animation graphs read values that are stored on a ped. `vise.anim.graph` sets and reads those.

| Function | What it does |
|---|---|
| `vise.anim.graph.set_bool`, `vise.anim.graph.set_float`, `vise.anim.graph.set_int`, `vise.anim.graph.set_hash` | `(ped, key, value, scope)`. Sets the value. True, or false when `ped` isn't a ped that is there. `key` is a name or its hash. `scope` is -1 when you leave it out. |
| `vise.anim.graph.get_bool`, `vise.anim.graph.get_float`, `vise.anim.graph.get_int`, `vise.anim.graph.get_hash` | `(ped, key)`. Reads it back, or gives false. |

- The rest of `vise.anim.graph` does nothing yet: `list` is empty, `vise.anim.graph.info` gives nil, and `has`, `send_signal`,
  `trigger_event` and `request_transition` give false.

## Your own pictures

Since next. A picture from a file, or from pixels your script makes, for the places where the game's UI shows a picture. You
don't need an archive or a texture dictionary for it.

| Function | What it does |
|---|---|
| `vise.gameui.picture_load(path, name)` | Loads a PNG, a JPEG or another picture Windows can read. `path` is under the scripts folder, or starts with `@/` for the package's own folder. Returns the picture's key as text, or false and why. Without a `name` it's the script's name, a slash and the path. |
| `vise.gameui.picture_rgba(name, w, h, pixels)` | The same from pixels, 4 bytes each: red, green, blue and alpha. `pixels` is a buffer or a string. |
| `vise.gameui.picture_release(key)` | Lets one of your pictures go. True, or false and why. |
| `vise.gameui.picture_bind(asset, key)` | Shows your picture where the game shows its own picture `asset`, a name64. With `nil` for `key` the game's picture is back. True, or false and why. |

```luau
-- a phone tile with a picture of your own
local icon, why = vise.gameui.picture_load("mymod/icon.png", "mymod_icon")
if not icon then
    vise.log("no picture: " .. why)
    return
end
local tile = vise.gameui.phone.app_add("mymod_app", nil, icon)

vise.on_unload(function()
    if tile then
        vise.gameui.phone.app_remove(tile)
    end
end)
```

- The key is the name64 of the name, the same as `vise.mm3_64(name)`. Put your mod's name in front, because all mods share
  the names. The last script that loads a name has it.
- A side is 1 to 4096 pixels. The game's phone icons are 128 x 128.
- The same name again replaces the picture. What is on screen already changes when the game makes that screen again.
- Your pictures and binds go when the script stops or reloads.
- This is tested without the game, not in it yet.

## Phone tiles

`vise.gameui.phone` puts a tile of your own on the home screen of the in-game phone, after the game's tiles.

| Function | What it does |
|---|---|
| `vise.gameui.phone.app_add(name, label, icon)` | Adds the tile. Returns its id, or false and `"the phone took no tile"`. `name` is any name no game app has. `icon` is the name64 of a texture, as `vise.mm3_64` gives it, or the key of [your own picture](#your-own-pictures). ViceHook doesn't use `label`. |
| `vise.gameui.phone.app_remove(id)` | Takes it off. Returns false when there is none. |
| `vise.gameui.phone.app_poll(id)` | How many times the phone has shown the tile, or false and `"no such tile"`. |

```luau
-- a tile with the game's grey placeholder icon
local tile, why = vise.gameui.phone.app_add("mymod_app", nil, vise.mm3_64("APP_ICON_DEFAULT"))
if not tile then
    vise.log("no tile: " .. why)
    return
end

vise.on_unload(function()
    vise.gameui.phone.app_remove(tile)
end)
```

- Take your tile off in `vise.on_unload`, as above. ViceHook doesn't do it for a Luau script that reloads or goes off.
- 14 added tiles fit (6 before 0.29.0), counted over every mod. The next one is refused.
- The game doesn't name the tile and opens nothing when the player picks it. The calls for that aren't in ViceLuau yet.
  A Lua mod can draw the name and a screen with [`vh.phone`](wiki/lua-hud-and-phone.md#add-an-app-to-the-phone).

### The phone's screen

Since next. Tested without the game, not in it yet.

`vise.gameui.phone.overlay_set(token, on, label)` says that your script draws over the phone's screen now, so other scripts can
see it in `screen_state()`. `token` is a number of your own, not 0. With `on` false it lets go. It returns true, or false and why.

- `overlay_set` draws nothing, and it doesn't stop the player from turning the home pages.
- There is one such claim for all scripts, and the last one has it. It ends when the phone closes or the script stops.

### Reading the phone

Since 0.37.0. Each gives false and why when it can't tell.

| Function | What it does |
|---|---|
| `vise.gameui.phone.is_open()` | True while the phone is open. |
| `vise.gameui.phone.home_apps()` | The game's own tiles, each with `id`, `slot` (from 0) and `custom`. The phone has to have been open once. `label_hash` is always 0 and `locked` always false. |
| `vise.gameui.phone.unlocked_apps()` | The same list: the game shows only unlocked apps there. |
| `vise.gameui.phone.selected_app()` | The tile that was picked last. `slot` is -1 for a tile that isn't the game's. |
| `vise.gameui.phone.app_dot(id, on)` | Puts the red dot on a tile a mod added, or takes it off. The game's own tiles give false and `"no such tile"`. The dot stays when the script stops, for as long as the tile does. |
| `vise.gameui.phone.messages()` | The messages of every thread, each with `slot`, `message_hash`, `thread_hash` and `state`. `state` is the game's own flags. |
| `vise.gameui.phone.call_state()` | A table: `state` is `"idle"`, `"ringing"`, `"connected"` or `"ended"`, and there are `is_on_call` and `active_id`. `can_launch`, `applied` and `screen_registered` are always false. |
| `vise.gameui.phone.screen_state()` | A table: `home_active`, `focused_app_id`, `focused_slot` and `focused_app_kind` (`"stock_app"`, `"vise_app"` or `"none"`), and the counters. `overlay_token` and `overlay_label` are what a script gave `overlay_set` (since next), or 0 and an empty text. |
| `vise.gameui.phone.reminders()` | Always false and `"not_supported"`. |

## Alert pages

The game's own full-screen page with a title, a text and buttons. Since 0.37.0.

| Function | What it does |
|---|---|
| `vise.gameui.page(title, body, buttons)` | Opens a page with 1 to 4 buttons, on A, B, X and Y. Returns a handle, or false and why. The priority and background VISE takes after these aren't used. |
| `vise.gameui.page_poll(handle)` | The button that was pressed since you last asked, from 1, or 0. |
| `vise.gameui.page_update(handle, title, body, buttons)` | Changes the page. A `nil` title or `nil` buttons keep what is there. |
| `vise.gameui.page_close(handle)` | Closes it. |

```luau
local page = vise.gameui.page("Race", "Start the race now?", { "Start", "Not now" })
vise.on_tick(function()
    if not page then return end
    local pressed = vise.gameui.page_poll(page)
    if pressed ~= 0 then
        vise.log(pressed == 1 and "start" or "not now")
        vise.gameui.page_close(page)
        page = nil
    end
end)
```

- A press takes the page off the screen. `page_update` shows it again.
- The title is up to 127 bytes, the text up to 4095 and a button up to 63, on one line.
- A script can have 4 pages at once. They close when the script stops.

## Pause menu and Settings rows

Since 0.37.0.

| Function | What it does |
|---|---|
| `vise.gameui.pause.row_add(label)` | A row in the pause menu. Picking it opens a page with that label, and your script isn't told. Returns an id, or false and why. |
| `vise.gameui.pause.row_remove(id)` | Takes it out. |
| `vise.gameui.settings.section_add(label)` | A tab of your own in Settings. Returns an id, or false and why. |
| `vise.gameui.settings.section_remove(id)` | Takes the tab out, with its rows. |
| `vise.gameui.settings.row_add(section, label, "bool", value, fn)` | A row in your tab. Each pick turns the value around and calls `fn` with the new one. Returns an id, or false and why. |
| `vise.gameui.settings.row_remove(id)` | Takes it out. |

`"bool"` is the only kind of row. The row doesn't show if it's on or off, so tell the player in a notice.
ViceHook doesn't keep the value either: save it with `vise.storage`. Rows and tabs go when the script stops.

## Menu pages

Since next. A script can have its own pages in ViceMenu, under **Plugins**.

| Function | What it does |
|---|---|
| `vise.menu.sync(json)` | Makes the script's pages what the JSON text says. True, or false and why. |
| `vise.menu.poll_cmd()` | The last thing the player used on those pages, as JSON text, or `nil` if there was none yet. |

```luau
local god = false
local last

local function sync()
    local ok, why = vise.menu.sync(string.format([[
        {"menus": [{"id": "my_mod", "title": "My mod", "items": [
            {"id": "god", "label": "God mode", "type": "toggle", "value": %s},
            {"id": "heal", "label": "Heal me", "type": "action"}
        ]}]}]], tostring(god)))
    if not ok then
        vise.log(why)
    end
end

sync()
vise.on_tick(function()
    local cmd = vise.menu.poll_cmd()
    if not cmd or cmd == last then
        return
    end
    last = cmd
    local item = string.match(cmd, '"item_id":"([^"]*)"')
    if item == "god" then
        god = string.find(cmd, '"value":true', 1, true) ~= nil
    end
    vise.log(item .. " was used")
end)
```

What `poll_cmd` gives looks like this:

```json
{"session":"81234","seq":3,"menu_id":"my_mod","item_id":"god","type":"toggle","value":true}
```

- Luau has no JSON functions of its own here, so the example puts the text together itself.
- `seq` goes up with each use. `poll_cmd` gives the same text until the next one, so compare it with the last text you
  handled.
- A switch the player used keeps the player's value, whatever `sync` says, until the script calls `poll_cmd`.
- Only the last use is kept. Ask every frame, or a quick second press hides the first.
- A script gets only the uses of its own pages.
- `sync` replaces the whole list. A menu you leave out goes away, and `'{"menus":[]}'` takes out all of them. If nothing
  changed, the page stays as it is.
- A new title makes a new page. A player who has the old one open sees that it's gone.
- `type` is `"toggle"` or `"action"`. There are no sliders or lists, and descriptions aren't shown.
- An `id` keeps its letters, digits, `_`, `-` and `.`, at most 64. A title or a label is cut at 80 bytes.
- A script can have 64 menus with 500 items each, in at most 256 KiB of JSON. A `null` in a list isn't
  allowed. If the list breaks a rule, `sync` answers false and why, and ViceHook.log says it too.
- The pages go when the script stops.

## Bone poses

`vise.anim.pose` turns, moves and resizes a ped's bones on top of the animation that plays. Since 0.37.0.

| Function | What it does |
|---|---|
| `vise.anim.pose.set(ped, bone, pose)` | Poses one bone. True, or false and why. |
| `vise.anim.pose.set_many(ped, poses, options)` | Up to 512 bones at once. `poses` is `{ skel_head = {...} }` or a list of `{ bone = "skel_head", ... }`. |
| `vise.anim.pose.clear(ped, bone)` | Gives that bone back. Without `bone`, all that this script posed on the ped. |
| `vise.anim.pose.clear_all()` | Gives back every bone this script posed. |
| `vise.anim.pose.is_available()` | False on a game version where ViceHook can't do it. |

```luau
local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
local ok, why = vise.anim.pose.set(me, "skel_head", { scale = 1.5, ttl = 5000 }) -- a big head for 5 seconds
if not ok then
    vise.log(why)
end
```

A pose has at least one of these three:

- `rot`: the turn, a quaternion `{ x, y, z, w }` by name.
- `pos`: the move in metres, `{ x, y, z }` by name or a vector. At most 1 m each way.
- `scale`: one number or `{ x, y, z }`, from 0.1 to 4.

It can also have `weight`, from 0 to 1, for a part of the pose, and `ttl`, the milliseconds until the bone goes back. For
`set_many` they can be in `options`. All bones of one call share them.

- `ped` is the 16-byte handle a native gives, its 32 hex digits, or `{ lo = , hi = }`. An address is refused.
- `bone` is a name, or 0 for the root. Other numbers are refused.
- A new pose replaces the whole old one of that bone.
- `additive = false` is refused, because a pose always goes on top of the animation here.
- Bones go back when the script stops.

## Wardrobe, gun shop, weapons and add-on cars

Since 0.37.0. An item or a weapon is a name or its hash.

| Function | What it does |
|---|---|
| `vise.wardrobe.count(ped)` | How many clothes are in the wardrobe. Without `ped` it's the player's. `nil` and why if it can't be read. |
| `vise.wardrobe.get(ped, i)` | The hash of one of them, counted from 0. `vise.wardrobe.get(i)` is the player's. |
| `vise.wardrobe.has(item, ped)` | True if it's in there. |
| `vise.shop.is_available()` | True once the gun shop's list is loaded. |
| `vise.shop.add_item(item, { category = c })` | Puts an item in the gun shop's list. The category is needed unless it is listed already. A price or a filter is refused. True, or false and why. We haven't seen an added item on the counter yet. |
| `vise.shop.remove_item(item)` | Takes out an item this script put in. The game's own stay. |
| `vise.shop.clear()` | Takes out everything this script put in. That happens too when the script stops. |
| `vise.weapon.is_available()` | True once the list of weapons is there. The first ask starts it, and it takes a few seconds. |
| `vise.weapon.catalog()` | A table: `available`, `count` and `weapons`, each with `hash`, `group_hash` and `default_ammo`. `ammo_slots` is empty. |
| `vise.weapon.find(weapon)` | One of them, or `nil` and why. |
| `vise.weapon.default_ammo(weapon)` | The hash of its ammo, or `nil` and why. |
| `vise.weapon.ammo_catalog()` | Always empty for now, with `available` false. |
| `vise.vehicle_addons.list()` | The cars that mods added, each with `id`, `name`, `model` and `hash`. `maker`, `category` and `path` are empty. |
| `vise.vehicle_addons.has(car)` | True if a mod added it. `car` is the model, the name or the hash. |

## What isn't here yet

These are there, so a script loads, but they do nothing: your own map icons, opening a phone app, map
styles, phone contacts, sending messages and making calls, adding clothes to the wardrobe, new weapons
(`vise.weapon.register`), spawn rules, and signals and events for AnimGraphs.

Most of them answer false or nil and `"not in ViceHook yet"`. Some give no reason: they answer only false, nil, 0 or an
empty list, as `vise.anim.graph.list` does. A script that checks the answer keeps working.

The first time a script calls one that answers `"not in ViceHook yet"`, ViceHook.log says so with its name, such as
`vise.gameui.map.style_add`. A script that calls it again gets the same answer without another line.

Two things are an error instead. If the script doesn't catch it with `pcall`, ViceLuau turns the script off and says so in
a notice and in ViceHook.log. If it happens while the script loads, the script isn't loaded, and only ViceHook.log says so.

- A call to any `VISE::_...` native other than the six under [What works](#what-works). The error is
  `vise.native.call: no native VISE::_... here`. `vise.native.available()` is always true, so it can't tell you.
- Anything in `vise.item`, because that table isn't there.

`vise.native.interface_call` isn't in ViceHook on purpose, because a wrong slot crashes the game. Plugins can do that in C.

## Limits

- 256 KiB of source per script file. A bigger one doesn't load, and the log says `over the 256 KiB source limit`.
- 16 MB of memory per script, and a call that runs too long (an endless loop) turns that script off alone.
- A value that is copied as JSON (through an export, an event or `vise.storage`) can be at most 16 MB as JSON. Past it
  is an error the script can catch with `pcall`. A table used in many places counts each time. An event has a
  smaller limit of its own, 32 KiB, and so does `vise.storage`. Since 0.31.0.
- A call to an export runs on what is left of the caller's instructions, and at most 32 calls to exports can run inside
  each other. Since 0.31.0.
- `vise.storage` holds up to 64 KiB of JSON for each script. A `set`, `remove` or `clear` that can't be saved gives `false`
  and keeps what was there. Since 0.31.0. Up to 0.31.0, `vise.storage.get` gives the store's own table. Change a copy of it:
  if the store gets too big that way, a `set` gives `false` while it is still too big. Make it smaller with `remove`,
  `clear` or a smaller value, or reload the script.
- `require` loads only `scripts\lib\<name>.luau`, and `"@/..."` files inside a package.
- Up to 8 tick handlers, 8 unload handlers, 64 event listeners and 256 timers per script.
