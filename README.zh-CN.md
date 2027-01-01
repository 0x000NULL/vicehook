# ViceHook：GTA VI 脚本钩子、.asi 加载器和修改器（中文说明）

![ViceHook：GTA VI 故事模式的脚本钩子和模组菜单](assets/social-preview.png)

[![Release](https://img.shields.io/github/v/release/0x000NULL/vicehook?color=ff3e9a)](https://github.com/0x000NULL/vicehook/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/0x000NULL/vicehook/total?color=2ee6d6)](https://github.com/0x000NULL/vicehook/releases)
[![Build](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml/badge.svg)](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml)

<p>
<img src="assets/menu.png" width="49%" alt="游戏中打开的 ViceMenu">
<img src="assets/spawn.png" width="49%" alt="ViceMenu 的生成页面">
<img src="assets/lua.png" width="49%" alt="Lua 模组页面，列出了 Garage">
<img src="assets/console.png" width="49%" alt="ViceHook 控制台">
</p>

[English](README.md) | [Français](README.fr.md) | [Türkçe](README.tr.md) | **中文说明**

> 本文对应 **0.33.0** 版的[英文 README](README.md)。这是机器翻译，欢迎母语者指正。如两者不一致，请以英文版为准。
> 除 `.zh-CN.md` 文件外，本文链接的文档都是英文的。

ViceHook 是 GTA VI 的脚本钩子，作用相当于 GTA V 的 Script Hook V。它把 `.asi` 插件和 Lua 模组加载到游戏里，并让插件作者
调用游戏的原生函数。它还自带一个模组菜单 ViceMenu。[Kerosene](https://github.com/ACDevkit/Kerosene) 就是在它上面做的，
它也能运行为 VISE 编写的插件和脚本。

**玩：**先[安装](#安装)（下载，运行 `install.bat`），再看[最初十分钟](docs/wiki/first-ten-minutes.md)。
**写模组：**[Lua，不需要编译器](#lua-模组)，或[写插件](#编写插件)。**Wiki：**[docs/wiki/home.md](docs/wiki/home.md)，
每个主题都有一页。**哪些东西能在上面运行：**[docs/COMPAT.md](docs/COMPAT.md)。

它只能用于离线故事模式。对应的游戏版本是 Xbox Series 版 v1.0.2.1（`game_scarlett_master.exe`，PE 时间戳
`1794606036`），在 PC 上通过 Xbox 兼容层运行。这里没有任何东西会触及在线游戏。

请只从本仓库的 [Releases](https://github.com/0x000NULL/vicehook/releases) 或镜像
[vicehook.com](https://vicehook.com/) 下载。每个 zip 旁边都有一个 `.sha256` 文件
（[怎样校验下载的文件](docs/wiki/check-your-download.md)）。别处转发的副本不是我制作的，我也不检查。基于 ViceHook 制作的菜单
我同样不检查。那些东西出了问题，请找它们的发布者。

杀毒软件报警？ViceHook 会挂钩游戏的代码，并把其他 DLL 加载进去，恶意软件也这么做。它的文件从 0.29.2 起有代码签名，
更早的下载没有。请先核对文件的哈希值。之后怎么做，见
[docs/INSTALL.md](docs/INSTALL.md#why-does-my-antivirus-complain)。

## 安装

1. 先在你的层（larp、VODKA、darner 或其他 VIctory 系的层）下运行一次游戏，然后关闭。
2. 打开[最新版本](https://github.com/0x000NULL/vicehook/releases/latest)，下载 `ViceHook-<版本>-windows-x64.zip`，解压到一个
   文件夹。大多数玩家只需要这一个文件。那里的其他 zip 是给开发者用的，例外有三个：`garage` 是一个模组；`ViceHook-loader`
   用于自己不会加载模组的层；`ViceHook-dotnet` 用于 C# 模组。
3. 运行 `install.bat`。它会找到电脑上每个层的 mods 文件夹，把 `ViceHook.dll` 复制进去，并问你要哪个菜单：Kerosene
   （按 Enter）、ViceMenu，或者不要菜单。Kerosene 会从[它的最新版本](https://github.com/ACDevkit/Kerosene/releases/latest)
   下载，并先经过校验。
4. 启动游戏，打开菜单。ViceMenu 用 F4 打开。Kerosene 在 larp 和 VODKA 下用 F4，在 Nerr 下用 F5，在 darner 下用 F6，
   在 VIctory 下用 F7。

要添加模组，把它的 zip 拖到那个文件夹里的 `install.bat` 上。不要先解压模组。可以一次拖多个。如果某个 zip 不是它能安装的
模组，它会说明原因和该怎么做，并且不改动任何东西。0.30.0 起。各种模组的装法见[添加模组](docs/wiki/add-mods.md)。

Lua 模组配合 Kerosene 也能运行，由 `ViceLua.asi` 负责，但它们的页面只在 ViceMenu 里显示。如果文件夹里已经有 ViceMenu，
更新时会保留它。

手动安装时，把 zip 的 `bin` 文件夹里的 `ViceHook.dll` 和各个 `.asi` 文件复制到层的 mods 文件夹。VIctory 的是
`%LOCALAPPDATA%\victory\mods`，没有就新建一个。每个文件的作用见[手动安装](docs/wiki/install.md#install-by-hand)。

在 Linux 上，第 3 步改为运行 `sh install.sh`。它会找到 Wine 和 Proton 的前缀。

在 Mac 上，ViceHook 通过 [WinMac](https://github.com/sahib453/WinMac) 运行（预览，我们没有在 Mac 上测试过）。同样运行
`sh install.sh`，然后用 `WINMAC_MODS=1` 启动游戏。步骤见 [Linux 和 Mac](docs/wiki/linux-mac.md)。

要卸载，运行 `install.bat -Uninstall`。如果有什么不正常，先看同一文件夹里的 `ViceHook.log`，再到
[docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) 里找对应的问题。游戏崩溃后，那里的 `ViceHook-crash.txt` 会写明崩溃发生在
哪个模组里。

如果某个模组有问题：

- 游戏启动时按住 F8。所有插件和 Lua 模组都不会启动，菜单也不会。改动游戏文件的模组仍然有效。0.32.0 起。
- 如果某个插件自己的代码让游戏崩溃，下次启动会跳过它。会有一条消息告诉你是哪一个，你可以再把它打开。0.32.0 起。
- 在控制台输入 `culprit start`，可以找出是哪个模组引起的问题。每次启动会停用大约一半的模组，然后你输入 `culprit good`
  或 `culprit bad`。留下崩溃报告的崩溃会自动计入。0.32.0 起。[步骤](docs/wiki/add-mods.md#find-the-mod-behind-a-problem)在
  wiki 里。
- 按住 F8、插件崩溃后的消息和 `culprit` 还没有在游戏里检查过。
- ViceHook 每次启动时都会备份你的存档，保留最近 10 份。0.31.0 起。你可以从 ViceMenu 或控制台恢复其中一份。0.32.0 起。
  恢复功能只在 larp 下的游戏里测试过。在 darner 和 GIMZZY 的版本上需要手动恢复。它认识哪些启动器，见
  [存档备份](docs/wiki/files-and-logs.md#copies-of-your-saves)。

每个层的 mods 文件夹见[启动器](docs/wiki/launchers.md)。安装程序的选项，以及别的模组已经放了一个 `ViceHook.dll` 时它会怎么做，
见[安装](docs/wiki/install.md)。每个层下运行过什么，见 [docs/COMPAT.md](docs/COMPAT.md)。更新的游戏版本见
[docs/NEW-BUILD.md](docs/NEW-BUILD.md)。

## ViceMenu

ViceMenu 是 ViceHook 自带的模组菜单。可以用键盘或 Xbox 手柄操作，键盘不需要有小键盘。它有英文和另外 12 种语言，包括简体中文。

| 键盘 | 没有小键盘时 | Xbox 手柄 | |
|---|---|---|---|
| F4 | F4 | RB + 十字键右 | 打开 / 关闭 |
| 小键盘 8 / 2 | 上 / 下 | 十字键上 / 下 | 移动 |
| 小键盘 4 / 6 | 左 / 右 | 十字键左 / 右 | 更改数值 |
| 小键盘 5 | Enter | A | 选择 |
| 小键盘 0 | Backspace | B | 返回 |
| 小键盘 * | End | Y | 添加或移除生成收藏 |
| 小键盘 / | Home | | 给菜单项设置快捷键 |

里面有：

- 玩家：无敌、治疗、通缉等级、热度、不会摔倒、隐身、快速奔跑、超级跳、水上行走、加现金、回血、专注、体力、钱包、藏匿处和
  银行、切换角色、更换玩家模型，以及 1,212 个动画（游戏的场景动作）和 37,525 个动画片段
- 武器：按类别排列的 117 种武器、保存的装备和预设、无限弹药、爆炸子弹
- 载具：喷漆、车窗贴膜、霓虹灯、车轮和 475 种轮毂、修理、引擎功率和性能部件、飞行、自动驾驶、警笛档位
- 生成：325 辆载具、26,566 个物体和 2,715 个人物（含 260 种动物），带搜索、收藏、道具编辑器和保镖
- 车库、保存的位置，还可以传送到 149 个地标、地图的 1,086 个区域、2,190 个活动地点（特技跳跃、商店、加油站……）和
  大约 2,590 个室内场所
- 剧情：让当前可接的任务直接通过
- 时间、天气（167 种类型、4,591 个时间循环预设、热成像和夜视）和世界设置
- 模组：每个模组一个开关、没有加载时的原因，以及你的存档备份
- 任何开关或操作都可以设置快捷键，每个菜单按键都可以更改
- 每个道具和每辆载具的图片，由 `tools/previews.py` 从你自己的游戏文件生成（需要 Blender）

全部内容见 [wiki 的 ViceMenu 页面](docs/wiki/vicemenu.md)：每个页面、快捷键、设置文件和可选的预览图片。每个版本在游戏里运行过
什么，见 [docs/TEST-LOG.md](docs/TEST-LOG.md)。

## Lua 模组

从 0.9.0 起，ViceMenu 可以运行 Lua 5.4 模组。大多数模组不需要编译器。一个模组就是 `ViceMenu.asi` 旁边的一个
`scripts\<模组>\` 文件夹，里面有 `main.lua`。从 0.16.0 起，没有 ViceMenu 时由 `ViceLua.asi` 运行它们，所以配合 Kerosene
或不装菜单也能用。它们的页面只在 ViceMenu 里显示（[docs/lua-api.md](docs/lua-api.md#without-vicemenu)）。

模组可以：

- 按名称调用原生函数
- 添加菜单页面和菜单项
- 绑定快捷键，读取按键、手柄和鼠标（0.12.0）
- 每帧、延迟后或按定时器运行代码，也可以在分步任务里等待（0.12.0）
- 响应游戏事件（玩家死亡、上车、通缉等级、任务开始），并通过事件与其他模组和插件通信（0.12.0）
- 在自己的文件夹里保存文件，并把设置存进重启后仍然保留的存储（0.12.0）
- 有一个玩家可以编辑的 `config.ini`，以及自己的日志。0.32.0 起。
- 生成东西
- 查找某个点附近的车、人或物体，以及两点之间有什么。它会漏掉一部分路上的车流，以及世界自带的大多数物体。0.32.0 起。
- 读取和更改载具部件
- 在屏幕上绘制：方框、线条、图形、文字和自己文件夹里的图片（0.12.0）
- 播放自己文件夹里的声音文件，也可以放在世界中的某个位置，离得越远越小声（0.14.0）
- 在玩家或任何人身上播放游戏的动画片段，并用自己的字体和图片绘制（0.16.0）

模组在沙盒里运行。它不能访问自己文件夹以外的文件，没有 `os.execute`，`require` 也只能加载自己文件夹或共用的 `scripts\lib`
里的模块（0.12.0）。模组之间可以互相调用函数（0.12.0）。如果某个模组出错，只有它会被关闭，出错的文件和行号写在
`ViceHook.log` 里。

安装模组：把它的 zip 拖到 `install.bat` 上（0.30.0 起），或运行 `install.bat -Mod <模组.zip>`，或把它解压到 mods 文件夹。
ViceMenu > Lua 模组会列出它们。
`install.bat -ListMods` 显示[我们自己的模组](https://vicehook.com/mods/)，`install.bat -FromList <id>`
从它的 GitHub 发布里安装其中一个，先核对它的 SHA-256。
如果模组还带有插件或改过的游戏数据，可以打成一个包（zip）。`install.bat -Mod` 同样能安装它，`install.bat -RemoveMod <id>`
可以移除它。改过的游戏数据也可以是散装文件，由 vicerpf 的模组加载器代替游戏自己的文件读取，不需要重建任何东西。制作方法见
[docs/PACKAGE.md](docs/PACKAGE.md)。
“重新加载 Lua 模组”会重新加载全部模组，不需要重启游戏。从 0.12.0 起，保存模组的某个 `.lua` 文件时，该模组也会自己重新加载。
如果改动里有错误，旧版本会继续运行。

要写一个模组，先跟着 [Lua 快速入门](docs/wiki/quick-lua-mod.md)和[你的第一个 Lua 模组](docs/wiki/first-lua-mod.md)做一遍，再从 [template-lua/](template-lua/) 开始。它在
GitHub 上也有：[vicehook-lua-template](https://github.com/0x000NULL/vicehook-lua-template)。它带有离线测试，针对一个模拟的
游戏运行。API 在 [docs/lua-api.md](docs/lua-api.md)。
[docs/cookbook.md](docs/cookbook.md) 有 75 个可以照抄的小模组。发布 zip 里的 `.\vh.bat` 可以从命令行新建、测试、打包和部署
模组（[docs/vh.md](docs/vh.md)）。写 Lua 模组不需要再下载别的东西。0.31.0 起。在 VS Code 里，ViceHook 扩展（每个版本里的
`vicehook-<版本>.vsix`，见 [vscode/README.md](vscode/README.md)）可以补全原生函数名，在代码旁边显示游戏日志，并在游戏里
运行 Lua。

[examples/](examples/) 有 33 个 Lua 模组，每个都带测试。[examples/garage/](examples/garage/) 是一个完整的模组：它保存载具和
载具的每个部件，用 F11 生成收藏的载具，还有 “Keep my last car”（保留上一辆车）选项。
[examples/position-recorder/](examples/position-recorder/) 是一个小模组，把你的位置记录到文件里。

从 0.17.0 起，`ViceLuau.asi` 还可以原样运行为 VISE 编写的 `.luau` 脚本：同样放进 `scripts\`。哪些能用、哪些还不能，见
[docs/luau.md](docs/luau.md)。

## 编写插件

Lua 做不到的事用 C++ 插件来做：覆盖层、直接访问引擎，或自己的线程。SDK 就是 `sdk/inc` 加上 `ViceHook.lib`，两者都在发布
zip 的 `SDK/` 里。

[你的第一个插件](docs/wiki/first-plugin.md)会一步一步带你做。先复制 [template/](template/)。它在 GitHub 上也有：
[vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template)。它是一个 CMake 工程，生成 `MyPlugin.asi`，
按 F12 打开一个只有一项的菜单。

```cpp
#include "natives.h"   // includes main.h, types.h, nativecaller.h
#include <stdio.h>

void scriptMain() {
    for (;;) {
        Ped me = PLAYER::PLAYER_PED_ID();
        Vector3 p = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        char text[64];
        snprintf(text, sizeof(text), "%.1f %.1f %.1f", p.x, p.y, p.z);
        drawRect(0.40f, 0.01f, 0.20f, 0.03f, 0x101418E0);
        drawText(text, 0.50f, 0.014f, 0.018f, 0xFFFFFFFF, 1);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

把它编译成名为 `*.asi` 的 x64 DLL，并链接 `ViceHook.lib`。[docs/PLUGINS.md](docs/PLUGINS.md) 有每个 SDK 函数，也讲了
GTA VI 的脚本虚拟机与 GTA V 的有什么不同。

[在 C++ 里播放动画片段](docs/research/animation-clips.md)讲怎样加载动画字典，在玩家身上播放游戏自带的片段，并检查它是否开始了。

从 VISE、ScriptHook VI 或 Menyoo DX12 过来？[docs/porting/](docs/porting/) 里各有一份指南，每份都带一个由 CI 构建的移植实例：
[从 VISE](docs/porting/from-vise.zh-CN.md)（C 和 Luau）、[从 ScriptHook VI](docs/porting/from-scripthook-vi.zh-CN.md)
和[从 Menyoo 插件](docs/porting/from-menyoo.zh-CN.md)。

每个导出函数和它首次出现的版本都列在 [sdk/abi/exports.txt](sdk/abi/exports.txt) 里。列出的导出函数不会被移除或更改，CI 会
检查这一点。`main.h` 也是纯 C：[docs/rust.md](docs/rust.md) 有 Rust 的 crate 和模板，还有 C 和 Zig 的例子。
`getHookFeature(name)` 告诉你某个导出函数在正在运行的游戏里能不能用，而不只是它在不在。一致性插件会在游戏里按那份列表检查任意
一个 ViceHook.dll（[sdk/conformance/README.md](sdk/conformance/README.md)）。

## 热重载

按 Insert，或在控制台输入 `reload`。每个插件都会被卸载并重新加载。插件是从 `%TEMP%\ViceHook` 里的副本加载的，所以游戏运行时
你可以直接把 `.asi` 重新编译到 mods 文件夹里。更多内容见 [docs/PLUGINS.md](docs/PLUGINS.md#hot-reload)。

## 原生函数控制台

在游戏里按数字 1 左边的键，美式键盘上是 `` ` ``。输入原生函数的名称和参数，结果会显示在下面。每次调用和结果也会写进
`ViceConsole.log`。这有助于弄清那些还没有名称的原生函数。

```
SET_CLOCK_TIME 12 0 0
GET_ENTITY_COORDS me false          -> $1 = (123.40, -456.70, 21.03)
SET_ENTITY_COORDS me $1 false false false false -1.0
GET_ENTITY_MODEL me                 -> $2 = 0x6B13B6B43F959856   (模型键是 64 位的)
```

它还有读取和推进故事的 `flow` 命令，只在 1.0.2.1 版上有效。全部命令见 [docs/CONSOLE.md](docs/CONSOLE.md)。

## 原生函数调用追踪器

在控制台里，`trace NAME` 会记录游戏自己的脚本对某个原生函数的调用。每种不同的调用记一次，带参数和结果。日志是
`ViceTrace.log`。`trace count 10` 会统计 10 秒内对每个原生函数的调用次数。这样你可以在游戏里做一件事，看它用到了哪些原生函数。
其余内容见 [docs/CONSOLE.md](docs/CONSOLE.md#native-call-tracer)。

## ViceHook.ini

`ViceHook.dll` 旁边的 `ViceHook.ini` 是可选的，0.9.1 起支持。它可以更改 ViceHook 的两个按键，还可以设置几个选项，例如耗时
日志、更新检查和覆盖层画在哪里。

```ini
; ViceHook.ini, beside ViceHook.dll
[keys]
console_key=F12
reload_key=Insert
[debug]
perf_log=1
```

没有这些行时，控制台用数字 1 左边的键，重新加载用 `Insert`。在[某些键盘](docs/wiki/vicehook-ini.md#the-console-key-on-other-keyboards)上，
控制台用的是另一个键。按键名称和其他选项见 [ViceHook.ini](docs/wiki/vicehook-ini.md)。

## 随你的模组分发 ViceHook

ViceHook 采用 MIT 许可证，所以你的模组可以附带它。我觉得最好还是不要附带。一个 mods 文件夹里只有一个 `ViceHook.dll`，
里面的每个插件都用它。请写明你的模组需要哪个版本，并链接到[发布页](https://github.com/0x000NULL/vicehook/releases)。

如果你确实要附带：

1. 使用官方的 `bin\ViceHook.dll`，不要改动。
2. 把 `LICENSE` 和 `NOTICE.md` 放在一起。
3. 不要覆盖更新的版本。

[docs/SHIPPING.md](docs/SHIPPING.md) 讲安装程序、修改过的构建和插件。Lua 模组不需要这些。启动器可以使用每个版本里的
`vicehook-bundle.json`，用法见 [docs/LAUNCHERS.md](docs/LAUNCHERS.md)。

如果你在 GitHub 上给仓库加上 `vicehook` 标签，它就会出现在 [github.com/topics/vicehook](https://github.com/topics/vicehook)。

## 构建

你需要 Visual Studio 2022（MSVC，x64）、CMake 3.21+ 和 Python 3。MinHook 和 Lua 5.4.7 会在配置时下载。

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

离线测试、发布脚本和各个生成器见 [docs/BUILDING.md](docs/BUILDING.md)。测试不需要游戏。拉取请求需要什么，见
[CONTRIBUTING.md](CONTRIBUTING.md)。

## 工作原理

1. 游戏启动之前，层从自己的 `mods` 文件夹加载 `ViceHook.dll`。
2. ViceHook 等待层映射游戏。它查找调试记录里写着 `game_scarlett_master.pdb` 的最大模块。名为 `victory-image-*`、
   `darner-image-*`、`larp-image-*` 或 `cnf-image-*` 的模块也算。如果没有名字符合，它在 5 秒后开始查找 64 MB 或更大、
   含有 1,000 个或更多游戏原生函数处理函数的映像，不在 Windows 模块列表里的也算。然后它扫描该映像的异常表，找出原生函数的处理函数，并读取每个的 id。
3. 它挂钩 `PLAYER_PED_ID` 的处理函数。几乎每个游戏脚本每帧都会调用这个原生函数，722 个程序里大约有 100,000 个调用点。
   每个游戏帧里，它在这个调用内部运行一次插件脚本。所以插件脚本运行在游戏的更新路径上，并且当前有一个游戏脚本线程。
4. 它加载自己旁边的每个 `.asi`。加载的是 `%TEMP%\ViceHook` 里的副本，这样热重载才能用。每个插件在 `DllMain` 里注册自己的
   脚本。

每次原生函数调用都有保护。如果某次调用出错，错误会被捕获，每个模组的每个原生函数只记录一次，并返回零。连续 3 次插件调用都出错的原生
函数，在游戏重启之前不会再被调用。

代码里没有游戏版本的地址。原生函数按每个处理函数自带的 id 绑定。在 1.0.2.1 上，6,829 个已知 id 里绑定了 6,820 个。不是原生
函数的引擎函数用特征码查找。我的博客上有更长的说明：
[How a GTA VI script hook works](https://ethanaldrich.org/blog/vicehook-script-hook)。

## 链接

- 项目页面、更新日志和带校验和的镜像：
  [vicehook.com](https://vicehook.com/)
- 接下来的计划：[ROADMAP.md](ROADMAP.md)
- 全部 6,829 个原生函数，可按名称或哈希搜索：
  [原生函数页面](https://vicehook.com/natives.html)
- 每个插件导出函数和 Lua 函数各一页，还有 Lua 示例集：
  [API 参考](https://vicehook.com/api.html)
- GTA VI 的脚本虚拟机怎样工作：[NATIVES.txt](https://vicehook.com/NATIVES.txt.html)
- 带 `vicehook` 标签的模组和工具：[github.com/topics/vicehook](https://github.com/topics/vicehook)。我不检查这些。其中有些
  自带 `ViceHook.dll`。
- [Kerosene](https://github.com/ACDevkit/Kerosene)（[kerosene.gg](https://kerosene.gg)）：用 ViceHook SDK 制作的故事模式
  模组菜单和修改器
- 提问、提建议，或展示你的模组：[Discussions](https://github.com/0x000NULL/vicehook/discussions)
- 求助、聊天和新版本通知：[Discord 服务器](https://discord.gg/JMUHz5CDF3)
- 如果你想帮忙：
  [good first issues](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22)
  和 [CONTRIBUTING.md](CONTRIBUTING.md)

## 其他 GTA VI 工具

- [GTA 6 模组工具](https://vicehook.com/start/)讲每个工具做什么，还有每个层的安装指南。
- [vicerpf](https://github.com/0x000NULL/vicerpf) 是处理 GTA VI RPF9 归档的工具，类似 OpenIV。它可以列出、提取、搜索、挂载、
  转换和重新打包。[项目页面](https://vicehook.com/vicerpf/)
- [GTA VI 存档编辑器](https://vicehook.com/save-editor/)在浏览器里编辑 GTA VI 的故事模式存档，不需要安装。
- 格式说明：[NATIVES.txt](https://vicehook.com/NATIVES.txt.html)（GTA VI 的原生函数和脚本虚拟机）、
  [RPF9 归档](https://vicehook.com/vicerpf/FORMAT.txt.html)和
  [存档文件](https://vicehook.com/save-editor/FORMAT.txt.html)

如果 ViceHook 对你有用，[点个星](https://github.com/0x000NULL/vicehook/stargazers)可以帮助其他玩家找到它。

## 致谢

- letilav0：VISE 的插件头文件，以及它为 ScriptHook VI 插件写的头文件。ViceHook 运行这两种插件的宿主据此编写（MIT）。
- ACDevkit：darner 支持（#3）；读取 larp 的 SDL 3 手柄和 `getPadState`（#6，并入 0.6.0）；`getHookKey`、`setHookKey`、
  `requestPluginReload`、`setPerfLog` 和 `ViceHook.ini` 格式，从 Kerosene 的 ViceHook 构建移植到 0.9.1；来自同一构建的覆盖层
  工作（没有所有者窗口、游戏没有被遮挡时照常显示、按各显示器的 DPI、不被缩放程序捕获、只重绘一部分），以及 XInput 错开重试和版本信息
  （#51 至 #54，0.10.0）；可选的 `xinput1_4.dll` 加载器（0.11.0）。
- XandarNull：在 Wine 的 X11 驱动下，让覆盖层显示在无边框全屏的游戏之上（#60，0.10.1）。
- DeVerino-DVR：找到了菜单打开时游戏变灰、显示“未响应”的原因（Kerosene issue #47）。
- NicolaiVdS：`getFlowState`、`setFlowRunning`、`getFlowActiveNodes`、`keyToText`、`unloadHandlerRegister`、
  `getTextWidth`、`nativeWatch`、手机磁贴和 examples/phone-app、地图标记、生成的人物可见、追踪器的指针单元和研究笔记
  （#24 至 #30、#45 至 #47、#49、#50；0.10.0）。
- Kabosune：`flow jump` 的警告（#21）、“给予全部武器”问题的原因和修复（#43）、examples/position-recorder（#44）；0.10.0。
- afkarxyz：可选的预览图片及其图片包（#19，0.10.0），以及 #18 的报告。
- M-Rocchinotti：水上行走（#32，0.10.0）。
- ItsMK1：投降和逮捕的研究笔记（#22，0.10.0）。
- acuteflower：VODKA 作为测试过的层（#14）、`pluginsReload`、`getPluginCount`、`getPluginInfo`（#16），以及实时读取
  ViceMenu.ini（#17）；0.9.0。
- Cosatal（Leonida Undead）：`ViceHookOnLoad` 的名称和调用时机（ssyst3mfr/leonida-undead#4，0.9.1）。
- Woovie：在 Direct2D 没有 DC 目标时用软件绘制，用于 Wine（#8，并入 0.6.0）。
- Geckomacabre：金钱、载具外观和移动的研究笔记（#10）。
- Gamen0ut：Lua 文档里的三个原生函数 id 和属性编号，来自 Gamen0ut 为 Kerosene 写的笔记。
- YorangSama：第一个简体中文翻译（#2），在 vicehook-zh 中继续。
- sdelectron：larp 下标记点崩溃的报告（#9）。

## 它是怎样做出来的

这里的大部分代码由 AI 编程代理编写。我定目标和规则，自己写一部分代码，并审查其余的部分。每个版本发布之前，我都会在游戏里测试。

## 许可证

ViceHook 的代码采用 MIT 许可证（[LICENSE](LICENSE)）。原生函数数据库和 `natives.h` 采用 CC BY 4.0。预览图片的读取代码来自
[Kerosene](https://github.com/ACDevkit/Kerosene)，并使用 Ahmet Dedeler 的
[bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs)。见 [NOTICE.md](NOTICE.md)。与 Rockstar Games、Take-Two、VIctory 或
Script Hook V 无关。
