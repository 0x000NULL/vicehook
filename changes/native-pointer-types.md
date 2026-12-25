- **43 natives had a wrong argument type.** The game reads all 64 bits of these arguments, but the headers and Lua cut
  them to 32 bits, or took two of them as one entity. Where the argument is an address, the game would read from a
  wrong place and could crash. They are plain values (`Any`) now, so a Lua mod can pass a buffer. This comes from the
  game's code, and the new types were not tried in a game yet.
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
