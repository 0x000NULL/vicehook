# Changelog

## 0.40.2 (2027-01-02)

- **A plugin that leaves its own thread running no longer crashes the game when it's reloaded or switched off.** ViceHook
  ends that thread when it comes back into the plugin. `ViceHook.log` and a message on screen name the plugin, so its
  author can fix it. If something else still calls into a plugin that is gone, `ViceHook-crash.txt` names it too.

- **Under a launcher like CNF 2.0, ViceHook now reads the game's own file.** The running game has no file name there, so
  ViceHook takes the file from the launcher's command line, but only when its time stamp and size match the running game.
  Plugins then also run in the frames where the game doesn't ask for the player. Mods can read and set the fields
  `weather.day_offset` and `weather.time_offset` there, but the launcher has its own code at that place, so setting them may
  do nothing. We tested this with our own test program, and nothing broke on larp. We haven't seen it work on CNF yet.

- **The installer brings vicerpf's mod loader 0.2.11.** It was 0.2.10. Rebuilt archives now work when the launcher runs the
  game's exe from another folder. New loose `.ztyp` files are loaded too. We checked the folder fix only with a test
  program, not with VODKA Continued or Darner.

- **Luau scripts can read a text label into a buffer.** `VISE::_GET_TEXT_LABEL` takes `"u32,buf,i32->b"` besides
  `"u32->str"`. The text is cut to the buffer's size. From cvrhaz-cyber (#136).

- **The spawn list's titles and the clip groups are in Turkish now.** The Turkish README also has the latest "How it
  works" steps. Both are from bugycugy (#133).

## 0.40.1 (2027-01-01)

- **ViceHook looks for the game in two more ways, for CNF 2.0.** The new CNF runs as `cnf.exe`, and a player told us that
  ViceHook 0.33.0 started there but didn't find the game. ViceHook makes no copies of your saves under `cnf.exe`. The
  release notes of 0.40.1 on GitHub say what we tried on CNF.
- **`install.bat` and `install.sh` find `cnf.exe`.** They tell you what to do when it has no `mods` folder. They don't make
  that folder by themselves.
- **ViceHook knows CNF's own keys.** CNF uses F10 and F11 itself. When a mod takes one of them, ViceHook names CNF as the
  other one that has it. A saved game you queued to be put back also waits while `cnf.exe` runs.
- **ViceHook works on the EngineHook launcher.** EngineHook loads the mods in its `mods` folder before the game, and ViceHook
  takes them over, so they start and reload like on other launchers. `install.bat` and `install.sh` find `enginehook.exe`,
  ViceHook copies your saves there, and **Keys in use** names EngineHook's keys. Two things don't work there: swapping
  textures while the game runs, and putting a save copy back. By ACDevkit (#131). Tested by the author of the change,
  not by us.

## 0.40.0 (2027-01-01)

- **`install.bat` and `install.sh` find larp-more-better 0.9.** It has `larp.exe` in its main folder, and they only looked in `bin`.
- **`install.bat -Loader` doesn't put ViceHook's loader beside larp-more-better 0.9.** larp-more-better loads mods itself, and with
  `xinput1_4.dll` beside `larp.exe` it may not start. If the loader is there already, both installers tell you how to take it off.
  They don't take it off by themselves.

- **A mod can take items out of the player's inventory.** `takeItem(ped, itemKey, count)`, in Lua `vh.take_item`. It takes them
  the way the game's own scripts use an item up, and it is TRUE when the game says it is done. When the player has fewer than
  `count`, nothing is taken. If the game takes longer than about 2 seconds it is FALSE, and no new take starts until that one
  has ended. It doesn't take cash (`moneyAdd` does), a weapon that isn't thrown, or items out of another ped's inventory.
  Tried in the game with ammo, one other item, and thrown weapons the player had one of (#122).

- **The titles of the spawn list and the clip groups can be translated.** ViceMenu showed them in English on the page
  itself, and the check for language files refused them. A language file may leave them out, then they stay in English.
  The built-in languages don't have them yet (#123).

- **Mods now run in every frame in the city (#126).** There they missed up to one frame in five, so anything a mod moves
  by hand stood still and then jumped. ViceHook only ran them when the game's script asked for the player, and in the
  city it doesn't ask every frame. The `script ticks` lines in the log now say how many frames were missed.
  `every_frame=0` under `[plugins]` in `ViceHook.ini` gives the old way back. By iwannaeatgoddamit-cloud, who also found
  the cause. Tested in the game on larp and VODKA, where we made the game miss frames ourselves. The reporter's own case
  isn't tried, and neither is a save loaded in the middle of a game.

- **95 French menu texts are corrected, and there is a French README.** Both are from louyike (#128, #129). Nobody looked at
  the new texts in the game yet.

- **The "make a friend" example in the wiki names the right character.** It spawns Lucia, and the code called her Jason.

- **More Luau scripts find their natives.** A `.luau` script stopped with "no native MISC::_REQUEST_OUTFIT_COLLECTION
  here" when it used another name for a native than ViceHook has. ViceLuau now takes 37 such names, natives named in
  another namespace, and names without the `_` in front. `VISE::_LOAD_OUTFIT_COLLECTION` works there too, and plugins get
  the same as `outfitLoad`. Tested with larp, with one outfit and two of the names. The others
  aren't tried in the game yet.

- **`install.ps1` and `vh.ps1` are signed.** These are the two scripts you start from the zip, through `install.bat` and
  `vh.bat`. Windows can now show who made them and that nobody changed them. `.bat` files can't have a signature.

- **`vh.native` takes a model's key in Lua and JavaScript.** Model keys have 64 bits, and `vh.native` cut them to 32. So
  `STREAMING::IS_MODEL_VALID` said false for a real model, and `STREAMING::REQUEST_MODEL` asked for one that isn't
  there. In JavaScript the key is a BigInt, as `vh.modelKey` gives it. 32-bit hashes and negative numbers work as
  before. If you work out a hash yourself, cut it to 32 bits with `& 0xFFFFFFFF` first, because the bits above that go
  to the game now too. This is tested in the game from Lua and JavaScript.

- **C++ and Rust plugins can give a native a model's key.** Model keys have 64 bits, and `natives.h` cut them to 32. So
  `STREAMING::IS_MODEL_VALID` said FALSE for a real model. Now the 41 natives that read all 64 bits take a `uint64_t`
  whole. In Rust they are there a second time, with `_64` at the end: `STREAMING::IS_MODEL_VALID_64(key)`. Plugins that
  build today still build and send the same, unless they give one of these natives a 64-bit number: that isn't cut any
  more.

- **The page of a mod's pause menu row, and a page from `alertOpen`, are readable now.** In our pictures of a row's page
  the text was white on white. ViceHook opened the page without telling the game which look it has. Now it gives the same one
  as the game's own code. Tested in the game on larp.

- **The Tested in the game page has 0.39.0's release test,** and what of 0.39.0 isn't tried in the game yet.

- **The installer brings vicerpf 0.19.1.** It was 0.18.0. The mod loader is still 0.2.10.

## 0.39.0 (2027-01-01)

- **The control pipe never runs the end of a line that is too long.** The end of a line over 8,192 bytes could run as a command
  of its own. Now the whole line is dropped and you get `a line is at most 4096 bytes`. By PraneetNS (#127).
- **The control pipe doesn't open when ViceHook can't limit it to your Windows user.** `ViceHook.log` says so. By PraneetNS (#127).
- **A program that sends its lines to the control pipe and closes at once gets them all run.** Now and then they were lost.

- **The overlay has the right brightness on a 16-bit HDR picture.** With `[overlay] in_frame=1` and a 16-bit back buffer (scRGB),
  menus and messages were too dark and their colours were off. ViceHook now converts its picture, with the white at
  `[overlay] hdr_nits` when the screen is in HDR. `frameshot` can save such a frame too. `presenttest` has the check. We have no
  HDR screen, so we did not see this in the game.

- **A Luau mod's settings window now shows only while a menu is open.** `vise.ui.on_menu` drew it all the time. With no place
  of its own the window is on the right now, beside ViceMenu.
- **A Luau window in the middle of the screen no longer takes your shots under larp's keyboard and mouse.** larp pins the
  hidden cursor there while you play. This part is tested without the game, not in it yet.

- **Shift+Insert and Ctrl+Insert no longer reload every plugin.** With Shift, Ctrl or Alt held, the reload key is a key like
  any other, so you can paste in a plugin's text box. The key alone still reloads (#110). By A6uh.
- **The console's and the pipe's `key` line takes `INSERT`, `SHIFT`, `CTRL` and `ALT`.** `key SHIFT INSERT 200` presses the
  two together, for plugins only.

- **New example: Unlock Doors.** A C++ plugin that unlocks a door the map keeps locked when you walk up to it. Off until
  you press Alt+U. It leaves a door alone when the game locks it again. The guide is in `examples/unlock-doors`.

- **A Luau script can have its own pages in ViceMenu, under Plugins.** `vise.menu.sync` makes the pages and
  `vise.menu.poll_cmd` tells the script what the player used. Up to now both did nothing. For C++ plugins there are two new
  exports, `menuPageClear` and `menuPageRemove`. A script's pages, a page swap and 600 more pages ran in the game.

- **`tools/live.py` ends a test part that hangs behind the pause menu.** An open pause menu stops the game's scripts, so such
  a part waited until its 10 minutes were over. Now `live.py` asks the game if any script still runs once a part has logged
  nothing for 3 minutes. After three times no, the part ends as `NO DONE LINE` with the reason. Tested without the game.

- **A cookbook recipe for animations.** Recipe 77 plays a looping animation on the player and stops it when you pick the
  item again. We haven't tried it in the game yet. By Nasrin-Pherdowsi.

- **A mod can draw a route on the map like a mission's, with its distance.** `mapRouteAdd` goes to a place,
  `mapRouteAddForEntity` to an entity and `mapRouteAddForMarker` to a map marker. In Lua it is `vh.route_add`. There is one route
  at a time over all mods, and the player's waypoint is left alone. The HUD shows the distance while there is no waypoint and no
  mission route. Seen in the game on larp from a car.
  We have not seen the line on foot yet.

- **A mod can read what a ped is saying.** `pedSpeech` in C++ and `vh.ped_speech` in Lua give the line, its recording and its
  voice as hashes, how much of it was heard and how long it is. The game has no text for a line. It only reads.

- **The game moves the marker you put on a ped, a car or an object.** `mapMarkerAddForEntity` and Lua's `vh.marker_add_for`
  now make a marker that belongs to it, so ViceHook doesn't have to move it every frame. When the ped or car is gone, the
  marker is gone too, and `mapMarkerRemove` says FALSE for it. Before, the marker stayed at the last place. The player, and
  a ped or car that already has such a marker, still get the kind that ViceHook moves. `mapMarkerMove` takes a marker off
  its ped or car and leaves it at the place. Its id still works for ViceHook's own calls then, but the game knows the
  marker by another number. Tried in the game with peds and a car. A marker on an object wasn't,
  and neither was a route on a marker that `mapMarkerMove` took off its ped or car.

- **A phone app that moves costs less.** Putting a new picture on the phone's screen took about 2.6 ms in a small test program
  on my PC and now takes 0.4. In the game on larp, on my second PC, it took 0.3 ms on average over 388 pictures. One of them
  took 25 ms, in the first 10 seconds. A screen that doesn't change costs the same as before.
  If the graphics card falls behind, the phone keeps its last picture, and past 8 frames the game's own screen shows until it
  catches up. Before, it could show a wrong picture. With `perf_log=1` the log says how long it took.

- **A vehicle from ViceMenu's garage no longer keeps parts of the new car.** The game gives a new car random parts of its
  own. ViceMenu put the saved parts on top, so a saved VDPD SUV came back with 16 or 17 parts it never had. Now those go off
  first. Its aerials (#117) can still be missing: the game takes that part off by itself, and why is not known yet.

- **A mod's menu under another menu gets no keys, pad or mouse, also when its function ends in the call.** ViceHook could
  take `keyIsDown`, `getPadState` and `getMouseState` for its own call then, so both menus moved. `vh.money` and
  `vh.money_add` also name the other ViceHook when one is running, and don't say to update. This is tested without the
  game, not in it yet.

- **ViceHook copies your saves on larp-more-better's `larp-znver5.exe` and `larp-alderlake.exe` too.** Its launcher starts
  one of these on some processors. ViceHook didn't know the names, so it made no copy unless you named the save folder.
  A queued restore on another launcher also waits while one of them runs. ViceHook doesn't put a copy back on these two,
  so do that by hand. This is tested without the game, not in it yet.

- **The overlay is drawn in the game's frame when the game is in HDR.** With `[overlay] in_frame=1` and a game in HDR10, the
  back buffer is 10-bit (`frame: Direct2D can't draw on the back buffer (format 24)` in ViceHook.log), and the overlay went
  back to its window. ViceHook now draws its picture there with a Direct3D 12 pass of its own, in BT.2020 PQ when the screen
  is in HDR. `[overlay] hdr_nits` sets how bright the picture's white is (200 nits when it isn't set, 40 to 1000). Blurs
  behind widgets are not drawn on such a back buffer: a widget shows its tint alone. `presenttest` has the check.
  The author played with HDR10 on, before our last fixes to it. We have no HDR screen, so we did not try that part
  ourselves.

- **ViceMenu no longer crashes when plugins add a lot of menu pages.** The list of plugins could be written to memory that was
  already given back. In the simulator it took between 400 and 700 pages.
- **A plugin's page you have open stays that plugin's page.** When a plugin replaced several pages at once, the open one could
  turn into another one, and Enter used that one's item. Now it says the page is gone.
- **vhsim keeps the menu pages a plugin adds, and a menu loaded beside it can show them.** Items are numbered from 0 there now, as
  in ViceHook. They were numbered from 1.

- **vhsim no longer crashes now and then when a plugin calls ViceHook from two threads.** About 1 start in 30 did with ViceMenu
  loaded beside a plugin. Its transcript and menu pages have a lock now. The game was not affected.

- **Four newer Turkish menu texts match the rest of the menu.** The Turkish README also has the latest changes. Both are
  from bugycugy (#119).

- **`install.bat` puts ViceHook where darner loads it when `DARNER_HOME` is set.** That's `%LOCALAPPDATA%\darner\mods`. Before, it went into
  `DARNER_HOME\mods`, and darner doesn't load mods from there. It still goes there when `darner.exe` is in the `DARNER_HOME` folder or
  in a folder right in it. `install.bat` tells you about an old copy and doesn't change it.

- **The installer brings vicerpf 0.18.0.** It was 0.17.1. The mod loader is still 0.2.10. The licenses of the libraries in
  `vicerpf.exe` are in the zip too, in `vicerpf\LICENSES.md`.

## 0.38.1 (2026-12-31)

- **The game could close when you loaded a save after a mod's spawn had failed.** When the game turned a spawn down
  or took too long with it, ViceHook kept hold of it. We think that is what closed the game at the next load. ViceHook now
  lets go of it. This goes for objects, peds, vehicles, weapons and items.
- **A spawn of a model the game doesn't have fails at once**, not after a few seconds. ViceHook.log says
  `refused: the game has no model 0x...`. When the game turns an object or a vehicle down, it says
  `the game turned it down (status 7)`. A ped it turns down gives FALSE without a line. A save you load while a spawn is
  still running isn't covered yet, and a plugin you reload in the middle of one isn't either.

- **The installer brings vicerpf 0.17.1 and its mod loader 0.2.10.** They were 0.17.0 and 0.2.8. The loader isn't tried on
  VODKA, Coroq or larp-more-better yet.

## 0.38.0 (2026-12-29)

- **Take money out of the bank.** `moneyAdd(VH_MONEY_CHECKING, -500)` takes $500 out of BuckMe checking the way the game does.
  It always leaves $1. It is refused during a mission, and when the money is in more than one cash stack, so expect that with
  more than $15,000 in checking. ViceHook.log says how each bank transaction ended. Lua mods get `vh.money(kind)` and `vh.money_add(kind, amount)`.
  Tested with larp, on a copied save with one cash stack, from a C++ plugin. Not tested with VODKA.
  The two Lua calls are not tried in the game yet.

- **1,024 text labels at once for plugins and Lua mods.** It was 896. ViceHook's own pause rows, pages and radio names have
  their 128 besides that.

- The installer also sees a running `vodka-continued.exe` and asks you to close it before it installs or removes a mod
  package. ViceHook itself hasn't been tried on Vodka Continued yet.

- **The pages under Teleport > Places > Interiors open safely.** ViceMenu makes them the first time you open Interiors. It
  didn't make room for their cursors, and it could write to a page that had just moved in memory. That could crash the
  game or leave rows out. In ViceMenu since 0.14.0. We opened it and two of its pages in the game on larp.

- **The log says which mod made a native crash.** ViceHook catches the crash, but the game can still hang after it. The
  line in ViceHook.log now has the native's name and the mod that called it, and it says the game may hang. For a Lua
  or Luau mod it's the mod's own name, not only ViceLua.asi. Each mod gets its own line, once for each native.
- **`VI_GET_DOOR_ID_FROM_NAME_HASH` has a text on the natives page.** It says to ask for few names and keep the answer.

- **You can change the console key and the plugin reload key in ViceMenu.** They are on the Keys page: select one, press the new key,
  and it's saved at once. Delete turns the key off, and one row puts both back to the defaults. A key that can't be used
  changes nothing, and the menu says why. `console_key` and `reload_key` in `ViceHook.ini` work like before.
- For plugins: `getHookKeyName`, `getHookKeyDefault`, `resetHookKeys` and `passHookKeys`, for a menu of your own that changes
  those two keys.

- **A mod's labels, texture swaps, radio stations, anim scenes and bone changes go when it reloads.** When a plugin's
  function ended in the call that made one, ViceHook could take it for its own, and it stayed until the game closed. The same
  is fixed for rows a VISE plugin adds to the menu.
  This is tested without the game, not in it yet.

- **Long texts in ViceMenu stay inside the menu.** A name or value too long for its row ends in "…", so the two no longer overlap or run off the panel.
  Move to the row and the whole text is under the list. The hints on the Keys page go on a second line instead.
  We looked at both in the game on larp.

- **Changing the language outside the game is safe with an Interiors page open.** ViceMenu reads ViceMenu.ini again when it
  changes, and a new language builds every page again. The Interiors pages are only made when you open them, so the menu
  was left on a page that was gone. It now goes back to Places. We tried it in the game on larp.

- **The log names both mods when two hook the same function.** The first plugin still gets the function and the second is
  refused. `ViceHook.log` now says which one was refused and which one has it, also when a mod changed the function by
  itself and its jump leads to a file. VISE plugins' `register_hook` gets the same lines. The
  [C++ page](docs/wiki/cpp-engine.md#when-two-mods-hook-the-same-function) lists them.
  This is tested without the game, not in it yet.

- **A plugin that starts before ViceHook no longer turns pause rows off for every mod.** When another loader started a
  plugin first and it called `pauseRowAdd`, ViceHook hadn't searched the game yet and took that for a game it doesn't
  know. Rows then stayed off until a restart. Now that row waits and goes in when ViceHook is ready. This is tested
  without the game, not in it yet.

- **A opens the game's own controller pages in Settings again while a mod has a tab there.** Up to 0.37.0, once a mod or
  plugin had added a tab to the game's Settings screen, A did nothing on the game's own rows that open a controller page.
  This is tested without the game, not in it yet.

- **The installer brings vicerpf 0.17.0 and its mod loader 0.2.8.** They were 0.16.0 and 0.2.7. Add-on cars from an older
  vicerpf move over to a new way at your next install or uninstall. Don't use an older `vicerpf.exe` on that mods folder
  after that. Its `mod live` can leave a game that doesn't start. We tried the loader in the game on larp, not on VODKA yet.

## 0.37.0 (2026-12-28)

- **New example: Bad Hurricane.** A Lua mod that builds up a storm from a weather alert to the hurricane. A file edit you
  make from your own copy of the game puts the game's unused hurricane day in the autumn. The guide is in
  `examples/bad-hurricane`.

- **New example: Explosion Lab.** A Lua mod that sets off any of the game's 68 explosion types on a row of parked cars, in
  slow motion. A file edit you make from your own copy of the game adds a new type with a radius of 20 m. The guide is in
  `examples/explosion-lab`.

- **New example: Neon Night.** A Lua mod that turns the city into a wet neon night. It has three looks. Each one is a list
  of the game's own time-cycle settings, so it changes no game files. The guide in `examples/neon-night` builds it step by
  step.

- **New example: Packed City.** A Lua mod that fills the street with people and cars or empties it, with a live count of
  both. The guide in `examples/packed-city` builds it step by step. A file edit you make from your own
  copy of the game lets people appear further away. That edit has not been in the game in its last form yet.

- **New example: Six Stars.** A Lua mod that lets you get six stars and counts how long you last. A file edit you make
  from your own copy of the game sends the five-star units at six stars too. The guide is in `examples/six-stars`.

- **New example: Worst Day in Vice City.** A Lua mod that runs the six other new examples one after the other, with a
  camera and a title for each. The guide in `examples/worst-day` shows how one mod starts another.

- **New example: A Year in Vice City.** A Lua mod that shows all four seasons in under a minute, from a camera above you.
  The guide in `examples/year-in-vice-city` builds it step by step.

- **The game's own fonts and icons load again after a game update, also with vicerpf 0.16.0.** When ViceHook can't read
  them itself, vicerpf copies them out. vicerpf 0.16.0 stops when an older copy with other contents is there, so
  ViceHook now deletes its old copy first. Not tried in the game yet.

- **The C++ page and `main.h` now say which player states were checked in the game.** `gameState` was right about the map, the pause menu
  and paused in a test run. Switching, cutscene and shop menu have not been checked yet. Only the text changed.

- **Gravity in ViceMenu's World page works.** The choice did nothing before, because the game's own function for it does
  nothing. Now it goes through a new call. The steps are Normal, Low, Very low and Moon: 9.8, 6, 3 and 1.6 m/s2. A Gravity
  setting saved by an older version isn't used. Tried in the game on larp in one run, with one car model and a barrel.
  Both fell at about 61%, 30% and 16% of their normal speed-up, and as fast as before on Normal again. People fell slower
  too. Other launchers are not tried.
- **C++ mods can set the gravity.** `gravitySet` takes 1.6 to 9.8 m/s2, `gravityReset` puts 9.8 back and `gravityGet`
  reads it. ViceMenu's choice uses `gravitySet`. `gravityReset` is not tried in the game yet.

- **The installer tries again when a file is held for a moment.** A virus scanner or a sync program can have
  `ViceHook-installed.json` open just as the installer writes it. The installer said "NOT written" and stopped with an
  error. Now it tries five times within a second first.

- **ViceLuau runs more of VISE's functions.** New are the game's alert pages, reading the phone (its tiles, messages and
  call), a tab and rows in Settings, a row in the pause menu, bone poses, text in any size, gradients, and reading the
  wardrobe, the weapons and the add-on cars. A script can also list an item in the gun shop. A script's pages, rows,
  tabs, shop items and poses go out when it stops. [docs/luau.md](docs/luau.md) lists the functions with what each one
  can't do yet, and ViceHook.log names a missing function the first time a script calls it.

- **The Luau page said that VISE's own natives do nothing when ViceLuau doesn't have them.** They are an error, and the
  script is turned off, or not loaded, if it doesn't catch it. docs/luau.md now says which six are there.

- **Each mod's row in the pause menu has a name of its own.** ViceHook copies the game's Settings row for a mod, and every copy
  kept the Settings row's name too. With two of them, Down stopped at the first one, so a controller couldn't
  get to the second. A mod that comes with a row of its own beside another mod with one is enough for that.
  Tried in the game on larp with two rows, one from a plugin and one from a Lua mod. Three rows or more, VODKA and
  VIctory are not tried.
- `ViceHook.log` says when the mods' rows went into the pause menu's layout, or why they didn't. A layout that isn't the one
  ViceHook knows stays the game's own.
- `pauserow ID` on the control pipe also gives the label of the row that got the focus last, and `pauserow rows` the label, name
  and IDs of every row in the list, and the last row that lost the focus.

- **Two native names are confirmed in the game:** `VI_IS_VEHICLE_INDICATOR_LIGHT_ON` and `VI_IS_VEHICLE_LIGHT_ON`. Nothing
  changes for a mod that uses them.

- **The mod list has only our own mods.** `-ListMods` and `-FromList` work as before, and `-ListUrl` still reads your own
  list. To help people find your mod, add the topic `vicehook` to your GitHub repo.

- **A mod's first pause menu row no longer looks added when rows are off.** `pauseRowAdd` gave the first row an id even if
  ViceHook couldn't add rows in that game. Only the second one was refused. Now it gives 0 from the first one on.
- `getHookFeature("pauseRowAdd")` and `getHookFeature("alertOpen")` say 0 when rows or alert pages are off. They always said
  1 before. In Lua, `vh.pause.row_add` and `vh.alert.open` give nil and say that they're off.
- `ViceHook.log` says when another mod's jump is on a place in the game's code that ViceHook needs.

- **The wiki has a Lua quick start.** You paste one short script, reload the Lua mods and a car with your own plate stands
  in front of you. The longer first mod page is the next step.

- **ViceMenu's self-test says more when a saved position leaves you too high.** It logs what is under you, how the vehicle
  stands and which other vehicle is nearest, and takes a picture. The check is as strict as before.

- **A long row on the Save backups page stays inside the menu.** The row of a backup made before a restore could run
  out past the menu's edge. It now leaves the save names out when they don't fit. The question before a restore still
  lists them all.

- **The wiki has a page with what was tested in the game.** It lists each release and feature with the launcher, the date
  and the result. It also says what failed and what isn't tried yet.

- **More lines in the Turkish README.** README.tr.md now has the Mods page, `config.ini` and finding things near a
  point.

- **Turkish menu texts in one style.** The newer lines in lang/tr.txt now match the rest of the file: short
  wording, hardly any direct address and one word for a game start.

- **`install.bat -Doctor` checks a folder that has VISE in it.** It says whose `xinput1_4.dll` and `ViceHook.dll` are there.
  It also names the ViceHook mods in VISE's `plugins` folder, and says which ones ViceHook loads and which ones may not
  start. It changes nothing.
- **`install.bat -Loader` says when the `xinput1_4.dll` it keeps is VISE's.** VISE starts through that file.
- **The log says when VISE may be why a feature is off.** VISE changes some of the same places in the game's code, so
  ViceHook may not find them.

- **ViceHook loads the ViceHook mods in VISE's plugins folder.** VISE 0.9.8 skips them while ViceHook runs, so they
  didn't start at all. Now they load about 10 seconds after VISE starts. If VISE loads one itself, ViceHook leaves it
  alone and the log says `VISE runs it already`. If VISE loads the same file later, it still starts only once. If the
  same file is in your mods folder too, that one is used, also under another name. If VISE already runs one with the
  same name, yours doesn't load and the log says so. VISE's own plugins stay with VISE, so keep a VISE plugin in only
  one of the two folders. A mod there that crashed the game is set aside at the next start, like one in the mods
  folder. `vise_folder=0` under `[plugins]` in `ViceHook.ini` turns it off. ViceHook
  loading a mod that VISE skipped is tried in the game with a stand-in for VISE, not with VISE itself.

- **Insert no longer reloads your plugins while VISE runs.** VISE opens its menu with Insert, so one press did both.
  With VISE there, plugin reload has no key unless you set `reload_key` in `ViceHook.ini` or picked one in a menu. A key you
  set always stays, also Insert. The console's `reload` still works.
- **ViceHook says which mods didn't start when VISE's own `ViceHook.dll` runs.** The log gave the wrong advice.
  Now it names the mods that didn't start and VISE's folder to try them in. A message on screen says it once per start.
  `vise_message=0` under `[ui]` in `ViceHook.ini` turns the message off.

- **`install.bat` no longer skips larp by default when VISE is there.** It said two hooks crash the game. ViceHook and VISE
  ran together on larp in our test, one start for each of two setups. Enter now installs there, and N skips. On every
  other launcher Enter still skips and Y installs, because that isn't tested. A run that can't ask still skips.
- **New page: [ViceHook and VISE together](docs/wiki/vise-together.md).** It says which folder a mod goes in, which keys
  do what, and what to do when VISE's menu is gone.
- **Known limit:** while VISE runs, a mod's own pause menu rows and alert pages are off.

- **A save restore now waits while Vodka Continued runs.** That runner can use the same data folder as larp and VODKA.
  A restore queued in one of those two didn't see it running, so it could have replaced the saves of a running game.
  Now it waits and says which game to close. This is tested without the game, and ViceHook itself hasn't been tried on
  Vodka Continued yet.

- **ViceMenu's teleports no longer leave you inside a hedge.** When the spot is inside something solid and you are on
  foot, ViceMenu puts you beside it, at most 6 m away. Before, you landed inside it and now and then ended on top of it.
  With no room within 6 m you stay where the spot is. It needs ViceHook 0.32.0 or newer.
  Tried in the game on larp at one hedge: 4 of 4 teleports ended beside it, on the ground. Other places are not tried.

## 0.36.0 (2026-12-27)

- **VISE plugins get version 1.10 of the plugin interface (#102).** It was 1.8, so a plugin built for a newer version
  stopped when it started. New are gradients, clips and canvases, which are pictures a plugin makes from its own pixels.
  Plugins built for an older version still run. If a plugin needs a newer version than ViceHook has, the log now says
  which one ViceHook has. The log line of a loaded plugin shows the version the plugin gives, not ViceHook's own. We
  tried the new draw calls in the game on larp, with a test plugin of our own.

- **Change model puts you on the ground.** The new body was put about 1 m above it, and your own body too when you
  went back. How high depends on the model. It needs ViceHook 0.32.0 or newer.

- **The installer brings vicerpf 0.16.0.** It was 0.15.0. If you use that `vicerpf.exe` in a script of your own, read its
  release notes first: `extract`, `convert` and more now leave a file that is there, unless you add `--overwrite`.

- **A Lua mod is told when another ViceHook is running.** When a mod needs something the running `ViceHook.dll` doesn't
  have, and that file is another project's, the message names the file. It used to say the mod needs a newer ViceHook,
  and updating didn't help. The Mods page and `ViceHook.log` say the same. ViceMenu says it
  too when it can't run under that file. Your Windows user folder is hidden in the path, and in the text of **Copy for
  bug report**. Tested outside the game only.

- **ViceMenu asks before a model change when the pause menu's Save can't be refused.** That's the case with a
  `ViceHook.dll` older than 0.32.0, or another project's file with the same name. A save made as another model may load
  another lead. You pick Yes or No, and a Yes counts until you close the game. Tested outside the game only.

- **ViceMenu keeps its shape in windows that aren't 16:9.** Its text went by the window's height, but its width went by the
  window's width. So the menu was too wide at 21:9 and 32:9, and long rows ran out of it at 4:3. Now it has the same shape
  in all of them. At 16:9 nothing changes. Tried in the game in windows of 21:9, 32:9 and 4:3
  shape, where the game kept a 1280x720 picture and stretched it. Not tried on an ultrawide screen or with an ultrawide
  picture.
- **ViceHook.log says the size of the game's picture and of its window.** It also says how Windows fits one to the other.
  The line comes once, and again when one of them changes.

- **The known problems now name the saved position issue.** Going to a saved position in ViceMenu while you sit in a
  vehicle can leave you about 2 m above it. Only the text changed, the cause isn't found yet.

## 0.35.0 (2026-12-26)

- **Native calls are faster.** ViceHook asked Windows about a piece of memory before every native, and that took longer than
  most natives do. It now reads it directly, and a bad address is still caught. A mod that calls many natives a frame gains
  the most. Measured outside the game only (#99).

- **ViceHook copies your saves on Coroq by itself.** You don't need a `folder=` line in `ViceHook.ini` for it any more. It
  finds Coroq's own data folder, or the one you picked in Coroq's settings. It only reads that folder. If there are no saves
  in it, ViceHook makes no copy and says so in `ViceHook.log`. Tested with made-up folders, not tried in the game.

- **755 more natives have names.** They cover peds, players, vehicles, tasks, the camera, weapons, sound, video and more. The
  names come from the game's code and scripts. We called 71 of them in the game. 65 did what the name says, four didn't give
  the answer we expected, and two gave an answer that proves nothing. 23 have the name GTA V gave the same native. The other 732 are new names that start with `VI_`, because the real name isn't known, and they are marked
  `inferred-descriptive`, or `verified-descriptive` when the game showed it. The natives page has a line on what each one does. The old `_0x` names still work.
  `docs/NATIVE-NAMES.md` says how a name is checked.
- **A native's name now says when nobody has checked it in the game.** The console's `info` and `find`, the comments in `natives.h`,
  the VS Code extension and the natives page show "not checked in game" next to it.
- **15 natives had a name for the wrong thing, so they have a new one.** The old names still work in C++, Lua, Rust,
  JavaScript, C# and the console. What they do comes from the game's code. A test in the game showed that the last
  two names were wrong.
  - `SET_AI_WEAPON_DAMAGE_MODIFIER` is now `VI_RESET_PED_AI_WEAPON_DAMAGE_MODIFIER`. It sets the weapon damage of one AI
    ped back to normal.
  - `RESET_AI_WEAPON_DAMAGE_MODIFIER` is now `VI_RESET_TOTAL_PED_DAMAGE_FROM_AI`. It sets the damage one ped takes from AI
    peds back to normal.
  - `DOES_LATEST_BRIEF_STRING_EXIST` is now `VI_DOES_NAVMESH_BLOCKING_AREA_EXIST`. It tells if a script area makes AI peds
    walk around it.
  - `REQUEST_STREAMED_TEXTURE_DICT` is now `VI_HIDE_HELD_ITEMS`. It hides the items that peds hold. It loads no textures.
  - `REMOVE_VEHICLE_COMBAT_AVOIDANCE_AREA` is now `VI_REMOVE_STORED_VEHICLE`. It takes one vehicle off the game's list of
    stored vehicles.
  - `IS_INTERIOR_SCENE` is now `VI_IS_PED_RESPONDING_TO_WITNESSED_CRIME`. It tells if a ped is acting on a crime they saw
    and has not started to report it.
  - `GIVE_PLAYER_RAGDOLL_CONTROL` is now `VI_GET_PED_WITNESSED_CRIME`. It copies the crime a ped saw into a block of 160
    bytes.
  - `_IS_ANIMAL_SKINNED` is now `VI_IS_BLOODY`. It tells if a ped has blood on it.
  - `IS_CONVERSATION_PED_DEAD` is now `VI_IS_DYED`. It tells if a ped has dye on it.
  - `GET_MAKE_NAME_FROM_VEHICLE_MODEL` is now `VI_GET_LOCALIZED_NAME_FROM_VEHICLE_MODEL`. It gives the name of the model,
    not of the maker.
  - `_FORCE_LAW_ON_LOCAL_PLAYER_IMMEDIATELY` is now `VI_CREATE_FIRE_INCIDENT_FOR_ENTITY`. It calls the fire service to
    something that burns. It gives no wanted level.
  - `VI_FORCE_LAW_ON_PED` is now `VI_CREATE_MEDICAL_INCIDENT_FOR_PED`. It calls an ambulance for a ped.
  - `VI_CLEAR_PROMPT_LIST_FOR_ENTITY` is now `VI_CLEAR_PROMPT_TEXT_FOR_ENTITY`. It takes off a plain text, not a list.
  - `VI_GET_POSIX_TIME_MS` is now `VI_GET_POSIX_TIME_SECONDS`. It gives seconds, not milliseconds.
  - `VI_GET_VEHICLE_BODY_HEALTH_FRACTION` is now `VI_GET_VEHICLE_DEFORMATION_LEVEL`. It tells how dented a vehicle is. A
    whole car gives 0.
- **11 more names are probably wrong, and the natives page says so.** There is no better name for them yet. The page
  says what the game's code does for each one, for example `TASK_POLICE` takes a piece of clothing off a ped.
- **Four natives give a vector.** The headers said they give an entity. They are `VI_GET_ENTRY_POINT_POSITION_FOR_SEAT`,
  `VI_GET_VEHICLE_FRONT_OR_REAR_POSITION`, `VI_GET_PHOTO_MODE_LIGHT_POSITION` and `VI_QUATERNION_LOOK_AT`.
- **Five natives take vectors where the headers had entities or single numbers.** They are `VI_INVERSE_TRANSFORM` (its
  second value), `VI_QUATERNION_LOOK_AT`, `VI_QUATERNION_LOOK_AT_KEEP_UP`, `VI_MULTIPLY_TRANSFORMS_WITH_SCALE` and
  `VI_TRANSFORM_POINT_WITH_SCALE`. Code that calls them by the old `_0x` name has to pass vectors now.
- **Two natives take a scenario point as one value.** `VI_SET_SCENARIO_POINT_USE_DURATION` and
  `VI_GET_SCENARIO_POINT_USE_DURATION` had it as two numbers. Code that calls them by the old `_0x` name has to pass the
  scenario point now.
- **Four natives give a number, not true or false.** They are `VI_GET_PHOTO_MODE_LIGHT_PRESET`,
  `VI_GET_PHOTO_MODE_LIGHT_TYPE`, `VI_GET_COMPOUND_USED_ELEMENTS` and `VI_GET_FACTION_HOSTILE_CHARACTERS`. In Lua,
  compare them with 0, also under the old `_0x` name.

- **`catalogGet` lists the add-on cars of the mods you have on.** They come after the game's own cars in `"vehicle"`, and the
  new kind `"addon-vehicle"` gives only those. It reads the game's own list of cars, so it needs no vicerpf and no list from the
  mod. After a game update, the game's new cars show as add-ons until ViceHook knows that build.
- **ViceMenu lists the add-on cars too.** They are on Spawn, Vehicles, Add-on cars, and in search, favourites and the garage.
  The row is only there while the game has one.
- **Lua mods can list the vehicles with `vh.vehicles()`.** It gives each one's name, key and whether a mod added it.
  `vh.find_model` and `vh.model_name` know the add-on cars too.
- **Too many add-on cars no longer stop the game.** The game has room for 23. ViceHook leaves the rest out, says how many on
  screen and writes their names to `ViceHook.log`.

- **Mods can give their add-on cars and peds a name to show.** Put `"cars": [{"name": "my_car", "shown": "My Car"}]` or the same
  in `"peds"` in the mod's `vicerpf-mod.json`. ViceMenu's lists and search, `catalogGet` and the new `shown` field of
  `vh.vehicles()` and `vh.peds()` use it. Spawning goes by the model's name as before. A ped listed there also has its model's
  name instead of only its key.

- **`catalogGet` lists the add-on peds of the mods you have on.** They come after the game's own peds in `"ped"`, and the new
  kind `"addon-ped"` gives only those. The game keeps no names of its peds. So a ped has its name when a loose file of the mod
  has the same name, and only its key when none has. After a game update, the game's new peds show as add-ons until ViceHook
  knows that build.
- **Too many add-on peds no longer stop the game.** By ViceHook's count about 736 fit, and it keeps 50 more places free
  for the game. That many peds at once is not tried in game yet. A ped pack that doesn't fit is left out whole, and so is
  one ViceHook can't count the room for. A message says so, and `ViceHook.log` says how many peds it has, and how many fit
  when that is known. A mod's list that also brings in the game's own peds is never left out. You get a warning when it
  has too many.

- **ViceMenu lists the add-on peds of the mods you have on.** They are on Spawn, Peds, Add-on peds, and in search and
  favourites. Change model has an Add-on peds row too, so you can become one. The rows are only there while the game has one.
- **Lua mods can list the peds with `vh.peds()`.** It gives each one's name, key and whether a mod added it.
  `vh.find_model`, `vh.model_name` and `vh.change_model` know the add-on peds too.

- **The installer brings vicerpf 0.15.0 and mod loader 0.2.7.** It had stayed on vicerpf 0.9.9 and mod loader 0.2.5.
  An update replaces our mod loaders 0.2.5 and 0.2.6 in your mods folders too.
- **An update leaves a newer vicerpf alone.** If you put a newer one in `%LOCALAPPDATA%\ViceHook\vicerpf` yourself, the
  installer keeps it and says so. Before, it put its own older one over it.

- **A Lua mod that spawns something isn't named as slow for it.** The wait for the game was counted as the mod's own time.
  Checked outside the game only.

- **Spawn by name or key makes an add-on ped a ped.** Typing the name of a ped that isn't in the lists made an object.
  Checked outside the game only.

- **Known issue: a pad can't get to the second mod row in the pause menu.** When two mods each add a row there, only the
  first one can be picked with a pad. This isn't new in this version.
- **Known issue: a saved position can leave you too high.** When you go to a saved position in ViceMenu while you sit in a
  vehicle, you can end up about 2 meters above it. We saw it in 1 of 4 test runs of 0.35.0 and don't know the cause yet.

## 0.34.0 (2026-12-25)

- **"Into the nearest vehicle" no longer misses a car that is right there.** The game's own command for the nearest
  vehicle fails when one of the cars around you has no seats loaded, and then ViceMenu said there was no vehicle.
  ViceMenu now looks through the vehicles itself and takes the nearest one with a free driver's seat. We haven't seen
  the fix at work beside a car that causes the fault. Getting into the nearest free car works.

- **1,194 more natives have names.** They cover peds, players, vehicles, tasks, the camera, weapons, sound, video and
  more. The names come from the game's code and scripts, not from tests in the game. 91 have the name GTA V gave the
  same native. The other 1,103 are new names that start with `VI_`, because the real name isn't known, and they are
  marked `inferred-descriptive`. The natives page has a line on what each one does. The old `_0x` names still work.
  `docs/NATIVE-NAMES.md` says how a name is checked.
- **Six natives had a name for the wrong thing, so they have a new one.** The old names still work in C++, Lua, Rust,
  JavaScript, C# and the console. We tried `VI_IS_CLOCK_PAUSED` in the game and it works. What the other five do comes
  from the game's code, not from a test.
  - `SET_WIND_DIRECTION` is now `VI_SET_WETNESS_OVERRIDE`. It fixes how wet the ground is.
  - `GET_TV_VOLUME` is now `VI_GET_SUNSET_TIME`. It gives the hour of sunset.
  - `SET_SPECIAL_FLIGHT_MODE_RATIO` is now `VI_SET_VEHICLE_DRIVING_SPEED_LIMIT`. It limits how fast the driver of one
    vehicle may go.
  - `IS_CINEMATIC_IDLE_CAM_RENDERING` is now `VI_IS_CLOCK_PAUSED`. It tells if the game clock is paused, not if the idle
    camera is on.
  - `SET_VEHICLE_ALLOW_HOMING_MISSLE_LOCKON_SYNCED` is now `VI_SET_VEHICLE_ALL_INDICATOR_LIGHTS`. It switches both
    indicator lights of a vehicle.
  - `GET_CITY_DENSITY` is now `VI_GET_CAMERA_ZOOM_AMOUNT`. It gives how far the player's view is zoomed in, from 0.0 to 1.0.
- **Three natives give a vector.** The headers said they give an entity. They are `VI_GET_WORLD_BLIP_COORDS`,
  `GET_COLLISION_NORMAL_OF_LAST_HIT_FOR_ENTITY` and `VI_GET_LOCAL_ROTATION_OF_ENTITY_BONE`, and had only a `_0x` name before.
- **Four natives take one more argument than the headers said.** Two pointers were down as one entity. They are
  `GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL` and three `VI_` natives that take a stored game time apart. Code that calls
  them by the old `_0x` name has to pass the two pointers now.

- **An entity works as a table key in Lua.** `vh.nearby`, `vh.world` and the other calls give the same key for the same
  entity each time, so `seen[ped]` finds what you kept under it before. A new entity never finds an old one's entry. The
  entry of an entity that is gone stays in your table until you take it out.

- **A mod's drawing no longer blinks while a spawn waits.** `vh.spawn_ped`, `vh.spawn_vehicle` and ViceHook's other calls
  that wait for the game took everything the mod drew off the screen until they were done. Now the mod's last whole picture
  stays up. It stands still for that time.

- **An update no longer calls ViceHook's own files unofficial.** The installer said that about `ViceModSdk.asi`,
  `ViceLuau.asi`, `ViceJS.asi` and `ViceLua.asi`. It now says they came from an earlier install, when that
  install wrote a list of its files (0.12.0 and newer).

- **43 natives had a wrong argument type.** The game reads all 64 bits of these arguments, but the headers and Lua cut
  them to 32 bits, or took two of them as one entity. Where the argument is an address, the game would read from a
  wrong place and could crash. They are plain values (`Any`) now, so a Lua mod can pass a buffer. We tried 7 of them
  in the game and they work: `GET_POSIX_TIME`, `_GET_GROUND_Z_AND_MATERIAL_FOR_3D_COORD`, `GET_CLOSEST_ROAD`,
  `GET_NTH_CLOSEST_VEHICLE_NODE_FAVOUR_DIRECTION`, `_SET_ENTITY_CARRYING_FLAG`, `_GET_ENTITY_CARRYING_FLAG` and
  `REMOVE_VEG_MODIFIER_SPHERE`. The other 36 come from the game's code only.
  **15 of those natives take one more argument now**, so a mod that calls one has to change the call:
  `GET_CLOSEST_ROAD`, `GET_NTH_CLOSEST_VEHICLE_NODE_FAVOUR_DIRECTION`, `GET_POSIX_TIME`, `VI_CREATE_PED_ASYNC`,
  `_0x0B88DA9E042A8057`, `_0x1CCE7A09C5E0E660`, `_0x1DB7C07A600EA75A`, `_0x2021112D62335EEF`, `_0x76517B4F83CD27C4`,
  `_0x8B0CFD21E25B51C4`, `_0xA811ABDA63DACBFC`, `_0xC3A8018F37C83A00`, `_0xEC2A81094EF254A1`, `_0xEE2CB9F59BC22092`
  and `_GET_GROUND_Z_AND_MATERIAL_FOR_3D_COORD`.
  The other 28 keep the same number of arguments: `ATTACH_ENTITY_TO_ENTITY_PHYSICALLY`, `CLEAR_AREA`,
  `GET_PED_WEAPON_GUID_AT_ATTACH_POINT`, `GIVE_PLAYER_RAGDOLL_CONTROL`, `HAS_VEHICLE_ASSET_LOADED`,
  `NETWORK_HANDLE_FROM_MEMBER_ID`, `NETWORK_HANDLE_FROM_USER_ID`, `REMOVE_VEG_MODIFIER_SPHERE`,
  `REMOVE_VEHICLE_ASSET`, `REPORT_CRIME`, `REQUEST_IPL_HASH`, `SET_AMMO_IN_CLIP`, `STAT_ID_SET_BOOL`, `TASK_CONFRONT`,
  `TASK_ENTER_ANIM_SCENE`, `TASK_FLEE_COORD`, `TASK_FLEE_PED`, `TASK_FOLLOW_NAV_MESH_TO_COORD`, `TASK_GRAPPLE`,
  `TASK_PUT_PED_DIRECTLY_INTO_GRAPPLE`, `TASK_PUT_PED_DIRECTLY_INTO_MELEE`, `_CLEAR_VOLUME_AREA`,
  `_GET_ENTITY_CARRYING_FLAG`, `_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA`, `_INVENTORY_USE_MISSION_INVENTORY`,
  `_ITEMDATABASE_GET_BUNDLE_ITEM_INFO`, `_SET_ENTITY_CARRYING_FLAG` and `_SET_FISHING_BAIT`.

- **`ADD_SHOCKING_EVENT_FOR_ENTITY` takes an entity as its second value.** Up to 0.33.2 it was a vector, and the
  native had only its `_0x` name.

- **Known issue: a waypoint teleport can leave the player too high.** After a waypoint teleport in ViceMenu the player can
  stand a few meters above the ground. We saw it in 1 of 4 test runs of 0.34.0, and in older versions too. We don't know the
  cause yet.

## 0.33.2 (2026-12-25)

0.33.1 was tagged but not released: its release build stopped because the installer didn't know 0.33.0's files. Its changes
come out with 0.33.2.

- **ViceHook runs on the Coroq launcher.** Put `ViceHook.dll` and your plugins in one folder and pick `ViceHook.dll` with **Add a mod…** on
  Coroq's Mods tab. `ViceHook.dll` has the export Coroq calls, `coroq_on_title_mapped`, so it needs no adapter. When it can't
  take the game, it gives Coroq a number that says why, and `ViceHook.log` has the reason. Tested in the game with Coroq 1.5.1, built from its source.

- **Keys in use knows Coroq's keys, F9, F10 and F12.**

- **`gameImageSet` can be called twice with the same image.** The second call gives TRUE too. It also no longer refuses the launcher's image
  when ViceHook is still looking at the launcher's own program.

## 0.33.0 (2026-12-24)

- **The red dot on your own phone tile: `phoneAppBadge(id, on)`, and `vh.phone_app_badge(id, on)` in Lua.** It turns the dot on or off without
  adding the tile again, also while the phone is open. The dot stays until the mod changes it, takes the tile off or reloads. A new
  tile starts without one. Until now it copied the dot of the game's Settings tile.

- **Show a text message on the game's own card: `hudTextCard`, and `vh.phone.text(sender, text)` in Lua.** With a layer of yours, the
  phone shows your page when the player opens it while the card is up, and the event `phone_card` says so. Nothing goes in the game's
  messages or the save.

- **A phone tile whose id a game app has is added too.** `phoneAppAdd` took the game's own tile for the mod's, so the mod's tile never came,
  and `phoneHomeApps` left the game's tile out. ViceHook now looks for its tiles only after the Settings tile, where it puts them.

- **Bones in every part of a ped's skeleton are looked up.** ViceHook looked at the first 8 parts only, the game has up to 48. This is
  for `pedBonesSet`, `pedBoneRotationSet`, `pedBoneTransformSet` and the Lua calls. When a bone `pedBonesSet` was given is still
  refused, `ViceHook.log` names it, once for each reason, for the first 16 until the plugins reload. Checked in the game: a call that did 18 of 20 bones
  before now does all 20.

- **The installer updates ViceHook next to a Leonida Undead that runs on it.** It looks for `getTextWidthFont` in
  `ZombieMode.asi`. With it, the old `ViceHook.dll` there is backed up and replaced. Without it, that copy stays as it is.

- **The wiki has the last commands and menu lines that were missing.** `vh help` and `vh doctor`, the lines on the Save
  backups page, and what C#, Rust and Luau each had left out.

- **The Luau page lists every function.** `docs/luau.md` has each `vise.*` call that does something here, what it takes and
  what it gives back.
- **The Chinese README and porting guides match the English ones again.**

- **ViceHook's menus can now show in Florida Driving Sim on a Mac.** It draws the game with Metal, where ViceHook's window
  and `in_frame=1` don't show. ViceHook now gives its picture to Florida Driving Sim, which draws it over the game. We
  haven't tested this on a Mac. [Linux and Mac](docs/wiki/linux-mac.md#florida-driving-sim) has the steps.
- **The log says which step failed when ViceHook can't draw in the game's frame.** The line "could not hook the swap chain's
  Present" now has the step and the error code.

- **`flowRun` and the console's `flow` say so when they don't know a command.** `flowRun` returned 1 before, as if it
  had worked, and nothing ran. Now it returns 0 with the list of commands.

- **The wiki has a page on bringing a GTA V mod over.** It says which kinds convert today, and links to vicerpf's guide for each.
  A car's handling is on the page itself, step by step, with which values come over and what stays behind.

- **The wiki page on GTA V mods shows the easy way first.** That's vicerpf's window, from vicerpf 0.12.0 on.

- **The log shows the size of the game's image.** ViceHook.log's `game image at` line ends with it now, so a bug report
  tells a build with another image size apart.

- `tools/live.py` and `tools/mcp.py` stop waiting when a frozen game doesn't answer on the pipe. They waited until the game ended.

- `tools/live.py` finds the pause map when BACK opens another tab, such as JASON & LUCIA in a new game. It used to leave that tab open, so the part never went on.

- **A pause menu row without a function goes when its plugin is unloaded.** Each reload left the old row in before, so
  after four reloads `pauseRowAdd` had no room left. Rows, Settings tabs and alert pages added in the last statement of
  `ViceHookOnLoad` belong to their plugin now too. That last part is checked offline, not in the game yet.

- **`holdPauseSave` works after another plugin has let go of the same function.** Before, a hook that a plugin had taken
  out again still kept ViceHook from holding the pause menu's Save until the game was restarted.
  Not checked in the game yet.

- **The phone's home screen scrolls.** It shows four rows of apps and moves to the rest, so the lowest rows are no longer cut
  off. ViceHook edits the screen's layout in memory as the game reads it, and no game file is replaced. `[phone] scroll=0`
  in `ViceHook.ini` keeps the game's own.
- **For plugins:** each phone app (`phoneAppAdd`) takes the next free place, and taking one off keeps the others in order.

- **Two phone apps no longer wipe each other's screen.** `phoneScreenShow(0)` takes away only the calling plugin's own layer.
  Before, an app that gave the phone back could clear the one opened after it. A plugin's layer also comes off when it is
  freed or the plugin is unloaded. `phone hide` in the console takes off any layer.

- **Running out of memory while ViceHook looks for the game's natives no longer ends the game.** ViceHook now stays off for
  that run and `ViceHook.log` says so. Checked offline, not in the game.

- **The first text a mod sets no longer stops the picture for a moment.** ViceHook's hook on the game's text now goes in at the start, while the game loads.
  Before, it went in with the first text a mod set, which could be a radio station added in the middle of play. `[text] labels=0` still keeps it out.

- **Turkish.** Fixed wording and context errors in the Turkish menu texts (lang/tr.txt), and added a
  Turkish README (README.tr.md).

## 0.32.0 (2026-12-24)

- **The other anim scene calls are refused off the script thread too.** `animSceneStart`, `animSceneEnter`,
  `animSceneSet`, `animSceneGet` and `animSceneRelease` give FALSE there and `animSceneState` gives -1. ViceHook.log
  says it once for each. A plugin's scenes still go when it is unloaded or switched off. Checked offline, not in the game yet.

- **A sound with a bad number is silent.** A volume that was NaN (the result of 0 divided by 0) went on to Windows. It counts as 0 now,
  and a sound at a place that is NaN isn't heard. This is for `audioPlay`, `audioPlayAt`, `audioVolume` and `audioMove`, and for `vh.audio`.
  Not checked in the game yet.

- **The game's fonts and button icons no longer need vicerpf.** `gameAtlas`, `gameAtlasAt`, `gameAtlasSdf` and
  `drawGameText` in C++, and `vh.game_atlas` and `vh.game_atlas_sdf` in Lua, now read them from the player's own game
  files with ViceHook alone. A mod that draws in Pricedown doesn't have to come with vicerpf any more. The calls are the
  same. If ViceHook can't read a file, it tries vicerpf when the player has it, and `ViceHook.log` says which one was
  used. A font also works when only the button icons can't be read.

- **`phoneCall` tells a plugin about the call on the phone.** It gives whether the phone is ringing, dialing or talking, who the
  other side is, which way the call goes and how the last one ended. It only reads. Ringing and
  incoming calls haven't been seen in game yet.

- **`flow phoneobjects` shows what the phone holds in memory.** It lists the open apps, the home screen's and Contacts' own
  lists and the apps marked as unavailable. It is for tests and only reads. Nothing in the phone is changed by it. Only the
  first 16 apps of the phone's list are shown.

- **A Lua mod's added items, awards and prices can come back after the game loads its item catalogue again.** The mod's
  own list still had them, so an edit of the mod left the items out, and `vh.item_info_add` said `true` for an item the
  game no longer had. ViceMenu now asks the game first, and adds the item when the mod asks again or is edited. Tested
  offline, not seen in game.

- **A plugin that crashes the game, or whose code keeps faulting, is left out of the next start.** One crash in its script, or three
  faults in its other handlers, are enough. ViceHook sets it aside and tells you which one and why. Turn it back on on the Mods page, or type `mods on Name.asi` in the console. A new version of the plugin loads
  by itself. No mod file is changed.
  The notice about it is not checked in the game yet.

- **Safe mode starts the game with every plugin and Lua mod off.** Hold F8 while the game starts, or set `mode=1`
  under `[safe]` in `ViceHook.ini`. No mod file is changed. `safe_key` picks another key.
- **`culprit start` in the console finds the mod behind a problem.** Each start leaves out half of the mods that could be
  at fault. Answer `culprit good` or `culprit bad`. A crash with a crash report counts as bad by itself. After a hang,
  hold F8 at the next start and type `culprit bad`. At the end it names the mod and leaves it out.
  If only a crash or a hang points at a mod, that mod runs once more before it is named.
  If you remove or switch off a mod it is looking at, or ViceHook sets one aside, the search stops and says so.
  Safe mode from `ViceHook.ini` is tested in the game. F8 and `culprit` are not yet.

- **ViceHook.log and the Mods page now say why a mod didn't load, and what to do about it.** Each launch lists every plugin and Lua mod as
  Loaded, Refused or Skipped. A refused one names the missing DLL, the missing function, the wrong kind of file or the ViceHook it needs.
  Not checked in the game yet.

- **ViceMenu has a Save backups page.** Open Main → Mods → Save backups. It lists the copies of your saves, and **Back up now**
  makes a new one. Choose a copy to put it back at the next start. The menu asks first, and the saves you have by then are kept
  as a copy too. You can cancel it until you restart, and a notice after the restart says if it worked.

- **You can put a copy of your saves back from the console.** `saves` lists the copies, and `saves restore` with its number or name puts one in at the next
  start, before the game reads your saves. The saves you had are kept as a copy too, so you can undo it. `saves cancel` takes it
  back, and `saves backup` makes a copy now. Close every other runner first. If you play on for more than a
  day before that start, it asks you again and changes nothing. docs/INSTALL.md says when a restore waits, and it has the steps by
  hand. Tested in the game on larp only.
- **Plugins can use the copies of the saves.** `savesState`, `savesInfo`, `savesList`, `savesBackup`, `savesRestore` and
  `savesCancel` are new exports. docs/PLUGINS.md has an example.

- **A file two mods share stays while one of them needs it.** An update or `-RemoveMod` of one mod took it out for both.
  It goes with the last mod that has it, also when the mods came with different builds of it.
- An update of Kerosene with a big `ViceHook-backup` folder is faster.

- **A mod package now uses the new vicerpf after an update.** `install.bat -Update` left an old vicerpf beside your old
  `install.bat`, and a package you dropped there still used it. The installer now takes the newer of the two. One you
  give with `-Vicerpf` still wins, and so does one on PATH. `-Update` does not replace the `install.bat` you ran, so
  download this release's zip once and use the `install.bat` in it from then on.

- **Lua mods can keep single pad buttons from the game.** `vh.block_pad("rs", "lb")` holds them for one frame, so call it
  every frame. It takes the button and trigger names in `vh.pad()`, plus `"lstick"` and `"rstick"`. The rest of the pad
  still reaches the game, and `vh.pad()` sees all of it. START can't be held.

- **One call says if the player is free.** `gameState(&known)` in C++ and `vh.game_state()` in Lua give the states that are
  on: loading, faded out, fading, the map, the pause menu, paused, switching character, cutscene, dead, a shop's menu, the
  phone and a mod's menu. A state that can't be told is never given as "no". Switching, cutscene and shop menu have not
  been checked in a test run yet. It can't tell that a mission took the controls away.

- **A C++ plugin can ask whether a key is held.** `keyIsDown(VK_SHIFT)` is TRUE while the key is held, from any thread, for keyboard keys,
  mouse buttons and pad buttons. It still reads a key the plugin keeps from the game.
- **A key let go while the console is open no longer stays held for mods.** Plugins and Lua mods get the release of every held key when
  the console opens, so a mod that acts on key-up does so then. A key still held when it closes counts again at its next press.
  `keyIsDown` reads such a key as held at once.
- **Lua and ViceMenu.ini know more key names.** `SHIFT`, `CTRL`, `ALT`, `LBUTTON`, `RBUTTON` and `MBUTTON` work as key names,
  as in `vh.key_down("SHIFT")`. A ViceMenu hotkey still can't be one of them alone.
  None of this is checked in the game yet.

- **What is near a point.** `worldGetNear` lists the peds, vehicles or objects within a radius, nearest first, and Lua has it as
  `vh.nearby(kind, pos, radius)`. `vh.world(kind)` lists all of a kind. What they give goes straight into `vh.delete_entity`. They list
  only what the game has given a script handle: what a mod spawns has one, but some traffic and nearly all of the world's own objects
  don't, and the docs of `worldGetAll` say so now too. docs/cookbook.md recipe 70 names the nearest car.

- **`worldGetAll` and `worldGetNear` take less time.** A call for the objects took 7 to 21 ms in the game, enough to drop a frame. In an
  offline test of a pool that size it went from 1.96 ms to 0.25 ms. Most of the time went to one `VirtualQuery` call and a copy of the whole
  pool. ViceHook now asks Windows about the pages in use only and reads a few bytes of each entity. The lists are the same as before.
  If part of the pool goes away during a call, the entities in it are left out of that call. ViceHook checks the pages again then, so it
  doesn't run into a fault for each ped or object in it.
  `vh.world` and `vh.nearby` gain from it too. In a game test with 72 objects, a call for the objects took about 0.17 ms.
  In a later one, on larp and on VODKA, a call for the vehicles took about 0.06 ms.

- **Mods can ask what is in the way, and where a point is on the screen.** `raycast` and `worldToScreen` for plugins,
  `vh.raycast` and `vh.world_to_screen` for Lua. A ray gives the point it hit, the direction of the surface and the vehicle,
  ped or object. A ray that could not run is told apart from one that hit nothing.

- **A mod has its own .ini and log without writing the code for it.** A plugin calls `configGetInt`, `configGetFloat`,
  `configGetBool`, `configGetString` and `configSet` for `<plugin>.ini`, and `modLog` for `<plugin>.log`, both beside its
  .asi. A set changes one key and keeps comments and order. `configVersion` says when the player edited the file. A log
  over 1 MB becomes `<plugin>.old.log`. No call waits for the disk after the .ini's first read. Lua mods have
  `vh.config.get`, `vh.config.set` (`config.ini`) and `vh.log_file` (`mod.log`) in their own folder. Checked offline, not
  in the game yet.

- **Adding the first item, award or price is safer.** The game could look one row past the end of its own table for a moment.
  ViceHook now puts a copy with spare rows in first, and the bigger table in about 2 ms later. If the game loads its item
  catalogue again in between, the add stops and ViceHook.log says why. Adding and taking out are
  checked in game, a catalogue reload in the middle of one is not.

- **`shopItemAdd` and `shopItemRemove` no longer free a list the game may still be reading.** A changed list is now a new one, and the old one stays until the game closes.
  While a changed list is in, the shop's capacity is 0, so the game doesn't free ViceHook's list when it clears its catalogue.
  A session has room for 4096 lists over all shops; after that `shopItemAdd` returns FALSE when it needs a new one and ViceHook.log says why. `shopItemRemove` still works.
  When a shop's list has the game's own pairs in their order again, the game's own goes back and no new list is needed.

- **Taking out added items, awards and prices is safer.** When the last one goes, the game could look past the end of its own
  table for a moment. ViceHook now leaves a copy of the game's own rows in, with spare rows after them. The next add doesn't
  wait, unless the game has loaded its item catalogue again. A plugin reload puts that copy in first too, and the game's own
  table back about 2 ms later. An item copied from another added item stays when the first one is taken out. If something else
  changes how many records the table has, or the game loads its item catalogue again during a change, the change stops and
  ViceHook.log says why. The first add of each kind logs how big the game's own table is. Adding and taking out are checked in game.
  A catalogue reload in the middle of one and the plugin reload are not.

- **Mods can change up to 512 bones at once, and many in one call.** It was 64. The new `pedBonesSet`, and `vh.bones` in Lua, set, clear and
  check many bones of one ped, and they all change in the same frame. A bent bone also gives its place back when its ped is gone. A ped that has
  no skeleton for a moment keeps its bends. Some bones can't be bent yet: in a game test it did 18 of 20. Bones a plugin set go back when ViceHook turns that plugin off after faults.
- **A Lua mod that bent a ped's root bone no longer takes other mods' bones off when it stops.** `vh.bone_rotation_clear` and
  `vh.bone_transform_clear` with that bone (tag 0) did the same.
- **Mods can change up to 896 of the game's texts.** It was 256. ViceHook keeps another 128 for its own pause rows and radio names, so a mod that
  uses many can't take those. When the room is used up, ViceHook.log says so once. Two quick changes of one text no longer write
  over the text the game is still showing.
- **Two more switches in ViceHook.ini.** `[text] labels=0` stops all changes of the game's texts, ViceHook's own rows and radio names too.
  `[phone] tiles=0` stops tiles on the phone's home screen.

- **No broken saves from the pause menu.** While you're another model (Change model, Play as the nearest NPC), the pause
  menu's Save is refused, and a line at the bottom left says why. Before, that save could load as the other lead. Go back to
  your own character and save again. Plugins can do the same with `holdPauseSave`. A save screen that was already open when
  you changed isn't covered. Not checked in game yet.

- **Lua mods can list the game's weapons.** `vh.weapons()` gives each weapon's name, hash and key, and `vh.find_weapon("Pistol")` finds
  one. `vh.text_height` measures how high a text is drawn, `vh.text_width` takes a font, and C++ plugins get `getTextHeight`.
  Ammo types are not in the list.

- **A refused `clipBegin` no longer breaks the clip around it.** When a number in the box is not finite, it clips nothing,
  and its `clipEnd` closes only itself. Before, that `clipEnd` closed the clip around it, which could be another
  plugin's.
  Not checked in the game yet.

- **Updating a Lua mod keeps your `config.ini`.** A new version's zip replaced the one in the mod's folder. Now yours stays, from `install.bat`,
  the in-game Mods page and `vh deploy`. For mod makers: `vh package`, `tools\vicemod.ps1` and the Lua template's `package.ps1` leave
  `store.json` out of the zip, and `vh deploy` says which file it kept.
  The Mods page part is not checked in the game yet.

- **Cookbook recipes that clean up after themselves.** God mode, police ignore, never reload, the stopped clock and slow
  motion go back to normal when the mod reloads. The waypoint teleport puts you back if it fails halfway, so you don't
  stay frozen in the air. The weather recipe now changes the weather and has a "Back to normal" item.
  Not checked in the game yet.

- **Play an animation clip from C++.** The example in `docs/research/animation-clips.md` plays a stock clip on
  the player and shows how to check when it starts (#70).

- **`animSceneMake` and `animSceneBind` are refused off the script thread.** They give 0 and FALSE there, and
  ViceHook.log says so. ViceHook also looks for the game's thread data again when the place it found before no longer
  has a script context. Checked offline, not in the game yet.

- **The Lua docs now name a weapon the game has for `vh.give_weapon`.** The old example, `weapon_pistol`, gave nothing.

- **A wrong weapon name shows up in the log.** When `vh.give_weapon` gives nothing for a name that isn't in ViceHook's list, `ViceHook.log`
  says so with the name as the mod wrote it, once for each name. The docs named `"weapon_pistol"`, which this game doesn't have.
  They say `"WEAPONSPEC_PISTOL_SERVICE_DEFAULT"` now.
  Not checked in the game yet.

- **The SDK says headings are in radians.** The .NET API said degrees for `Heading`, and main.h and the Rust crate named no
  unit. Only the comments changed.

- **The installer says when vicerpf could not start.** It said "exit -1" before. A game folder with quotes around it or a `\` at the end also works for mods that change game files.

- **Known issue: the game can lose the graphics device and close.** This isn't new in this version. We have also seen it with 0.25.0, 0.27.1, 0.29.2
  and 0.31.0, on two PCs. It has happened in the game without ViceHook too, but we don't know yet if ViceHook makes it more likely. We haven't found
  the cause. If it happens to you, please send us `ViceHook.log`, your graphics card and your driver version.

- **Fixed Luau timers that start themselves again.** A timer with 0 ms that started itself again could run many times in one frame and slow the game. It now runs once a frame. Also, a script that used `vise.timer.after` a lot kept using more memory, because a timer that had run was never let go.
- **`vise.storage.get` gives a copy.** Before, changing a table it gave you also changed the store, and the file only got it with the next `set` or `remove`. Now the change stays out of the store until you call `vise.storage.set`.
  Not checked in the game yet.

- **`mapSpriteAdd` works on the pause map with any texture name.** With a texture named after one of the game's map
  sprites, such as `blip_store_pawn`, the pause map drew the game's sprite and not the mod's. That comes from the game's
  code, it was not seen in the game.

- **`mapSpriteSwap` and `vh.map_sprite_swap` are changed to cover all of the game's map sprites that have a picture.** We checked 3 of them
  in the game. For 433 of 1,565 the swap said it worked and changed nothing. A name the game doesn't have gives `false` now, with a line in
  ViceHook.log. Sprites that draw the same picture change together.

- **A map marker's size works.** `mapMarkerScale` and `vh.marker_scale` said TRUE and changed nothing: the game's own call
  takes no size for this kind of marker. The size is now written where the map reads it, as a multiple of the icon's own size,
  and it stays when the icon changes. FALSE when it can't be written, also on a game version ViceHook doesn't know.

- **Turned bones ask Windows less.** While a mod held a ped's bone turned or moved, ViceHook called `VirtualQuery` at least
  twice a frame for each bone. It now uses the quick check that `memRead` uses.
- **`perf_log=1` counts `VirtualQuery` calls.** The `perf: game thread` line in `ViceHook.log` ends with the calls ViceHook made
  in those 10 s, in how many frames, and the most in one frame.

- **A bad number doesn't reach the game.** A NaN (the result of 0 divided by 0) or an infinity went on to the game from the spawn calls,
  `timecycleSet`, `timecycleVarSet`, `mapMarkerAdd`, `mapMarkerMove`, `gameFieldSet`, `animSceneMake`, `animSceneSet` and the blends of
  `vh.anim.play` and `vh.anim.stop`. They give FALSE or 0 now and change nothing. `ViceHook.log` says it once for each function of the hook. A
  picture, a box or a text with a NaN isn't drawn.
  Not checked in the game yet.

- **Namespace links on the natives page.** A click on a namespace, `PED` for example, filtered the list but left you far
  below it. It now takes you to the first native of that namespace, also without JavaScript.

- **A plugin that fails to start leaves nothing behind.** When a VISE or ScriptHook VI plugin's init returned an
  error, its scripts, keys, events, hooks and menu pages stayed on, and could crash the game later.
- **Shutting a plugin down no longer hangs the game.** A VISE plugin whose shutdown waited for its own thread could
  lock up a reload. Shutdown also runs only once now.
- **Reloading during startup waits its turn.** A reload or a plugin fault while plugins were still loading could
  crash the game. It is now done right after loading.
- **Textures made from pixels survive preloading.** `preloadTextures` marked one that was not drawn yet as failed,
  so it never showed.
  None of this is checked in the game yet.

- **`radioStationTune(0)` ends only your own tune.** When another plugin has tuned the car radio since, that tune stays,
  and the call still returns TRUE. A tune that fails leaves another plugin's tune alone too.
  Not checked in the game yet.

- **Reloading plugins no longer crashes the game when a game thread is still in a plugin's hook.** The hook goes out, and the
  thread can still call the game's own function. ViceHook looks at the game's threads before it frees a plugin. One that a
  thread is still in stays in memory until the game closes, and `ViceHook.log` says so. The new copy loads and runs. This
  also covers a VISE or ScriptHook VI plugin whose start failed, and a hook a module takes out. docs/PLUGINS.md has the
  cases ViceHook can't see, and when each reload keeps one more copy.
- **ViceHook's own late hooks leave a plugin's hook on the same function alone.** Bone poses, `pedsDressed` and the pictures
  took it off when their own hook was refused, and that could crash the game. The overlay counted its hook as on when it
  wasn't. Now it says so in `ViceHook.log` and tries again.
- A VISE plugin can use its host's log until its DLL is gone. Before, a call from its DllMain during a reload crashed the
  game.
- Drawing on the phone's screen: a set-up that failed is tried again every 5 seconds, not on every call, and
  `ViceHook.log` gets at most 4 lines about it.
- **A long notice goes onto more lines in its box, up to 6.** The one after a crash ran past the box on one line.

- **For test runs:** the self-tests of ViceMenu and ViceHookTest wait 15 s at every game start again. They took a game start for a
  reload and waited 1 s, so the first teleport could let the player go on ground that hadn't loaded. `settle N` in the word file
  still sets the wait, as in `settle 1 weather1`, and `tools/live.py` writes `settle 1` itself.

- **Shop lists a mod changed are now safe when the game loads its item catalogue again.** ViceHook kept the address of
  the old list and could write it into the new catalogue on a plugin reload, or write to freed memory. It now looks
  the shop up again each time and leaves the game's new list alone. The mod has to make its changes again, and
  ViceHook.log says so at the next change or reload. While the catalogue is still loading, `shopItemAdd` and
  `shopItemRemove` (`vh.shop_item_add` and `vh.shop_item_remove`) are now refused, and `shopItems` is -1
  (`vh.shop_items` is nil). The add and the remove are also off on a build where ViceHook can't find how the game
  reads a list's capacity.

- **A menu teleport now holds you until the ground is really there.** It has to be loaded and stay at one height for 2 s,
  and it waits 30 s at most. After that you go back to where you were and a notice says so. For 10 s after a landing it
  holds you and your car again if the ground unloads, and puts you back up if you sank into it. Before, you were let
  go after 5 s either way and could fall through.
- **A menu teleport right after a save loads now waits for the game's own scene to end.** The game puts you on the
  save's spot near the end of that scene, so a teleport before that was undone. You stay where
  you are until 3 s after the scene, 35 s at most, and a notice says so. If you load a save while the game is already
  running, a teleport in the few seconds before that scene can still be undone.

- **`vise_plugin_shutdown` and `shvi_plugin_unload` can call natives when plugins reload.** Before, ViceHook refused
  every native a plugin called there, so a plugin could not delete what it had made. A ViceHook unload handler already
  could.
  Not checked in the game yet.

- **ViceHook has a wiki.** It has a path for players and a path for modders: install and update, the first ten minutes,
  every ViceMenu page, a first Lua mod and a first plugin, each part of the API with an example, and what to do when
  something doesn't work. It is at https://vicehook.com/wiki/, and the zip has the same pages in `docs\wiki`. A few links
  in the zip's copy go to files that are only on GitHub. The old
  docs pages are still there and link to the new ones.

## 0.31.0 (2026-12-22)

- **Entity tags stay now.** A tag set with `entityOwnerSet` or `vh.entity_owner` was gone after about a second, even with
  the entity still there. It now stays until the entity is gone.

- **Mods that add items too early while the game loads are now told to wait.** This fixes two faults with added items,
  awards and prices. If a mod added one before the game's item catalogue was loaded, the game could load the catalogue
  again and ViceHook could put a freed table back. The add is now refused until the catalogue is ready, and ViceHook.log
  says so. If the game loads the catalogue again later, ViceHook leaves the new table alone, and the mod has to add its
  items again. The game also no longer tries to free ViceHook's copy of a table when it clears the catalogue. Found by
  reading the code, not seen in game.

- **Four more natives have names.** `GET_VEHICLE_DOOR_ANGLE_RATIO` and `GET_VEHICLE_DIRT_LEVEL` read a number from 0 to 1,
  `TASK_GOTO_ENTITY_OFFSET_XY` sends a ped to a spot beside an entity and `SET_CINEMATIC_CAM_SHAKE_AMPLITUDE` sets how
  hard the cinematic camera shakes. The names come from the game's code and scripts. None of the four was run in the game
  yet. The old `_0x` names still work. `docs/NATIVE-NAMES.md` says how a name is checked.

- **The installers find the VODKA that AmericasLauncher built.** The files go in `mods` beside that `vodka.exe`, not in
  `release` or `release\deps`. If ViceHook is in the installed VODKA's `mods` folder too, both are updated. Checked on
  made-up folders and against the public source of both, not in the game yet.

- **Copies of your saves.** ViceHook copies your saves once each time it starts, and keeps the last 10 copies in
  `%LOCALAPPDATA%\ViceHook\save-backups`. It only reads the save folder, and the game doesn't wait for it. `[saves] backup=0` in
  `ViceHook.ini` turns it off, and `folder=` names the data folder of a runner ViceHook doesn't know. Putting a copy back is by hand for
  now, with the game closed. docs/INSTALL.md has the steps.

- **The installers know more runners.** `install.bat` and `install.sh` now find larp-more-better, ReVIctory, MiniXS,
  Kovak, Vodka-RDNA, Larp-AMD, Bogdy's VIctory, and what AmericasLauncher and VILauncher installed. If a runner
  they know loads no mods, like Vesper, they tell you what to do. They leave a `mods` folder that is Keystone's alone,
  unless ViceHook is already in it. [docs/INSTALL.md](docs/INSTALL.md) lists the runners they know. Checked on made-up
  folders, not in the game.

- **See your mod's places in the world.** `require("debugdraw")` lets a Lua mod draw lines, boxes, spheres and labels in the world, and a
  label with a box over a ped, a car or an object. It starts off, so you can leave the calls in your mod. `examples/xray` shows it, and
  the cookbook has a recipe.

- **Missions in a few lines.** `require("mission")` gives a Lua mod a list of steps: go somewhere, wait, or any check of your own, with a
  time limit, an objective on screen and a marker on the map. It fails when you die or run out of time. `examples/delivery` shows one, and
  the cookbook has a recipe.

- **Send a ped or a car somewhere.** `require("nav")` lets a Lua mod send a ped on foot or in a car to a place, and tells it when the ped
  is there, got stuck, died or left the car. It gives the task again when the ped is stuck, and it can put a marker on the map.
  You can also set the longest time a trip may take.
  `examples/errand` sends a car to your waypoint, and the cookbook has a recipe.

- **Put characters in your mod.** `require("npc")` lets a Lua mod spawn peds that take orders: stay, go somewhere, follow you, guard a place,
  fight or leave. It tells the mod when one dies, arrives or gets near you, and removes them all when the mod reloads. `examples/lookout`
  puts two lookouts on guard ahead of you, and the cookbook has a recipe for a bodyguard.

- **Put a HUD in your mod with a few lines.** `require("hudkit")` gives a Lua mod labels, counters, bars, timers, checklists, short
  messages and yes/no questions. Pieces at one place stack, fit any window shape and share one theme you can change.
  `examples/getaway` shows them, and the cookbook has a recipe.

- **A troubleshooting page.** docs/TROUBLESHOOTING.md goes by what you see, like no menu, a mod that doesn't load, or a crash at boot. Each one
  has the line to look for in `ViceHook.log` and what to do. `ViceHook-crash.txt` has its address, and ViceMenu > About can copy it.

- **You can write your first Lua mod with only the ViceHook zip.** `lua.exe` is in it now, so `.\vh.bat test` works without installing Lua. `.\vh.bat deploy`
  finds your mods folder by itself, in the same places as `install.bat`. If ViceHook is in more than one, it lists them and you pick one with `-Mods`.
  Every `vh` error now says what to do next. The steps are in [docs/vh.md](docs/vh.md).

- `vh test` works when your Windows user name has letters like Ł or Ж. One test of a new Lua mod failed there.
- `vh deploy` says when a zip is damaged, and puts nothing in. It said "deployed".
- `vh package` says what a version can be when `manifest.ini` has one like `1/2`.
- The link to the Lua API in `docs/vh.md` works in the ViceHook zip.

- **`memRead` and `memWrite` are fast in a big heap.** A small copy in a 64 MB region took 44 us to 0.2 ms and now takes about 0.35 us.
  That is for copies of up to 16 pages of memory already in RAM. Longer copies, memory Windows moved out of RAM and large pages take as long as
  before. They refuse the same bad addresses as before.

- **A plugin can keep chosen gamepad buttons, triggers and sticks from the game.** `holdGamePad(module, owner, mask)`
  holds them for one frame, so call it every frame. The rest of the pad still reaches the game, and `getPadState` sees
  all of it. A plugin that unloads, faults or stops asking lets go by the next frame. A button that is still down then
  stays held back until it is let go. START can't be held, so the pause menu always opens. On the control pipe,
  `pad HOLDS` lists who keeps what and `pad FREE` gives the game the whole pad. `[input] pad_holds=0` in `ViceHook.ini`
  turns it off. The pipe's `pad` line also takes `LS` and `RS`, the stick clicks. Pads that the game reads itself, not
  through xinput1_4.dll or SDL, aren't held.

- **ViceHook now reads a DualShock 4 over Bluetooth.** Its reads were too short for the pad's Bluetooth reports, so the
  buttons never arrived. A DualSense's short Bluetooth reports can't be mistaken for USB ones now either. This was tested
  with made-up reports. No real pad has tried it yet. If a pad doesn't work, `ViceHook.log` has the longest report length
  it gives, the error if its reads stop, and the ID and length of the first report ViceHook doesn't take.

- **Buttons in a Luau script's window work past the first one.** In a `vise.ui` window only the first button, checkbox
  or slider saw a click. Now the one under the mouse gets it, and only that one. A slider follows the mouse until you let
  go. A click on a window with buttons no longer reaches the game. Checked offline, not in the game.
- **`vise.ui.same_line` puts widgets side by side.** The second one was drawn over the first. It now goes to the right of
  it, or in a new row if there is no room.
- **`vise.ui.canvas_update` works without a stride, and canvases are given back.** It did nothing without one. A buffer
  that is too small gives `false`. `canvas_destroy` frees the pixels, and so does the end of the script. `canvas_draw`
  takes the opacity from its last argument, `a`.
- **`vise.ui` follows a change of window size.** It kept the size from its first use. Colours and clip boxes a script
  leaves on are put back after each call.
- **`vh.ui.same_line` gives a click to one widget.** A click on the right one also pressed the left one. A row holds two
  widgets, and a third one starts a new row. It was drawn over the second.
- **The press that opens a `vh.ui` window is not a click in it.** The mouse, a pad's A or Enter also pressed what came up
  under the mouse or the highlighted row. Now it counts once you let go and press again.

- **ViceHook no longer writes over the first bytes of `PLAYER_PED_ID`.** Every plugin's tick starts there, and another mod that checks or hooks
  those bytes could refuse to start or stop working beside ViceHook. The tick now comes from a call inside the function. If the function or the
  call isn't the one ViceHook knows, it hooks the first bytes as before, and the `tick on PLAYER_PED_ID` line in `ViceHook.log` says why.
  `[debug] tick_entry=1` in `ViceHook.ini` brings the old way back. The new tick was tested beside a jump of our own
  tests, not beside a real mod. A plugin still can't hook `PLAYER_PED_ID` with `hookInstall`, and `ViceHook.log` now says why.

- **One menu is on after an install.** `install.bat -Menu Kerosene` left you with no menu if you had turned Kerosene off
  before. It turns it back on now, and so does Enter at the menu question. `-Menu ViceMenu` turns Kerosene off, so the
  two no longer open together. If Kerosene can't be downloaded, the one you have stays, and ViceMenu isn't added beside
  it. If both are on already, a plain `install.bat` keeps ViceMenu and turns Kerosene off. It left both on before. On
  Linux and Mac, `install.sh` leaves ViceMenu out when Kerosene is there.

- **Asking the game for the ground's height works from Lua, Luau and the console.** The cookbook's waypoint teleport said
  "No ground found there" every time. Memory from `vh.buffer`, a `buf` argument of `vise.native.call` and the console's `&0`
  to `&7` now start on a 16-byte boundary. Natives that write a vector failed before, and
  `PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING` could crash the game. Put vectors at offsets that divide by 16.

- **The console opens with the key left of 1 on French, German and most other keyboards.** That's
  `²` on a French one and `^` on a German one. Before, ViceHook looked for the US `` ` `` key, which is `ù` or `ö`
  there. A `console_key` line in `ViceHook.ini` works as before. A hotkey or a plugin that already uses that key stops getting it.
  `keyToText` now uses the keyboard layout of the game's window, for every plugin that calls it.

- **The console's `spawn` puts things in front of you.** It read your heading in the wrong unit, so they came up 3 m
  north of you.

- **A Lua mod can delete what it spawned.** `vh.delete_entity(entity)` deletes a vehicle, ped or object, and
  `buf:set_entity(offset, entity)` writes a handle into a `vh.buffer` for the other natives that take a pointer to one.
  Before, a mod had no way to give `ENTITY::DELETE_ENTITY` what it needs.
  It leaves the player's own ped and the car they're using alone. Cookbook recipe 63 shows it.

- **Saving an edit to a Lua mod no longer removes what the new version just set.** Text labels, weapon stats, wheel items, phone apps, the
  camera view, bones and time cycle values the mod set went away on each save, and item keys, awards, prices and shop items on every other
  one. The old version's go first now. When the edit doesn't load, they are set again for the version that keeps running.
  An item key the new version adds again stays in the game, so edits no longer use up the 40 item changes the game takes a run. When two mods
  set the same name, an edit of one no longer replaces what the other set last. `vh.text_label_clear`, `vh.phone_app_remove`,
  `vh.wheel_item_remove` and `vh.camera_view_mode_set(-1)` take out only what the mod set itself, so a mod's `vh.on_unload` leaves the other
  mod's alone. An edit that drops an item other items of the same mod were copied from no longer blocks item changes for the mod's other
  items. `vh.item_info_remove` returns `false` while another item of the mod was copied from that one, and `vh.award_add` returns `false`
  for an item the last version made and the edit has not added yet.

- **ViceMenu no longer wipes your settings when ViceMenu.ini can't be read at start.** When another program had the file open, ViceMenu took it
  for a first start and could save the defaults over your settings, garage and hotkeys. It now tries for 3 seconds, then starts with the
  defaults, saves nothing and keeps trying. ViceHook.log says when it can't read the file and when it can again.

- **Insert lets Lua mods clean up first.** `vh.on_unload` ran when a mod's files changed and on Reload Lua mods, but not when Insert
  reloaded the plugins. So whatever a mod had changed in the game stayed changed. It runs then too now, with `"reload"`.
  ViceLua and ViceLuau do the same.

- **`install.bat mod.zip` works from a folder with an `&` in its name, like `R&D`.** It said to rename the zip.

- **An update of Kerosene keeps a copy of the files you changed.** `install.bat` puts them in `ViceHook-backup` before the new ones go in.

- **A mod loader update that stopped halfway is finished the next time.** If only an older `vicerpf_mods.dll.new` was left in the
  mods folder, the installer left you with no loader. Now it puts in the one from the zip. It keeps a file it doesn't know
  and says so.
- **The installer's note about larp is right when larp has its own mods folder.** It used to say you had no mods folder, after it
  put ViceHook in the one in AppData. Now it names that one, and still says what to do if your build loads no mods.
- **A VODKA that a portable AmericasLauncher names is found every time.** The installer could skip it when it came across VODKA
  first.
- **`install.bat` takes a zip from a shared folder.** A zip on `\\server\share` could not be opened.
- **A zip with two Lua mods in it gets a clear answer.** The installer names them and says to get each mod's own zip, or copy the
  folders in yourself.

- **Mod packages with file names that don't belong are now refused.** Uninstall and `-RemoveMod` name each file they leave alone.
- `install.bat -Uninstall` now says it when the list names only files outside the mods folder. It said the list can't be read.
- `install.bat -RemoveMod` says it when it can't read what a package installed, and changes nothing. It stopped with an error.
- `install.bat -Uninstall` goes on with the next mods folder when an empty folder is in use. It stopped there.

- `install.bat -Uninstall` takes out everything after an install that stopped halfway.
- An update of a Kerosene with many files is faster.

- **An update of a mod takes out what the new version doesn't have.** Old plugins, loose files and game data go, in the game and with `install.bat -Mod`. A file you changed stays. If a file of the new version can't be written, or there is no room for its game data, the old parts stay too.
- A Lua part the new version doesn't have goes to `ViceHook-backup`, with what the mod saved in it.
- `install.bat -RemoveMod` also takes out a mod's plugin that is turned off.
- A mod's record is written whole or not at all, so a full disk can't leave half of one.

- **A mod's zip made in Explorer keeps the accents in its file names.** `install.bat -Mod` and the mod list in ViceMenu read them wrong, so a mod didn't find its own files.
- `install.bat` says so when a file in a mod's zip, a mod from the list, an update or Kerosene's download is damaged, and changes nothing.
- A mod can't have the id `nul`, `con` or `com1`. Windows keeps those names for devices, so the mod went in without its folder.

- **Lua mods can add a radio station.** `vh.radio.add("my_station", "My Station FM", "music")` makes a station from the music
  in one folder of the mod, and `vh.radio.tune` tunes the player's car to it. `vh.radio.icon`, `vh.radio.now` and
  `vh.radio.remove` go with it. The stations go away with the mod. You can't pick one on the car's radio row yet.
- **Fixed: the car stayed on a plugin's station after the plugin was unloaded.** When a plugin put the car on one of the
  game's stations with `radioStationTune`, the car now gets its own station back when that plugin is unloaded or reloaded.

- **`tools/live.py` says SETUP when a part could not test something.** A part logs `selftest SETUP: WHAT (WHY)` for that. It used to end as PASS. The MCP server's `run_part` shows that line, and `tools/results.py` counts it.

- **The installer finishes a mod loader swap that stopped halfway.** If an earlier run left only `vicerpf_mods.dll.new` in
  a mods folder, the next `install.bat` from the same zip renames it to `vicerpf_mods.dll` and says so.

- **Lua exports can pass nil.** An exported function can return `nil, "why"`, and a call can have a nil before a later
  argument. Both were an error that turned the calling mod off.

- **`vh.wait(0)` and `vh.after(0)` always wait for the next frame.** The first `vh.wait(0)` in a timer went on in the
  same frame. So did a `vh.after(0)` called in a menu item, a hotkey, or an event or key handler.
  A `vh.after(0)` made while the mod loads now runs after the first `vh.on_frame`, not before it. If `on_frame` needs
  something set there, set it while the mod loads.

- **`vh.settings` no longer offers a number past `max`.** With min 0, max 10 and step 4 it offered 12, and the mod went back
  to the default at the next load. A step of 0 or less is an error now.

- **`vh.store` keeps the old value when a new one can't be saved.** After a value past 4 MB, `vh.store.get` gave the
  refused value and every later `set` failed too. A `delete` or `clear` that can't be written keeps the values too.
- **`vh.store.get` gives a copy of a table.** A change to it was in the store before `vh.store.set`, and a refused `set`
  still kept it. Call `vh.store.set` after you change the table, or the change is lost. If another part of the mod sets
  the same key, get the table again before you change it.

- **Fixed two crashes from Lua values.** An event with a payload that a mod has no memory left for closed the game, and so did
  a console line with a value whose `__tostring` fails. The mod is turned off now, and the console shows the error.

- **Fixed a crash when a Lua export's arguments or results can't be copied.** That happened when the other mod had no
  memory left for them, or when a result's `__len` failed. The calling mod now gets an error naming the export.

- **Lua and Luau: copies have a size limit.** A value passed through an export, an event or the mod's saved data can be
  at most as long as the mod's memory limit as JSON, 64 MB for Lua and 16 MB for Luau. Past it is an error the mod can
  catch. Events and saved data keep their own smaller limits: 32 KiB for an event, 4 MB for `vh.store` and 64 KiB for
  `vise.storage`.
- **Lua and Luau: an export uses its caller's instructions.** A call to another mod's export runs on what is left of the
  caller's limit, so two mods can't keep each other going forever. A Luau script also can't get more by catching the
  error.
- **Lua and Luau: at most 32 export calls inside each other,** over all mods. One more is an error the mod can catch.
- **Lua: the name of an export has to be a string.** Anything else is an error the mod can catch.
- **Lua: mods close more safely.** Every mod is off before the first one closes, so a cleanup function can't call into
  another one.
- **Luau exports can pass nil.** An exported function can return `nil, "why"`, and a nil at the end is counted.
- **Luau: a result that can't be copied is an error.** An export that returns something that can't be copied, such as a
  function, is now an error for its caller, and it says which result it was. Before, the caller got nil or nothing.
- **Luau: `vise.on_tick` works inside a tick handler.**
- **Luau: `vise.storage` refuses a value it could not read back.** With tables nested 32 deep, the next load started
  with an empty store and kept the old file as `.json.bad`. `set` now gives `false`.
- **Luau: a store over 64 KiB can shrink.** `vise.storage.remove` now works on it one key at a time.

- **Fixed a crash when a Lua export returns very many values.** Thousands of values now come back whole. If there are
  more than Lua can hold, the calling mod gets an error naming the mod and the export.

- **`vh.settings` checks its numbers.** An endless `min`, `max` or `step` is an error that names the setting. A `step`
  that makes more than 10000 steps still loads, and the page shows every second one, every third one and so on.
- **The fake game runs timers when the real one does.** A `vh.after(0)` made while the mod loads, or in a menu item or a
  key handler, runs in the frame after the next one. A test that expects it after one `fake.frame()` needs
  `fake.frame(2)`.

- **Lua and Luau: a mod that is out of memory is turned off.** ViceHook says so in the log. The game goes on when the
  memory runs out while ViceHook hands the mod a key, a timer, an event or a text.

- **ViceMenu no longer deletes `memory_mb` from ViceMenu.ini.** The first save of any setting removed the line under `[lua]`, so Lua mods were
  back to 64 MB at the next start. Taking the line out while the game runs now also goes back to 64 MB.

- **The Lua editor types ask for an entity where the function takes one.** `vh.ped_worn`, `vh.ped_ammo`,
  `vh.vehicle_wheels`, `vh.game_field` and 9 more said a number, which is an error in the game.
  `vh.vehicle_paint_nearest` said `Entity`, a class that does not exist.
- The help for `vh.item_info_add` named `vh.give_item`, which does not exist. It is `vh.give_weapon`.

- **Two Lua mods can't take each other's name page any more.** When a mod called `vh.ask_text` while another mod's name page was open, the
  second took the page over and the first never got an answer. Now the first keeps its page, and the second gets `false` and
  "another mod's name page is open", so it can ask again later. A page
  the player closed the menu over gives way. `vh.ui.text_input` and a settings page show the reason. Without ViceMenu the reason is
  "there is no menu to ask with". `vh.ask_text` returns `true` when the page is on its way.
- **Editors know more of the Lua API.** `vh.pad` lists `kind` (`"xbox"`, `"playstation"` or `"other"`), and the lists from `vh.ped_worn`,
  `vh.ped_worn_keys` and `vh.ped_body` show their fields.
- **The Lua docs say what `vh.thumb` and `vh.award_add` answer.** `vh.thumb` also takes `"ped"` for animals and gives nil and the reason for
  a person. A refused `vh.award_add` gives `false`, and ViceHook.log has the reason.

- **ViceMenu asks about the update check only when you haven't answered.** On a first start with no ViceMenu.ini it asked again, even
  when ViceHook.ini already had an answer.

- **A ViceLuau script can read its own `.ini`.** `vise.ini.read("mymod.ini")` gives a table of the sections and their
  keys. The file has to be in the mod's own folder.

- **Luau: a storage value that is too big doesn't block later saves.** When you set a new value,
  `vise.storage.set` gives `false` and the old value stays. `remove` and `clear` also give `false` and change nothing when the file can't be written.

- **Push and Fly go where the camera points.** Gun mode Push and Fly for vehicles read the camera's radians as degrees, so both went almost straight north whichever way you looked.
- **A ped from the Spawner faces you.** ViceMenu added 180 to a heading that is in radians, so the ped faced some other way.

- **A mod whose game files are a new size now installs.** `install.bat` stopped vicerpf at its first note or warning. vicerpf prints one when a changed file is a different size from the game's, or when two mods change the same file. The mod's game files weren't installed, and `-RemoveMod` didn't know the mod. A mod whose game files couldn't be unpacked, on a full disk for example, wasn't recorded either. If that happened to you, download this release's zip and install the mod with the `install.bat` in it. `install.bat -Update` doesn't replace `install.bat` itself.

- **The cookbook shows how to keep a value on a ped.** Recipe 62 sets, reads and removes one on the ped's blackboard with the game's own
  natives. The same natives passed in a game run of the test plugin.

- **Two games on one PC can each have their own control pipe.** Set `name = ViceHook-2` under `[pipe]` in one game's `ViceHook.ini`.
  `tools/live.py --pipe NAME`, or `VICEHOOK_PIPE` for it and the MCP server, picks the game.
  `tools/live.py` stops before it writes anything when the game on the pipe has another mods folder, or when it can't tell.
  `--any-folder` runs without the check on a ViceHook older than 0.16.0, or when the game's folder can't be seen from here.

- **A save that fails no longer ruins a prop set you saved before.** ViceMenu now writes the set to a new file and puts it in place when it is
  complete, as it does with its settings. A full disk or a crash in the middle used to leave the old set cut short.

- **The installer replaces an older mod loader.** Running `install.bat` from this zip replaces an older `vicerpf_mods.dll` of ours
  in your mods folder, and copies the old one to `ViceHook-backup` first. It keeps a build it doesn't know. `install.bat -Update`
  from 0.30.0 or older does not do this, so run it from this zip.

- **A Lua mod's or Luau script's saved values are no longer lost when their file can't be read.** ViceLuau used to replace a broken
  `scripts\.data\<script>.json` with an empty one. It now keeps it as `<script>.json.bad` and says so in ViceHook.log. When another program has
  that file, or a Lua mod's `store.json`, open at the first read, `vise.storage` and `vh.store` now give an error and try again on the next
  call. Before, the mod started with an empty store and its next save wiped the file. A Lua mod that reads its store as it loads is loaded
  again when the file can be read within 5 seconds. After that it needs Reload Lua mods. A full disk no longer leaves a Luau script with a
  cut store.

- **Typing in a mod's text field no longer opens it again.** `vh.ui.text_input` asks for the text on ViceMenu's name page. The mod's
  window took the Enter or A that saved the text as a press on its own row, so the page came straight back. Backspace, Esc and the
  arrows moved its rows too. A mod's window now reads no keys, pad or mouse while the page is open. `vh.asking()` tells a mod that
  reads keys itself. If the menu was closed before, it closes again with the page. The page also gets the keys when the mod has
  them to itself with `vh.input_owner`.

- **A ped spawned by name faces you.** ViceMenu added 180 to a heading that is in radians, so the ped faced some other way.

- **`install.bat -Uninstall` removes the files you turned off too.** If a file was off during an update, uninstall used to leave
  ViceHook there and lose its list. Now it takes out the files on its list, on or off. If you switched menus with this
  version or a later one, the menu you had before goes too. A file you changed is still kept, and the list keeps it until it
  is gone.
- **The installer's list of files survives a stopped install.** It used to write over `ViceHook-installed.json`, so a stop
  halfway left half a list. Now it writes a new file and swaps it in. If only the new file is left, the
  next run puts it in place. If a list can't be read, uninstall says so and removes nothing. If a list can't be written, the
  installer says so, goes on to the next mods folder and exits with an error.

- `vh deploy` takes a folder or zip with `[` or `]` in its name.

- **One press no longer works in two windows of a Lua mod.** Enter, a click or a pad button that closes or picks a window
  used to press a button in the next one too. Where two windows overlap, only the one on top takes the click.
- **Sliders in Lua mods don't jump when their window opens.** The click that opened the window could move one.
- **`vh.stats().frame_fns` is one higher.** ViceMenu now has a frame function of its own in each mod, for `vh.ui`.

- **The vicerpf in the zip is 0.9.9.** It was 0.9.8. The installer downloads the same version when a mod needs vicerpf and the PC has none.

- **The wanted example gives your stars back.** After a reload with "Never wanted" on, you got no stars until you switched it on
  and off again. Now a reload gives back the game's own number, and the police notice you again. It needs 0.16.0 or newer now.

- **The waypoint example always lets you go.** After an error or a reload in mid-air it could leave you frozen 300 m up.
  Now it lets you go and puts you back where you started. It needs 0.16.0 or newer now, for `vh.on_unload`.

- **The weather example's weather stays.** It now sets the weather the way ViceMenu does. It also has "Back to normal",
  which gives the weather back to the game in about a minute. "Forget my picks" does that too.

## 0.30.0 (2026-12-22)

- **A car's own brake bias: `VH_HANDLING_BRAKE_BIAS` for `vehicleHandlingSet` and `vehicleHandlingGet`.** The split of the brakes
  front to back, 0 to 1 (0.58 on a banshee), in the same chassis record as the brake force, so setting it changes only that car.
  At 0.1 a banshee braking from 13 m/s took 7.6 m to stop where it took 5.4 stock.

- **Anim scenes for plugins and Lua mods: `animSceneMake` and the other `animScene` calls.** An anim scene is the game's .zas state
  machine: states, transitions on the scene's own variables, and the peds and props it plays. A plugin makes one by name (stock, or a loose
  file through vicerpf), places it, starts it, walks a ped in (`animSceneEnter`), and sets and reads its bool, int, float and hash variables,
  which is how the game's scripts move a scene from state to state. ViceHook holds the scene until the plugin lets it go or unloads (16 from all
  plugins). Lua mods get the same as `vh.anim_scene` (make, release, bind, start, enter, state, list, has, set_bool, set_int, set_float,
  set_hash, get_bool, get_int, get_float, get_hash), 4 per mod, released when the mod unloads or reloads (W8).

- **Read the phone's reminders card: `phoneReminders`.** The card on the phone's home screen ("Reminders, 6 Notifications")
  lists new texts, news and social posts. `phoneReminders` gives each one's source (a message thread, a social account or
  a news item), its title and action as text labels, and its kind. The game builds the card each time the phone opens, so
  ViceHook keeps a copy from the last time the home screen was up. Lua mods get it as `vh.phone.reminders()`. Build
  1.0.2.1 only.

- **`vh.wardrobe(ped)` lists the player's wardrobe in Lua.** It gives the keys `vh.item_count` takes, in the game's order, the same list as
  `wardrobeItems`. Items a mod granted are in it too. It returns nil and a reason for another ped, or for a wardrobe the game hasn't filled yet.

- **Drop a mod's zip on `install.bat` to install it.** Several at once work too. A zip it can't install changes nothing, and the message says what
  to do: download it again, unzip ViceHook's own zip first, or copy a plugin yourself. The README names the one file to download,
  `ViceHook-<version>-windows-x64.zip`. A mistyped option is named in one line now, and running `install.bat` from inside the zip says to unzip it first.

- **Updating a mod keeps what you saved in it.** A mod's zip could carry a `store.json` of its own, and it replaced yours. Now the one
  in the mod's folder stays, from `install.bat`, the in-game Mods page and `vh deploy`. For mod makers: `tools\vicemod.ps1` and
  `vh package` leave your own `store.json` out of the zip.

- **`catalogGet` gets its weapons, clothing and kits back after vicerpf 0.9.5 to 0.9.7.** Those three versions wrote empty lists, and ViceHook kept
  them until the next game update. It now asks vicerpf again when the saved weapon list is empty. Update vicerpf to 0.9.8 or newer first.

- **A mod whose plugin has an accent in its file name now installs from the menu.** It can be switched off and removed there too.

- **Mod packages with file names that don't belong are now refused.**

- **A mod zip that can't be unpacked is now refused before anything changes.**

- **Rust: the raw calls that take a `double` have the right types.** In the `vicehook` crate's `sys` module `gameFieldSet` took a pointer
  where the C call takes a `double`, so the game got a wrong value. It takes an `f64` now, and `gameFieldGet` takes a `*mut f64`. Code
  that calls one of these two has to pass the new types.

- **The mod loader in the zip is signed now.** `vicerpf\vicerpf_mods.dll` is vicerpf-modloader 0.2.5. It fixes a crash under VODKA when a mod's
  loose streamed file replaces one of the game's, and a mods folder on a real drive G: works under VODKA now. A damaged game .exe no longer
  stops the game. Updating ViceHook does not replace a `vicerpf_mods.dll` that is already in your mods folder.
  If you have one there, close the game and copy the one from the zip's `vicerpf` folder over it. Keep only one copy: two copies of 0.2.5 no
  longer both run, but an older copy beside it still does.

- **The vicerpf in the zip is 0.9.8, and it's signed.** It was 0.8.0, which wasn't. The installer downloads the same version when a mod needs vicerpf and
  the PC has none.

## 0.29.2 (2026-12-21)

0.29.0 and 0.29.1 were tagged but not released. 0.29.1's own self-test of ViceMenu failed before it went out: the test changed the player's
model during an autosave. Their changes, under 0.29.1 and 0.29.0 below, come out with 0.29.2.

- **Known issue: a waypoint teleport can leave the player too high.** After ViceMenu's waypoint teleport the player can stand about 4 m above the ground at some spots. In our tests it was
  one street, in 3 of the 5 times a run on one PC went there, and never on the other PC. We don't know the cause yet.

- **Known issue: a slow first load.** In one of 10 test runs the screen stayed black for about 34 seconds after the game started, where 3 to 7 is usual. We don't know the cause yet.

- **The phone calls no longer slow down on a busy PC.** ViceHook asks Windows whether memory can be read before it reads
  the game's script data, and it asked again for every 4 KB page of every read, about a thousand times for one phone
  call. It now keeps the answer for the rest of the frame. `phoneMessageState` also reads the game's table once a frame:
  asking for all 229 messages of a test save took 0.2 s, and up to 1.8 s in slow runs, and now takes under 1 ms once
  the table is read. Memory that is freed or protected in between is still refused. Tested in game (B41).

- **Fixed: ViceHook could keep a mod's `version.dll` beside the game's program from loading.** Since 0.21.0 ViceHook loaded Windows' own `version.dll` and `winhttp.dll` when it started. With ViceHook's loader
  (`xinput1_4.dll`, which Kerosene ships for larp) that came first, so Windows' copy took the name and the mod's file was never used. ViceHook and ViceMenu now load the two only when they need them, for the
  support bundle and the online checks. Tested outside the game with a stand-in `version.dll`; not tested with a frame generation mod.

- **The player's wardrobe as a list: `wardrobeItems`.** `wardrobeItems(ped, out, cap)` writes the key of each item in the player's wardrobe to `out` (the key `itemCount` takes) and returns how many there are,
  so a plugin can walk the wardrobe instead of asking about one item at a time. It reads the container the game keeps them in, so it also lists an item a mod granted through an award (`awardAdd`,
  `itemAwardGrant`). In the test save it listed 63 items, and 64 after a mod-granted item. It only reads, and only for the player's ped (B54). Since 0.29.2.

- **Animal previews in ViceMenu.** Spawn and Change model now show the game's own pictures for 243 animal models.
  ViceHook keeps the game folder search order and prefers the larger UI store within the same installation.

## 0.29.1 (2026-12-21)

Tagged, not released. These changes came out with 0.29.2.

0.29.0 was tagged but not released: its ViceLua.asi went into the zip unsigned. Its changes, under 0.29.0 below, come out with 0.29.2.

- **Seven more natives have names.** 35 natives have names now, and 21 are names we gave after running the native in the game
  (they start with `VI_`). The new ones are `VI_CLEAR_HUD_MESSAGE` and `VI_GET_HUD_MESSAGE_STATUS`,
  `VI_GET_LEADS_RELATIONSHIP_LEVEL`, `VI_IS_AWARD_GIVEN_TO_INVENTORY`, and `VI_CREATE_OUTFIT_COLLECTION`,
  `VI_COPY_PED_OUTFIT_TO_COLLECTION` and `VI_IS_OUTFIT_LOOK_LOADED`. The old `_0x` names still work, and so does any name a
  plugin used before. `docs/NATIVE-NAMES.md` says how a name is checked.

- **Rows on a plugin's Settings tab: `settingsRowAdd`, `settingsRowRemove`.** `settingsRowAdd(tab, label, fn, ctx)` puts a row on a tab of
  `settingsSectionAdd`, under a heading with the tab's label, up to 16 rows from all plugins. When the player picks it, `fn` runs on the game's
  UI thread and nothing else happens in the game. A row shows the next time its tab is shown, a tab takes its rows with it when it is removed,
  and a plugin's rows go when it is unloaded. Tested in game: the row shows on the tab with no controller picture beside it, and A on it ran
  `fn` once with the row's id (B12). Lua mods get `vh.settings_row_add(tab, label, fn)` and `vh.settings_row_remove(id)`, 8 rows per mod,
  where `fn(id)` runs on the mod's tick; they go when the mod unloads or reloads.

- **A price the store finds for an item: `itemPriceAdd`, `itemPriceRemove`, `itemPriceHas`.** The game keeps what an item costs in one sorted table. `itemPriceAdd(item, like)` publishes a copy of that table with one
  more record, the price record of `like` (an item that has one, such as a clothing piece) under the key `item`, so `item` costs what `like` costs and the game's own lookup finds it. `itemPriceRemove` takes one
  out, and a plugin reload gives the game's own table back. Nothing is touched until the first call, the tables published are never freed (the game may point into them), and a session allows 40 table swaps,
  counted with the item table's. It only makes the price known: the store's list (`shopItemAdd`) and the fit check are separate. Lua has `vh.item_price_add`, `vh.item_price_remove` and `vh.item_price_has`, and a
  mod's prices are taken out when it closes, before its awards and items (B54). Since 0.29.2.

## 0.29.0 (2026-12-21)

Tagged, not released. These changes came out with 0.29.2.

- **How to lift a whole ped with `pedBoneTransformSet`.** The offset on the pelvis (`SKEL_PELVIS`, 0xDB88) lifts the legs and the offset on the spine root (`SKEL_SPINE_ROOT`, 0x2D31) lifts the upper
  body, each only its own half, and the root bone is refused. Setting the same offset on both lifted a foot and the head by about 0.4 m for 0.4 m, and the ped's own coordinates did not move. This is
  the existing call, so no new hook is needed; the docs and a self-test part (`rootlift`) say so. Lua's `vh.bone_transform` works the same way (B38).

- **Signed release files.** ViceHook.dll, the .asi files and the loader DLLs in a release now carry a code signature, with Ethan Aldrich as
  the publisher (Azure Artifact Signing). They are signed before they are zipped, so the .sha256 files and the attestations are of the signed files.

- **An award that puts an item in the wardrobe: `awardAdd`, `awardRemove`, `awardHas`.** The game hands out items through awards, not by key. `awardAdd(newKey, item, like)` publishes a copy of
  the game's awards table with one more award: the award of the clothing piece `like`, with its list cut down to `item` and the unlock flags it sets copied for `item`. `itemAwardGrant(newKey)` then
  gives `item` through the game's own grant, and `giveItem` is not needed. An item made with `itemInfoAdd` can be given this way. `awardRemove` takes one out, and a plugin reload gives the game's own
  table back. Nothing is touched until the first call. A made item does not survive a save and a load: the game drops an item it doesn't know, so a plugin grants it again each session. Lua has `vh.award_add`, `vh.award_remove` and `vh.award_has`, and a mod's awards are taken out
  when it closes, before its items (B54). Since 0.29.2.

- **A car's own steering lock, handbrake force and wheel mass: `VH_HANDLING_STEERING_LOCK`, `VH_HANDLING_HANDBRAKE_FORCE` and
  `VH_HANDLING_WHEEL_MASS` for `vehicleHandlingSet` and `vehicleHandlingGet`.** They're in the same chassis record as the brake
  force, so setting one changes only that car. At half the steering lock a banshee turned 55 degrees in 1 s where a stock one
  turned 79. At a tenth of the handbrake force it went 33 m on the handbrake without stopping where a stock one stopped in
  14.5. With 10 times the wheel mass it was at 5.8 m/s 1 s into a full-throttle start where a stock one was at 8.2.

- **The police heat as game fields: `police.heat_tier`, `police.known_look.appearance`, `police.known_look.clothing`, `police.known_look.vehicle`.** After the stars are gone the police keep searching: the
  heat shown under the minimap and the icons for what they know of the player (looks and vehicle). The game keeps them in records under an ECS component of the player, and ViceHook walks that
  table (no memory scan). `gameFieldGet` reads the highest tier (0 to 6) and whether each look is held. `gameFieldSet` with 0 on the tier clears the heat through the game's own clear. The game then
  drops those records, so the heat can't be given back: only 0 is taken for the tier. A 0 on a look hides it, keeping what was there, and 1 gives it back; a plugin reload gives hidden looks back. Lua has them through `vh.game_field` and `vh.game_field_set` (B38). Since 0.29.2. Kerosene's research notes
  described the record's parts; every offset and the walk were found again in the game's code and in game.

- **The loaders are about 11 KB instead of 185 KB (winmm is 24 KB instead of 203 KB).** `xinput1_4.dll` and the `dinput8`, `dxgi`, `version` and `winmm` loaders no longer
  carry the C runtime, so each one imports 14 or 15 functions from `KERNEL32.dll` instead of 82 or 83. They export the same names and
  ordinals, hand calls on the same way and load `ViceHook.dll` from the same folders. `ViceHookLoader.log` has the same lines.

- **A car's own low-speed traction loss: `VH_HANDLING_LOW_SPEED_TRACTION_LOSS` for `vehicleHandlingSet` and `vehicleHandlingGet`.**
  It's in the same chassis record as the brake force, so setting it changes only that car. It's how much the wheels spin pulling
  away: at 3 times a banshee was at 3.6 m/s 1 s after a full-throttle start where a stock one was at 8.0.

- **Traffic that treats a car as if its siren were on: `vehicleSirenTraffic(vehicle, on)`.** It puts the car on the game's siren
  list, the same list a real siren joins, so ambient drivers close ahead of it run the game's give-way check for it. In our runs that
  check said yes in 8 of 11 rounds with it on and in none of 11 without it, and the cars it said yes for stopped within 5 s. We
  haven't shown a clean pull-over to the side yet, so don't count on one. The siren doesn't sound or light up. It's the game's
  `SET_VEHICLE_ACT_AS_IF_HAS_SIREN_ON`, and a plugin reload turns it off again for every car that still has it.

- **A car's own brake force and traction bias: `VH_HANDLING_BRAKE_FORCE` and `VH_HANDLING_TRACTION_BIAS` for `vehicleHandlingSet`
  and `vehicleHandlingGet`.** Every car has its own copy of its model's chassis record, so setting one changes only that car. At a
  tenth of the brake force a banshee braking from 13 m/s took 10.3 m to stop where a stock one took 5.6. At a traction bias of
  0.95 it barely pulled away: 4.9 m in 4 s where a stock one went 28.2. `vehicleHandlingReset` and a plugin reload put the car's
  own values back.

- **A tab of a plugin's own in the Settings screen: `settingsSectionAdd`, `settingsSectionRemove`.** The Settings screen keeps its tabs in a
  list that it fills each time it opens. A plugin's tab goes on the end of that list, with the label the plugin gives it. It has no rows yet:
  the player can move to it and back out. Up to 4 tabs from all plugins, and a plugin's tabs go when it is unloaded. The console line
  `settingstab` says how many tabs were added. Tested in game: the tab is last in the strip, the player moves to it and back out, and every stock tab
  still opens (B12). Lua mods get the same as `vh.settings_tab_add(label)` and `vh.settings_tab_remove(id)`, 2 tabs per mod, taken out when
  the mod unloads or reloads.

- **An item the game knows, made from another item's info: `itemInfoAdd`, `itemInfoRemove`, `itemInfoHas`.** The game keeps its items in one sorted table.
  `itemInfoAdd(newKey, cloneKey)` publishes a copy of that table with one more record, the record of an item the game has under a new key, so the game's
  own lookup finds the new key. `itemInfoRemove` takes one out again, and a plugin reload gives every item and the game's own table back. Nothing is touched
  until the first call. It only makes the item known: its model, its place in the wardrobe and its price are not set, and `giveItem` still turns such an item down (the game's give refuses it; a copy of a weapon, a clothing piece and cash were tried on 1.0.2.1). Lua has `vh.item_info_add`,
  `vh.item_info_remove` and `vh.item_info_has`, and a mod's items are taken out when it closes (B54). The tables it publishes stay in memory until the game
  closes, because the items the game makes from one point into it: each swap keeps about 2.8 MB, so a session allows 40 swaps.

- **A plugin's own item in the weapon wheel: `wheelItemAdd`, `wheelItemRemove`, `wheelItemHas`.** By its catalogue key,
  such as a weapon copy the mod's catalogue adds. The game drops items it doesn't count as owned when the session
  starts, so ViceHook gives the item again whenever it goes missing. Remove and the plugins' reload take it out, but an
  item the player had already is never taken. Lua has `vh.wheel_item_add`, `vh.wheel_item_remove` and `vh.wheel_item_has`.
  When the player takes one in hand, plugins and mods get the event `wheel_item_chosen` with its key. The game drops
  such an item when the player puts it away, so ViceHook gives it back after 3 s and puts back what the player held. The wheel shows the
  name of the item's own two UI labels, so a copy made by vicerpf with the label fix shows its own name, and
  `textLabelSet` on its key changes it.

- **A short gas or brake input for a car: `vehiclePedal`.** `VH_PEDAL_GAS` or `VH_PEDAL_BRAKE`, a value from 0 to 1 and a time of 1 to 200 ms,
  sent through the game's own driver input path. It replaces what the driver is doing with that pedal for that long, so a plugin that holds a
  pedal sends it each frame. Lua has `vh.vehicle_pedal` (B38).

- **The phone-app example needs no UI mod.** It draws its own name under the tile and its own screen on the phone's
  screen with `phoneScreenShow`: the name while the tile has focus, in the place of the game's own pill, and a screen when
  the tile is chosen. Moving the focus or closing the phone takes them away. The game names and opens only its own apps,
  so before this the example needed a UI mod made with vicerpf. That route is still there behind `kOwnScreen` in
  `examples/phone-app/src/plugin.cpp`. Tested in game (B14). Newer than 0.28.1.

- **Docs: reading Jason's and Lucia's weight, muscle and health.** Two natives the game has no name for read a lead's base ranks, and `vh.native` calls
  them by id. The new example in docs/lua-api.md has the ids and the attribute numbers. A part of the self-test checks them in game for both leads (B38).

- **The heap scan reads each part of the script heaps once.** On build 1.0.2.1 both GC spaces sit in one
  allocation, and the scan walked it once for each, so it read the same memory twice. The mission check behind
  `mission_started` and `mission_ended`, the story flow calls and the phone's message store read half as much now.

- **Read the phone's text messages.** `phoneThreads` lists the player's message threads from the game's own store, with
  how many messages each holds and the newest one. `phoneMessages` gives a thread's messages, oldest first. A message's
  key is its text label, so `textLabelGet` gives its text. Build 1.0.2.1 only. The threads come newest first, the
  order the Messages app lists them in. Each thread also says how many of its messages are unread, and `phoneMessageState` gives a
  message's read and reply state. Lua mods get the same as `vh.phone.threads()`, `vh.phone.messages(thread)` and
  `vh.phone.message_state(key)`. `phoneContacts` lists the phone's contacts and the SIMs each is on, `phoneSims` each
  lead's SIM with its newest thread, and `phoneSimThreads` the threads on one lead's phone in its own order. In Lua
  they are `vh.phone.contacts()`, `vh.phone.sims()` and `vh.phone.sim_threads(sim)`. Newer than 0.28.1.
- **A plugin can put up to 14 tiles on the phone's home screen.** It was six. The game's list holds 16 and the game
  uses 10 of them, so more than six needed a longer array, which ViceHook now makes when the phone opens. The home
  screen shows 24 tiles and does not scroll, so 14 is what fits. A 15th `phoneAppAdd` still gives FALSE, and if the game
  ever has more tiles of its own, fewer of a plugin's are put there. Tested in game with 14 tiles (B14). Newer than 0.28.1.

- **A ped's own movement speeds as game fields: `ped.locomotion.low_0` to `low_3` and `high_0` to `high_3`.** Floats in m/s, the four speed
  bands of the ped's movement (band 3 is the sprint). `gameFieldGet` and `gameFieldSet` read and change them, from plugins and from Lua
  (`vh.game_field`). They are the ped's own copy, so the game's shared speed tables are untouched, and a set holds until the game
  recomputes the band (B38).

- **A car's wheels: `vehicleWheels`.** Read only: each wheel's radius, how fast it turns, the load on it and its drive share, in the game's
  own order. The rotation speed times the radius is the car's speed over the ground. Lua has `vh.vehicle_wheels`. It builds on
  `handlingWheels`, so it adds no engine pattern (B38).

- **The manifest.ini example in docs/lua-api.md was wrong.** It had notes after the values on the same line. ViceMenu only skips a whole line that starts with `#` or `;`, so a mod that copied the example got the note as part of its name, its `repo` and its `min_vicehook`. The notes are now on their own lines. Docs only, nothing in ViceMenu changed.
- **A car's tyre grip.** `vehicleHandlingSet(car, VH_HANDLING_GRIP, value)` sets the grip on every wheel of one car (1 for
  a banshee), and the other cars of its model keep theirs. At 0.5 a banshee slid at 17.6 m/s in a turn at 22 m/s where a
  stock one slid at 3.1, and took 7.6 m to stop from 13 m/s against 4.9. It's held each frame, and reset and a plugin reload
  put the car's own back. The handling test part brakes a car at half grip against a stock one (W21).
- **A VISE plugin that reads the keyboard itself now sees the pipe's keys and a pad combo.** Modmee's F5 editor asks Windows
  for the key, so a press from the `key` line (pipe or console) never reached it, and a pad player had no key to press. Now,
  for code of a VISE plugin only, `GetAsyncKeyState` also says down for a key the `key` line holds and for a key a
  `[padkeys]` line in `ViceHook.ini` holds while its pad combo is held (`F5=LB+RB+Y`). The game and every other reader get
  what they got before. Nothing is mapped by default. Newer than 0.28.1.

- **Skip the start-up screen: `[ui] skip_intro=1` in ViceHook.ini.** ViceHook presses A on the first pad every 2 s until
  the game's scripts run, which gets past the "ACCOUNT PICKER / PLAYER" screen the game waits on at start-up. The presses
  go into the game's own pad reads, so the window can be in the background. Off by default (B56).
- **Hide the mouse cursor in play: `[ui] hide_cursor=1` in ViceHook.ini.** The cursor goes away over the game once the
  mouse has been still over it for 3 s, and comes back at the next move. Off by default. It stays shown
  while a plugin uses the mouse pointer. The console's `cursor` line says what it is doing (B56).
- **A pause row can hand the press on to the game: `pauseRowPass`.** `pauseRowPass(id, TRUE)` makes a pick of the row go on to
  the game instead of opening the row's page. The row is a copy of Settings, so what the game does is open Settings. The row's
  function now runs before the page would open, so it can call `pauseRowPass` for that very pick. It is off until a plugin
  turns it on, and it stays on until a plugin turns it off. Newer than 0.28.1.

- **Plugins start even when no game script calls PLAYER_PED_ID.** ViceHook runs plugins and Lua mods on the game's script
  ticks, which come from that call. A runner could run the game without any script making it, and then nothing started.
  If no tick has come 20 s after the hook goes in, `GET_GAME_TIMER` ticks as well, on the same game script thread, once a
  frame, and `ViceHook.log` says so. It's harmless when the game is just still loading. In a test with only the fallback,
  plugins ticked about 15 times a second, not 30, as the script ViceHook picks calls `GET_GAME_TIMER` every other frame.

- **A ped's ammo: `pedAmmo` and `pedAmmoSet`.** They read and set the rounds in the magazine and the total of the weapons a ped has
  out on it, in the game's own ammo records, which the ammo natives don't reach on 1.0.2.1. The records are found through the pool
  the game makes its weapon objects from, so nothing scans memory, and a weapon the game has no object for isn't listed. A write
  changes each number only if it is still what was read. Lua has `vh.ped_ammo` and `vh.ped_ammo_set` (B38).

- **A weapon type's aim numbers: `weaponStatGet`, `weaponStatSet` and `weaponStatClear`.** They read and change the spread of a
  weapon's bullets and how its aim circle blooms and recovers (`accuracy_spread`, `recoil_accuracy_max`, `recoil_error_time`,
  `recoil_recovery_rate`). The numbers belong to the weapon type, so a change is for everyone who holds that weapon, the player
  and every ped, until it is given back or the plugins reload. Lua has `vh.weapon_stat`, `vh.weapon_stat_set` and
  `vh.weapon_stat_clear` (B38).

- **The on-foot camera's view: `cameraViewMode` and `cameraViewModeSet`.** They read whether the game is in third person (0) or
  first person (2), and ask for one of them until it is given back. Nothing in the game changes until a plugin asks: ViceHook then
  points the game's one call of its view switch at a stub of its own only until it has caught the camera component, and puts the
  game's call back. If another mod has already changed that call, ViceHook refuses, says in ViceHook.log which module did, and
  touches nothing. Lua has `vh.camera_view_mode` and `vh.camera_view_mode_set` (B38).

- **Alert pages for plugins and Lua mods.** `alertOpen(heading, body, buttons)`, `alertUpdate`, `alertPoll`, `alertState` and
  `alertClose`, newer than 0.28.1: the game's alert page with text of your own. A heading, a body of up to 4095 bytes and 1 to 4
  buttons (pad A, B, X and Y). A press closes the page and `alertPoll` gives the slot of the last press once. Nothing calls into the plugin, so ask from
  your tick. 8 pages at a time from all plugins, and a plugin's pages go when it is unloaded. The page only needs the game's alert
  functions, so it works without the pause rows' patterns. Lua has `vh.alert.open`, `update`, `poll`, `state` and `close`. Tested
  against a stand-in game: the limits, a press read once, update after a press, close then poll, a reload and a close of the mod,
  and a ViceHook without the exports.
- **A car's gear ratios.** `vehicleHandlingGet(car, VH_HANDLING_GEAR_COUNT, &n)` reads how many gears one car has, reverse
  included, and `VH_HANDLING_GEAR_RATIO(n)` reads or sets each one, reverse first. They're the car's own, so the other cars of
  its model keep theirs. At 0.6 times a banshee reached 14.3 m/s in 3 s where a stock one reached 18.6. Reset and a plugin
  reload put the car's own back. The handling test part drives a car with lower ratios against a stock one (W21).

- **Putting a piece on a ped by its key: `pedWornEquip`.** It asks the game to load the piece's asset, waits for it, and runs the game's
  own equip command, so a key from `pedWornKeys` can put a piece on another ped (the equip command alone returned 0 without the
  request). TRUE when the ped wears the piece afterwards. Lua has `vh.ped_worn_equip`. It adds pieces: `pedWornRemove` takes them
  off (B38).

- **A car's upshift point.** `vehicleHandlingSet(car, VH_HANDLING_UPSHIFT, value)` sets where one car's gearbox shifts up
  (0.9 for a banshee), and the other cars of its model keep theirs. Lower, the car shifts up sooner and gains speed slower.
  At 1.35 it stays in its gear: in a 4 s pull from standing it tops out about 16 m/s, where a stock banshee reaches 20.
  It's the handling file's field `0x138D6563`, so the hash already worked, but it's the first of the file's fields shown
  to change the driving. The handling test part drives a car at half and at 1.5 times against a stock one (W21).
- **The key of each piece a ped wears: `pedWornKeys`.** It lists the pieces `pedWorn` lists, in the same order, and adds the
  12-byte asset key for each piece, made by the game's own key builder for the ped's body, with a flag for a piece
  the builder has no version of. Lua has `vh.ped_worn_keys`. `pedWorn` is unchanged. Tested in
  the game on the player and on spawned peds (B38).

- **The version notes say "Since X".** The docs, `sdk/inc/main.h` and the Lua type stubs said "Newer than X". They now name the release that
  first has the thing, and "Since next" stands for the release being cut. `tools/doccheck.py` checks them against the release tags, and
  `tools/release.ps1` turns "Since next" into the number before it tags.

- **28 natives have names.** 14 fit the game's own order, its code, its scripts or a game run, and 14 are names we gave after running the native in the game (they start with `VI_`). `docs/NATIVE-NAMES.md` says how a name is checked. The old `_0x` names still work, and so does any name a plugin used before. The natives page and the console show the new names with their confidence.

## 0.28.1 (2026-12-20)

0.28.0 was tagged but not released: a test was out of date. Its changes, under 0.28.0 below, come out with 0.28.1.

- **Fixed: another mod's hooks failed because ViceHook kept a second copy of the game mapped (#93).** Since 0.25.0,
  ViceHook mapped a read-only copy of the game's file to find natives another mod had patched, and kept it for the whole
  run. A mod that finds the game by scanning memory could take that copy for the game, and its hooks failed (Protagonist
  Swap: "VirtualProtect failed"). ViceHook now unmaps the copy as soon as the natives are found. The self-test checks the
  game is mapped once. With 0.25.0 to 0.28.0, `[natives] file_bytes=0` in ViceHook.ini avoids the copy.

- **The warning for a script that doesn't wait gives the real limit.** The game ends itself 30 s after its last frame, not
  about 25 s as the warning said. ViceHook.log now names the script at 2 s, 15 s and 25 s, with the seconds left. PLUGINS.md
  and the Lua API say what the limit counts: any stall, a slow console line included. A test part runs a script that holds
  the frame for 20 s and checks the game runs on (B50).
- **Pause rows for Lua mods.** `vh.pause.row_add(label, text, fn)`, `vh.pause.row_remove(id)` and `vh.pause.row_state(id)`,
  newer than 0.28.0: a row of the mod's own in the pause menu, on the plugin rows (`pauseRowAdd`). A mod has at most 2 rows. The game runs a
  row's function on its UI thread, so the host calls `fn(id)` on its next tick, which is after the pause menu closes. A mod's rows go
  when it unloads or reloads, and a pick that comes after its row or its mod is gone is dropped. Tested against a stand-in game: the
  limits, a pick after the row was removed, after a reload and after the mod closed, and a full queue of picks.

- **A bone's position and scale: `pedBoneTransformSet` and `pedBoneTransformClear`.** They move a ped's bone and scale it on top
  of its animation, every frame, as `pedBoneRotationSet` turns it, and the bones under it follow. An offset is at most 1 m each way
  and a scale 0.1 to 4. A bone's turn and its transform are separate, each with its own clear. Lua has `vh.bone_transform` and
  `vh.bone_transform_clear`. It uses the same pose hook as the turn, which is still put in only when a plugin first sets a bone:
  a game where none does keeps its own pose code (B38).

- **Ten gearbox and engine fields for `gameFieldGet` and `gameFieldSet`.** `vehicle.gearbox.gear_count`, `.current_gear`,
  `.target_gear`, `.first_forward_gear`, `.reverse_gear`, `.final_drive` and `.cvt`, and `vehicle.engine.speed`, `.idle_speed`
  and `.redline_speed` (radians per second). No native reads these, so ViceHook finds the game's own getters of a vehicle's
  transmission and drive and only uses a field when the gearbox looks like one. Tested in the game on a car that drives
  off, from a plugin and from a Lua mod (B38).

- **A ped's body controls: `pedBody` and `pedBodySet`.** `pedBody(ped, out, cap)` lists the named values the game shapes a
  body with (fat and muscle of each part, breasts, hips) as an id and a value each, and `pedBodySet(ped, id, value)` sets one
  through the game's own setter. Lua has `vh.ped_body` and `vh.ped_body_set`. Tested in the game on the player: the list, a move
  of every control with pictures before and after, and the controls put back, from a plugin and from a Lua mod (B38).

- **A row of a plugin's own in the pause menu.** `pauseRowAdd`, `pauseRowRemove` and `pauseRowInfo`, newer than 0.28.0.
  The row sits below Settings. Picking it opens the game's own alert page with the plugin's label and text, and runs the plugin's
  function. Up to 4 rows in all, and a plugin's rows go when it is unloaded. A row shows the next time the game reads the pause
  menu's layout, which is when the pause menu first opens in a run, so add it from `ViceHookOnLoad`. The console's `PAUSEROW`
  line gives a row's state while the pause menu holds the scripts, and `[debug] pause_probe=1` in ViceHook.ini turns on logging of
  what the pause list holds. Tested in the game under larp: the row is in the list, Down gives it the focus, A opens its page and
  runs the function, A on Back closes the page (B12).

## 0.28.0 (2026-12-20)

Tagged, not released. These changes came out with 0.28.1.

- **Three weapon carry limit fields for `gameFieldGet` and `gameFieldSet`.** `inventory.weapon_carry_limit.long`,
  `.short` and `.third` are the numbers the game's room check counts the weapons the player carries against (2, 2 and 1).
  They take no entity (Lua: nil), read as unavailable until the player's inventory is there, and a write takes 0 to 50.
  Tested in the game against the game's own long gun setter, from a plugin and from a Lua mod (B38).
- **Fixed: the game froze on a black screen at save load under Wine on macOS.** ViceHook read the running fiber
  through `GetCurrentFiber`, which reads a slot that Wine on macOS (WinMac) doesn't fill. So scripts never gave the
  thread back. It now reads the fiber through the thread's TEB, which works on Windows and Wine alike, and CI fails
  on any `GetCurrentFiber` call in ViceHook's source. Thanks to LakshanSivakumar for tracking this down and showing
  the fix (#89).

- **Two more switches in ViceHook.ini, to find a crash beside other mods (issue 90).** `[textures] storage_hook=0`
  leaves the game's storage alone: no hook on its file opens at startup, and no texture swaps. `[phone] read=0` keeps
  ViceHook from reading the phone's home screen when a plugin asks. `ViceHook.log` now says when a plugin starts that
  reading. docs/INSTALL.md has both.

- **What a ped wears, piece by piece: `pedWorn`, `pedWornRemove` and `pedWornRemoveCategories`.** `pedWorn(ped, out, cap)` lists
  the pieces of a ped's look as an item and a category each; `pedWornRemove(ped, item)` takes one off and
  `pedWornRemoveCategories(ped, categories, count)` takes every piece of some categories off, through the game's own removal.
  They give TRUE once the pieces are gone from the list. Lua has `vh.ped_worn`, `vh.ped_worn_remove` and
  `vh.ped_worn_remove_categories`. `outfitSave`, `outfitApply` and `outfitRelease` are as before. Tested in the game: the list on the player
  and a spawned ped, the removals on a spawned ped, from a plugin and from a Lua mod (B38).

- **Four relationship fields for `gameFieldGet` and `gameFieldSet`.** `relationship.value` (0 to 100), `relationship.range_high`,
  `relationship.range_low` (the range the story allows now) and `relationship.blocked`. They take no entity (Lua: nil), and
  read as unavailable until the story has made the relationship object. Tested in the game against the game's own read and
  set, from a plugin and from a Lua mod (B38).

- **Fixed: `giveWeapon` and `vh.give_weapon` said true for a give that never arrived.** The game finishes the give task for a
  key it makes no item of (a catalog-only copy of the pistol, 0x21BEDAE7, in a test run), and `giveWeapon` took that for
  success while the ped's count stayed 0. It now looks at the ped after the give: true only when the ped has the weapon (one it
  already had counts), false otherwise, and ViceMenu says "The game refused" for it. `giveItem` already did this. A new check
  gives a key that can't arrive and expects false (B47).

- **Fixed: a mod's map sprite showed as the bank icon on the pause map.** `mapSpriteAdd` sprites showed right on the
  minimap, but the pause map drew the bank icon the sprite was copied from. The pause map now draws the mod's picture
  too (#86).
- **Four more weather fields for `gameFieldGet` and `gameFieldSet`.** `weather.time_offset`, `weather.season_count`,
  `weather.season` and `weather.season_part`: the weather schedule's time offset, how many seasons there are, and the active
  season and its part. They take no entity (Lua: nil). Tested in the game against the game's own season call, from a
  plugin and from a Lua mod (B38).
- **Five more weather fields for `gameFieldGet` and `gameFieldSet`.** `weather.stay_after_change`, `weather.releasing`,
  `weather.hold_until`, `weather.scripted_type` and `weather.day_offset`: whether a timed change stays when it ends, the flag the
  game's call `_0xB271E5BC174BBA1F` raises for a timed change, the time the weather is held until, the first type of a scripted
  change and the schedule's day offset. Like the other weather fields they take no entity (Lua: nil). Tested in the game
  against the weather natives, from a plugin and from a Lua mod (B38).

- **VISE's packages with Luau install for ViceLuau.** `install.bat -Mod` now takes VISE's one-folder package
  (`vise.mod.json`): it goes to `packages\<id>\`, its listed `.asi` plugins into the mods folder. A Luau mod in VISE's
  `mods.json` goes into `scripts\` instead of being refused. `ViceLuau.asi` runs a package's entry after the plain
  scripts, with `require("@/...")` for its own modules, `"@/..."` files, and `vise.mod`.
- **Tested: ViceHook loaded before the game.** CI now loads ViceHook.dll the way VODKA and larp do, before the game
  exists, then hands it a made-up game image. It must keep running and write no crash file, also with VISE's core
  (built from its source) loaded first. The same test on 0.26.0's ViceHook.dll must fail, as 0.26.0 crashed there
  (#87). Fixes for crashes players report now come with a check like this one.
- **Fixed: a mod's radio station played in a car whose radio was off.** In a car whose radio nobody had switched on
  or off yet, `radioStationTune` to a mod's station played its files even though the car's radio row said OFF. It had
  been there since 0.27.0's fix for the radio being off. ViceHook now reads a second field of the car's radio that is
  right in fresh cars too. Tested by tuning a mod station into a fresh car with its radio off, which stays silent,
  and by switching the radio on and off from the car's menu (B46).
- **`thumbGet` makes pictures of animals.** `thumbGet("ped", key, size)` draws an animal the same way as a vehicle or
  a weapon, with a vicerpf newer than 0.8.0. For a person vicerpf says why it can't yet, and `thumbGetError` gives
  that. Clothing comes later.
- **A snapshot of the phone for Lua, and a counter for the home grid.** `vh.phone.state()` says whether the phone is open, which tile
  last had focus, its place in the list, whether it is one of the game's or a tile a mod added, and a number that changes when the grid is
  rebuilt. The number is the new `phoneHomeGeneration()`.

- **Five weather fields for `gameFieldGet` and `gameFieldSet`.** `weather.snow_level`, `weather.forced_type`,
  `weather.frozen`, `weather.change_type` and `weather.override_type` are the game's own weather state: the snow level, the
  forced weather, the frozen flag, the type of a timed change and the override. They belong to no entity, so the entity
  you pass is ignored (Lua: `vh.game_field(nil, "weather.snow_level")`). ViceHook finds each by the bytes of code that
  uses it, so a build whose code differs says "unavailable" and why. Tested in the game against the weather natives,
  from a plugin and from a Lua mod (B38).

## 0.27.1 (2026-12-20)

- **Fixed: the installer put a second hook next to VISE.** A layer with VISE beside its program (vise_core.dll) runs
  VISE's own ViceHook.dll, and our ViceHook.dll in mods\ made two hooks, so the game crashed at start. install.bat
  now asks: Enter skips that layer, Y installs ViceHook there anyway and says VISE's plugins may stop working. A run
  that can't ask skips it. VISE's files are never touched.
- **Fixed: a crash at startup under larp on Wine (#87).** Since 0.25.0, ViceHook could crash about a second after
  it loaded, before the game's first frame. The first scan for natives ran over larp's own exe, before larp had
  mapped the game. ViceHook kept that exe's file and then read the game's offsets in it. It now maps the game's own
  file for the game, and uses it only when its time stamp and size match the game in memory. `[natives]
  file_bytes=0` in ViceHook.ini turns that step off, if a setup still crashes there.

- **Fixed: `ViceModSdk.asi` opened its F5 panel with no mods to show.** With nothing in `mods\gta6-mod-sdk\`, F5 still
  drew a "No mods in mods\gta6-mod-sdk" panel and took F5, the arrow keys and Enter from the game, so another mod's
  F5 hotkey did not work next to it (issue 85). With no mod loaded it now leaves the keys alone and draws nothing, and
  the log says so.

- **Fixed: a car's set mass now holds while someone drives it** (the known issue in 0.27.0). With a driver in, the
  game sets a car's mass again every frame, after plugins run, so `VH_HANDLING_MASS` went back to the car's own. ViceHook
  now hands the game the set mass at that point. In a test, a banshee held at 4 times its mass rose 0.25 m from a push
  that lifted the other one 2.82 m, and covered 39 m in a 10 s drive against the other's 99.

## 0.27.0 (2026-12-20)

- **Paint by RGB, to the nearest colour the game has.** `paintNearest(slot, rgb, ...)` finds the paint part whose colour is nearest to
  an RGB, and `vehiclePaintNearest(car, slot, rgb, ...)` puts it on a car, saying which colour it used and how far off it is.
  The game has no custom RGB, only its palette's 250 colours in each of Paint slots 1 to 3 (slot 1 colours the body), 59 in slot
  4 and 21 in slot 5. Lua has `vh.paint_nearest` and `vh.vehicle_paint_nearest`. docs/PAINT.md has the route to an exact colour
  of your own, through vicerpf's mod loader.

- **Badges on the phone's home screen, and its wallpaper.** `phoneHomeStatus` gives the game's tiles on the home screen with their
  flags: bit 0 is the red notification dot. Lua has `vh.phone.home_status()`. The wallpaper is the UI picture with key
  `c58e8a5d46542b25`, which `uiPictureSwap` replaces like any other; `vh.phone.wallpaper_set(dictionary, texture)` and
  `vh.phone.wallpaper_restore()` do that and give it back when the mod closes.
- **Fixed: switching the car radio on or off could crash the game after `radioStationTune`.** It put a request of
  ViceHook's own in the car radio's list, and the game hit a breakpoint on it when the car's menu switched the radio,
  with any station tuned. `radioStationTune` now retunes the car's own request in place, and `radioStationTune(0)` gives
  it back. Tested by switching the radio off and on from the car's menu after tuning, and by three tunes in a row (B13).
- **Fixed: a mod's radio station kept playing with the radio off.** A station from `radioStationAdd` played its files
  while it was the car radio's selected station, even with the radio switched off. It now plays only while the radio is
  on, and stops when the player switches it off (B13).
- **The installer brings vicerpf 0.8.0.** When no vicerpf is on the PC, install.bat now puts in 0.8.0, not 0.7.0.
  Texture swaps (`textureReplace`) need 0.8.0 or later, and vehicle and weapon pictures (`thumbGet`) need a vicerpf
  newer than 0.7.0.
- **ViceHook.log says what a covered game holds back.** When another program covers the game, the line now reads
  "a player's own pad waits until the game is in view; pipe presses still pass", and the console's `view` says
  "covered" in place of "held". The old wording made it look as if test scripts' presses waited too.
- **How fast a car can turn.** `vehicleHandlingSet(car, VH_HANDLING_TURN_CAP, radiansPerSecond)` caps one car's
  turning and leaves the others of its model alone. A banshee's is 6.28, one full turn a second. In tests, a banshee
  capped at 0.5 turned 25 to 30 degrees in a second with the stick held fully left, and the other one 68 to 86.
- **A held value lets go of a deleted car.** Each frame ViceHook checks the car still exists and is the same car
  before it writes a held mass, speed cap or turn cap again, so nothing is written to a car that took its place.
- **Known issue: `VH_HANDLING_MASS` may not hold.** In some situations the game puts its own mass back within a
  frame, so a set mass reads and acts as the car's own. Being fixed (W21).
- **tools/live.py only says the view now.** In 0.26.0 it failed a part when another program covered the game. But
  its own pad presses reach the game whatever covers it, so a terminal in front failed whole runs for nothing. It still
  says the view at each part's start, and what covers the game if that changes during the part.

## 0.26.0 (2026-12-20)

- **The console's `view` line says whether pads reach the game**: in front, in plain view behind another program, or
  held, with the program that covers it. It answers on the pipe's own thread. tools/live.py asks it at each part's start
  and fails a part at once, with that reason, when the pads are held.
- **`worldGetAll` works under VODKA 0.8.1.** The peds and objects pools failed there with "the pool's entities
  can't be read", because the pool isn't readable in one piece. ViceHook now reads it region by region when that
  happens and leaves out only slots it can't read (vicehook #83).
- **The console's `pad` holds the sticks too**, for test scripts: `pad LX=-1 RT 3000` steers fully left with the
  throttle down for 3 seconds. `LX=`, `LY=`, `RX=` and `RY=` take -1 to 1.
- **Reading the phone's home screen.** `phoneHomeApps` lists the ids of the game's tiles on it, `phoneFocusedApp` says which
  one has focus, and the event `phone_select` says when the player chooses an item. Lua has `vh.phone.home_apps()` and
  `vh.phone.selected_app()`. Tiles a plugin added with `phoneAppAdd` are not in the list.

## 0.25.0 (2026-12-20)

- **Fixed: ViceHook stayed off beside a mod that detours native handlers (#75).** A mod that writes a jump over the
  start of a game native, as bbc-mods does to four timer natives, hid that native from ViceHook. If it was one ViceHook
  needs for its tick, ViceHook stayed off. ViceHook now reads those natives from the game file's own bytes and binds
  them anyway. ViceHook.log says how many it bound that way. Tested in 10 launches under larp with four natives
  detoured first.
- **Texture swaps while the game runs.** `textureReplace` gives a store texture a PNG's picture with no rebuild or
  restart. It shows from the next time the game streams the texture in, and goes when the plugin removes it or
  reloads. `textureSwapAdd`, `textureSwapRemove` and `textureSwapReads` are the parts. docs/PLUGINS.md "Texture swaps".

## 0.24.0 (2026-12-19)

- **ViceHook.log says when it can't read a PlayStation pad.** A DualSense or DualShock 4 found but not opened for
  reading now gets one line with the error, and "another program holds it alone" when that's why.
- **A car's own top speed.** `vehicleHandlingSet(car, VH_HANDLING_SPEED_CAP, metresPerSecond)` caps one car's speed
  and leaves the others of its model alone. Every car read so far has a cap of 150 m/s. In a test a banshee capped at
  8 drove no faster than 8.00 m/s, and the other one reached 14.8. ViceHook holds the cap each frame, like the mass.
- **Gradients and clip rectangles.** `drawGradient` fills a rectangle with a fade between two colours, top to bottom
  or left to right, with rounded corners if you like, or draws just its outline. `clipBegin` and `clipEnd` keep what is
  drawn between them inside a rectangle, for a list that scrolls in a panel; clips nest and move with a layer. For a
  canvas you draw once and show each frame, use a layer. Lua has `vh.draw.gradient`, and `vh.draw.clip` now has an
  exact edge, and a clip a mod leaves open is ended when its function returns.
- **Radio stations of a plugin's own.** `radioStationAdd("radio_my_fm", "My FM", folder)` puts a station on the game's
  radio and plays the sound files in `folder` one after another while the player listens to it. `radioStationTune`
  puts the player's car radio on any station, ours or the game's, and `radioStationNow` says which one plays.
  `radioStationIcon` and `radioStationRemove` change or take it off. In a test the game counted the new station, the
  car's radio stayed on it and its three files played in order. Picking it on the radio wheel isn't checked yet.
- **Draw on the phone's screen.** `phoneScreenShow(layer)` puts a layer you recorded with `layerBegin` and `layerEnd` on
  the in-game phone's own screen, drawn over what the game shows there while the phone is open. The screen is 512 x 1024
  pixels, so `x` and `y` run 0 to 1 across and down it. A colour that isn't opaque lets the game's screen show through.
  `phoneScreenShow(0)` gives the game's screen back. `phoneScreenOpen()` says whether the phone is open now. Lua has
  `vh.phone.show(layer)`, `vh.phone.hide()`, `vh.phone.is_open()` and `vh.phone.screen()`. The console has `phone`.
- **A warning when a save starts with mods on.** When the game's autosave starts and a plugin or Lua mod is on, ViceMenu
  shows a short notice naming up to three of them: the save may not load without them. Misc has a toggle to turn it off
  (`saveWarning` in ViceMenu.ini). A save from the pause menu is not seen.
## 0.23.0 (2026-12-19)

- **Mac, through WinMac (preview, untested on a Mac).** WinMac runs the game on Apple Silicon Macs and loads
  ViceHook from the `mods` folder beside its `winmac.exe` (with `WINMAC_MODS=1`). `install.sh` now works on macOS and
  finds that folder. In WinMac's Metal mode ViceHook draws its overlay through WinMac's `winmac_overlay_*` calls when
  WinMac has them, and without them runs with no overlay. ViceHook.log says which GPU mode WinMac is in and how the
  overlay is drawn. docs/INSTALL.md has the steps.
- **The console's `pad` presses LT and RT too.**
- **`thumbGetError` says why `thumbGet` refused**: a kind with no pictures yet, a key that isn't one `catalogGet` gives,
  or a size outside 16 to 1024.
- **When the game dresses a ped.** `pedsDressed` lists the peds the game dressed itself in the last frame, as it
  makes them, streams them in or changes them in its scripts, and the event `ped_dressed` says how many. With
  `outfitSave` and `outfitApply` a plugin can keep a look on a ped. A saved look comes back piece for piece, pieces
  with no catalogue name included.

## 0.22.0 (2026-12-19)

- **Pictures of vehicles and weapons.** `thumbGet("vehicle", key, 256)` gives a texture of the car for `drawImage`, made
  on your PC from your own game files the first time (a few seconds) and kept after that. Weapons work the same way. It
  needs a vicerpf newer than 0.7.0. Peds and clothing come later. Lua has `vh.thumb(kind, key, size)`, which gives the
  texture, or nil and `"pending"` while it is made.
- **A car's own mass.** `vehicleHandlingSet(car, VH_HANDLING_MASS, kg)` makes one car heavier or lighter without
  touching the others of its model. A banshee at four times its 1565 kg covered about a sixth less road in 10 s than a
  normal one. The game puts its own mass back while a car drives, so ViceHook writes the set mass again each frame.
  The handling file's other values can be set per car by their hash too, but the game only uses them for its speed
  estimate and for where AI drivers aim, not for how the car drives. `vehicleHandlingReset` undoes both.
- **Fixed: `OBJECT::GET_CLOSEST_OBJECT_OF_TYPE` takes a position.** Its first argument was typed as an entity. The
  game reads it as x, y and z, like GTA V's, so it is now a `Vector3` in natives.h, the Lua and JavaScript types, the
  Rust crate and the console.
- **What a script owns against the game's limit.** `scriptSpawnCount` says how many vehicles, peds and objects the
  calling script owns and the most the game lets it own (98 vehicles, 120 peds), and `scriptSpawnCounts` lists every
  script thread's counts. `spawnVehicle` and `spawnPed` now refuse at the limit at once, with the count in ViceHook.log,
  instead of waiting about 18 seconds and failing. Letting one go or deleting it makes room.

## 0.21.1 (2026-12-19)

- **Luau scripts can emit with no payload.** A script that called `vise.events.emit(name)` with no second argument was
  turned off with "a no value can't be JSON". It now sends `null`, as an explicit `nil` already did, and the script goes
  on. Leonida Patrol v1.1.6 does this.

## 0.21.0 (2026-12-19)

- **The newest vicerpf wins.** When ViceHook finds more than one vicerpf.exe (in `%LOCALAPPDATA%\ViceHook\vicerpf`, beside
  ViceHook.dll and on PATH), it asks each for its version and uses the newest, and ViceHook.log says which. Before, the
  first one found won, so an old copy in `%LOCALAPPDATA%` hid a newer one. `exe=` in ViceHook.ini is still used as named.
- **vicerpf 0.7.0 in the release zip**, with its mod loader 0.2.2 (it was 0.4.0 and 0.1.0). `catalogGet` needs 0.7.0, so
  the catalogues now work with the bundled copy.
- **Which parts fit a car, and what a wheel step is worth.** `vehicleModFits` says whether a part suits a car (the car's
  own model names it, or no model does), so a roof siren is a 0 on a banshee, and `vehiclePartValue` gives a wheel
  step's rim size, wheel size or width as a number. Both read the catalogues of vicerpf 0.7.0 or newer.
- **Update check.** `updatesState`, `updatesAnswer`, `updatesCheck`, `updatesStatus` and `updatesList` are an opt-in
  check for a newer ViceHook and newer plugins. It's off until you say yes (`[updates] check` in ViceHook.ini, or `updates
  yes` in the console), and with it off ViceHook makes no request. With it on, ViceHook asks GitHub's releases API about
  itself and about each plugin whose manifest has `version` and `github`, once per start, and lists the new release
  files with their SHA-256. Nothing is downloaded. docs/PLUGINS.md says exactly what is sent. ViceMenu's question and
  its Misc toggle set it, and Misc > Updates lists what it found, each newer release with its file and SHA-256.
- **A plugin can say what it needs.** `MyPlugin.manifest.ini` beside `MyPlugin.asi` names the oldest ViceHook it runs
  on, the exports it calls and the tools it runs. When one is missing ViceHook doesn't load it, and says which one in
  ViceHook.log and a notification. `install.bat -Doctor` checks the same (docs/PLUGINS.md).
- **License plates.** `vehiclePlateGet` reads the text on a car's plate and `vehiclePlateSet` gives a car its own text.
  The game draws a plate once, about a second after the car is made, so call `vehiclePlateSet` right after
  `spawnVehicle`; a plate that is drawn already can't be changed. The console has `plate get` and `plate set`. Lua has
  `vh.vehicle_plate` and `vh.vehicle_plate_set`; the second one returns `false` for a plate that is drawn.
- **Who an entity belongs to.** `entityOwnerSet` tags an entity with a mod's name, and `entityOwnerGet` and
  `entitiesOwnedBy` read the tags, so cleanup tools and other menus can leave other mods' entities alone or ask first.
  A tag lasts as long as its entity. Lua has `vh.entity_owner` and `vh.entities_owned`.
- **One stack of who has input.** A menu or window pushes an input owner when it opens (`inputOwnerPush`) and pops it
  when it closes. Only the owner on top gets keys, the pad and the mouse, so two menus open at once no longer both
  move on one key press. ViceMenu uses it. Lua has `vh.input_owner`, `vh.input_owner_close` and `vh.input_is_top`.
- **Cached layers.** `layerBegin` and `layerEnd` record a group of drawing calls once. `layerDraw` draws them again
  with one call, moved where you like, so a panel that seldom changes costs the plugin almost nothing each frame. Lua
  has `vh.layer_begin`, `vh.layer_end` and `vh.draw.layer`.
- **Blur behind a panel.** `drawBlur` blurs the game's picture in a rectangle, with a tint over it, when the overlay
  draws in the game's frame (`in_frame=1`). Lua has `vh.draw.blur`.
- **Styled text.** `textStyleCreate` makes a style once: an outline, a shadow (soft or hard), a top to bottom
  gradient, letter spacing, kerning on or off, and a box to wrap in or shrink to fit. `drawTextStyled` draws text in
  it, and `drawGameText` draws it in one of the game's own fonts. Lua has the same in `vh.text_style`,
  `vh.draw.text_styled` and `vh.draw.game_text`.
- **Test a C++ plugin without the game.** vhsim, the plugin simulator (`SDK/sim`), runs a plugin against a stand-in
  ViceHook.dll. It picks menu items, presses keys, gives natives the values you set and writes down each native the
  plugin calls by name, so a test checks them with `--expect`. The C++ template builds it and runs its own test in it on
  every push (sdk/sim/README.md).
- **`vh`, a tool for mods.** `vh new lua|cpp|rust|js|cs NAME` makes a mod from the templates, `vh test` runs its tests
  (or builds it), `vh package` makes the zip `install.bat -Mod` takes, `vh deploy -Mods FOLDER` puts it in one mods
  folder, and `vh doctor` checks every one. It's `vh.bat` in the release zip, with the templates beside it. A mod's
  own repository can run `vh test` on GitHub with the `test-mod` action (docs/vh.md).
- **A VS Code extension.** `vicehook-<version>.vsix` in the release: native names inside `vh.native("...")` for Lua
  and JavaScript, the game's log in a panel beside your code, Lua and console lines run in the game, and new Lua mods
  and scripts from the templates. A saved Lua mod or script reloads by itself, so a mod is edited, reloaded and its log
  read without leaving the editor. It talks to the game through the control pipe (vscode/README.md).
- **Room left in the pools.** `poolCapacity` says how many peds, vehicles or objects the game has now and how many
  each pool holds. A script's own spawns stop sooner than a full pool (98 cars, 120 peds) until it lets each one go:
  `docs/PLUGINS.md` has the numbers.
- **Screenshots.** `captureScreen(path, overlay)` saves the game's frame as a PNG wherever you say, the game's
  picture alone or with the overlay in it, and `captureScreenState` tells when the file is written. The console's
  `frameshot` uses it.
- **The game's catalogues.** `catalogGet("weapon")` gives every weapon as JSON, and the same for vehicles, peds,
  clothing, kits, vehicle parts, paints and shop items. Each has a key that stays the same, and a name in the language
  the game shows. vicerpf (0.7.0 or newer) reads them from your own game files once per game build.
- **A support bundle.** The console's `bundle` (or `supportBundle` for a plugin) zips ViceHook.log, the other logs,
  the crash report, the settings files, the plugin list, the mods folder with each file's version, the layer, the
  runner and the game build into one file next to ViceHook.dll. Nothing is sent. Look through it before you post it:
  your Windows user name is written as %USERPROFILE%, but a log can still hold other personal text.
- **More of the game from scripts.** The MCP server has `player` (position and a teleport), `world` (clock and
  weather), `stats` (frame time, pools, memory), `log_stream`, `pad` sequences and `wait_until`. The console has
  `pools`, how full the ped, vehicle and object pools are.
- **Which test runs passed.** `tools/results.py` indexes a PC's in-game runs, one line each (job, commit, verdict,
  counts, parts, time, each check), and names the checks that passed and failed on the same build.
  `tools/status.py` writes a status page of both test PCs: queues, the running step, the last results, locks and
  memory.
- **Pictures of the map's index lists.** `selftest: legendpic NAME [tab=K]` pictures each tab's list, or one tab's list
  a page at a time, to be read.
- **Lua: your own pictures where the game shows its own.** `vh.picture_dictionary` loads a texture dictionary your mod
  streams, `vh.map_sprite` makes a map sprite from one of its pictures, and `vh.map_sprite_swap` and `vh.ui_picture_swap`
  answer a stock map sprite or UI picture (a phone icon, say) with yours. A mod gives back only what it swapped, when it
  closes or reloads.
- **Fixed (Lua):** an item, label, time-cycle variable, marker sprite or weapon given as a number that has a fraction,
  or is over 32 bits, is now an error. It used to be hashed as text (`65.5`) or cut to its low 32 bits.

## 0.20.0 (2026-12-18)

- **A script that doesn't wait is named in the log.** A plugin's script holds up the frame until it waits, and after
  about 25 s the game's own hang watchdog ends the game. ViceHook.log now names the plugin after 2 s and again after
  15 s, and writes the log out at once in case the game goes. The docs for `WAIT` and `vh.wait` say how to split long
  work.
- **Test fixtures.** A self-test part asks `tools/live.py` for a ready state by name (`onfoot`, `penthouse`, `keys`,
  `car`, `pausemap`) and gets it set up and checked first, in about 3 s; the MCP server has it as `fixture`.
- **`money` in the console.** It prints the wallet, stash, checking and savings on one line, and checking says "not open"
  for a save whose account the game hasn't opened yet, so a test can tell that from $0.
- **Keys in use.** A plugin says which keys or pad combo it uses with `inputClaim`, and a Lua mod with
  `vh.input_claim`. When two want the same keys, or one takes a key the runner (larp, VODKA, darner, VIctory,
  FoxHound) or ViceHook already has, ViceHook.log says so. ViceMenu's Keys > Keys in use page lists every claim, the
  ones that clash first, then the runners' own keys and the keys of the VISE mods we know. Claiming takes no key away,
  so nothing stops working when two mods want one.
- **A mod's pictures where the game shows its own.** `mapSpriteAdd` gives a map marker a sprite of the mod's own,
  `mapSpriteSwap` shows a mod's picture in place of one of the game's sprites, and `uiPictureSwap` does the same for a
  picture of the game's UI, such as a stock phone icon. The pictures come from a texture dictionary the mod ships as a
  loose file for vicerpf's mod loader. A plugin reload puts the game's own back.
- **`tools/jobcheck.py`** checks a job file for the second PC before it's queued, for the setup faults that
  cost whole runs (see docs/CONSOLE.md, "Jobs for a second PC").
- **Game font text that stays sharp at any size.** `gameAtlasSdf` gives the game's fonts as one distance field picture,
  and `drawImagePartSdf` draws from it at any size and colour without the edges going soft. ViceHook draws the field
  from the fonts' outlines itself, and the overlay turns it into sharp text on the CPU, so it works where the overlay
  draws in software too.
- **Game functions and fields by name.** `gameFn("uilog.objective.set")` gives an engine function or global by a name
  that stays the same from build to build. `gameFieldGet` and `gameFieldSet` read and write a field of a vehicle or a
  ped by name (`vehicle.top_speed_modifier`, `vehicle.siren.state`, `ped.knock_off_vehicle`). ViceHook reads where
  each field is out of the code of a native that uses it, so on a build whose code differs the field says
  "unavailable" and why, never a wrong address. Lua has `vh.game_field`, `vh.game_field_set` and
  `vh.game_field_info`. The list is in docs/PLUGINS.md.
- **The game's fonts at any size.** `gameAtlasAt` makes the font atlas at the size you ask for, of every font or one
  alone, so big text stays sharp: pricedown alone at 180 px is one picture of about 2000 x 1600.
- **Rust, C and Zig plugins.** `sdk/rust/vicehook` is a Rust crate for plugins: `vicehook::sys` has every export,
  made from `sdk/abi/exports.txt`, and `vicehook::natives` every native, typed. `vicehook::plugin!` sets up the script
  and the keys. `template-rust` builds a plugin with `cargo build`. `examples/c` and `examples/zig` do the same from
  the plain C header. All three put a Banshee in front of you on F7. See docs/rust.md.
- **Bone poses.** `pedBoneRotationSet` turns one of a ped's bones on top of its animation, every frame, and the bones
  under it follow, so a turned forearm carries the hand. `pedBoneRotationClear` gives it back, and a plugin reload
  clears them all.
- **giveItem tells you when the game gave nothing.** It returned TRUE once the game took the request, even when
  the game then turned the give down or the item never reached the ped. Now it is TRUE only when the ped got it (a
  weapon it hadn't had, or more of the item), and ViceHook.log says when it didn't.
- **Test runs: the map's index.** A self-test part can ask `tools/live.py` for pictures of the pause map's index, one
  per tab, with `selftest: pausemappic NAME`. ViceHookTest's `pausemap` part checks it. `live.py`'s window pictures
  also come out right with Windows scaling on: a game window that isn't DPI aware used to come with black around it.
- **Fixed: ViceHookTest's done line after a part reloads the plugins.** It counted only the checks after the reload.
- **Fixed: one line could block the control pipe while the game was paused.** The pause menu holds the game's
  scripts, and a pipe line that needs them (a native, say) waited for them with no limit, so not even `pad B` got
  through to close the menu. Now such a line gives up after 10 s with `ok` false, and the pipe takes the next line.
- **Lua: the game's own fonts and button icons.** `vh.game_atlas` gives the game atlas, with its fonts and icon
  names, and `vh.game_atlas_glyph` and `vh.game_atlas_icon` say where each glyph and icon sits in it. `vh.draw.image_part`
  draws part of a picture, so a mod can write in pricedown or show a button icon.
- **Lua: bone poses.** `vh.bone_rotation(ped, "SKEL_L_FOREARM", 0, 0, 80)` turns a bone, by its tag or its name,
  and `vh.bone_rotation_clear` gives it back. A mod's own turns are given back when it closes or reloads.
- **Lua: the game's fonts at another size.** `vh.game_atlas("pricedown", 180)` makes the atlas of one font at 180 px to the em,
  and `vh.game_atlas(nil, 64)` of every font at 64, so large text stays sharp. Pass that table to `vh.game_atlas_glyph` and
  `vh.game_atlas_icon` to find a glyph in it.
- **Lua: sharp game fonts at any size.** `vh.game_atlas_sdf("pricedown")` gives the font as a distance field, and
  `vh.draw.image_part_sdf` draws a part of it sharp at any size and in any colour.

## 0.19.0 (2026-12-18)

- **The game's fonts and button icons for your own UI.** `gameAtlas` gives one picture with the glyphs of the game's
  17 fonts and its 38 pad button icons, and `gameAtlasGlyph` and `gameAtlasIcon` give where each one is. ViceHook
  draws them itself from the outlines in your own game files (vicerpf copies the two files out). `drawImagePart`
  draws part of a picture, so a mod can write a word in pricedown or show the A button.
- **Where a plugin's script faulted.** The log line for a script that faults now says where, as
  `module+offset`, and for an access violation the address it read or wrote:
  `faulted (0xC0000005) at MyPlugin.asi+0x1A2B, writing 0x10`.
- **Fixed:** a plugin built for a newer ViceHook made Windows show an "Entry Point Not Found" box at start, which
  held the game until it was closed. Now only `ViceHook.log` says what the plugin needs, as it already did.
- **JavaScript and TypeScript scripts.** `ViceJS.asi` runs `.js` files from `mods\js\` on QuickJS, each on its own,
  and runs a file again when you save it. `vh.native` takes every native by name, and `SDK\js\vh.d.ts` types them
  all for TypeScript, so a wrong argument is an error before the game starts: `docs/javascript.md`.
- **The game's running scripts.** `scriptList` lists them with their name hashes, `scriptStatics` finds a running
  script's statics, `scriptNativeAs` runs a native as another script, and `scriptFunctionCall` calls a function of
  a program by its hash. The story flow calls now find their program the same way, so they no longer rely on a fixed
  address.
- **C# scripts.** `ViceHook.NET.asi` runs `.cs` files from `mods\dotnet\scripts\` on .NET 8, compiled when the game starts
  and again when you save one. A script derives from `Script` and gets every native by name, `Ped` and `Vehicle`
  classes, `World.CreateVehicle` and the keys. A compile error names the file and line. It ships in a zip of its own
  (`ViceHook-dotnet-<version>-x64.zip`) and needs the .NET 8 runtime: `docs/csharp.md`.
- **Lua: the mod loader's loose files.** `vh.stream_files` lists the loose streamed files vicerpf's mod loader
  registered, a page at a time, and `vh.stream_files("clip_dictionary")` just the custom animations. It needs
  `vicerpf_mods.dll` 0.2.2 or newer.
- **gta6-mod-sdk mods run unchanged.** `ViceModSdk.asi` loads the mods in `mods\gta6-mod-sdk\` (the DLLs that
  export `victory_mod_query`) and gives them that SDK's API on ViceHook, with its F5 menu. It stands aside when the
  SDK's own `gta6-mod-sdk.dll` is loaded. What works and what doesn't yet: `docs/porting/from-gta6-mod-sdk.md`.
- **Lua: shop lists.** `vh.shop_items` reads a shop's list, `vh.shop_item_add` and `vh.shop_item_remove` change
  what it offers, the gun counter included, and `vh.shop_clear` undoes a mod's changes. They're undone when the mod
  reloads too, and a change another mod made since is left alone.
- **Shop item lists.** `shopItemAdd` and `shopItemRemove` change which items a shop offers, the gun counter
  included, until the plugins reload. `shopItems` reads a shop's list. Each item goes under one of the shop's
  categories, as in the game's own catalogue.
- **The loose files a mod streamed.** `streamFiles` lists the models, map files and clip dictionaries the game
  registered through vicerpf's mod loader (0.2.2 or newer), each with whether it replaced a game file or was added.
  `VH_STREAM_CLIP_DICTIONARY` lists only the custom clip dictionaries.
- **Lua: clothing and awards.** `vh.item_count` reads how many of an inventory item a ped has, and `vh.item_award`
  grants one of the game's awards, the way the game gives its clothing. An award stays with the save, and a reload or
  uninstall doesn't take it back.
- **Money into BuckMe checking.** `moneyAdd(VH_MONEY_CHECKING, amount)` puts money into checking the way the game
  deposits it, read back with `moneyGet`. It needs a save where the account is open (from Buck Me, in chapter 1);
  before that it says no and nothing moves. Family Savings and taking money out of the bank aren't done yet.
- **Clothing that stays with the save.** `itemAwardGrant` grants one of the game's awards into the player's
  inventory the way its own scripts do, and an award is how the game gives clothing: 0xA7328FCC gives a set of 14
  pieces. `itemCount` reads how many of an item a ped has, so a piece in the wardrobe counts 1.
- **Lua: time-cycle values.** `vh.timecycle_var` reads one of the game's time-cycle values by name, such as
  `"postfx_exposure"`. `vh.timecycle_var_set` holds one over the weather and the game's modifiers, and
  `vh.timecycle_var_clear` gives it back. A mod's held values go back when it reloads.
- **ViceLuau runs nofilter.** VISE's `_SET_TIMECYCLE_VAR_OVERRIDE`, `_CLEAR_TIMECYCLE_VAR_OVERRIDE` and
  `_GET_TIMECYCLE_VAR` now work in `.luau` scripts. One difference: while a value is held, `_GET_TIMECYCLE_VAR`
  reads the held value, not the game's own from under it.

## 0.18.0 (2026-12-18)

- **Both MCP servers side by side.** `docs/CONSOLE.md` shows how to add vicerpf's server (0.6.0 and later) next to
  `tools/mcp.py`, so one client can read an archive, pack a mod and check it in the running game.
- **Fixed: Modmee's menu pages didn't show in ViceMenu.** Its menu code is in a second DLL, which looks for
  vise-menu.asi by walking the loaded modules. DLLs that a VISE plugin loads itself now find ViceHook's menu table
  too, so Modmee's "Look" and "Become someone" pages show under Plugins.
- **Streamed files in a mod package.** `data/stream/<name>` holds models, map files, clip dictionaries and archetype
  files as `vicerpf mod pack --loose` writes them, read by vicerpf-modloader 0.2.1 or newer. A file with one of the
  game's names replaces it, a new name is added. A clip dictionary under a new name doesn't play yet (docs/PACKAGE.md).
- **Lua: marker icons, colours and sizes.** `vh.marker_sprite`, `vh.marker_colour` and `vh.marker_scale` change a
  mod's marker, and `vh.marker_info` reads back its style, icon, filter row and size. Colours go by name, such as
  `"red"` or `"light_blue"`.
- **Fixed: `tools/live.py` passed a part whose pictures failed.** It printed PASS from the part's own checks, and
  the picture check ran after it. Now it checks the pictures before the verdict, so a failed picture fails the part.
- **`selftest: fixedpic NAME` for before and after pictures.** `tools/live.py` takes them from one fixed camera, with
  a pad press first so the HUD stays up and a wait for the change to show.
- **Single time-cycle variables.** `timecycleVarGet` reads one variable's value this frame (by the joaat of its name,
  `postfx_exposure` or `light_dir_mult` for example), and `timecycleVarSet` holds one at a value until
  `timecycleVarClear` or a reload. It goes through the game's own modifier list, so nothing else of the look changes.
- **Porting guides.** `docs/porting/` says how to move a VISE plugin or Luau script, a ScriptHook VI plugin or a
  Menyoo DX12 plugin to ViceHook's own API, in English and Chinese. Each has a worked port in `examples/ports/`, and CI
  builds them and runs the Lua port's test.

## 0.17.0 (2026-12-18)

- **ViceHook runs under Kelvaroq.** Kelvaroq maps the game itself and loads only "script hooks", so it gets an adapter,
  `ViceHookKelvaroq.dll`: put it beside `ViceHook.dll` and add it on Kelvaroq's Mods page with **Add a script hook…**
  (loader/LOADER.md). For a launcher of its own kind, `gameImageSet` tells ViceHook where the game is mapped.
- **Fixed: `mapMarkerColour` changed nothing.** The game's colour native only colours blips that have another object
  behind them, and a marker has none. It now puts on one of the game's blip modifiers that sets a colour:
  `VH_MARKER_COLOUR_RED`, `_GREEN`, `_LIGHT_BLUE`, `_YELLOW`, `_GOLD`, `_ORANGE`, `_PURPLE`, `_PINK`, `_WHITE` and
  `_GREY`, and 0 takes it off again.
- **Debugging a running mod.** The console line `lua @MOD CODE` runs code inside a running Lua mod, and `menu` prints
  the menu tree, both through the control pipe. The MCP server in `tools/mcp.py` gets a `menu` tool and a `mod`
  argument for `lua`.
- **ViceHook.log is written on a thread of its own.** A plugin or Lua mod that logs a lot no longer holds up the
  game's frame while the disk catches up. A crash report still writes out every line that was waiting.
- **Fixed: `giveItem` with a count other than 2 sent the game a request it doesn't take.** The count now goes where
  the game reads it, with "exactly this amount".
- **The mod list:** `install.bat -ListMods` shows the mods on
  [projects.ethanaldrich.net/vicehook/mods/](https://projects.ethanaldrich.net/vicehook/mods/), and
  `install.bat -FromList <id>` installs one. It downloads the author's own GitHub release and refuses it unless its size
  and SHA-256 are the ones the list approved. A plain `.asi` zip goes in by the entry's copy rules, and
  `-RemoveMod <id>` takes it out again. The list links only; it hosts no files.
- **VISE's Luau scripts run on ViceHook.** The new `ViceLuau.asi` runs the `.luau` scripts written for VISE,
  unchanged, from `scripts\`: each in its own Luau VM with the `vise` functions, reloaded when you save one. All 51 of
  VISE 0.8.0's example scripts load. What isn't there yet answers "not in ViceHook yet" ([docs/luau.md](docs/luau.md)).
- **Any UI picture of the game.** `createTexture("game-picture:<name>")` loads a picture from the game's UI texture
  store by its name (or `game-picture:#<key>` by its key), at its own size and with its transparency. A plugin draws
  it with `drawImage` and frees it with `releaseTexture`. Phone wallpapers, icons and vehicle pictures all work this
  way, except pictures stored with one compression ViceHook can't read yet. In a Lua mod it's
  `vh.texture("game-picture:<name>")`.

## 0.16.0 (2026-12-18)

- **ViceMenu answers `vicehook.menu.tree`** with its pages, their items and values, and the page open now, so a
  tool on the control pipe can show the whole menu.
- **Fixed: no game pictures under a larp started away from the game's folder.** larp is started as
  `larp run "<game folder>\game_scarlett_master.exe"`, and ViceHook didn't look there for the game's picture store. It
  now checks the folders named on the layer's command line too.
- **Fixed: Mods > Install from a zip did nothing under Wine and Proton.** It used Windows' `tar.exe`, which they don't
  have. ViceMenu now reads the zip itself (stored or deflated, each file's CRC-32 checked), and uses `tar.exe` only for
  a zip it can't read (#78).
- **Fixed: the self-test's cash check failed on a wallet already at $20,000,** the most the cash cheat tops it up to.
  It now takes the wallet down to $10,000 first (#78).
- **`moneyGet` reads the stash and the bank the way the game totals them**, from the accounts' cash, not the stats
  the game keeps of them. Those stats often lag behind.
- **Fixed: ViceHook sometimes stayed off under larp-more-better** with "PLAYER_PED_ID, GET_FRAME_COUNT or
  GET_ID_OF_THIS_THREAD missing". The layer can finish a few native handlers after the game is mapped. ViceHook now
  scans again for up to 30 s before it gives up (#75).
- **Teleports to the waypoint and to landmarks hold you on the ground until it loads.** In one test the player
  was put on the ground and then fell through it, 138 m down.
- **Removed from ViceMenu: rounds for the weapon in hand, and "Who plays it" on Animations.** Neither worked in the
  game: the ammo kind never changed, and a clip didn't start on the nearest person. Clips play on you.
- **Text labels from plugins.** `textLabelSet` changes the text the game shows for a label, its own labels included,
  with no file rebuilt, and can change it again while it shows. `textLabelClear` gives the game's text back and
  `textLabelGet` reads what the game would show. A plugin's labels go when it reloads.
- **Mod packages with loose files.** A package's `data/` can be plain files in `data/<mount>/<path>`, with no
  `vicerpf-mod.json`. `install.bat -Mod` copies them to `loose\<id>` in the mods folder, where vicerpf's mod loader
  reads them in place of the game's, and `-RemoveMod` takes them out again. Nothing is rebuilt.
- **Lua mods without ViceMenu.** The zip has a new `ViceLua.asi` that runs the Lua mods in `scripts\` on its own, so
  they work with Kerosene or with no menu at all. When ViceMenu is loaded it stands aside and ViceMenu runs them as
  before, so a mod never runs twice. Without ViceMenu a mod's pages and `vh.ask_text` don't show, and the mods you
  switched off in ViceMenu stay off ([docs/lua-api.md](docs/lua-api.md#without-vicemenu)).
- **More for Lua mods:** clips from the game's animation dictionaries (`vh.anim`), fonts from files or Windows
  (`vh.font`), pictures from pixels (`vh.pixels`), a clip box for drawing (`vh.draw.clip`) and box outlines, the
  game's text labels (`vh.text_label`), a choice of up to four buttons on the HUD (`vh.hud.choices`, and
  `hudPromptFor` for plugins), `vh.on_unload` before a reload, moving a sound placed in the world
  (`vh.audio.move`, and `audioMove` for plugins), the story's missions (`vh.missions`), the pad's kind, the window's
  size, and a few smaller ones: `vh.store.keys` and `clear`, `vh.cancel_all`, `vh.mem_string`, `vh.native_id`,
  `vh.imports`, `vh.platform`, `vh.stats`. Widgets get a separator, two on a row, and colours of your own. All in
  [docs/lua-api.md](docs/lua-api.md).
- **An MCP server for the running game:** `tools/mcp.py` lets an MCP client (Claude Code, an editor) run console lines,
  natives and Lua, read `ViceHook.log`, take pictures, reload plugins and run self-test parts, all through the
  control pipe. See docs/CONSOLE.md.
- **New console lines** `where` (the mods folder and the log's path), `log [N] [TEXT]` (the log's last lines) and
  `lua CODE` (run Lua in the game's Lua host).

## 0.15.0 (2026-12-18)

- **Kerosene is the default menu in the installer.** `install.bat` asks: Kerosene (Enter), ViceMenu or none.
  `-Menu Kerosene|ViceMenu|None` picks without asking. Kerosene comes from its latest release on GitHub, checked
  against the release's SHA256SUMS file. Only `Kerosene.asi` and the `Kerosene` folder are copied. If the download
  or the check fails, ViceMenu is installed instead. A folder that has ViceMenu keeps it on an update. Kerosene
  doesn't run Lua mods, so pick ViceMenu for those.
- **The installer leaves VISE's own ViceHook.dll alone.** A mods folder with VISE's `ViceHook.dll` is kept as it is
  unless you give `-Replace`. VISE installed next to a layer's program is named and left as it is.
- **ViceHook's self-test runs without ViceMenu.** Its checks of ViceHook's own exports moved out of ViceMenu into a
  test plugin, `ViceHookTest.asi`, built with the repo and never in the zip. ViceMenu's self-test keeps its own checks
  (Lua mods, Garage, pages, keys). See docs/BUILDING.md.
- **Checks in a running game:** `tools/live.py` reloads a test plugin through the control pipe and runs one of its
  parts, so a changed plugin is checked in the game in seconds, with no restart between checks. See docs/CONSOLE.md.
- **Fixed: native calls through the control pipe** were refused ("called outside a script fiber"). The pipe's lines now
  run in the console's script, the console open or closed, so `GET_ENTITY_COORDS me false` sent through the pipe
  answers with the coordinates.
- **An API reference on the site:** a page for each export and each Lua `vh` function, made from the SDK's header and
  the Lua stubs by `tools/apidocs.py`, and the Lua cookbook as a page. CI fails when one has no page. A link such as
  `natives.html#ENTITY::GET_ENTITY_COORDS` now shows just that native.
- **Pictures from memory:** `createTextureFromPixels` makes a texture from pixels a plugin has in memory, with no file,
  and `setTexturePixels` gives it new ones, drawn from the next frame. By ACDevkit (#79).
- **Animation clips:** Animations > Clips plays 37,525 of the game's animations one by one, in six groups
  (dances, gestures, faces, club, sports, scenario loops). They loop until you stop them.
- **Fixed: no PlayStation pad under larp builds without SDL.** LarpCity's larp reads the DualSense through Windows' HID
  driver, so ViceHook, which listened to XInput and SDL only, saw no pad there: ViceMenu didn't open with RB + d-pad
  right and Lua widgets got no pad. ViceHook now also reads DualSense, DualSense Edge and DualShock 4 pads from their HID
  reports, over USB or Bluetooth.
- **Fonts from files, and any installed font.** `createFont` makes a font for `drawTextFont` from a `.ttf`, `.otf` or
  `.ttc` file, or from a family installed in Windows by its name, at any weight and italic; nothing is installed, and
  the file's font is the game's alone. `getTextWidthFont` measures text in it. On the software path (Wine) too.
  By ACDevkit (#82).
- **Animated GIFs.** A GIF of several frames plays when drawn, as browsers play it: each frame drawn over the last
  with the file's delays, disposal and loop count. A new frame repaints only the picture's own box. `getImageInfo`
  gives a picture's size, frame count and length; `drawImageFrame` draws one frame, for plugins that play it on their
  own clock. Checked in `overlaytest` on both paint paths, and in the new `animtest`. By ACDevkit (#82).
- **Fixed: the mouse did nothing in ViceMenu under larp's keyboard and mouse controls.** larp hides the cursor and
  pins it to the window's centre for its camera. While the menu is open there, the mouse now moves a pointer the menu
  draws, and the camera stops until the menu closes. Plugins get the same with `VH_BLOCK_MOUSE_POINTER`.
- **Fixed: a bodyguard that fell behind** only walked back, and late. More than 8 m behind, it now runs to you.
- **Fixed: the mouse wheel did nothing on short pages** in ViceMenu. It only scrolled a page longer than the menu.
  On a page that fits, the wheel now moves the selection a row a notch.
- **Fixed: a place teleport could leave you in the water** where a place's point lies at the water's edge. When the
  ground there is under water, you now go to the nearest dry ground within 150 m.
- **Fixed: two places landed you in the sea:** Corsair Key, area 10 and Abismo Key, neighbourhood 1. Their points
  are off the shore, so they're out of Places now.
- **Fixed: an interior high up could drop you to your death** before its floor loaded. Going into an interior now holds
  you still until it has, and puts you back where you were if there is still no floor.
- **Fixed: going into a far interior** sometimes gave up before it loaded. It now waits up to 15 s.
- **Fixed: `install.bat -Mod` with two mods.** The installer's help showed `-Mod a.zip -Mod b.zip`, which stops with an
  error. `install.bat -Mod a.zip,b.zip` now installs both.

## 0.14.2 (2026-12-17)

The same fixes as the 0.14.1 tag, which has no release: its release build stopped on a stale version in the
plugin template's NOTICE.md.

- **Fixed: the game stuttered with ViceMenu loaded** (since 0.12.0). ViceMenu subscribes to every event for its Lua
  mods, and ViceHook then checked for a mission twice a second by searching the game's script heaps, which takes 100
  to 300 ms on a long session. The check now runs only while a plugin or Lua mod listens for `mission_started` or
  `mission_ended`, and then at most 5% of the time.
  Thanks to the three players who sent their logs.
- **Drawing in the game's frame:** with `[overlay] in_frame=1`, ViceHook now hooks the game's frames once its hooks
  are ready, and draws there whichever window is in front.

## 0.14.0 (2026-12-17)

- **Drawing in the game's frame.** With `[overlay] in_frame=1` in `ViceHook.ini` the overlay is drawn into the game's
  own picture, so a game capture records the menu. Plugins draw there with Direct3D 12 through `presentRegister`,
  which hands them an open command list each frame.

- **The game's HUD.** `hudObjective` writes the game's own objective line (never over one of the game's), and
  `hudHint` shows the game's hint box with your words, `hudSubtitle` a subtitle line, `hudNotice`
  a tip or a toast, and `hudPrompt` a button prompt with your label.
  Lua mods get them as `vh.hud`.
- **Map markers:** `mapMarkerSprite`, `mapMarkerColour` and `mapMarkerScale` change a marker's icon, colour and size,
  and `mapMarkerInfo` reads back what the game holds for it.
- **The world.** `worldGetAll` lists every ped, vehicle, object and pickup the game has now, from its own lists.
- **Helpers for menus.** `giveItem` gives any inventory item with a count. `outfitSave` and `outfitApply` save what
  a ped wears and put it on any ped, and `spawnPedOutfit` makes a ped in it. `timecycleSet` and `timecycleClear` put
  the game's time-cycle modifiers on and off, `moneyGet` reads the wallet, the stash and both bank accounts, and `moneyAdd` pays money into the wallet
  or takes it out, or deposits it into the stash, the way the game does.
- **Sound.** Plugins play a WAV or MP3 with `audioPlay`, or at a place in the world with `audioPlayAt`, quieter with
  distance from the camera, and `audioStop` and `audioVolume` it. Lua mods get the same as `vh.audio.play`, `play_at`,
  `stop` and `volume`, for files in the mod's folder ([docs/lua-api.md](docs/lua-api.md#sound)).
- **Other launchers' packages:** `install.bat -Mod` takes Keystone's `mod.json` and VISE's `mods.json` packages for
  their plugins, and says why when it can't run one (a Luau mod, a Keystone script or framework).
- **Loader under four more names:** the loader zip has `other-names\` with `version.dll`, `winmm.dll`, `dinput8.dll`
  and `dxgi.dll`, for a program that doesn't import `xinput1_4.dll`. One that finds `<name>.next.dll` beside it (a
  proxy that was there first, renamed) passes its calls on to that, so both keep working.
- **The unknown-build drill:** `pretend_build` under `[debug]` in ViceHook.ini makes ViceHook take the game for another
  build, and the self-test part `drill` checks that everything tied to the known build switches off and says why
  ([docs/NEW-BUILD.md](docs/NEW-BUILD.md)).
- **Console:** `pad BUTTON [ms]` and `key KEY [ms]` press pad buttons and keys for test scripts, through the control
  pipe too, where they answer at once, also under the pause menu.
- **Fix:** a plugin with both VISE's and ScriptHook VI's entry points was started twice. It now starts once, on the VISE
  host.
- **Fix:** a native that faulted while holding the game's natives lock left it held, and the game hung on its next
  native. ViceHook now gives back what that native took.
- **ViceMenu: places.** Teleport > Places has 3,278 places from the map's shapes: its own regions with ground to stand on (1,088, 94 named
  from the game's text, the rest by the region they lie in) and 2,190 activity spots in 15 kinds (stunt jumps, shops,
  gas stations, photo spots ...), plus Nearest places, Back to where I was, Go to coordinates, and
  the game's own interiors (about 2,590), read from the game and named from the game's files.
- **ViceMenu: weather.** Every weather type the game can set (167), its 4,591 time-cycle presets, a lightning flash,
  thermal and night vision, and waves. The weather types now take at once (the old ones often didn't).
- **ViceMenu: player.** Switch to the other character, health regeneration (Off to x10), fill and unlimited focus,
  refill stamina, wallet, stash and bank (checking and savings, from the game's own stats), and heat. The game gives no
  health back by itself on this build, so regeneration's x2, x5 and x10 are the menu's own. Jason and Lucia's relationship (1 to 4). Armour, training levels and criminal profile can't be read
  on this game build; [docs/VICEMENU.md](docs/VICEMENU.md) says why.
- **ViceMenu: animations.** Player > Animations has 1,212 of the game's scenarios in 20 categories, named after the
  anim scenes they play, from the game's scenario files.
- **ViceMenu: loadouts.** Weapons > Loadouts saves the weapons you have (up to 20 loadouts) and gives them back, with
  four presets.
- **ViceMenu: pictures from your own game.** `tools/previews.py` draws a picture of every prop and of each vehicle
  the game has none for, from your copy of the game's models (vicerpf and Blender), into `VicePreviews`. The menu
  shows them beside the row.
- **ViceMenu: siren stages.** Vehicle > Siren turns a car's siren off, to lights only, or to lights and sound.
- **ViceMenu: every object.** Spawn > Props has every model under the game's props and vegetation: 26,566 (was about
  13,500), with prefabs, plants, rocks, the props in the two packs the story loads, and the flat cards the game draws for plants far away.
- **ViceMenu: bodyguards.** Spawn > Bodyguards makes or recruits up to 7, with follow, stay, attack and dismiss.
- **ViceMenu: garage.** Vehicle > Garage keeps every part a car has, for up to 200 cars (was the looks set in
  ViceMenu, for 10).
- **ViceMenu: vehicle.** Fly, auto drive, and drive me to the waypoint.
- **ViceMenu: gun modes.** A shot can delete, push, freeze, set on fire or teleport you to its target.
- **ViceMenu: spawn by name or key.** Type any model name or key on the Spawn page.
- **ViceMenu self-test:** landing is judged by a separate height probe, each part puts the weather, heat and position
  back, and checks that could not fail are now INFO lines.

## 0.13.0 (2026-12-16)

- **vicerpf mods from plugins:** `rpfModInstall`, `rpfModUninstall`, `rpfModList`, `rpfModJobState`,
  `rpfModJobOutput` and `rpfModInfo` run vicerpf.exe to install texture, label and map mods, one job at a time on a
  thread of ViceHook's own. What a job builds is used from the next start. The console has `rpfmod`.
  [docs/PLUGINS.md](docs/PLUGINS.md) "vicerpf mods" has an example.
- **vicerpf in the zip:** `vicerpf\` holds vicerpf 0.4.0 and its loader (vicerpf_mods.dll 0.1.0). install.bat copies
  them to `%LOCALAPPDATA%\ViceHook\vicerpf` for the exports above, and uses them for a package's `data\` without a
  download. When it does download vicerpf, it now gets 0.4.0 and the loader, both checked against their SHA-256.
- **ViceMenu: every ped.** The Peds list and Change model have every character kit in the game's files: 2,715
  models in 24 categories, 260 of them animals (was about 1,000). New in Change model: play as the nearest NPC, wear
  its look, saved looks (200), and abilities for when you are an animal (jump, attack, fly for birds).
- **VISE plugins:** an `.asi` that exports `vise_plugin_init` now loads with a VISE host table (ABI 1.8): ticks, HUD
  drawing, natives, events, scripts, keys, hooks and the log. ViceHook's own pages and pause menu rows for them are not
  there yet. [docs/PLUGINS.md](docs/PLUGINS.md) says what each function does here.
- **ScriptHook VI plugins:** an `.asi` that exports `shvi_plugin_load` now loads with a table at ABI 1.14: scripts,
  ticks, keys, natives by id or name, notifications, pictures, input blocks, spawning a ped, and finding, calling and
  hooking game functions. The functions ViceHook has no part for yet say so.
- **New game builds:** `selftest.exe --report <exe>` and `tools/newbuild.ps1` say what a new build changed.
  Spawning, giving a weapon and phone tiles stay off on a build ViceHook doesn't know.

## 0.12.0 (2026-12-16)

From this release on, the plugin SDK's changes come under three headings. **SDK: added** is new exports, macros and
lists. **SDK: contract fixes** is where the header or docs said something the code didn't do. **SDK: behaviour
changes** is where an existing export now does something different.

### SDK: added

- 22 exports, each with its thread rule in `main.h`: `getMouseState` and `getPadKind`; the event bus
  (`eventSubscribe`, `eventUnsubscribe`, `eventEmit`); menu pages of a plugin's own (`menuPageAdd`, `menuItemAdd`,
  `menuItemSet`, `menuPageOpen`, and the calls a menu uses to show them); `memRead`, `memWrite`, `hookInstall`,
  `hookRemove`, `patternFind`, `getGameImage`; and `getPluginTime`. `VhMouse` (24 bytes) keeps its size for good.
- `getHookFeature(name)`: 1 when an export works in this game, 0 when this ViceHook has it but it can't work here, -1
  when it isn't an export.
- **The interface as a list:** `sdk/abi/exports.txt` has every export with its first release and declaration, and
  `sdk/abi/natives.txt` every native name. `tools/abi.py check` fails CI when a line is removed or changed. A renamed
  native keeps its old name as an alias. The conformance plugin (`ViceHookConformance.asi`, a zip of its own on the
  release page) checks any ViceHook.dll in the game against the export list.
- `main.h` and `types.h` compile as plain C11, for bindings in Rust, Zig or C#.
- `VH_DEPRECATED("why")` marks a retired export. It keeps working, and the compiler warns.

### SDK: contract fixes

- The "Since" notes in `main.h` and docs/PLUGINS.md now match the releases: `blockGameKey`, `getNativeCount`,
  `getLayerName`, `getLogPath` and `getPatterns` came in 0.9.0, not 0.7.0, and `addStoryCash` in 0.5.0.
- `VhPad` (12 bytes) and `VhFlow` (16 bytes) keep their sizes for good, and the header checks that at build time.
- Every export's thread rule is written in `main.h`, and the code now keeps it. The script thread's exports
  (`getPadState`, `nativeWatch`, `holdGameSaves`, `setHookKey`, the story, flow and vehicle part calls) refuse a call
  from another thread instead of racing the game's tick. The drawing calls, `blockGameInput` and `blockGameKey` are
  safe from any thread: before, a draw from another thread could corrupt the frame's list.

### Other

- **Change model after an autosave (#72):** the game's autosave still takes you back to your own character first, so
  the save loads as the right lead. Now ViceMenu puts you back in the model once the save is written. Choosing Back to
  my own character before then keeps you as yourself.
- The event bus: a poll that can't read the autosave's state no longer makes ViceHook miss the `save_done` after it,
  and Lua mods get the bus's events from the start, also during ViceMenu's self-test.
- **Lua: a cookbook.** [docs/cookbook.md](docs/cookbook.md) has 61 short mods, one job each, and 15 new example mods
  are in [examples/](examples) with their own tests. CI runs every recipe and every example offline.
- **Lua: drawing.** `vh.draw.rect`, `line`, `poly`, `text` (six fonts, three alignments) and `image` draw on the
  screen from a mod, as ViceHook's overlay calls do. `vh.texture(name)` loads a picture from the mod's own folder and
  `vh.text_width(text, size)` measures text. [examples/hud](examples/hud) is a small HUD with a picture. The Lua
  template's stand-in game records the drawing in `fake.draws`.
- **ViceMenu: 13 languages.** English, Arabic, Chinese (Simplified and Traditional), French, German, Japanese,
  Korean, Polish, Portuguese (Brazil), Russian, Spanish and Turkish, each a file in `lang/`. All but English are
  machine-made and marked so. A file in `ViceMenu-lang` beside ViceMenu.asi adds a language without a rebuild.
- **ViceMenu: the look.** Six accent colours and five layouts (Left, Right, Centre, Compact, Sidebar) on Misc, and
  `ViceMenu.theme` for your own colours, banner and font, read again when you save it. overlaytest renders each
  layout.
- **ViceMenu: the mouse.** Hover, click, drag through a choice's options, scroll with the wheel, right click to go
  back. Clicks over the menu are kept from the game. For plugins: `getMouseState` and `blockGameInput(VH_BLOCK_MOUSE)`;
  for Lua: `vh.block_input("mouse")`, and a `vh.ui` window keeps clicks over it from the game.
- **For launchers:** every release has `vicehook-bundle.json`, with the zip's and each file's SHA-256 and where
  each file goes. The latest one is always at `releases/latest/download/vicehook-bundle.json`.
  [docs/LAUNCHERS.md](docs/LAUNCHERS.md) says how to use it.
- **Installer for Linux:** `install.sh` finds the Wine and Proton prefixes (Steam, Lutris, Heroic, Bottles, umu)
  and installs into the layers' mods folders there. CI runs it against made-up prefixes.
- **Installer: -Update, -Doctor, -Toggle, -Uninstall.** `-Update` downloads the latest release and checks its
  SHA-256 first. `-Doctor` says what's wrong in each mods folder. `-Toggle` turns a file off or on. `-Uninstall`
  removes what the installer put there, from `ViceHook-installed.json`. A file that can't be copied puts the ones
  copied before it back, so a folder keeps a pair that runs together. Also fixed: `Expand-Archive` failed when
  install.bat was started from PowerShell 7.
- **ViceMenu: Mods.** Every Lua mod and plugin on one page, each with a switch, its version, time per frame and
  errors, its settings, a check for a newer version and Remove (to the Recycle Bin). Install a Lua mod zip or a
  package without game data from Downloads, without leaving the game. Lua mods: `repo = owner/name` in manifest.ini.
- **ViceMenu: the Time page is a Lua mod now**, built into ViceMenu.asi. It works and saves as before, and
  hotkeys and favourites on its options still work. Its three settings move from ViceMenu.ini to
  `scripts\time\store.json` the first time. A `scripts\time\` folder of your own replaces it. For contributors:
  each page has a file in `menu/pages/`.
- **ViceMenu: profiles.** Misc → Profiles saves every setting under a name and switches to it at once. Also "Turn
  everything off" and "Reset every setting".
- **ViceMenu: key bindings.** Any option can have a hotkey now, choices and pages too. Hold Ctrl, Shift or Alt for a
  key combination, or two pad buttons for a pad combo. Keys → Hotkeys sets where each one works: anywhere, on foot or
  in a vehicle. Old `[hotkeys]` lines read as before.
- **ViceMenu: help on every line.** The selected option says what it does in a line or two under the menu, in your
  language. New options carry a NEW badge, risky ones EXPERIMENTAL. The key hints show PlayStation buttons when a
  PlayStation pad was used last. For plugins: `getPadKind`.
- **ViceMenu: favourite options.** Num * or Y on any toggle, action or choice adds it to Favourites, now the first
  line of the main page. Kept in ViceMenu.ini.
- **ViceMenu: search finds options too.** Every option on every page, by its name, its page's title or its English
  name, and it works from the search page.
- **Lua: settings.** `vh.settings{...}` makes a mod's settings page from one table and keeps the values with
  `vh.store`. ViceMenu > Lua mods lists it under the mod. `vh.page(title, "settings")` marks any page so. Garage 1.2.0
  has its two options there.
- **Lua: widgets.** `vh.ui.window` with `label`, `button`, `checkbox`, `slider`, `text_input` and `list`, used with
  the mouse, the keys or a pad. [examples/settings-window](examples/settings-window) is a settings window with tests
  for all three. The stand-in game has the same widgets (`tools/vh.lua`).
- **Lua: input.** `vh.key_down`, `vh.key_pressed`, `vh.on_key(fn)`, `vh.pad()`, `vh.mouse()` and
  `vh.block_input("keyboard" / "pad" / key)`. In the stand-in game: `fake.key`, `fake.pad_state`, `fake.mouse_state`,
  `fake.blocked`.
- **Lua: timers.** `vh.after(ms, fn)`, `vh.every(ms, fn)`, `vh.cancel(id)`, `vh.wait(ms)` inside a timer's function
  (it runs as a coroutine), and `vh.game_time()`. The stand-in game runs them in `fake.frame`.
- **For plugins: an event bus.** `eventSubscribe`, `eventUnsubscribe` and `eventEmit`: a name and a UTF-8 text (JSON by
  convention) up to 32 KiB, queued from any thread and handed to each subscriber on the script thread in the next
  frame. A handler that faults is unsubscribed; a reload drops a plugin's subscriptions. ViceHook raises the game's
  events itself: `player_spawned`, `player_died`, `entered_vehicle`, `left_vehicle`, `wanted_changed`,
  `mission_started`, `mission_ended`, `save_started`, `save_done`. ViceMenu adds `menu_opened`, `menu_closed`,
  `mod_loaded` and `mods_reloading`.
- **For plugins: menu pages.** `menuPageAdd` and `menuItemAdd` (action, toggle, choice, slider, link, info),
  `menuItemSet` and `menuPageOpen` put a plugin's pages in ViceMenu > Plugins, so a plugin needs no menu of its own.
  The registry is in ViceHook.dll and any menu can read it. A reload removes a plugin's pages. The C++ template uses it
  now instead of drawing its own menu, and needs ViceHook 0.12.0.
- **For plugins: hooks and patterns.** `hookInstall` (with the bytes the plugin expects at the target) and
  `hookRemove`, removed for a plugin when it is unloaded and refused while ViceHook stands down; `patternFind` in the
  game's code and `getGameImage`.
- **A control pipe**, off unless ViceHook.ini has `[pipe] on = 1`: `\\.\pipe\ViceHook` takes console lines from
  programs of the same Windows user on this PC and answers each with one line of JSON. For editors, macro pads and
  scripts. The console also has `perf`.
- **A crash report.** When the game dies of a crash nothing caught, `ViceHook-crash.txt` beside ViceHook.dll names
  the module it happened in (with the offset), the loaded plugins and the last natives plugins called. Written
  locally, never sent. `crashtest` checks it in CI.
- **Time per plugin.** ViceHook times each plugin's scripts and handlers. `getPluginTime` gives a plugin's ms per frame,
  the console's `perf` lists them, and one over 5 ms is named once in ViceHook.log.
- **A plugin that keeps crashing is switched off.** A fault in a plugin's script, keyboard handler, event handler,
  menu callback or native watcher stops that piece only; the third switches the plugin off (named in the log and a
  notification, `VH_PLUGIN_SWITCHED_OFF` in `getPluginInfo`) and the others keep running. Keyboard handlers were not
  guarded before.
- **For plugins: guarded memory.** `memRead` and `memWrite` return FALSE instead of crashing on an address that isn't
  readable or writable memory. `memWrite` never writes code pages and refuses while ViceHook stands down.
- **Lua: events and JSON.** `vh.on(name, fn)`, `vh.off(id)`, `vh.emit(name, value)` on the same bus, so Lua mods and
  plugins talk to each other; `vh.json.encode` and `vh.json.decode`. The stand-in game: `fake.event`, `fake.emitted`.
- The Lua instruction limit's error names the looping function's own line.
- **Lua: storage.** `vh.store.get(key, default)`, `vh.store.set(key, value)` and `vh.store.delete(key)` keep values in
  the mod's `store.json` across reloads and restarts. A broken file is set aside as `store.json.bad` and the mod still
  loads. The stand-in game keeps it in `fake.files["store.json"]`.
- **Lua: modules and calls between mods.** `require(name)` loads a module from the mod's folder or a shared
  `scripts\lib`, and refuses any name that could reach outside them. `vh.exports.<name> = fn` offers a function and
  `vh.import(mod)` calls another mod's, with arguments and results copied. [examples/exports](examples/exports) has a
  bank and a shop. The stand-in game: `require` and `fake.imports`.
- **Lua: natives by id and pointer arguments.** `vh.native(0x...)` calls a native by its id; one natives.h doesn't
  name gets its arguments as they are and gives its raw result. `vh.buffer(size)` is memory for a pointer argument,
  read back with `buf:i32`, `f32`, `entity`, `vector`, `string` and the rest. `vh.api` (2), `vh.has(name)`, a
  `min_api` line in manifest.ini, `vh.joaat` and `vh.model_hash`. The stand-in game: `fake.natives_by_id`.
- **Lua: edit a mod while the game runs.** ViceMenu reloads a mod by itself when its `.lua` files change, that mod
  alone. An edit that doesn't load leaves the running version on, and says why. `vh.keep(name, value)` and
  `vh.kept(name)` carry values through a reload.
- **Lua: game features.** Map markers (`vh.marker_add`, `marker_add_for`, `marker_move`, `marker_remove`,
  `marker_name`), phone tiles (`vh.phone_app_add`, `remove`, `shown`), the story flow (`vh.flow_state`, `flow_active`,
  `vh.flow("pass ...")`), save holds (`vh.hold_saves`, `vh.autosave_running`), `vh.give_weapon`, `vh.mem_read` and
  `vh.game_base`, each as ViceHook's plugin function. The stand-in game has them all.
- **Lua: editor stubs.** `tools/vh.d.lua` in the Lua template and Garage: the whole `vh` API and all 6,829 native
  names as type stubs for the Lua language server, made by `tools/luanatives.py`. luatest checks it names every
  function the host has; the template's tests check the stand-in game has each one.
- **Lua: time and memory per mod.** ViceMenu times each mod; one over 5 ms a frame is named once in the log and a
  notification, ViceMenu > Lua mods > Time per frame lists them, and `vh.perf()` gives a mod its own. ViceMenu.ini
  `[lua] memory_mb` sets each mod's memory cap (64 MB by default).
- `vh.write_file` and `vh.store` try the final rename a few more times when another program (a virus scanner) holds
  the old file for a moment.
- **Mod packages:** one zip with `vicemod.json` and up to three parts: plugins (`asi/`), a Lua mod (`scripts/<id>/`)
  and changed game data (`data/`, installed through vicerpf). `install.bat -Mod` installs it and `-RemoveMod <id>`
  removes it. `tools/vicemod.ps1` makes one. See docs/PACKAGE.md.
- The installer uses `VICTORY_HOME` when it is set, as VIctory does.
- ViceMenu shows the game's own pictures for vehicles, rims, props and inventory items where available, with optional local images as a fallback (#66).
- CI loads plugins built against the 0.1.0 and 0.6.0 SDKs on today's ViceHook.dll.

## 0.11.0 (2026-12-16)

- **For plugins: nine drawing and script calls:** `drawTextFont` (six fonts), `drawPoly`, `drawLine`, `beginMask` and
  `endMask` (an opacity grid over what is drawn between them), `drawImageAdd` (an additive glow), `preloadTextures`,
  `releaseTexture` and `scriptRegisterAdditionalThread`. Each refuses a NaN, an infinity or a number past 1e6. ViceMenu's self-test has a `draw` part for them.
- **The optional loader** (`xinput1_4.dll`, a zip of its own on the release page) loads ViceHook under a layer with
  no mods loader of its own. Today that is GIMZZY's larp build. It passes XInput on to the system's DLL. ACDevkit
  wrote it for Kerosene. `install.bat -Loader <folder>` places it after a backup of anything there, and
  `-RemoveLoader <folder>` takes it out again. See [loader/LOADER.md](loader/LOADER.md).
- **Releases are built by GitHub Actions from the tag** and every file is attested. `gh attestation verify <file> -R
  0x000NULL/vicehook` shows a file came from this repo's release workflow. Both READMEs say how to check a download.
- `scriptRegister` ignores a null main function instead of starting a script that crashes.
- MinHook is fetched by commit, not by its tag, which can be moved.
- Software drawing (Wine): a line is at least one pixel wide.

## 0.10.1 (2026-12-15)

- **Fix: under Wine's X11 driver the menu was hidden behind a borderless-fullscreen game.** There the overlay window
  has the game's window as its owner, so the window manager keeps it above the game (native X11, XWayland,
  Gamescope); on Windows, and under Proton's Wayland driver, it still has none (see 0.10.0). By XandarNull (#60).
- Docs: a shorter README, with the manual moved to docs/ (INSTALL, VICEMENU, CONSOLE, PLUGINS, SHIPPING, BUILDING,
  TEST-LOG); the release zip carries docs/.

## 0.10.0 (2026-12-15)

- **For plugins: map markers.** `mapMarkerAdd(pos, style)` puts a marker of the plugin's own on the map and the
  minimap, `mapMarkerAddForEntity(entity, style)` one that follows an entity (ViceHook moves it every frame),
  `mapMarkerMove(id, pos)` moves one and `mapMarkerRemove(id)` takes it off; a plugin reload removes them all.
  `style` picks the look: `VH_MARKER_WAYPOINT` (a pin), `VH_MARKER_FRIENDLY` (a blue dot), `VH_MARKER_OBJECTIVE` (a
  pink dot) and `VH_MARKER_SAFEHOUSE` were seen drawn in game under VODKA (larp) on 2026-12-15. They use
  `BLIP_ADD_FOR_COORDS`, `SET_BLIP_COORDS` and `REMOVE_BLIP` (which takes a pointer to the id). What was tried is in
  [docs/research/peds-blips-mission-flag.md](docs/research/peds-blips-mission-flag.md). ViceMenu's self-test has a
  `marker` part for them. `mapMarkerName(id, label)` names one on the map with the text of one of the game's text
  labels. No colour of the plugin's own: the native for it changed nothing.
- Docs: [docs/research/peds-blips-mission-flag.md](docs/research/peds-blips-mission-flag.md), what
  `TASK_GO_TO_COORD_ANY_MEANS`, `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS`, `SET_ENTITY_COORDS` on a ped,
  `_BLIP_ADD_FOR_STYLE` and `SET_MISSION_FLAG` did in game under VODKA (larp) on 2026-12-13, from a plugin; the README
  notes `flow stop` / `flow start` tried the same day.
- **Console: `flow jump` warns** in its help and output that it triggers real autosaves of the jumped chapter state
  and that a jump from inside a mission does not end the mission's script cleanly: back up the saves and jump from
  free roam (seen under VODKA, issue #20).
- **For plugins: `getTextWidth(text, size)`**, how wide `drawText` draws a text, in the same 0..1 window units, measured
  with the text path in use (DirectWrite, or GDI where the overlay draws in software), to lay out text beside text.
- **Fix: a ped from `spawnPed` was hidden.** The game creates it with `IS_ENTITY_VISIBLE` false (seen under larp on
  2026-12-13: the console's `spawn ped`, a plugin's `spawnPed`), so `spawnPed` now calls `SET_ENTITY_VISIBLE` on it;
  that covers the console, ViceMenu's Peds and Change model, and Lua's `vh.spawn_ped`. The self-test's ped and prop
  checks only looked at whether the entity exists: they now ask `IS_ENTITY_VISIBLE` too (a vehicle reads not visible
  for its first seconds, so its check still asks only that it exists).
- **Tracer: what a pointer argument points to.** A `trace` line now ends with the 4 cells behind each `Any` argument
  after the call (`*arg1 = ...`), so a buffer a native fills (a message, a vector) shows in `ViceTrace.log`; a call
  is distinct by those cells rather than by the buffer's address.
- **For plugins: `keyToText(vk, buf, n)`**, the text a key press types with the modifiers held now, as the console
  works it out (the console now calls it), for a plugin's own text input.
- **For plugins: `unloadHandlerRegister(module, handler)`**: the handler runs on the script thread, where natives
  work, just before a reload (Insert, `reload`, `pluginsReload()`) unloads the plugin, so it can put the game back as
  it found it. It can't wait, and it is not run when the game exits.
- **For plugins: `getFlowState(&flow)`, `setFlowRunning(run)` and `getFlowActiveNodes(out, cap)`**: the story flow's
  state as values (IsRunning, whether the runner ticks, the controller's busy byte, the active nodes), and StopFlow /
  StartFlow with a start refused while a mission holds the runner (unless `setFlowRunning` itself stopped a flow
  that was ticking), so a plugin no longer searches `flowRun`'s English lines. ViceMenu's "Missions on offer" page reads the active nodes with it: it looked for `0x` before each id in
  `flow active`'s lines, which print ids without it.
- **For plugins: `nativeWatch(id, watcher)`**: the plugin's `watcher` is called after each call a game script makes to
  that native, with the arguments as passed and the result, through the tracer's hook (calls by ViceHook and plugins
  are not shown). Until now a plugin could only read that from `ViceTrace.log`. A reload forgets every watcher.
- **#18, still open after 0.9.0 and 0.9.1: "Give every weapon" gives the weapon wheel's 96 weapons**, no longer the tools
  (binoculars, camera, gas can...), sports items (balls, golf clubs, fishing rod...) and the uncategorised Other
  items. afkarxyz's 0.9.0 log shows the 117 gives ran once, so repeated presses weren't the cause; with those items
  given too, picking unarmed kept switching weapons. Each is still given alone or with "Give all of these". Run in
  game on 1.0.2.1 under VODKA: "Gave 96 of 96 weapons", and the player stayed unarmed.
- **ViceMenu: Walk on water** (Player page, on foot): nine invisible blocks follow you at the calm water level, so
  you walk on the surface; switched off, they are deleted. By M-Rocchinotti.
- **Example Lua mod: [examples/position-recorder/](examples/position-recorder/)** records your position on foot to a
  tab-separated file, with its own offline test (run in CI). By Kabosune.
- **ViceMenu: optional pictures** beside the highlighted vehicle, prop or weapon (spawn lists, Search, Favourites,
  Garage, Give weapons), from a `VicePreviews` folder beside `ViceMenu.asi`; none ship with ViceHook (the README links
  afkarxyz's pack). By afkarxyz.
- **Overlay: images** keep their id when a plugin registers the same file again (a reload), and at most 64 stay
  decoded: the one drawn longest ago is let go and decoded again when next drawn, so a menu that shows thousands no
  longer holds them all in memory.
- **For plugins: `phoneAppAdd(id, icon)` and `phoneAppRemove(id)`**: a tile of the plugin's own on the in-game phone's
  home screen, after the game's, each time the phone opens. The game gives it focus and reports its id in
  `ITEM_FOCUSED` like any other tile; it shows no name for it and opens nothing when it is selected, so the plugin (or
  a UI mod) reacts to the events itself. `icon` is the name64 of a tiled texture's name. Up to six; a reload removes
  them. Nothing is added when the game's app list is not as ViceHook expects (ViceHook.log says so once), or when a
  garbage collection ran while the tile was made; `phoneAppShown(id)` says how many times the tile was put there.
  The name and the screen behind a tile come from a UI mod. ViceMenu's self-test has a `phone` part for it, which opens the phone, moves to the tile and selects it by itself.
  With `perf_log` the cost of the tile code goes to `ViceHook.log` every 10 s.
- **Example: [examples/phone-app/](examples/phone-app/)**, an app of a plugin's own on the phone, end to end: the
  plugin adds the tile and tells the UI when it has focus, and `tools/make_mod.py` makes the UI mod (the tile's name,
  select opens a screen, Back returns to the home screen) from stock layout files converted with vicerpf.
- **Pads: no 4 ms hitch every 2 s without an Xbox pad.** Empty XInput slots are asked again half a second apart
  instead of all in one frame (Kerosene issue #119). By ACDevkit.
- **Version info on ViceHook.dll and ViceMenu.asi** (Properties > Details: product, version, publisher, licence,
  source), read from `kHookVersion` in `src/core.cpp` when CMake configures (CMake reconfigures when it changes). By ACDevkit.
- **Fix: the game greyed out as "not responding" while a menu was open.** The overlay window had the game's window
  as its owner, which tied the overlay thread's input to the game's; it now has none (found by DeVerino-DVR,
  [Kerosene issue #47](https://github.com/ACDevkit/Kerosene/issues/47)). By ACDevkit.
- **Overlay: on the game in front, or in plain view.** Which window it covers is decided on every pass; with another
  program in front (Discord on a second monitor) and nothing of it over the game, the overlay stays, toasts count as
  seen and pad buttons reach plugins (keyboard keys only with the game in front); `gameInView()` says so. Physical
  pixels (per-monitor DPI) on any monitor (an `overlay-legacy-dpi.txt` file beside `ViceHook.dll` turns that off);
  `ViceHook.log` says where it went and why a drawn menu isn't shown. By ACDevkit.
- **Overlay: not shown twice under Lossless Scaling or Magpie.** Kept out of their capture (Windows 10 2004 and
  later) and drawn over their scaled picture (Kerosene issue #61); raised to the top only when another window covers
  it. By ACDevkit.
- **Overlay: repainted only where it changed** (`src/overlay_dirty.h`, `dirtytest`), into a software Direct2D target;
  `perf_log` times the repaints. By ACDevkit.

## 0.9.1 (2026-12-13)

- **Every Xbox compatibility layer.** [docs/COMPAT.md](docs/COMPAT.md) says which layers ViceHook works with and lists
  the runs, with evidence; a **Compatibility report** issue form adds one. The new rule for a PC build (below) skips a
  layer's own exe of 64 MB or more (VODKA's is): ViceHook waits for the layer to map the title. The README's
  layer table names GIMZZY's larp and Nerr and links larp's own home; the VIctory-NVIDIA link is gone (taken down
  2026-12-01).
- **Ready for a PC build** ([docs/NEW-BUILD.md](docs/NEW-BUILD.md), the steps for any new build). The game is found by
  a `game_<platform>_master.pdb` PDB name (any platform, not only Xbox's `game_scarlett_master.pdb`), or as the
  process's own exe when it holds the game's native handlers, and the log says which rule matched. The builds ViceHook knows are one table
  in src/core.cpp; About and the log name the build ("Xbox Series 1.0.2.1"), and SDK `getGameBuildName` and
  `gameStoryKnown` give it to plugins. Loaded by an ASI loader, ViceHook does not load an `.asi` the loader already
  loaded. With BattlEye or EasyAntiCheat in the process ViceHook stays off (or stands down if one loads
  later): it is for offline story mode only. None of this has met a PC build yet.
- **Self-test: a last line to quote.** `selftest: done: N PASS, M FAIL; ViceHook x.y.z release|dev <commit>; game
  build ...; layer ...`, for docs/COMPAT.md and the new compatibility report form (GitHub issues).
- **Story: 38 more missions named** (220 of 266). Their titles come from the game's offer definitions, where the
  save editor now reads them. `menu/storylist.h` now lists all 266 missions, with each one's story `order`; a
  mission without a known title has an empty title, and ViceMenu's Story pages leave those out.
- **Lua: `vh.change_model(key)` and `vh.back_to_own()`**, ViceMenu's Change model for Lua mods (a ped model key from
  `vh.find_model`; on foot only; false when it can't, and ViceMenu says why). `fake-game.lua` has them too, so a
  mod's offline tests can use them: the stand-in player becomes a new ped and `fake.own` keeps their own.
- Self-test: the saved-position check allows 1.5 m (a car just spawned is still settling; it was 1.1 m off once).
- **Change model, tried further in game (2026-12-12, VIctory):** a mission that starts while changed runs normally and
  its lead switch takes the player out of the model. A save made as a model (the game autosaves in free roam) loaded as
  the other lead: Lucia instead of Jason. The page now says so in a second line, and Back to my own character, or a new
  change, deletes the model's ped when the game has switched the player away from it.
- **Save guard: the game's saves wait while you are a model.** A save made as a model can load as the other lead, so
  while you are one, ViceMenu holds the game's free-roam autosave and its `_QUEUE_SAVEGAME_OPERATION` saves (ops 0 and
  1). When one waits, ViceMenu takes you back to your own character ("The game is saving: you are your own character
  again") and the save goes through. Tried in game on 2026-12-13 under VIctory, on a copy of the "What's in the Bag?"
  autosave (Lucia): the autosave came 50 s after the change, waited, and was written once Lucia was back, with her as
  the lead. A first build that held only `_QUEUE_SAVEGAME_OPERATION` let it through, and that save had no lead.
  Change model says "The game is saving: try again in a moment" while the game is saving. Not held: a save from the
  pause menu (go back before you save there). In a vehicle, the save waits until you get out. A held save the game
  still refuses after 10 s is dropped, and the game asks again later; so is an autosave held when the game itself
  switches the player (a mission start, a load). `CHANGE_PLAYER_PED` called by a Lua mod or plugin itself is not
  guarded; `vh.change_model` is.
- **SDK: `holdGameSaves(ms)`, `dropHeldSaves(bits)` and `autosaveRunning()`**, the save guard's parts, for a plugin that
  changes the player itself (ViceMenu holds only while its Change model is in use). A new engine pattern,
  `autosave_job`, finds the autosave (7 patterns now).
- Self-test: `guard` in `ViceMenu.selftest` changes to a model, waits for the game's own autosave, and checks that it
  waited for Back to my own character and then went through.
- Self-test: `edge` in `ViceMenu.selftest` runs Change model, a story autosave while changed, then 20 minutes of
  logging while the story is driven from the console (a `ViceMenu.back` file asks for Back). The Change model checks
  take a seated player out of the vehicle first (moving the ped when getting out doesn't work).
- Retest: Copy for bug report passes with the screen unlocked (it failed only with the session locked).
- **ViceMenu says when its ViceHook.dll can't run it.** Under an older `ViceHook.dll`, or another project's build
  (several mods ship one, and a mod's installer may put it over ViceHook's), Windows refused ViceMenu with error 127
  and nothing showed in game. ViceMenu now loads anyway (it delay-loads `ViceHook.dll`), logs which `ViceHook.dll` it
  got and what that one lacks, and shows "ViceHook x.y.z can't run this ViceMenu: see ViceHook.log" and where to get
  ViceHook, at start and on each press of its open key (under 0.1.0, which has no toasts, it only logs). The menu stays
  off and `ViceMenu.ini` is left alone.
- **Installer: it checks the `ViceHook.dll` it replaces.** `install.bat` reads the one already in each mods folder,
  never loading it, and knows every official build by its SHA-256. An older official ViceHook is replaced as before; a
  newer one is kept, with its ViceMenu. A `ViceHook.dll` another mod put there (a build of ACDevkit's fork, as
  Kerosene, Riptide, SunBurn and others ship; VISE's shim; a rebuild) is replaced, and the installer names the mod that
  probably put it there: that mod's installer or updater may put its copy back, and ViceMenu then says so in game. A
  folder is left as it is when its `ViceHook.dll` isn't ViceHook at all (mimilopa's VIceHook has the same file name),
  or when Leonida Undead's `ZombieMode.asi` needs the build beside it. `install.bat -Replace` installs there anyway,
  and over a newer ViceHook.
- **Installer: backups.** Every replaced file that isn't an official build, `ViceMenu.asi` included, is first copied
  to `ViceHook-backup` beside the mods folder, never over an earlier backup (a name already taken gets the time, then
  -2, -3). A file that can't be backed up is not replaced. When `ViceHook.dll` can't be replaced (the game is running
  it, it can't be backed up, or it is turned off in VODKA's launcher), the new `ViceMenu.asi` isn't copied there
  either: it can't run on the old one.
- **Installer: a dry run gives the same answer.** A file the game holds is found before anything is copied, in
  `-DryRun` too, so a dry run prints the same lines and exit code as a real run, unless a write then fails for a
  reason it can't see without writing (no write access, a full disk, a read-only file the game holds); the last line
  counts the files not installed. A second ViceHook in a folder (a renamed copy) is named, and a file turned off in
  VODKA's launcher (`.disabled`, `.off`) stays off. Started from a PowerShell 7 prompt, the installer no longer stops
  at the first folder that already has ViceHook (`Get-FileHash` is missing there).
- **Installer: larp's and VODKA's other mods folders.** larp and VODKA run the first `ViceHook.dll` in their mods
  folders, so of one larp's or VODKA's folders the installer updates only those that already hold ViceHook or a
  `ViceMenu.ini`: a new copy in a folder loaded earlier would run instead, without the settings and mods beside yours.
  With none, a new install goes to the first folder larp loads (beside `bin` for a `larp.exe` in `bin`), or beside
  `vodka.exe`. The installer says when the `xinput1_4.dll` loader that Kerosene and others ship sits beside `larp.exe`
  or `vodka.exe` (it starts this ViceHook too). It warns about a `ViceHook.dll` beside `larp.exe`
  (Riptide's layout), about a folder larp loads first that holds another one, and, when that folder is kept as it is,
  that the `ViceMenu.asi` after it can't run on its `ViceHook.dll`. When it finds no `larp.exe`, it says where else to
  look. VODKA: `%LOCALAPPDATA%\VODKA\mods` (where its setup installs) and the extra mods folder set in its launcher.
- **ViceHook names its build.** SDK `getHookBuild` gives the build as text: `0.9.1 release 1a2b3c4` when
  `tools/release.ps1` built it, `0.9.1 dev 1a2b3c4` for any other build (`-dirty` with uncommitted changes; `unknown`
  for the commit outside ViceHook's own git checkout, such as a copy vendored into another project). `ViceHook.log`'s
  first line reads `ViceHook 0.9.1 (release 1a2b3c4) in <folder>`, and ViceMenu's About page, Copy for bug report and
  the self-test's last line show the build. "release" only says how a file was built: the SHA-256 on the release page
  proves it official. The bug report form asks where `ViceHook.dll` came from.
- **One ViceHook per process.** Plugins use the first module loaded as `ViceHook.dll`, so a renamed copy of 0.9.1 or
  newer, or a second such `ViceHook.dll` from another folder, now stays off: it hooks nothing, loads no plugins and says
  why in a log of its own beside it (`ViceHook.dll.log`, or `<name>.log` for a renamed copy; never `ViceHook.log`), and
  in the running copy's log. The plugins beside a copy in another folder don't load (before 0.9.1 that copy loaded
  them): both logs name them and the folder to move them to. An older build or another project's build still runs in
  full. When one of those loaded first, the 0.9.1 copy is the one that stays off, and both logs say to remove or move
  the first (and to rename the 0.9.1 copy `ViceHook.dll` if it has another name, or, with Leonida Undead's
  `ZombieMode.asi` beside the first, that it needs that one); the plugins beside the 0.9.1 copy load once it runs. A
  running 0.9.1 reports any other ViceHook in the process, under any name and of any build (a module exporting
  `scriptRegister` and `getHookVersion`), once: "A second ViceHook (<path>) is loaded: remove it" in the log (about a
  newer copy, which stays off, it says to put that one in its place), and "A second ViceHook is loaded: see
  ViceHook.log" on screen.
- **A plugin that needs a function this ViceHook lacks says which.** When an `.asi` fails to load with Windows error
  127, ViceHook reads its imports (nothing in it runs) and names the ViceHook functions it needs that this build
  doesn't have in `ViceHook.log`, and says on screen that it didn't load. Before, the log gave only the error number,
  read after another call that could change it. `getPluginInfo` gives the same errors as before.
- **Toasts wait until they can be seen.** A toast's few seconds now start when it can first be seen, not when it is
  sent. Plugins load about 45 s before the game draws, so a toast from a plugin's `DllMain` at the first load, or from
  ViceHook at that point, used to run out unseen; so did one sent while the player was in another window, where
  ViceHook's overlay hides. Five show at a time. A toast sent while others still wait queues behind them, up to 16;
  before, a sixth pushed out the oldest even if it had not been shown.
- **Five functions Kerosene looks up.** `getHookKey`, `setHookKey`, `requestPluginReload` and
  `setPerfLog` are ported from ACDevkit's `larp-support` branch, with ACDevkit as author. `getHookKey` and `setHookKey`
  read and move ViceHook's own two keys, the console's `` ` `` and the plugin reload's Insert, which stay the defaults
  (`VH_KEY_CONSOLE`, `VH_KEY_RELOAD`; 0 is no key); `requestPluginReload` is `pluginsReload` under Kerosene's name;
  `setPerfLog` logs the game thread's timings every 10 s (keys and pads, plugins, the end of the frame). `gameInView`,
  written here, is TRUE while the game is in front; Kerosene's build also counts the game in plain view behind another
  program, which comes with its overlay changes, not in 0.9.1. Kerosene looks all five up by name at run time.
- **`ViceHook.ini`** beside `ViceHook.dll` (optional): `[keys] console_key` and `reload_key` take a key name such as
  `F12` or `Page Up`, `0x2D`, or `none` (`off` and `0` also mean no key), and
  `[debug] perf_log=1` turns the timings on. Kerosene reads and writes this file too, so keys set there
  carry over, and a key a plugin moves is written into it (the 0 key as `0x30`). Pick keys you never type: neither of ViceHook's keys can be typed in the console or reaches any plugin,
  and each press of the reload key reloads every plugin. The log's ready line and the console's help and title name the
  keys as they are set. Windows reads a UTF-8 BOM (Windows PowerShell's `-Encoding UTF8` writes one) as part of the
  file's first line, which hides the section there: `ViceHook.log` warns about one, and a comment line first avoids it.
- **ViceMenu follows ViceHook's keys.** A key ViceHook no longer uses can be a menu key or a hotkey; the Keys page
  refuses the ones it uses now, wherever they are (they never reach the menu). ViceMenu reads them every frame, because
  a plugin can move them at any time. A `ViceMenu.ini` hotkey or menu key that one of them moves onto is kept and does
  nothing until that key moves away, and if the open key has become one of them ViceMenu says so once (RB + d-pad
  right still opens it).
- **For plugins: `ViceHookOnLoad`.** A plugin that exports `void ViceHookOnLoad()` (`extern "C"`) has it called right
  after it loads, outside the loader lock, for work `DllMain` must not do, such as starting a process. On the first
  load it runs on ViceHook's start thread; on a reload it runs on the script thread at the end of a frame. No natives
  in it. A fault in it is caught and logged, and the plugin stays loaded. It isn't called for an `.asi` that the layer
  or an ASI loader loaded. Thanks to Cosatal for the idea (ssyst3mfr/leonida-undead#4).
- **`ViceHook.log`: paths in UTF-8.** A path with a character outside ASCII (a Chinese user name in `%LOCALAPPDATA%`,
  say) cut its log line short there, the first line's folder included. Such paths are now written whole.
- **Release pages give the files' own SHA-256.** Before the shared footer, each release page lists the SHA-256 of
  `bin/ViceHook.dll` and `bin/ViceMenu.asi`, so a mod that ships `ViceHook.dll` can check its copy against the release,
  not only the zip.
- **`tools/release.ps1`** builds with `-DVICEHOOK_RELEASE=ON`, then configures `build/` again with it off, even when a
  step fails, so a later dev build doesn't call itself a release. Before it builds, it stops if a `ViceHook-*.zip` in
  the repository root (other than this version's) has a `bin` file whose SHA-256 isn't in `installer/install.ps1`'s
  table, or if `template/NOTICE.md` doesn't name this release. Every run, a dry run too, prints the build's two
  release-page hash lines; after `-Publish` it prints the two lines that add the new release to the table. It also
  runs `oldhost.exe` and `tests/installtest.ps1`, as CI does, and its printed site steps deploy only the ViceHook
  folder and the root pages.
- **Licence files and a guide for mod authors.** `NOTICE.md` opens with what the binaries contain and now reproduces
  MinHook's licence in full (MinHook and the Hacker Disassembler Engine, BSD 2-Clause), as binary releases must: ship
  it with `LICENSE`. `LICENSE` is the plain MIT text in ViceHook and both templates, and the Lua template gets a
  `NOTICE.md` for its NativeDB names. The README's new "Shipping ViceHook with your mod" says how a mod should ship
  ViceHook, if at all, and its mods link points to the GitHub `vicehook` topic (gta6mods.sh is closed).
- Tests: `oldhost.exe` runs ViceMenu against a stand-in for ViceHook 0.2.0 and a DLL that isn't ViceHook, then loads
  the `ViceHook.dll` built with it after that stand-in;
  `tests/installtest.ps1` runs the installer as `install.bat` does (Windows PowerShell 5.1), on made-up mods folders
  with stand-ins for other projects' `ViceHook.dll` (`tests/fakehook.c`); `selftest.exe` loads copies of `ViceHook.dll`
  side by side, reads a `ViceHook.ini` as Kerosene's build writes it, and walks a plugin's imports. CI runs them all.

## 0.9.0 (2026-12-12)

The first release since 0.6.1: it ships 0.7.0 and 0.8.0 as well. Lua mods, Change model, template repos, a natives
page, and Garage, the first mod made from the template.

- **Change model.** Player > Change model lists the Peds shelf groups (the same as Spawn > Peds). Pick a model and
  you play as it. **Back to my own character** (it can take a hotkey) goes back. On foot only ("Get out of the
  vehicle first"). Your own character is parked where you changed (hidden, not solid, frozen, unhurt); changing again
  deletes the previous model's ped. The page's first line warns: "Save first: missions expect your own character".
  - `SET_PLAYER_MODEL` does nothing in build 1.0.2.1: it only queues a request in a ring no code reads, and no game
    script calls it (its one script call is in a library wrapper nothing calls). So ViceMenu does what the game's own
    lead switch does: it spawns a ped of the model and switches the player into it with `CHANGE_PLAYER_PED`
    (`_0x0AB768C90340657C`, called by the game as `(GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE)`).
  - Run in game 2026-12-12 under VIctory and larp, with either lead. Dying as the model shows "Wasted" and respawns
    the player as the same model; Back to my own character still works after.
- **Fixed: #18, unarmed kept switching weapons** after "Give every weapon" (reported against 0.6.1 under VODKA by
  afkarxyz). Actions run on the script fiber, so a long one (117 gives) hides the menu and frees the pad, yet presses
  made meanwhile were still counted and ran the action again. Presses made while an action runs no longer count. The
  self-test covers it.
- **ViceMenu.ini read live** (#17, acuteflower). Changed by something else while the game runs (a mod manager, or by
  hand), it is read again within a second and what changed acts as if set in the menu; ViceMenu's own writes are
  skipped. The file is read once its write time has held for half a second, so a file still being written is left
  alone, and a file that can't be read, or reads empty, is tried again rather than applied.
- **For plugins** (#16, acuteflower): `pluginsReload()` reloads every plugin as Insert does, from any thread;
  `getPluginCount()` and `getPluginInfo()` list the `.asi` files of the last load, each with 0 or the Windows error that
  kept it from loading. Each reload now also clears the old plugin copies in `%TEMP%\ViceHook`.
- **Natives page:** https://projects.ethanaldrich.net/vicehook/natives.html lists all 6,829 GTA VI natives, with search
  by name or hash. `tools/nativedb_page.py` builds it from `data/natives-1794606036.json` (the ScriptHook VI NativeDB,
  CC BY 4.0). The CMake target `nativedb_page` (built by default) writes `build/natives.html` and runs again when the
  data or the script changes. **Python 3 is now needed to build ViceHook** (`find_package(Python3 REQUIRED)`).
- **Template repos.** Both templates are published as GitHub template repos:
  - `template/` (C++): https://github.com/0x000NULL/vicehook-plugin-template. A minimal .asi that builds as it is
    (CMake, `/W4 /WX`, its own copy of the SDK in `template/SDK`: the `sdk/inc` headers and `ViceHook.lib`). It draws a
    one-item menu on F12 ("Heal me"), because ViceMenu has no menu API for C++ plugins. It has its own CI build
    workflow.
  - `template-lua/` (Lua): https://github.com/0x000NULL/vicehook-lua-template, with an offline test workflow on Linux
    (`lua5.4 tools/test.lua`).
  - The originals live in ViceHook: change them here, never in their repos.
- **`tools/release.ps1 -Publish`** makes both template repos: created on first use (public, marked as templates), then
  one commit per release ("From ViceHook X.Y.Z"). Every `release.ps1` run (with or without `-Publish`) checks that
  `sdk/inc/*.h` equal `template/SDK/inc/*.h`; that `tools/natives.lua` is the same in `template-lua/tools` and
  `examples/garage/tools`; that `template-lua/tools/fake-game.lua` equals Garage's; and that every `VH_API` export in
  `sdk/inc/main.h` is in `template/SDK/lib/ViceHook.lib`; and that `template/SDK/LICENSE-nativedb` equals
  `data/LICENSE-nativedb`. It then builds `template/` and runs the template-lua and
  `examples/garage` Lua tests with `build\Release\lua.exe`. CI (`.github/workflows/build.yml`) also builds
  `template/`.
- **Lua mods.** ViceMenu runs Lua 5.4 mods: each `scripts\<mod>\main.lua` beside ViceMenu.asi, loaded at start.
  - **Menu:** ViceMenu > Lua mods lists them and opens their pages. **Reload Lua mods** (an item, and so a hotkey)
    loads them all again without a restart.
  - **What a mod can do:** call natives by their natives.h name (only those), add pages and items, bind hotkeys, run
    code each frame, read and write files in its own folder, spawn vehicles, peds and objects, look up models, and
    read, put on and take off vehicle parts.
  - **The full API** is in `docs/lua-api.md` (`lua-api.md` at the root of the release zip).
- **Sandbox.**
  - A mod has no `io`, no `os.execute`, `package`, `require` or `debug`, and no bytecode `load`.
  - Its files must be plain names in its own folder.
  - A mod that errors, loops endlessly (50 million instructions per call) or passes 64 MB is turned off alone. The
    log gets the file, the line and a traceback.
  - A manifest's `min_vicehook` keeps a mod from an older ViceHook.
- **Lua 5.4.7 rather than LuaJIT:** model keys are 64-bit, and LuaJIT's numbers can't hold them.
  - It is built from source into ViceMenu.asi, and there is nothing to install.
  - The build also makes a stock `lua.exe`, for testing mods offline.
- **`template-lua/`:** a mod to start from, ready to be its own repo. It has:
  - a manifest;
  - one page, one hotkey and one saved value;
  - `tools/fake-game.lua`, the whole API without the game, for tests with stock Lua;
  - a test runner;
  - `tools/package.ps1`, which makes a zip the installer takes.
- **Vehicle parts, read back.** Every look in this game is a part: paint and tint, rims, neon, body parts and trim,
  stripes, performance parts. ViceHook now reads the whole list a vehicle has, factory and shop parts included, and
  can put any part on or take it off (docs/research/vehicle-parts.md).
  - SDK: `getVehicleParts`, `addVehiclePart`, `removeVehiclePart` (sdk/inc/main.h). They are found through the
    add/remove-a-part natives' own code, so no address of this build is written in; the self-test checks that
    against the exe.
  - The parts a preset stands for (a paint's layers, a neon kit's lights, a trim's panels), which the game's add and
    remove natives refuse, are taken too.
  - Lua: `vh.vehicle_parts` returns the whole list (and whether it is), `vh.remove_part`, and `vh.session()`, a number
    for this run of the game.
- **`examples/garage/`: Garage 1.1.0**, made from the template with only the public API.
  - Save the vehicle you are in by name: the whole car, every part it has. No limit.
  - The Garage page spawns (the copy is exactly the saved car), renames, deletes and marks a favourite. F11 spawns
    the favourite (F1-F3 and F5-F10 are the layers' keys).
  - **Keep my last car:** the vehicle you last got out of comes back where you left it after a restart, once you are
    near it and the world around you has loaded; if it falls through a floor that hadn't loaded, it is put back.
    Once per game run: "Reload Lua mods" doesn't bring a second copy.
  - A missing model is skipped with a message and kept.
  - The save file has a version (3), and older formats load.
- **Installer:** `install.bat -Mod <zip>` installs a Lua mod zip into every mods folder. Files the mod saved are kept.
- **ViceMenu:** parts put on through the Performance page are now remembered for the vehicle, as Looks are. This is
  what `vh.vehicle_parts` returns.
- **ViceMenu.ini:** unchanged. 0.6 to 0.8 files work as they are.
- **Templates:** both have their hotkey on F12. Keys already taken: VIctory F1-F3 and F7-F9; larp and VODKA F5-F10
  (larp's F10 is its Controls menu); ViceMenu F4 to open, and Num keys, arrows, Enter, Backspace, Home and End while
  it is open; Garage F11; Insert reloads plugins. Free: Page Up, Page Down,
  or F13-F24 (on keyboards that have them).
- **Tests:**
  - The in-game self-test's hotkey check uses F13 instead of F5 (F5 is a layer key).
  - `luatest` covers the plugin without the game: load, reload, a failing mod turned off alone, the sandbox and the
    limits.
  - The template's and Garage's own tests run in CI with the built `lua.exe`.
  - `selftest <exe>` checks the vehicle-part code is found in the 1.0.2.1 exe.
  - In game (2026-12-11, VIctory and larp): ViceMenu's self-test has a Garage section that drives Garage's own menu
    items. Part read-back, every look, a trim changed by remove + add, Garage's exact copy, F11, keep my last car
    across a real game restart and from far away, and the reload case: all PASS on both layers.
  - In game (2026-12-12, VIctory and larp, screen locked): the full self-test again, with Change model there and back,
    #18 and the live ViceMenu.ini read, all PASS; a "model" run (in `ViceMenu.selftest`) under VIctory: change, die as
    the model, go back, PASS. Known non-passes: the cash cheat at the $20,000 cap, Copy for bug report (an empty
    clipboard, likely the locked session), and under VIctory the saved position 1.1 m off in a just-spawned car.

## 0.8.0 (released in 0.9.0, 2026-12-12)

Teleport lists, a prop editor, performance parts.

- **Saved positions.** Teleport → Saved positions: as many as you like, each with a name you type (or saved at once as
  "Position N"); go to one or forget it. They are kept in `ViceMenu.ini` under `[teleports]` (`N=x y z heading name`)
  and read at start. A 0.7 ini's three `[positions]` slots become "Position 1".."Position 3", and hotkeys on the old
  slot items follow them.
- **Landmarks.** Teleport → Landmarks: 149 places by name, the start points of the story's missions, read from the
  game's script data (build 1.0.2.1; `tools/landmarks.py` writes `menu/landmarks.h`). They are reached the way the
  waypoint is: held above, then lowered onto the ground once it loads.
- **Prop editor.** Spawn → Prop editor lists the props spawned through ViceMenu. Pick one and move it along the map's
  axes or turn, tilt and roll it in steps you choose; it is frozen where you put it. Level it, delete it, or delete
  them all. Save every prop as a named set (`ViceMenu props\<name>.txt`, `0xMODEL x y z pitch roll yaw` per line) and
  load a set back; only props in the spawn list are loaded.
- **Performance parts.** Vehicle → Performance parts: engine, transmission, brakes and suspension, the slots of the
  game's part catalogue that hold them (`tools/perflist.py` writes `menu/perflist.h`), numbered. What each part does
  has not been tried in game yet: `docs/research/performance-parts.md`.
- **Player model: research only.** `SET_PLAYER_MODEL` is the native for it, and its handler takes a full 64-bit
  model key, but it has not been called in game, so there is no Change model page yet (0.9.0 adds it):
  `docs/research/player-model.md` lists what is still unknown and how to confirm it.
- Menu steppers: an item that Left / Right acts on (shown `< >`).
- **Fixed: the story flow, Story page and cash were off under VIctory** with 0.7.0's byte patterns: VIctory rewrites
  the `mov rcx, gs:[0x58]` in `script_call`'s first bytes, so that pattern found nothing. Those 9 bytes are wildcards
  now; all 6 patterns resolve under VIctory and larp (seen in game 2026-12-11).
- The rotation natives take radians: the prop editor turns in degrees on screen and in set files, and converts.
- Run in game 2026-12-11 under VIctory and larp: the self-test's 0.8 steps all pass.
- Tests: `settingstest` checks the `[teleports]` and prop set formats (written and read back, damaged lines, a 0.7
  ini's positions, 500 positions, names). The in-game self-test saves and goes to a position, teleports to a landmark,
  and moves, saves, deletes and reloads a prop.
- `settingstest` reports its clipboard check as skipped, not failed, when Windows refuses the clipboard (a locked
  desktop does this); it still runs everywhere else.

## 0.7.0 (released in 0.9.0, 2026-12-12)

Easier to use: no numpad needed, an installer, hotkeys, and a page for bug reports.

- **No numpad needed.** Every menu key now has a second key: the arrows move and change values, Enter selects,
  Backspace goes back, End adds a favourite, Home sets a hotkey. The numpad keys work as before. While the menu is
  open its keys are kept from the game (the numpad keys, the arrows, Enter, Backspace, End, Home: through
  ViceHook's new `blockGameKey`); every other key still reaches the game, and once the menu is closed the game gets
  them all again.
- **Keys page.** Change any menu key in game: select it, press the new key. Keys already in use are refused with the
  reason. The change is written to `ViceMenu.ini`.
- **NumLock reminder.** While NumLock is off and a numpad key is a menu key, the menu says so (with NumLock off the
  numpad sends the arrows, and Num 0 sends Insert, ViceHook's plugin reload).
- **Hotkeys.** Give any toggle or action a key that works while the menu is closed (Num / or Home on the item, then
  the key): god mode on Page Up, Repair and clean on Page Down, a spawn on F13. Kept in `ViceMenu.ini` under
  `[hotkeys]`; a key that is a menu key or another hotkey is refused. Keys → Hotkeys lists and removes them.
- **install.bat** in the release zip. It finds the mods folder of each installed layer (VIctory, darner, larp,
  VODKA), copies `ViceHook.dll` and `ViceMenu.asi` there over an older ViceHook, keeps `ViceMenu.ini` and other mods,
  skips layers that aren't installed, and lists the folders it changed. `-DryRun` only says what it would do.
- **Update check asked once.** With no `checkUpdates` line in `ViceMenu.ini`, opening the menu asks "Check for new
  versions at start?" (Yes / No) once; the answer is kept. Checks stay off until you say yes. A 0.6 ini's
  `checkUpdates=0` counts as an answer, so it isn't asked.
- **About page.** The ViceHook version, game build, the layer found, natives bound and the log's path, and **Copy for
  bug report**, which puts them on the clipboard as plain text.
- For plugins: `blockGameKey(vk)`, `getNativeCount()`, `getLayerName()`, `getLogPath()`.
- Old `ViceMenu.ini` files work unchanged: the 0.6 keys stay as they were and the new second keys take their defaults.
- About's long lines (the layer, the log's path) wrap to the menu's panel.
- **No fixed addresses.** The engine functions and globals that aren't natives (pin, unpin, script_call, newobj and
  the GC heap pointers, used by spawning, console pin, the flow commands and story cash) are found by byte pattern
  when the game is found, instead of at addresses of build 1.0.2.1. A pattern that doesn't match exactly once turns
  its features off with the reason in `ViceHook.log`; About shows how many resolved. Each was checked against the
  1.0.2.1 exe: one match, at the old address. The flow commands still need build 1.0.2.1 for the script programs'
  layout. For plugins: `getPatterns()`.

Tested: run in game on 2026-12-11 under VIctory and larp dd35cab, installed by `install.ps1`; ViceMenu's self-test
passed in full under both (Keys page to the ini, F5 hotkey with the menu closed, update question once, About, Copy
for bug report to the clipboard, the keys kept from the game). Not run with real key presses: a key held while the
menu is open, and a real NumLock change.

## Earlier versions

- 0.6.1 (2026-12-11): 475 named rims; give a whole weapon category or every weapon. [Notes](docs/release-notes/0.6.1.md)
- 0.6.0 (2026-12-10): saved settings, spawn search, favourites, garage, Story page, single weapons, zh-CN, the
  update check, SDL pads under larp, and the waypoint crash under larp (#9) fixed. [Notes](docs/release-notes/0.6.0.md)
- Before 0.6.0: [GitHub releases](https://github.com/0x000NULL/vicehook/releases) and the
  [project page's changelog](https://projects.ethanaldrich.net/vicehook/).
