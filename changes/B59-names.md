- **755 more natives have names.** They cover peds, players, vehicles, tasks, the camera, weapons, sound, video and more. The
  names come from the game's code and scripts. We tried 65 of them in the game, and those did what the name says. 23 have the
  name GTA V gave the same native. The other 732 are new names that start with `VI_`, because the real name isn't known, and they are marked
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
