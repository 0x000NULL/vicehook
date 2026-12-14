# An app on the in-game phone: what is known, two experiments, and a proposal

Status (2026-12-13): **notes and a proposal, no code.** Nothing here was tried in game yet, and nothing was read
from the game executable. Sections 2 and 3 are experiments to run with the console and the tracer; section 4 is what
their results decide; section 5 is a proposed export that ViceHook can't implement today, because it needs a hook
ViceHook does not have.

## 1. How it is done on PS5

[FruitBasket](https://github.com/hadobedo/FruitBasket) (PS5, GPL-3.0) adds apps to the game's phone. Its
`docs/internals.md` describes the mechanism; in short:

- **Screens are UI files.** It replaces four of the phone's UI files as the game loads them: the phone's launcher
  (a new flow state for the app's screen), the home screen (a name label, hotkeys), the app tile (the icon) and an
  unused developer app screen, which becomes the app's own screen.
- **The home screen entry** is a list item it creates in the game's memory and appends to the home screen's app list
  each time the phone opens.
- **Buttons out:** a button on a screen posts an event on the UI channel `CELLPHONE` carrying the hash of the
  button's name. It copies those events where the game's code handles them.
- **Values in:** a screen binds to values of model objects. It writes a value into the object and sends the game's
  own "field changed" notice, and the bound label or switch follows.
- All of it rests on hooks at fixed places in the PS5 executable.

**Licence:** FruitBasket is GPL-3.0 and ViceHook is MIT. This note retells the mechanism from its documentation;
none of its code, edit programs, names lists or data may be copied into this repository, here or later.

What ViceHook has today: natives by id, the tracer, the overlay. It has no hook where UI files load, no way to make
the game's UI objects, and no knowledge of the UI file format.

## 2. Experiment: the UI event natives

`sdk/inc/natives.h` has `EVENTS_UI_IS_PENDING` `0x9C0D08DD9812A586` (hash -> bool), `EVENTS_UI_PEEK_MESSAGE`
`0x0D8086C86FDC8EFC` (hash, pointer -> bool) and `EVENTS_UI_POP_MESSAGE` `0x0B7137C67175DC96` (hash), all three
`guide-order-conflict`: the names may be on the wrong ids. The question: do the game's own scripts read the phone's
buttons through them, on which channel, and what does a message hold?

**Only trace. Call none of the three yourself:** the one named PEEK may be the one that pops, and a pop takes the
event from the game.

The tracer logs the game scripts' calls only, each distinct call once (at most 40 per native per `trace`), and
`untrace` writes each native's call total. So one `trace` ... `untrace` pair per phase. In the console (**`**), with the
console closed while you do the phase:

```
trace EVENTS_UI_*
```
phase 1: 10 s with the phone away. Then `untrace`, and the same two lines again around each of:

- phase 2: take the phone out, wait 5 s on its home screen;
- phase 3: move around the home screen: each direction a few times;
- phase 4: open one app, press the same button twice, then another button, go back;
- phase 5: put the phone away.

Or as `ViceConsole.run` beside `ViceHook.dll` (it runs when the file changes; keep to the times):

```
# phone events: 1 phone away 10 s, 2 take it out 15 s, 3 move on the home screen 20 s, 4 one app 25 s, 5 put it away 10 s
trace EVENTS_UI_*
wait 10000
untrace
trace EVENTS_UI_*
wait 15000
untrace
trace EVENTS_UI_*
wait 20000
untrace
trace EVENTS_UI_*
wait 25000
untrace
trace EVENTS_UI_*
wait 10000
untrace
```

What to look for in `ViceTrace.log` (the `trace on:` / `trace off:` lines separate the phases):

1. **Are they called at all?** The `trace off: NAME called N times` lines. All zero in every phase: the game's
   scripts don't read UI events through these natives, and section 4's "buttons out" needs another way.
2. **Which id is which.** The one called every frame (thousands of calls) is the real IS_PENDING. The other two are
   called equally often, once per event: the one with two arguments and a result is PEEK, the one with one argument
   is POP. If the counts say otherwise than the names, the labels are swapped.
3. **The channels.** The first argument of every line. `0xC44A10D7` is joaat("cellphone"). List every distinct
   value, and which phase it first appears in.
4. **When an event is pending.** An `EVENTS_UI_IS_PENDING(0x...) -> true` line: in which phase, for which channel.
5. **The message.** With a ViceHook that has the tracer change of the `trace-pointers` branch, a PEEK line ends in
   `*arg1 = A, B, C, D`: the first 4 cells of the message. The same button twice gives one line; another button
   gives a second line: the cell that differs holds the button (most likely the hash of its name). Without that
   change the line shows only the buffer's address and the result.
6. **Who asks.** `thread N` at the start of each line: one script thread, or several.

## 3. Experiment: the data binding natives

`natives.h` has ten: `DATABINDING_READ_INT` (guide-order-conflict) and nine `_DATABINDING_*` (guide): add a
container (by parent and hash, or from a path), add a bool or an int to a container, read a bool, write a bool, float
or int, remove an entry. No text ones are named. The question: which containers and values do the game's scripts make
and write while the phone is used?

The same phases as section 2 (a status value changes while you wait: let the clock's minute change in phase 2), with

```
trace DATABINDING_* _DATABINDING_*
```

and `untrace` after each. Then two more passes:

```
trace count 20
```
with the phone out, moving around (it counts every native, the unnamed ones too: the ones with thousands of calls
that are not there with the phone away are the phone's), and, once a container id is known from the lines below,

```
trace find 0x<that id>
```
which logs every native, named or not, that takes or returns that value: the unnamed ones are the candidates for
the text natives the database does not name.

What to look for:

1. `_DATABINDING_ADD_DATA_CONTAINER_FROM_PATH_BY_HASH(0x... "some.path", 0x...) -> 0x...`: the console shows a text
   argument in quotes. The paths, and the id each returns.
2. `_DATABINDING_ADD_DATA_INT_BY_HASH(container, 0x<name hash>, value) -> id` and the bool one: which containers get
   which entries, and when (taking the phone out, or already at load: then they are in phase 1 or not at all, and a
   trace started before loading a save is needed).
3. `_DATABINDING_WRITE_DATA_INT(id, value)`: which ids are written while the phone is out, and whether one follows
   something visible (the clock, the battery, a signal bar, a toggle in Settings).
4. The 40-line limit: `[no more distinct calls logged for this native]` means that phase was cut; split it.
5. Totals of zero everywhere: the phone is not fed through these natives.

## 4. What the results decide (to be filled in from the logs)

- **Buttons out with natives alone:** possible only if section 2 shows the game's scripts polling a channel for the
  phone and a message that names the button. Even then a plugin that calls PEEK itself races the game's script,
  which pops the message in the same frame. Seeing every message the game sees needs no race: let a plugin watch
  the game's own PEEK calls. ViceHook's tracer already detours native handlers for exactly that, so a
  plugin-facing "watch this native" export needs nothing new from the game. It is not proposed in detail here.
- **A value in with natives alone:** possible only if section 3 shows a container a screen binds to that a plugin
  can add an entry to, or an existing entry whose write shows on screen.
- **Labels:** the NativeDB is included unchanged (NOTICE.md), so findings go in this note, and to the database's
  authors, not into `data/`.

## 4a. What the game's UI files say

Read on 2026-12-14 from an Xbox Series 1.0.2.1 dump with [vicerpf](https://github.com/0x000NULL/vicerpf) 0.3.3
(`grep`, then `convert` to XML). Nothing here was run in game, and the executable was not disassembled. The entries
have no names: the ids below are `data.rpf/7586dd004de05e68.rpf/<id>.zmt`, an archive of 1,168 RBF0 UI files, 307 of
which mention the phone.

- **Buttons go to scripts on one channel.** 426 behaviours in the phone's files name `EventChannel` `CELLPHONE`
  (joaat `0xC44A10D7`, the value section 2 says to look for). A focusable control has a
  `uiFocusedScriptEventBehavior` whose `HashParameter` is bound to the item's `_uniqueId` (30 files), `_uId` (11) or,
  for a home-screen tile (`eee9f6b752ffb582`, prefab `phone/app_homescreen/controls/app_tile`), `_cellphoneAppId`. A
  selectable one has a `ScriptEventOp` with a fixed `HashParameter`: `EXIT` (62 times), `PAYMENT_ACTION`, `ACCEPT`,
  `CONFIRM`, `CANCEL`, `BUTTON_1` to `BUTTON_5`, `CALL` and some 40 more. So a message on that channel should carry
  the joaat of one of these names, or an item's id: what to look for in section 2's log.
- **The home screen's tiles are a list the files do not hold.** The home screen (`f1a2138fa194fa06`) makes one
  `app_tile` per item of `UiHomeScreenApp._homeScreenDynamicAppList`; each item gives `_cellphoneAppId`,
  `_appTiledTextureId`, `_isAppEnabled` and `_notificationVisible`. Which apps are listed is decided by whatever
  fills that list, not by a UI file.
- **Which screens exist is fixed in a file.** `9645f8a2a96c09f2` is the flow `phone_launcher`: an entry `app_<name>`
  and a link `to_app_<name>` per app (calls, camera, contacts, crypto, dating, fitness, gallery, news, payment,
  property_management, settings, social_media, taxi, text_messenger, vehicle_management, weather,
  texture_display_only). An app is itself a flow of scenes shown under
  `MV_Phone.PAN_PhoneContainer.VB_PhoneScaler.PAN_PhoneContent.PAN_PhoneHost` (`214c9fc2a86332b5` is that host).
- **A leftover test app.** `0861b947236de705` is a flow `app_sandbox` with two scenes (`a7e0bb0b4392d007`,
  `dccab778b124a064`) and a prefab `phone/app_sandbox/controls/list_item_labeled_button` (`7e0b4a186c92ade4`): a list
  of buttons from `UiSandboxApp._mainScreenOptionsDataList`, each a label, a focus event with its `_uniqueId` and an
  `ACCEPT` event, both on `CELLPHONE`. `phone_launcher` has no entry for it, so nothing in the files opens it. It is
  the shape a plugin's app would have: a list of labelled buttons that report to scripts.
- **Phone screens do not read the scripts' data store.** Every phone binding has a root named `Ui<Something>App`
  (`UiPaymentApp`, `UiHomeScreenApp`, `UiSandboxApp`, ...). The only root with "script" in its name,
  `ScriptDatastoreRoot`, is bound in 4 files, all for `ScriptDatastoreRoot.wantedInfo.*` (the wanted stars). Whether
  the `DATABINDING` natives write under that root or under the `Ui...App` ones is not known: section 3 decides it.
- **Not found.** The scripts (`script.rpf`: one `.zscript`, one `.zasd`) do not come out of `extract` as searchable
  data, so who reads `CELLPHONE` and who fills the `Ui...App` roots was not seen. Of the names above, only the joaat
  of `CELLPHONE` is in the executable as a 32-bit value (9 places, not looked at); the binding names are not there as
  text or as joaat.

What this changes: a "phone app" that only **listens** needs no new UI file. If section 2 shows the game's scripts
reading `CELLPHONE` messages, a plugin watching those calls (`nativeWatch`, a separate pull request) learns which
tile is focused and what is selected. Adding a tile needs a new item in `_homeScreenDynamicAppList`, and showing a
plugin's own screen needs a new entry in `phone_launcher` plus its scenes: both are section 5's missing capability,
or whatever fills the list.

## 4b. The two experiments, run

2026-12-14, VODKA (larp), Xbox Series 1.0.2.1, a ViceHook built from the open pull requests (tracer with pointer
cells). The phone was taken out, tiles moved over, an app opened and left.

- **Section 2, `trace EVENTS_UI_*`, 32 s.** One script thread called `EVENTS_UI_PEEK_MESSAGE` 876 times and
  `EVENTS_UI_POP_MESSAGE` 48 times, every call on channel `0xC44A10D7` (`CELLPHONE`); `EVENTS_UI_IS_PENDING` was
  never called. A peek that returns true fills the buffer with a message: the low 32 bits of cell 0 are the event,
  cell 1 is its parameter.
  - `0x984750E7` = joaat `ITEM_FOCUSED`; the parameter is the focused item's id. On the home screen the ids seen
    were `0xDAAF4950` (`CONTACTS`), `0x25584DB6` (`CAMERA`), `0x1A7E17BC` (`GALLERY`) and `0xDE4C1007` (not named).
  - `0xB841988C` = joaat `ITEM_SELECTED`; the parameters seen were `0x5DAFDC72` (`ACCEPT`), `0x728E4B44` (`EXIT`)
    and `0xE15DE0A1` (not named): the `HashParameter` names of section 4a.
  - `0xDA4D50F6` = joaat `ITEM_UNFOCUSED`, six in one frame as an app opened.
  - The high 32 bits of cell 0 were 0, 1, 2 or 4: not worked out (an index, perhaps).
  The names above are guesses that hash to the values seen. The log holds the first 40 distinct peeks only (20 s).
- **Section 3, `trace DATABINDING_* _DATABINDING_*`, 36 s.** None of the ten natives was called by a game script
  while the phone was used.

**What it decides.** Buttons out with natives alone: yes, by watching the game's own peeks (`nativeWatch`); the
watcher sees each message the game's script sees and takes nothing from it. A value in with natives alone: no sign of
a way; the phone's screens bind `Ui...App` roots (4a) and the game's scripts did not touch the data binding natives
while the phone was in use.

## 4c. A plugin that listens, run

2026-12-14, same setup. A small plugin registered `nativeWatch` on `EVENTS_UI_PEEK_MESSAGE` and showed each message
of the `CELLPHONE` channel a peek returned; it never peeked or popped itself. The phone behaved as usual.

- **Cell 0**: the event's joaat in the low 32 bits, the item's index in its list in the high 32 bits. **Cell 1**: the
  parameter, 32 bits (the upper half is whatever the script's buffer held before).
- **Home-screen tiles**, by index (the grid shows them four to a row, in this order): 0 `0xDE4C1007` `TEXTMESSENGER`
  (WhatUp on the phone), 1 `0xDAAF4950` `CONTACTS`, 2 `0x25584DB6` `CAMERA`, 3 `0x00945AD8` `FITNESS`,
  4 `0x1A7E17BC` `GALLERY`, 5 `0x590C3B27` `SOCIALMEDIA` (Snapmatic), 6 `0x6EAF6B7D` `NEWS`, 7 `0x5E18DE2B` `WEATHER`,
  8 `0xC55F9698` (WAiNK; not named), 9 `0xA4FEB6F7` `SETTINGS`.
- **Opening an app** is `ITEM_SELECTED` with `0xE15DE0A1` (`LaunchFocusedApp`), after the tile's `ITEM_FOCUSED`.
  Leaving the home screen is `ITEM_SELECTED` with `0xDE4D21CB` (`TEMP_EXIT_SCREEN`). Inside apps: `ACCEPT`, `EXIT`,
  `0x6407F5FE` (`VIEW_COMMENTS`), and in Settings `0x9493EF99` (`RINGTONE`) and `0xE4985CC2` (`WALLPAPER`).
- A message is peeked more than once before it is popped: a listener drops a repeat of the same two cells.

## 5. Proposal: replacing a UI file as it loads

**Not implemented, and not implementable from what ViceHook knows today.** It needs the place where the game loads
a UI file. Finding that takes work on the game executable that this note did not do.

```c
// ---- UI files (proposal, not implemented) ----------------------------------
// HANDLER is asked for every UI file the game loads, with the file's bytes as the game would use them. It returns
// NULL to leave the file alone, or a replacement: *NEWSIZE bytes that ViceHook copies before the handler returns
// (the plugin may free or reuse them at once). CHANGED is how many handlers before it already replaced this file.
// Called on the game's loading thread, not the script thread: no natives, no scriptWait, nothing that waits; it
// must answer within 100 ms or the game's own file is used. A handler that faults is logged and skipped.
typedef const void* (*UiFileHandler)(const void* data, size_t size, int changed, size_t* newSize);
VH_API void uiFileHandlerRegister(HMODULE module, UiFileHandler handler);
```

- **Which file it is.** The handler is given bytes, not a name: whether the load site knows a name is unknown.
  A handler recognises its file by something only that file holds (an element's name), as FruitBasket does.
- **Thread.** The game's own loading thread, whichever it is. ViceHook holds no lock while a handler runs.
- **Who owns the bytes.** The plugin owns what it returns only until it returns: ViceHook copies it into memory
  the game may keep for the session.
- **Reload.** A reload drops the plugin's handler with the plugin (as keyboard handlers are dropped). Files the game
  already loaded stay as they were replaced: the game loads the phone's files once. FruitBasket's notes say a
  different layout later under the same screen name made the game fault, so ViceHook keeps the first replacement
  of each file for the session and gives that again whatever a later handler returns; a changed app file needs a
  game restart.
- **Two plugins, one file.** Handlers run in the order registered, which is the order the plugins load (file name
  order). Each gets the bytes the one before returned, with `changed` counting them. A plugin that edits (finds an
  element, adds one) composes with another; one that replaces the whole file should return NULL when `changed` is
  not 0. ViceHook logs which plugin replaced which file.
- **Open:** whether the phone's files load before ViceHook has loaded the plugins. If they load at game start, the
  handlers must be registered earlier than plugins load today.

What a minimal app needs beside it, and what each still lacks:

| Part | How FruitBasket does it | For ViceHook |
|---|---|---|
| A screen of its own | replaces an unused app screen file | the hook above (missing), and a way to write a UI file: the format is not documented here, and FruitBasket's builder can't be used (GPL) |
| An entry on the home screen | a list item made in game memory, appended when the phone opens; edits to the home screen and tile files | the hook above for the files; making the list item is missing, unless section 3 shows the list is fed by data binding |
| Button events out | events on the `CELLPHONE` channel | section 2 decides; else a "watch this native" export (ViceHook's own code suffices) or a hook (missing) |
| A status value in | writes a model object's value and sends the game's notice | section 3 decides; else missing |

## 6. What would take this further

From a run in game, with the layer and build named:

1. `ViceTrace.log`, `ViceConsole.log` and `ViceHook.log` of sections 2 and 3, phase by phase.
2. The same section 2 run with the `trace-pointers` tracer change, for the message cells.
3. For section 3, one run with the trace started before a save is loaded.
4. Whether the phone's UI files in the Xbox game data are the ones FruitBasket's notes name for PS5 (a look at
   your own copy's files, not at the executable).

Not asked for, and needed before section 5 can be more than a proposal: where the game loads a UI file.
