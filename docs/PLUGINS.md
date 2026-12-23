# Writing plugins

The guide to C++ plugins moved to the wiki. Start at [Your first plugin](wiki/first-plugin.md), or at [Lua, C++ or another language](wiki/pick-a-language.md) if you don't know yet what to write your mod in.

Before you write a memory check, a pad reader or a hook of your own, look at [what is already built in](wiki/already-built-in.md).

## Exports

Every function of `ViceHook.dll`, by what it's for:

- [Scripts, natives and saves](wiki/cpp-scripts-and-natives.md)
- [Keys, pad and mouse](wiki/cpp-input.md)
- [Drawing](wiki/cpp-drawing.md)
- [Menu pages](wiki/cpp-menu-pages.md)
- [Peds, objects and the world](wiki/cpp-world.md)
- [Vehicles](wiki/cpp-vehicles.md)
- [Phone, map and HUD](wiki/cpp-phone-and-hud.md)
- [Events, sound, texts and settings](wiki/cpp-events-and-storage.md)
- [Hooks, patterns and game fields](wiki/cpp-engine.md)
- [Game files](wiki/cpp-game-files.md)
- [Versions, updates and other loaders](wiki/cpp-compatibility.md)
- [Reload and unload](wiki/hot-reload.md)

## Phone tiles

An app of your own on the in-game phone: [A phone app with its own screen](wiki/cpp-phone-and-hud.md#a-phone-app-with-its-own-screen).

## Game functions and fields by name

The list, and how to read and hook them: [Read and change a game field by name](wiki/cpp-engine.md#read-and-change-a-game-field-by-name).

## A plugin's manifest

Name, version and what the plugin needs: [The manifest](wiki/asi-mods.md#the-manifest).

## Update check

How players hear about a new version of your plugin: [The update check](wiki/cpp-compatibility.md#the-update-check).

## When a plugin crashes

What ViceHook does and what the log says: [When a plugin crashes](wiki/asi-mods.md#when-a-plugin-crashes).

## VISE plugins

What works and what doesn't: [VISE plugins](wiki/cpp-compatibility.md#vise-plugins).

## ScriptHook VI plugins

What works and what doesn't: [ScriptHook VI plugins](wiki/cpp-compatibility.md#scripthook-vi-plugins).

## vicerpf mods

Changes to the game's files, put in by your plugin: [Install a vicerpf mod from your plugin](wiki/cpp-game-files.md#install-a-vicerpf-mod-from-your-plugin).

## Texture swaps

Another picture on a car or a prop while the game runs: [Swap a texture while the game runs](wiki/cpp-game-files.md#swap-a-texture-while-the-game-runs).

## The interface list and the conformance plugin

What a new ViceHook never breaks: [What stays the same](wiki/cpp-compatibility.md#what-stays-the-same). The plugin that checks it: [The conformance plugin](wiki/cpp-compatibility.md#the-conformance-plugin).

## Hot reload

Build and see the change without a restart: [Hot reload](wiki/hot-reload.md).

## How the GTA VI script VM differs from GTA V

Entities, headings, models and buffers: [How the script VM differs](wiki/script-vm.md).

### The overlay

The window ViceHook draws in: [The overlay](wiki/cpp-drawing.md#the-overlay).

### Native names

What the word beside each name means: [How sure is a name](wiki/natives.md#how-sure-is-a-name).
