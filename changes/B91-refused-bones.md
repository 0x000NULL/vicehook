- **Bones in every part of a ped's skeleton are looked up.** ViceHook looked at the first 8 parts only, the game has up to 48. This is
  for `pedBonesSet`, `pedBoneRotationSet`, `pedBoneTransformSet` and the Lua calls. When a bone `pedBonesSet` was given is still
  refused, `ViceHook.log` names it, once for each reason, for the first 16 until the plugins reload. Checked in the game: a call that did 18 of 20 bones
  before now does all 20.
