# ViceMenu Lua API

The Lua guide moved to the wiki. Start at [Your first Lua mod](wiki/first-lua-mod.md) if you are new, or at [Lua mods: folder, manifest and limits](wiki/lua-basics.md).

## Without ViceMenu

`ViceLua.asi` runs the same mods on its own: [Without ViceMenu](wiki/lua-basics.md#without-vicemenu).

## The sandbox

Which parts of Lua a mod gets: [What a mod can use](wiki/lua-basics.md#what-a-mod-can-use).

## manifest.ini

Name, version and what the mod needs: [manifest.ini](wiki/lua-basics.md#manifestini).

## Values

Entities, vectors, model keys and buttons: [Values](wiki/lua-basics.md#values).

## Natives

Call the game's own functions: [Call the game from Lua](wiki/lua-natives.md).

### `vh.native(name, ...) -> result`

By name: [Functions](wiki/lua-natives.md#functions) and [Types](wiki/lua-natives.md#types).

### `vh.native(id, ...)`

By number: [Call a native by id](wiki/lua-natives.md#call-a-native-by-id).

#### Example: Jason's and Lucia's body

Now `vh.ped_body` and `vh.ped_body_set` do this: [Clothes and body](wiki/lua-game.md#clothes-and-body). The sample with a buffer is under [Buffers](wiki/lua-natives.md#buffers).

### `vh.buffer(size) -> buffer`

Memory for a native that fills in a pointer: [Buffers](wiki/lua-natives.md#buffers).

### The API level and hashes

`vh.api` and `vh.has`: [About the mod and the machine](wiki/lua-basics.md#about-the-mod-and-the-machine). `vh.joaat`: [Hashes](wiki/lua-natives.md#hashes).

## Menu

[Menu pages in Lua](wiki/lua-menu.md).

### `vh.page(title, kind) -> page`

Actions, switches, choices, links and info rows: [Pages](wiki/lua-menu.md#pages).

### `vh.back()`

Close the page that's open: [Pages](wiki/lua-menu.md#pages).

### `vh.ask_text(title, start, fn)`

A text box in the menu: [Ask for a text](wiki/lua-menu.md#ask-for-a-text).

### `vh.asking() -> true/false`

Since next. True while the name page a mod asked for is open, and in the frame it closes. It is the same for every
mod. The keys and the pad are for that page then, so a mod that reads them itself skips the frame:
`if vh.asking() then return end`. Always false where nothing shows the page (ViceLua without ViceMenu).

## Hotkeys and frames

[Keys, the pad and the mouse in a Lua mod](wiki/lua-keys-and-frames.md).

### `vh.hotkey(key, fn)`

Key names: [Hotkeys](wiki/lua-keys-and-frames.md#hotkeys).

### `vh.on_frame(fn)`

[Every frame](wiki/lua-keys-and-frames.md#every-frame).

### `vh.on_unload(fn)`

[Clean up when the mod closes](wiki/lua-modules.md#clean-up-when-the-mod-closes).

## Drawing

Text, shapes, pictures, fonts and layers: [Draw on the screen from a Lua mod](wiki/lua-drawing.md).

## Input

Held keys, the pad, the mouse, and keeping input from the game: [Functions](wiki/lua-keys-and-frames.md#functions).

## Widgets

[Windows with buttons and sliders in a Lua mod](wiki/lua-widgets.md).

## Settings

A settings page from one table: [Settings](wiki/lua-settings-and-files.md#settings).

## Timers and waiting

`vh.after`, `vh.every` and `vh.wait`: [Timers](wiki/lua-timers-and-events.md#timers).

## Events

The table of events is under [Events](wiki/lua-timers-and-events.md#events). Sending your own is under [Send events between mods](wiki/lua-timers-and-events.md#send-events-between-mods-the-event-bus).

## JSON

[JSON](wiki/lua-settings-and-files.md#json).

## Storage

Values that stay after a restart: [Store](wiki/lua-settings-and-files.md#store).

## Game features

Markers, weapons, clothes, items and the story: [Map markers, weapons, clothes and story in a Lua mod](wiki/lua-game.md).

## The phone: its pictures, and opening an app

[Swap the phone's icons and wallpaper](wiki/lua-hud-and-phone.md#swap-the-phones-icons-and-wallpaper) and [Open one of the phone's apps](wiki/lua-hud-and-phone.md#open-one-of-the-phones-apps).

## Animations

Clips from the game: [Play an animation](wiki/lua-animation-and-sound.md#play-an-animation). Bones: [Turn, move or grow a bone](wiki/lua-animation-and-sound.md#turn-move-or-grow-a-bone).

## Sound

Files from your mod's folder: [Play a sound at a place](wiki/lua-animation-and-sound.md#play-a-sound-at-a-place).

## The game's HUD

Objectives, hints, prompts and toasts: [Messages on the HUD](wiki/lua-hud-and-phone.md#messages-on-the-hud).

## Editing a mod while the game runs

Reload on save, and `vh.keep`: [Editing a mod while the game runs](wiki/lua-modules.md#editing-a-mod-while-the-game-runs).

## Modules and other mods

`require`, `vh.exports` and `vh.import`: [Split a mod into files](wiki/lua-modules.md#split-a-mod-into-files) and [Offer functions to other mods](wiki/lua-modules.md#offer-functions-to-other-mods).

## Missions

[Missions](wiki/lua-modules.md#missions).

## Drawing in the world

`require("debugdraw")`: [Draw in the world](wiki/lua-drawing.md#draw-in-the-world).

## Getting a ped or a car somewhere

Since next. `require("nav")` sends a ped on foot, or a ped with its car, to a place, and tells you when it is there or why it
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

Since next. `require("hudkit")` makes the pieces a mod's HUD usually needs: labels, bars, timers, checklists, short messages and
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

Since next. `require("npc")` spawns peds that take orders, and tells you when one dies, arrives or gets near the player. It removes them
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

`vh.notify` and `vh.log`: [Messages and the log](wiki/lua-basics.md#messages-and-the-log).

## Files

Read and write in your mod's folder: [Files](wiki/lua-settings-and-files.md#files).

## Spawning and models

[Spawn cars, people and objects from a Lua mod](wiki/lua-spawning.md).

## Vehicle parts

Parts, and also paint, the plate and the wheels: [Change a car from a Lua mod](wiki/lua-vehicles.md).
