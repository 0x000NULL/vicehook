# Moving from a Menyoo DX12 plugin

How to move a Menyoo DX12 plugin (SDK v6) to a ViceHook plugin, with a worked port. [中文](from-menyoo.zh-CN.md)

ViceHook doesn't load Menyoo plugins, so this one is a real port. ViceHook and Menyoo DX12 can be installed side by
side ([COMPAT.md](../COMPAT.md#beside-other-projects)), so you can keep the Menyoo version while you move.

Menyoo plugins are mostly written in Rust against its `menyoo-plugin-sdk` crate. ViceHook's SDK is C (`main.h`), so
the worked port is C++. A Rust plugin can stay in Rust: `main.h` is plain C, so bindgen reads it. That isn't covered
here.

## The worked port

[after/menu-demo.cpp](../../examples/ports/after/menu-demo.cpp) has the shape of Menyoo's own example plugin. It has
a page with an action, a toggle, a slider and a link to a second page, and a badge drawn every frame. CI builds it.

1. `cd examples\ports`
2. `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`
3. `cmake --build build --config Release`
4. Copy `build\Release\menu-demo.asi` to the mods folder. Its pages show in ViceMenu under Plugins.

The Menyoo side looks like this (not built here):

```rust
fn on_init(ctx: PluginContext) -> Result<(), String> {
    let menu = ctx.register_submenu("Menu demo", "A small example").ok_or("no submenu")?;
    menu.on_action("Hop up 3 m", "", move || {
        if let Some([x, y, z]) = ctx.player_pos() {
            ctx.teleport_player([x, y, z + 3.0]);
        }
    });
    menu.on_toggle("Badge", "", false, |on| BADGE.store(on, Ordering::Relaxed));
    menu.on_slider("Game speed", "", 1.0, 0.25, 1.0, 0.25, move |v| { let _ = ctx.set_time_scale(v); });
    Ok(())
}
```

On ViceHook each item is a `VhMenuItem` added to a page:

```cpp
int page = menuPageAdd(module, "Menu demo");
VhMenuItem hop = item(VH_ITEM_ACTION, "Hop up 3 m", onHop);
VhMenuItem badge = item(VH_ITEM_TOGGLE, "Badge", onBadge);
VhMenuItem speed = item(VH_ITEM_SLIDER, "Game speed %", onSpeed);
speed.value = 100, speed.min = 25, speed.max = 100, speed.step = 25;
```

## What changes

| Menyoo DX12 | ViceHook |
|---|---|
| a `.dll` in `menyooStuff\plugins\` | an `.asi` in the mods folder |
| `menyoo_plugin_init` (`define_menyoo_plugin!`) | `DllMain`: `scriptRegister(module, scriptMain)`. Add the pages at the top of `scriptMain` |
| `menyoo_plugin_tick` | `scriptMain` loops and calls `WAIT(0)` once a frame |
| `menyoo_plugin_shutdown` | `DLL_PROCESS_DETACH`: `scriptUnregister(module)`. The pages go by themselves |
| load and unload from Main Menu > Plugins | Insert reloads every plugin |
| `register_submenu(title, description)` | `menuPageAdd(module, title)`. There is no description |
| `register_child_submenu` | another `menuPageAdd`, then a `VH_ITEM_LINK` item to it |
| `on_action` | `VH_ITEM_ACTION` |
| `on_toggle(label, description, start, fn)` | `VH_ITEM_TOGGLE` with `value` 0 or 1 |
| `on_slider(label, description, start, min, max, step, fn)` (floats) | `VH_ITEM_SLIDER` (whole numbers: scale it, as the port does with per cent) |
| `notify(title, subtitle, text)` | `showNotification(text)`, or `hudNotice` for the game's own |
| `log_info` | `logLine` |
| `player_pos`, `teleport_player` | `ENTITY::GET_ENTITY_COORDS`, `ENTITY::SET_ENTITY_COORDS` |
| `set_time_scale` | `MISC::SET_TIME_SCALE`, every frame: the game resets it |
| `set_time`, `set_weather` | `CLOCK::SET_CLOCK_TIME`, `MISC::SET_WEATHER_TYPE` |
| `draw_overlay_rect`, `draw_overlay_text` (pixels) | `drawRect`, `drawText` (0 to 1 of the window, the same `0xRRGGBBAA`) |
| `game_base`, `lookup_rva`, `safe_read` | `getGameImage`, `patternFind`: patterns, not an address map |
| `get_trainer_feature`, `invoke_trainer_action_u64` | none: they drive Menyoo's own trainer. Call the natives instead |
| `set_custom_header_png` | none |

A menu callback runs in the plugin's script, so it can call natives straight away. It can't call `WAIT`. For work that
waits, set a flag and do it in `scriptMain`.

ViceHook has no plugin description or menu header of its own. ViceMenu lists the page under Plugins by its title.
Any other menu that reads ViceHook's page registry shows it too. [PLUGINS.md](../PLUGINS.md) has the full menu API.
