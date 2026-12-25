- **1,717 more natives have names.** They cover peds, players, vehicles, tasks, the camera, weapons, sound, video and more. The
  names come from the game's code and scripts, and none of them was run in the game yet. 109 have the name GTA V gave the
  same native. The other 1,608 are new names that start with `VI_`, because the real name isn't known, and they are marked
  `inferred-descriptive`. The natives page has a line on what each one does. The old `_0x` names still work.
  `docs/NATIVE-NAMES.md` says how a name is checked.
- **Sixteen natives had a name for the wrong thing, so they have a new one.** The old names still work in C++, Lua, Rust,
  JavaScript, C# and the console. What they do comes from the game's code, not from a test.
  - `SET_WIND_DIRECTION` is now `VI_SET_WETNESS_OVERRIDE`. It fixes how wet the ground is.
  - `GET_TV_VOLUME` is now `VI_GET_SUNSET_TIME`. It gives the hour of sunset.
  - `SET_SPECIAL_FLIGHT_MODE_RATIO` is now `VI_SET_VEHICLE_DRIVING_SPEED_LIMIT`. It limits how fast the driver of one
    vehicle may go.
  - `IS_CINEMATIC_IDLE_CAM_RENDERING` is now `VI_IS_CLOCK_PAUSED`. It tells if the game clock is paused, not if the idle
    camera is on.
  - `SET_VEHICLE_ALLOW_HOMING_MISSLE_LOCKON_SYNCED` is now `VI_SET_VEHICLE_ALL_INDICATOR_LIGHTS`. It switches both
    indicator lights of a vehicle.
  - `GET_CITY_DENSITY` is now `VI_GET_CAMERA_ZOOM_AMOUNT`. It gives how far the player's view is zoomed in, from 0.0 to 1.0.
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
- **12 more names are probably wrong, and the natives page says so.** There is no better name for them yet. The page says what
  the game's code does for each one, for example `TASK_POLICE` takes a piece of clothing off a ped.
- **Five natives give a vector.** The headers said they give an entity. They are `VI_GET_WORLD_BLIP_COORDS`,
  `GET_COLLISION_NORMAL_OF_LAST_HIT_FOR_ENTITY`, `VI_GET_LOCAL_ROTATION_OF_ENTITY_BONE`,
  `VI_GET_ENTRY_POINT_POSITION_FOR_SEAT` and `VI_GET_VEHICLE_FRONT_OR_REAR_POSITION`. The second value
  `VI_INVERSE_TRANSFORM` takes is a vector too.
- **Four natives take one more argument than the headers said.** Two pointers were down as one entity. They are
  `GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL` and three `VI_` natives that take a stored game time apart. Code that calls
  them by the old `_0x` name has to pass the two pointers now.
- **Two natives take a scenario point as one value.** `VI_SET_SCENARIO_POINT_USE_DURATION` and
  `VI_GET_SCENARIO_POINT_USE_DURATION` had it as two numbers. Code that calls them by the old `_0x` name has to pass the
  scenario point now.
- **Three natives give a number, not true or false.** They are `VI_GET_PHOTO_MODE_LIGHT_PRESET`,
  `VI_GET_COMPOUND_USED_ELEMENTS` and `VI_GET_FACTION_HOSTILE_CHARACTERS`.
