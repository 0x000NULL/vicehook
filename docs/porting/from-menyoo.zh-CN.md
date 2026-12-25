# 从 Menyoo DX12 插件迁移

如何把 Menyoo DX12 插件（SDK v6）或 `.ms` 宏迁移到 ViceHook，附带一个完整的移植示例。[English](from-menyoo.md)

> 本文对应 **0.33.0** 版的[英文页面](from-menyoo.md)。这是机器翻译，如两者不一致，请以英文版为准。
> 除 `.zh-CN.md` 文件外，本文链接的文档都是英文的。

ViceHook 不加载 Menyoo 插件，所以这是真正的移植。ViceHook 和 Menyoo DX12 可以同时安装
（[COMPAT.md](../COMPAT.md#beside-other-projects)），所以迁移期间可以保留 Menyoo 版本。

Menyoo 插件大多用 Rust 针对它的 `menyoo-plugin-sdk` crate 编写。移植示例用 C++。Rust 插件可以继续用
Rust：ViceHook 有一个 Rust crate，包含每个原生函数和 `main.h` 的全部内容（[rust.md](../rust.md)），
`vh new rust my-plugin` 会新建一个可以构建的工程。下面的表格写的是 C 函数，它们在 `vicehook::sys` 里，名称相同。

## 移植示例

[after/menu-demo.cpp](../../examples/ports/after/menu-demo.cpp) 和 Menyoo 自己的示例插件结构相同。它有一个页面，
包含一个动作、一个开关、一个滑块和一个通往第二个页面的链接，还有一个每帧绘制的标记。CI 会构建它。
它在源代码仓库里，不在发布 zip 里，所以请先克隆仓库。

1. `cd examples\ports`
2. `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`
3. `cmake --build build --config Release`
4. 把 `build\Release\menu-demo.asi` 复制到 mods 文件夹。它的页面显示在 ViceMenu 的“插件”（Plugins）下。

Menyoo 那边是这样的（这里不构建）：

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

在 ViceHook 中，每一项都是加到页面上的一个 `VhMenuItem`：

```cpp
int page = menuPageAdd(module, "Menu demo");
VhMenuItem hop = item(VH_ITEM_ACTION, "Hop up 3 m", onHop);
VhMenuItem badge = item(VH_ITEM_TOGGLE, "Badge", onBadge);
VhMenuItem speed = item(VH_ITEM_SLIDER, "Game speed %", onSpeed);
speed.value = 100, speed.min = 25, speed.max = 100, speed.step = 25;
```

## 变化

| Menyoo DX12 | ViceHook |
|---|---|
| `menyooStuff\plugins\` 中的 `.dll` | mods 文件夹中的 `.asi` |
| `menyoo_plugin_init`（`define_menyoo_plugin!`） | `DllMain`：`scriptRegister(module, scriptMain)`。在 `scriptMain` 开头添加页面 |
| `menyoo_plugin_tick` | `scriptMain` 循环，每帧调用一次 `WAIT(0)` |
| `menyoo_plugin_shutdown` | `DLL_PROCESS_DETACH`：`scriptUnregister(module)`。页面会自动移除 |
| 在 Main Menu > Plugins 中加载和卸载 | Insert 重新加载所有插件 |
| `register_submenu(title, description)` | `menuPageAdd(module, title)`。没有描述 |
| `register_child_submenu` | 再调用一次 `menuPageAdd`，然后加一个指向它的 `VH_ITEM_LINK` 项 |
| `on_action` | `VH_ITEM_ACTION` |
| `on_toggle(label, description, start, fn)` | `VH_ITEM_TOGGLE`，`value` 为 0 或 1 |
| `on_slider(label, description, start, min, max, step, fn)`（浮点数） | `VH_ITEM_SLIDER`（整数：自己换算，示例里用百分比） |
| `notify(title, subtitle, text)` | `showNotification(text)`，游戏自己的提示用 `hudNotice` |
| `log_info` | `logLine` |
| `player_pos`、`teleport_player` | `ENTITY::GET_ENTITY_COORDS`、`ENTITY::SET_ENTITY_COORDS` |
| `set_time_scale` | `MISC::SET_TIME_SCALE`，每帧设置，这样别处改了速度也能保持 |
| `set_time`、`set_weather` | `CLOCK::SET_CLOCK_TIME`、`MISC::SET_WEATHER_TYPE(hash, TRUE, TRUE, TRUE, 0.0f, TRUE, FALSE)`，会一直保持，直到调用 `MISC::CLEAR_WEATHER_TYPE_PERSIST` |
| `draw_overlay_rect`、`draw_overlay_text`（像素） | `drawRect`、`drawText`（窗口的 0 到 1，同样是 `0xRRGGBBAA`） |
| `game_base`、`lookup_rva`、`safe_read` | `getGameImage`、`patternFind`：用特征码，不用地址表 |
| `get_trainer_feature`、`invoke_trainer_action_u64` | 没有：它们控制的是 Menyoo 自己的修改器。改为调用原生函数 |
| `set_custom_header_png` | 没有 |

菜单回调在插件的脚本中运行，所以可以直接调用原生函数，但不能调用 `WAIT`。需要等待的工作，先设一个标记，再在
`scriptMain` 中完成。

ViceHook 没有插件描述，也没有自己的菜单标题图。ViceMenu 在“插件”（Plugins）下按标题列出页面。读取 ViceHook 页面注册表的其他
菜单也会显示它。完整的菜单 API 见[菜单页面](../wiki/cpp-menu-pages.md)。

## Menyoo 的 `.ms` 脚本

Menyoo DX12 还能在 Main Menu > Scripts & Macros 中运行纯文本宏（`menyooStuff\scripts\*.ms`）。ViceHook 没有 `.ms`
运行器。一个宏改写成一个小的 Lua 模组（`mods\scripts\<名称>\main.lua`），每条命令一两行。`wait` 可以在 `vh.after` 里用：

| `.ms` 命令 | Lua |
|---|---|
| `notify <title> \| <text>` | `vh.notify(text)` |
| `wait <ms>` | `vh.wait(ms)` |
| `repeat <n>` ... `end` | `for i = 1, n do` ... `end` |
| `god_mode on` | `vh.native("ENTITY::SET_ENTITY_INVINCIBLE", me, true)`，在 `vh.on_frame` 中每帧调用 |
| `never_wanted on` | `vh.native("PLAYER::SET_MAX_WANTED_LEVEL", 0)` 和 `PLAYER::CLEAR_PLAYER_WANTED_LEVEL`，每帧调用 |
| `set_time <h> <m>` | `vh.native("CLOCK::SET_CLOCK_TIME", h, m, 0, false)` |
| `set_weather <id>` | `vh.native("MISC::SET_WEATHER_TYPE", hash, true, true, true, 0.0, true, false)`，会一直保持，直到调用 `MISC::CLEAR_WEATHER_TYPE_PERSIST` |
| `set_time_scale <x>` | `MISC::SET_TIME_SCALE`，每帧设置，这样别处改了速度也能保持 |
| `teleport <x> <y> <z>` | `ENTITY::SET_ENTITY_COORDS` |
| `spawn_vehicle <hash>`、`spawn_ped <hash>` | `vh.spawn_vehicle(model, at, heading)`、`vh.spawn_ped(...)` |
| `give_item <hash>` | 武器用 `vh.give_weapon(me, hash)`，服装用 `vh.item_award` |
| `equip_item <hash>` | `WEAPON::SET_CURRENT_PED_WEAPON` |
| `rainbomizer_traffic`、`rainbomizer_peds` | 没有：它们控制的是 Menyoo 自己的功能 |

Menyoo 的 `god_cruise.ms`（无敌、永不通缉、18:30）改成启动时运行一次的模组：

```lua
vh.after(0, function()
  vh.notify("God Cruise: God Mode, Never Wanted and golden hour")
  vh.native("CLOCK::SET_CLOCK_TIME", 18, 30, 0, false)
end)
vh.on_frame(function()
  vh.native("ENTITY::SET_ENTITY_INVINCIBLE", vh.native("PLAYER::PLAYER_PED_ID"), true)
  vh.native("PLAYER::SET_MAX_WANTED_LEVEL", 0)
end)
```

Menyoo 的 Lua（`docs/LUA_SCRIPTING.md`）只用于它的多人服务器。ViceHook 只支持故事模式，所以这部分没有需要移植的内容。
