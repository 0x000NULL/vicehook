# 从 VISE 迁移

如何把 VISE 插件（C 或 C++）或 VISE 的 Luau 脚本改用 ViceHook 自己的 API，每种都附带一个完整的移植示例。
[English](from-vise.md)

> 本文对应 **0.33.0** 版的[英文页面](from-vise.md)。这是机器翻译，如两者不一致，请以英文版为准。
> 除 `.zh-CN.md` 文件外，本文链接的文档都是英文的。

你可能不需要迁移。ViceHook 可以原样运行这两种：VISE 插件从 0.13.0 起，Luau 脚本从 0.17.0 起（通过
`ViceLuau.asi`）。把 `.asi` 放进 mods 文件夹，或把 `.luau` 文件放进 `scripts\`。
包（带有 `vise.mod.json` 的文件夹）放进 `packages\<id>\`，0.28.1 起。
哪些能用、哪些还不能用，见[兼容性](../wiki/cpp-compatibility.md)和 [luau.md](../luau.md)。

需要 VISE 函数表在这里给不了的东西时再迁移：ViceMenu 页面、HUD 的目标行和提示框、生成实体、地图标记、服装、手机应用，
以及 Lua 模组的离线测试。另外，`register_ui`、暂停菜单项和 `invoke_interface` 在这里返回 `VISE_ERR_NOT_SUPPORTED`。插件用 VISE
的菜单扩展制作的页面可以显示，在 ViceMenu 的“插件”（Plugins）下。Luau 脚本用
`vise.menu` 制作的页面也显示在那里（since 0.39.0）。Luau 脚本还没有 VISE 自己的大多数 `VISE::_...` 原生函数。

## 移植示例

示例在 [examples/ports/](../../examples/ports/)。它们在源代码仓库里，不在发布 zip 里，所以请先克隆仓库。
CI 会构建其中每个插件，并运行 Lua 测试。

| VISE | ViceHook |
|---|---|
| [before/vise-hop.c](../../examples/ports/before/vise-hop.c) | [after/hop.cpp](../../examples/ports/after/hop.cpp) |
| [before/vise-hop.luau](../../examples/ports/before/vise-hop.luau) | [after/hop-lua/](../../examples/ports/after/hop-lua/) |

每个示例做同一件小事：按 Page Up 把玩家抬高 3 米，并显示一条提示。

构建插件：

1. `cd examples\ports`
2. `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`
3. `cmake --build build --config Release`
4. 把 `build\Release\hop.asi` 复制到 mods 文件夹。

测试 Lua 模组：在 `examples\ports` 中用任意 Lua 5.4 运行 `lua test.lua`。如果你在克隆的仓库里构建过 ViceHook，
`..\..\build\Release\lua.exe test.lua` 效果相同。安装：把 `after\hop-lua` 复制为 `scripts\hop`。

## 插件

| VISE | ViceHook |
|---|---|
| `vise_plugin_init(host, info)`，检查 `vise_host_compatible` | `DllMain`：`scriptRegister(module, scriptMain)` |
| `vise_plugin_shutdown` | `DLL_PROCESS_DETACH`：`scriptUnregister(module)`。需要调用原生函数的清理工作用 `unloadHandlerRegister(module, fn)` |
| `register_tick(ctx, fn, user, &handle)` | `scriptMain` 循环，每帧调用一次 `WAIT(0)` |
| `register_script`、`script_wait(ms)` | `scriptRegisterAdditionalThread(module, fn)`、`WAIT(ms)` |
| `register_key` | `keyboardHandlerRegister(handler)` |
| `invoke_native(ctx, hash, &cells)` | `natives.h` 中带类型的原生函数：`ENTITY::GET_ENTITY_COORDS(me, TRUE)` |
| `resolve_native_name` | 不需要：`natives.h` 有所有名称。`nativeExists(id)` 检查某一个 |
| `log` | `logLine(text)`；要显示在屏幕上用 `showNotification(text)` |
| `register_hud`（像素） | `drawRect`、`drawText` 等，坐标是窗口的 0 到 1，每帧绘制 |
| `subscribe_event`、`emit_event` | `eventSubscribe`、`eventEmit`：同一条事件总线 |
| `register_hook` | `hookInstall` |

最大的变化是原生函数调用。在 VISE 中你要自己填单元格：

```c
c.arg_count = 3, c.args[0] = me[0], c.args[1] = me[1], c.args[2] = 1;
if (!call(GET_ENTITY_COORDS, &c)) return;
float at[4];  // x and y in the first cell, z in the second
memcpy(at, c.returns, sizeof at);
```

在 ViceHook 中由 `natives.h` 完成：

```cpp
Vector3 at = ENTITY::GET_ENTITY_COORDS(me, TRUE);
```

底层的单元格是一样的。句柄占两个单元格，向量也是，所以 `Ped` 和 `Vector3` 都是 16 字节。

有些地方不变。按键回调仍然不能调用原生函数，所以它只留一个标记，由脚本在下一帧完成工作。原生函数仍然只能在脚本中运行。

## Luau 脚本

Luau 脚本是 `scripts\` 中的一个文件。Lua 模组是一个文件夹 `scripts\<mod>\`，里面有 `main.lua` 和给它命名的
`manifest.ini`。

| VISE Luau | ViceHook Lua |
|---|---|
| `vise.on_tick(fn)` | `vh.on_frame(fn)` |
| 在 tick 中调用 `vise.input.just_pressed("PAGEUP")` | `vh.hotkey("PAGEUP", fn)`，或在帧函数中用 `vh.key_pressed(key)` |
| `vise.native.call(name, "h,b->v3", ...)` | `vh.native(name, ...)` |
| 句柄（16 字节的字符串） | 实体值 |
| `v3`（三个数字） | 表 `{x =, y =, z =}` |
| `vise.gameui.notice("tip", title, text)` | `vh.hud.tip(text, seconds)` |
| `vise.log` | `vh.log` |
| `vise.storage` | `vh.store` |
| `vise.hot.keep`、`take` | `vh.keep`、`vh.kept` |
| `vise.events` | `vh.on`、`vh.emit` |
| `vise.timer.after`、`every` | `vh.after`、`vh.every` |
| `vise.ui.draw_rect`（像素，颜色 0 到 1） | `vh.draw.rect`（窗口的 0 到 1，`0xRRGGBBAA`） |
| 从 `scripts\lib` 中 `require` | 先从模组自己的文件夹，再从 `scripts\lib` 中 `require` |

`vh.native` 不需要签名字符串。它从 ViceHook 的原生函数列表中取类型，所以这段：

```lua
local x, y, z = vise.native.call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
vise.native.call("ENTITY::SET_ENTITY_COORDS", "h,v3,b,b,b,b,f32->", me, x, y, z + 3, false, false, false, false, -1)
```

变成这样：

```lua
local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
at.z = at.z + 3
vh.native("ENTITY::SET_ENTITY_COORDS", me, at, false, false, false, false, -1.0)
```

ViceHook 的 Lua 是 Lua 5.4，不是 Luau。所以 `+=`、`continue`、类型注解和反引号字符串都要去掉。改写成
`x = x + 1`、带 `::continue::` 标签的 `goto continue`，以及 `string.format`。

所有 `vh` 函数见 [lua-api.md](../lua-api.md)。要新建一个带测试的模组，运行 `vh new lua hop`（[vh.md](../vh.md)），
或复制 [template-lua/](../../template-lua/)。
