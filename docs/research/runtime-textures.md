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
pictures) looks one up in the store's buckets. A vehicle's or a ped's textures are in such dictionaries too.

## Replacing a texture

The cheapest change that needs no new memory: the same texture object, the same size, format and tile mode, with new
pixels written over its stored bytes. vicerpf already makes those bytes from a PNG (`texture::replace`: detiles,
encodes level 0 and every mip level, BC blocks included, retiles). So the plugin gives a PNG of the texture's own size,
the bytes are made as vicerpf makes them, and ViceHook writes them at +0x18.

Whether the picture on screen then changes is up to the runner, since the GPU is emulated:

- larp: its host copies of title GPU memory are refreshed from write watching (larp-gpu `watch.rs`: "Which title memory
  the title wrote since a host copy took it"). Every GPU reservation is write-watched, 64 KiB at a time, so a write
  into a texture's stored bytes is seen and the host texture is made again before its next use. Streamed resources
  sit in the layer's own arena, write-watched the same way (`pager.rs`).
- VIctory and the other runners: not read yet.

Mid-frame: the runner copies what it sees as written when the texture is next used. A copy taken while ViceHook is
still writing could show part of the old picture for one frame; the next write-watch pass sees the rest written and
copies again. Writing from the script thread between frames makes that unlikely, not impossible.

Going back on reload: keep the stored bytes that were overwritten and write them back (a reload, or the dictionary
leaving memory: then nothing is written).

## Adding a texture

A texture the dictionary doesn't have needs a header and GPU memory of the game's kind, and a sorted insert into both
arrays. A model only uses textures its own shaders name, so for "a runtime texture shows on a model" replacing one of
the model's textures does the job; adding comes later, if at all.

## Still to find, in game

- A dictionary of a model to try (the banshee's), found through the store, and its texture list read live.
- That a write into a texture's bytes shows on the model under larp, and how long that takes.
- The same under VIctory-NVIDIA.
- Where to make the bytes: vicerpf.exe called by ViceHook with the texture's header and the PNG (a small command to
  agree with rpf-improve), or the encoder in ViceHook itself.
