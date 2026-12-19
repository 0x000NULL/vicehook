# Textures changed at runtime (W27 research notes)

How a plugin could replace a texture of a dictionary the game has loaded, with no archive rebuilt. Offline reading so
far (2026-12-19); nothing is tried in game yet.

## A loaded dictionary in memory

A texture dictionary (`.ztd`) is a pgDictionary of grcTexture headers. In the file its pointers are block offsets
(0x50000000 + offset in the virtual block, 0x60000000 + offset in the physical block); loaded, they are addresses. From
vicerpf's reader (`src/texture.rs`, which reads Xbox Series dictionaries to PNG and writes PNGs back):

```
dictionary +0x20  hashes: u32 joaat of each texture's name, sorted
           +0x28  u16 hash count
           +0x30  textures: pointer to an array of grcTexture pointers
           +0x38  u16 texture count (the same as the hash count)
texture    +0x0C  u16 depth or array size in its low 12 bits (with the element count, the stored size)
           +0x18  the pixels: an address in GPU memory (the physical block in the file)
           +0x30  the name
           +0x38  u16 width, +0x3A u16 height, +0x3C u16 depth
           +0x3F  u8 format code (the platform's table: BC1..BC7, R8G8B8A8, R16, ...)
           +0x40  u8 tile mode (5 on every Xbox texture seen: Gfx10 4 KiB tiles)
```

ViceHook already finds dictionaries in the game's dictionary store by name64: P_TXD_IMAGE (src/picture.cpp, the UI
pictures) looks one up in the store's buckets. Cars keep theirs elsewhere (below).

### Finding a dictionary by name

P_TXD_IMAGE (build 1.0.2.1 game+0x1A2FED0) shows the dictionary store's lookup, all from rip-relative globals in its
first instructions:

```
game+0xAB42F20  u32 bucket count
game+0xAB42F18  u32 *buckets           bucket = name64 % count; -1 for none
game+0xAB42F08  entries, 16 bytes each { u64 name64, u32 slot (low 22 bits), u32 next (-1 ends the chain) }
game+0xAB42E94  u32 generation         handle = ((generation & 0x3F) << 22) | slot
game+0xAB42E88  the pool               call game+0x3B530(pool, handle) -> pointer to the dictionary pointer
```

then a binary search of the dictionary's sorted joaat array (+0x20, count u16 +0x28) and the texture pointer from
+0x30. The same offsets in the pattern ViceHook matches give all of these on any build the pattern fits.

### Which dictionaries a model uses

`vicerpf refs` on a model lists the textures its shaders name and where each is held. The banshee's
(`vehicles_cars_sport.rpf/banshee.zft`): of its 25 textures, 17 are in the texture stores
(`data/ttdb/vehicles/ttdb_vehicles.ttpf` and a loose part of it) and 8 in no store or dictionary (in the model
itself). So vehicles don't use pgDictionaries of the store above: a car texture would be a texture-store (ttpf)
entry, the kind P_UI_STORE_IMAGE and `src/ttpf.h` deal with for the UI. Standalone dictionaries are the textures.rpf
ones (vehicle_common, global_defaults, graphics, the UI's) and the world's.

## Replacing a texture

The cheapest change that needs no new memory: the same texture object, the same size, format and tile mode, with new
pixels written over its stored bytes. vicerpf already makes those bytes from a PNG (`texture::replace`: detiles,
encodes level 0 and every mip level, BC blocks included, retiles). So the plugin gives a PNG of the texture's own size,
the bytes are made as vicerpf makes them, and ViceHook writes them at +0x18.

Read live under larp on 2026-12-19 (a banshee spawned, then the slot table walked): this doesn't work under larp.
A loaded texture's +0x18 holds no address. It holds a handle like `0x4000000001002437`, and every loaded texture has
one. That is larp's mip handle (larp-gpu `mips.rs`): bit 62, a 16-bit generation in bits 24 to 39 and a 24-bit index
below. larp replaces the game's mip streaming functions whole. The levels' bytes land in a buffer of larp's, are
detiled on the CPU and are copied into a host texture. No copy stays in title memory, so there's nothing to write over.
The object's +0x68 points at larp's view record for it (tag `vVIE`, kind MIP, in larp-gpu `descriptor.rs`).

What the live read also settled:

- The format byte at +0x3F is a DXGI format: 71 and 72 are BC1, 83 is BC5, 98 and 99 are BC7. Tile mode is 5 or 9.
- A texture object is 0x70 bytes, and objects sit side by side. The slot table had 17,213 loaded objects out of
  44,096 slots, most of them 128 to 2048 pixels square.

So under larp a texture changes only where its bytes come in: the game's storage reads.

### The storage route

The game reads its texture pools through the console's DirectStorage (XCRDAPI): `DStorageGetFactory`, a factory that
opens files, and queues whose EnqueueRequest the game calls through the queue's table. Each runner supplies these, so a
hook on the queue's EnqueueRequest is the same on every runner. A request carries:

| offset | what |
|---|---|
| +0x00 | options: bit 0 zlib, bits 1 to 4 BCPack, bit 21 a page destination, bit 22 a memory source |
| +0x08 | destination address |
| +0x18 | destination size (u32) |
| +0x20 | the source: the runner's file object, or an address with bit 22 |
| +0x28 | offset in the file |
| +0x30 | source size (u32) |
| +0x40 | a name |

(larp's `Request` in larp-hle `modules/dstorage.rs`, read from the game's call sites.)

Checked live under larp on 2026-12-19 with a probe that hooks both, 300 requests after a car was spawned:

- larp empties the game's import table once it has filled it, so the factory is found through the import's slot
  (1.0.2.1: RVA 0x6793FB8), not by walking the imports.
- The layout above holds. Options are 1 (zlib) or 2 (BCPack), and a few are 0. The bytes at the file offset inflate to
  exactly the destination size (three requests from `ttdb_vehicles_loose_1_1.ttpf` checked: 8192, 131072 and 32768).
- Texture reads come from the split pools (`data\ttdb\vehicles\ttdb_vehicles_loose_1_1.ttpf`,
  `ttdb_maps_1_7.ttpf`, `ttdb_terrain_0_7.ttpf` and so on). The rest come from the RPFs (`levels.rpf`, `anim.rpf`,
  `packs.rpf`, `navmeshes.rpf`, `pack\core_bvh4\core_bvh4.rpf`).
- Texture reads land in larp's own buffers (host addresses), and world data in title memory. A swapped source leaves
  the destination alone, so both work the same.
- Every file was opened before the probe was on. So the swap's OpenFile hook has to go in at ViceHook's start.

The plan:

1. Hook the factory's OpenFile to learn which file object is which pool (`ttdb_vehicles.ttpf` and the others).
2. Hook EnqueueRequest. When a request reads the chunk of a pool texture a plugin replaced (src/ttpf.cpp maps chunks
   to textures), make it a memory request: options with only bit 22, source our bytes, source size the destination's.
   The destination stays, so the runner lands, detiles and uploads our bytes as it would the file's.
3. Our bytes are the level bytes as the game stores them, tiled and not compressed: `vicerpf texture encode`.

That works for a texture as it streams in. One that's already loaded needs the game to stream it again. So the first
test is a car whose model isn't loaded yet: register the texture, spawn the car, and it should show ours. Going back on
reload: drop the swap, let the model leave memory, and the next load reads the file again. Making a loaded texture
stream again is still open (the slot's two level bytes, +0x0C and +0x0E, are the likeliest way in).

## Adding a texture

A texture the dictionary doesn't have needs a header and GPU memory of the game's kind, and a sorted insert into both
arrays. A model only uses textures its own shaders name, so for "a runtime texture shows on a model" replacing one of
the model's textures does the job; adding comes later, if at all.

## Still to find, in game

- A dictionary of a model to try (the banshee's), found through the store, and its texture list read live.
- One live storage request for a vehicle pool texture, to check the request layout above.
- That a swapped request shows on the model under larp, then under VIctory-NVIDIA.
- Where to make the bytes: vicerpf.exe called by ViceHook with the texture's header and the PNG (a small command to
  agree with rpf-improve), or the encoder in ViceHook itself.
