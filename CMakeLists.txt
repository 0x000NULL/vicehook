cmake_minimum_required(VERSION 3.21)
project(ViceHook CXX C ASM_MASM)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook is x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)  # a target's files side by side; --parallel does targets
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

include(FetchContent)
FetchContent_Declare(minhook
  GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
  GIT_TAG 9fbd087432700d73fc571118d6a9697a36443d88)  # v1.3.3, by commit: a tag can be moved, and releases are attested
FetchContent_GetProperties(minhook)
if(NOT minhook_POPULATED)
  FetchContent_Populate(minhook)  # v1.3.3 has no CMake build of its own
endif()
add_library(minhook STATIC
  ${minhook_SOURCE_DIR}/src/buffer.c ${minhook_SOURCE_DIR}/src/hook.c ${minhook_SOURCE_DIR}/src/trampoline.c
  ${minhook_SOURCE_DIR}/src/hde/hde64.c)
target_include_directories(minhook PUBLIC ${minhook_SOURCE_DIR}/include)

# Lua 5.4 for ViceMenu's Lua mods (docs/lua-api.md). Source only, built here; nothing extra to ship.
FetchContent_Declare(lua
  URL https://www.lua.org/ftp/lua-5.4.7.tar.gz
  URL_HASH SHA256=9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30)
FetchContent_GetProperties(lua)
if(NOT lua_POPULATED)
  FetchContent_Populate(lua)
endif()
set(LUA_SOURCES lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable
  ltm lundump lvm lzio lauxlib lbaselib lcorolib ldblib liolib lmathlib loadlib loslib lstrlib ltablib lutf8lib linit)
list(TRANSFORM LUA_SOURCES PREPEND ${lua_SOURCE_DIR}/src/)
list(TRANSFORM LUA_SOURCES APPEND .c)
# Compiled as C++, so a Lua error unwinds through ViceMenu's C++ frames with their destructors.
set_source_files_properties(${LUA_SOURCES} ${lua_SOURCE_DIR}/src/lua.c PROPERTIES LANGUAGE CXX)
add_library(lua54 STATIC ${LUA_SOURCES})
target_include_directories(lua54 PUBLIC ${lua_SOURCE_DIR}/src)
# The stock interpreter, source unchanged, to run a mod's offline tests (template-lua/README.md): build/Release/lua.exe
add_executable(lua ${LUA_SOURCES} ${lua_SOURCE_DIR}/src/lua.c)

# The version info Windows shows for ViceHook.dll, ViceMenu.asi and the loader (src/versioninfo.rch): the version is read from
# kHookVersion in src/core.cpp, the one place it is set, into build/generated/vh_version.h.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/src/core.cpp VH_VERSION_LINE
  REGEX "^constexpr uint32_t kHookVersion = 0x[0-9A-Fa-f]+")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/core.cpp)  # a version bump reconfigures by itself
if(NOT VH_VERSION_LINE MATCHES "= 0x([0-9A-Fa-f][0-9A-Fa-f])([0-9A-Fa-f][0-9A-Fa-f])([0-9A-Fa-f][0-9A-Fa-f])([^0-9A-Fa-f]|$)")
  message(FATAL_ERROR "src/core.cpp: no 'constexpr uint32_t kHookVersion = 0xMMmmpp;' line to take the version from")
endif()
math(EXPR VH_VERSION_MAJOR "0x${CMAKE_MATCH_1}" OUTPUT_FORMAT DECIMAL)
math(EXPR VH_VERSION_MINOR "0x${CMAKE_MATCH_2}" OUTPUT_FORMAT DECIMAL)
math(EXPR VH_VERSION_PATCH "0x${CMAKE_MATCH_3}" OUTPUT_FORMAT DECIMAL)
configure_file(src/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/vh_version.h @ONLY)
# The hash of src/module.h, which a module file must share with ViceHook.dll (src/modules.cpp). Line ends are left out, so
# every checkout makes the same one.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/module.h)
file(READ src/module.h VH_MODULE_HEADER)
string(REPLACE "\r" "" VH_MODULE_HEADER "${VH_MODULE_HEADER}")
string(SHA256 VH_MODULE_HASH "${VH_MODULE_HEADER}")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/vh_modhash.h CONTENT "#define VH_MODULE_HASH \"@VH_MODULE_HASH@\"\n" @ONLY)
# menu/vh.lua (the parts of vh written in Lua: vh.ui, vh.settings) as bytes for menu/luahost.cpp, made again when it changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS menu/vh.lua)
file(READ menu/vh.lua VH_LUA_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," VH_LUA_HEX "${VH_LUA_HEX}")
# lang/*.txt (ViceMenu's languages) the same way, as one list for menu/menu.cpp
file(GLOB VH_LANG_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lang/*.txt)
set(VH_LANGS "// Made by CMakeLists.txt from lang/*.txt. Do not edit.\n")
set(VH_LANG_LIST "")
set(VH_LANG_N 0)
foreach(f ${VH_LANG_FILES})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${f})
  file(READ ${f} hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
  string(APPEND VH_LANGS "static const unsigned char kLang${VH_LANG_N}[] = {${hex}0};\n")
  string(APPEND VH_LANG_LIST "reinterpret_cast<const char*>(kLang${VH_LANG_N}), ")
  math(EXPR VH_LANG_N "${VH_LANG_N} + 1")
endforeach()
string(APPEND VH_LANGS "static const char* const kShippedLangs[] = {${VH_LANG_LIST}nullptr};\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/vh_langs.h "${VH_LANGS}")
# menu/mods/<id>/ (Lua mods built into ViceMenu: manifest.ini and main.lua each) the same way, for menu/menu.cpp
set(VH_BUILTINS "// Made by CMakeLists.txt from menu/mods/. Do not edit.\n")
set(VH_BUILTIN_LIST "")
foreach(id time)
  foreach(part manifest main)
    if(part STREQUAL "manifest")
      set(f ${CMAKE_CURRENT_SOURCE_DIR}/menu/mods/${id}/manifest.ini)
    else()
      set(f ${CMAKE_CURRENT_SOURCE_DIR}/menu/mods/${id}/main.lua)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${f})
    file(READ ${f} hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    string(APPEND VH_BUILTINS "static const unsigned char kBuiltin_${id}_${part}[] = {${hex}0};\n")
  endforeach()
  string(APPEND VH_BUILTIN_LIST "{\"${id}\", reinterpret_cast<const char*>(kBuiltin_${id}_manifest), reinterpret_cast<const char*>(kBuiltin_${id}_main)}, ")
endforeach()
string(APPEND VH_BUILTINS "struct BuiltinMod { const char* id; const char* manifest; const char* main; };\n")
string(APPEND VH_BUILTINS "static const BuiltinMod kBuiltinMods[] = {${VH_BUILTIN_LIST}};\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/vh_builtins.h "${VH_BUILTINS}")
# lua/lib/*.lua (the libraries require() finds without a file, such as mission) the same way, beside vh.lua
file(GLOB VH_LIB_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lua/lib/*.lua)
set(VH_LIBS "")
set(VH_LIB_LIST "")
foreach(f ${VH_LIB_FILES})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${f})
  get_filename_component(id ${f} NAME_WE)
  file(READ ${f} hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
  string(APPEND VH_LIBS "static const unsigned char kLib_${id}[] = {${hex}0};\n")
  string(APPEND VH_LIB_LIST "{\"${id}\", reinterpret_cast<const char*>(kLib_${id}), sizeof(kLib_${id}) - 1}, ")
endforeach()
string(APPEND VH_LIBS "struct BuiltinLib { const char* name; const char* text; size_t size; };\n")
string(APPEND VH_LIBS "static const BuiltinLib kBuiltinLibs[] = {${VH_LIB_LIST}};\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/vh_lua.h "// Made by CMakeLists.txt from menu/vh.lua and lua/lib. Do not edit.\nstatic const char kVhLua[] = {${VH_LUA_HEX}0};\n${VH_LIBS}")

# Compile the read-only UI texture decoder once for the overlay and its tests.
add_library(gamepictures STATIC src/ttpf.cpp)

# The loader: ViceHook.dll (+ ViceHook.lib, the import library plugins link to)
add_library(ViceHook SHARED src/core.cpp src/loadreport.cpp src/events.cpp src/menuapi.cpp src/hooks.cpp src/modfiles.cpp src/crash.cpp src/modguard.cpp src/culprit.cpp src/pipe.cpp src/overlay.cpp src/console.cpp src/bundle.cpp src/rpfmods.cpp src/trace.cpp src/input.cpp src/hidpad.cpp src/spawn.cpp src/route.cpp src/radio.cpp src/flow.cpp src/patterns.cpp src/vehparts.cpp src/gamefields.cpp src/keyclaims.cpp src/entityowners.cpp src/visehost.cpp src/visedraw.cpp src/shvihost.cpp src/audio.cpp src/present.cpp src/textlabel.cpp src/pause.cpp src/textures.cpp src/pose.cpp src/tickcall.cpp src/camview.cpp src/raycast.cpp src/weaponstats.cpp src/iteminfo.cpp src/awards.cpp src/costs.cpp src/heatfields.cpp src/wheels.cpp src/pedal.cpp src/speech.cpp src/gravity.cpp src/ammo.cpp src/peddress.cpp src/plate.cpp src/platemod.cpp src/modules.cpp src/updates.cpp src/picture.cpp src/catalog.cpp src/gameatlas.cpp src/thumbs.cpp src/handling.cpp src/animscene.cpp src/savebackup.cpp src/gamestate.cpp src/addoncars.cpp src/addonpeds.cpp src/addonnames.cpp
  src/version.rc)
target_include_directories(ViceHook PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(ViceHook PRIVATE minhook psapi gamepictures delayimp)
# Loaded at first use, not with ViceHook: frame generation mods stand in for these beside the layer's program. The loader
# loads ViceHook with its own folder in the program's place, so a plain import got Windows' copy, and a mod's copy never loaded.
# src/sysdelay.h has the helper take Windows' own copies.
target_link_options(ViceHook PRIVATE /DELAYLOAD:version.dll /DELAYLOAD:winhttp.dll)
target_compile_options(ViceHook PRIVATE /W4 /EHa)
# Its build (getHookBuild, the first line of ViceHook.log): the commit (--exclude=*: never a tag, which the release
# workflow builds from), and "release" only when tools/release.ps1 configures with -DVICEHOOK_RELEASE=ON (then OFF).
# shortcut: taken when CMake configures, so a build after a later commit or edit names the old one until CMake
# configures again; release.ps1 always does. Move it to a build step if dev builds are handed out.
option(VICEHOOK_RELEASE "Name ViceHook.dll a release build (tools/release.ps1 sets it)" OFF)
# Only when this folder is the top of its own checkout: git walks up to any repository around a tree that has none (a
# copy vendored into another project, a source zip unpacked inside a checkout), whose commit isn't ViceHook's.
execute_process(COMMAND git rev-parse --show-prefix WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  RESULT_VARIABLE VH_GIT OUTPUT_VARIABLE VH_PREFIX OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(VH_GIT EQUAL 0 AND VH_PREFIX STREQUAL "")
  execute_process(COMMAND git describe --always --dirty --exclude=* WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE VH_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT VH_COMMIT)
  set(VH_COMMIT unknown)  # no git, or not ViceHook's own checkout
endif()
target_compile_definitions(ViceHook PRIVATE VH_COMMIT="${VH_COMMIT}")
if(VICEHOOK_RELEASE)
  target_compile_definitions(ViceHook PRIVATE VH_RELEASE=1)
endif()

# The optional loader (loader/LOADER.md), shipped as a file of its own, never in the main zip: xinput1_4.dll beside a
# layer's program with no mods loader of its own hands every XInput call on to the system's and loads ViceHook.dll
# from the mods folder (loader/xinput1_4.cpp; VODKA: only the mods folder beside vodka.exe). Kerosene ships it too.
# Built to build/loader/<config>/, not build/Release: the test exes there load xinput1_4.dll by name and would get it.
# The conformance plugin (sdk/conformance): every export of sdk/abi/exports.txt there, and a set of them behaving.
# A release asset of its own, for forks and other copies of the interface to run.
add_library(ViceHookConformance SHARED sdk/conformance/conformance.cpp)
set_target_properties(ViceHookConformance PROPERTIES SUFFIX ".asi")

# The loaders (xinput1_4 and the four proxies below) are built without the C runtime: they call a handful of Win32
# functions and nothing else, so the DLL imports only those (the static runtime added about 80 imports they never
# call). /GS- because the cookie comes from the runtime; /Zl and /NODEFAULTLIB keep it out; the entry point is DllMain
# itself. Debug keeps the runtime, as its checks (/RTC1) need it.
function(vh_no_crt target)
  target_compile_options(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/Zl> $<$<NOT:$<CONFIG:Debug>>:/GS->)
  target_compile_definitions(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:VH_NO_CRT>)
  target_link_options(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/NODEFAULTLIB> $<$<NOT:$<CONFIG:Debug>>:/ENTRY:DllMain>
                      $<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>)
endfunction()

add_library(ViceHookLoader SHARED loader/xinput1_4.cpp loader/xinput1_4.def loader/xinput1_4.rc)
vh_no_crt(ViceHookLoader)
target_include_directories(ViceHookLoader PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
set_target_properties(ViceHookLoader PROPERTIES OUTPUT_NAME xinput1_4  # $<CONFIG>: no second per-config folder
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader/$<CONFIG> ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader/$<CONFIG>)
target_compile_options(ViceHookLoader PRIVATE /W4)
# The Kelvaroq adapter (loader/kelvaroq.cpp): a script hook Kelvaroq calls, which loads ViceHook.dll beside it
add_library(ViceHookKelvaroq SHARED loader/kelvaroq.cpp)
target_compile_options(ViceHookKelvaroq PRIVATE /W4)
add_executable(kelvaroqtest tests/kelvaroqtest.cpp)
add_executable(coroqtest tests/coroqtest.cpp)  # ViceHook.dll's own export for the Coroq launcher (src/core.cpp)
# The game found by its native handlers (src/core.cpp, findUnnamedGame), and a module of 64 MB with such handlers
add_executable(unnamedtest tests/unnamedtest.cpp)
add_library(bigmodule SHARED tests/bigmodule.cpp tests/bighandlers.asm)
# The proxy loaders (loader/proxy.cpp): the same, under the names other programs import. loader/gen is written by
# tools/loadergen.py.
foreach(proxy version winmm dinput8 dxgi)
  # Its version info names ViceHook, not Microsoft: it stands in for the system DLL of its name and says so
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/proxy_${proxy}.rc
    "#define VH_FILE_DESCRIPTION \"ViceHook loader: loads ViceHook.dll and passes calls on to the DLL it stands in front of\"\n"
    "#define VH_INTERNAL_NAME \"ViceHookLoader\"\n#define VH_ORIGINAL_FILENAME \"${proxy}.dll\"\n"
    "#include \"${CMAKE_SOURCE_DIR}/src/versioninfo.rch\"\n")
  add_library(ViceHookLoader_${proxy} SHARED loader/proxy.cpp ${CMAKE_CURRENT_BINARY_DIR}/generated/proxy_${proxy}.rc
              loader/gen/${proxy}.asm loader/gen/${proxy}.def)
  target_include_directories(ViceHookLoader_${proxy} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
  target_compile_definitions(ViceHookLoader_${proxy} PRIVATE PROXY_NAME=L"${proxy}" PROXY_INC="gen/${proxy}.inc")
  set_target_properties(ViceHookLoader_${proxy} PROPERTIES OUTPUT_NAME ${proxy}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader/$<CONFIG> ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader/$<CONFIG>/${proxy})
  target_compile_options(ViceHookLoader_${proxy} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4>)
  vh_no_crt(ViceHookLoader_${proxy})
endforeach()

# The bundled cheat menu: ViceMenu.asi
add_library(ViceMenu SHARED menu/menu.cpp menu/luahost.cpp menu/version.rc)
target_include_directories(ViceMenu PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
# ViceHook.dll is delay-loaded: under an older ViceHook.dll, or another project's build, ViceMenu still loads and says
# what that DLL lacks (menu.cpp, DllMain). A plain import fails the load with Windows error 127, and nothing shows in game.
target_link_libraries(ViceMenu PRIVATE ViceHook lua54 gamepictures delayimp)  # gamepictures: the zip reader's inflate
target_link_options(ViceMenu PRIVATE /DELAYLOAD:ViceHook.dll /DELAYLOAD:winhttp.dll)  # winhttp: as for ViceHook above
set_target_properties(ViceMenu PROPERTIES SUFFIX ".asi")
target_compile_options(ViceMenu PRIVATE /W4 /bigobj /utf-8)  # /utf-8: the zh-CN strings
target_compile_definitions(ViceMenu PRIVATE _CRT_SECURE_NO_WARNINGS)

# ViceLua.asi: Lua mods without ViceMenu (lua/vicelua.cpp), with ViceMenu's host; it stands aside when ViceMenu.asi
# is loaded. A plain import: beside a ViceHook.dll that lacks an export it needs, Windows doesn't load it at all.
add_library(ViceLua SHARED lua/vicelua.cpp menu/luahost.cpp)
target_include_directories(ViceLua PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(ViceLua PRIVATE ViceHook lua54)
set_target_properties(ViceLua PROPERTIES SUFFIX ".asi")
target_compile_options(ViceLua PRIVATE /W4 /bigobj /utf-8)
target_compile_definitions(ViceLua PRIVATE _CRT_SECURE_NO_WARNINGS)

# ViceModSdk.asi: mods built on gta6-mod-sdk's C ABI (KillianG/gta6-mod-sdk, MIT; sdk/compat/victory), from
# mods\gta6-mod-sdk\ (modsdk/modsdk.cpp). It stands aside when gta6-mod-sdk.dll is loaded.
add_library(ViceModSdk SHARED modsdk/modsdk.cpp)
target_link_libraries(ViceModSdk PRIVATE ViceHook)
set_target_properties(ViceModSdk PROPERTIES SUFFIX ".asi")
target_compile_options(ViceModSdk PRIVATE /W4 /utf-8)
target_compile_definitions(ViceModSdk PRIVATE _CRT_SECURE_NO_WARNINGS)

# QuickJS (quickjs-ng, MIT) for JavaScript scripts: the engine only, no qjs program or its libc module.
FetchContent_Declare(quickjs
  URL https://github.com/quickjs-ng/quickjs/archive/refs/tags/v0.18.0.tar.gz
  URL_HASH SHA256=28bcd89aa3683fd2a946537e5ce3f11cc46b5cbf3383c7561aaef3df5ff9f1dd)
FetchContent_GetProperties(quickjs)
if(NOT quickjs_POPULATED)
  FetchContent_Populate(quickjs)
endif()
set(QJS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(${quickjs_SOURCE_DIR} ${quickjs_BINARY_DIR} EXCLUDE_FROM_ALL)
# ViceJS.asi: JavaScript scripts in mods\js\ (js/vicejs.cpp), with menu/luanatives.h's native table.
add_library(ViceJS SHARED js/vicejs.cpp)
target_link_libraries(ViceJS PRIVATE ViceHook qjs)
set_target_properties(ViceJS PROPERTIES SUFFIX ".asi")
target_compile_options(ViceJS PRIVATE /W4 /utf-8)
target_compile_definitions(ViceJS PRIVATE _CRT_SECURE_NO_WARNINGS)
add_executable(jstest tests/jstest.cpp)
add_dependencies(jstest netvh ViceJS)

# ViceHook.NET.asi: C# scripts on .NET 8 (dotnet/host.cpp), with its managed half dotnet/ViceHook.NET published into
# build/Release/dotnet. The .NET SDK's static nethost finds the installed runtime.
file(GLOB VH_NETHOST_DIRS "$ENV{ProgramFiles}/dotnet/packs/Microsoft.NETCore.App.Host.win-x64/8.*/runtimes/win-x64/native")
list(GET VH_NETHOST_DIRS 0 VH_NETHOST_DIR)
add_library(ViceHookNET SHARED dotnet/host.cpp)
target_include_directories(ViceHookNET PRIVATE ${VH_NETHOST_DIR})
target_compile_definitions(ViceHookNET PRIVATE NETHOST_USE_AS_STATIC _CRT_SECURE_NO_WARNINGS)
target_link_libraries(ViceHookNET PRIVATE ViceHook ${VH_NETHOST_DIR}/libnethost.lib)
set_target_properties(ViceHookNET PROPERTIES OUTPUT_NAME "ViceHook.NET" SUFFIX ".asi")
# libnethost.lib is built with the static release CRT, so this target uses it in Debug too (a Debug build otherwise
# fails to link it: _ITERATOR_DEBUG_LEVEL and RuntimeLibrary mismatch).
set_target_properties(ViceHookNET PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
target_compile_definitions(ViceHookNET PRIVATE _ITERATOR_DEBUG_LEVEL=0)
target_compile_options(ViceHookNET PRIVATE /W4 /utf-8)
add_custom_target(ViceHookNETManaged ALL
  COMMAND dotnet publish ${CMAKE_SOURCE_DIR}/dotnet/ViceHook.NET/ViceHook.NET.csproj -c Release --nologo -v q
          "-p:PublishDir=${CMAKE_BINARY_DIR}/Release/dotnet/"
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/dotnet/ViceHook.NET)
add_dependencies(ViceHookNET ViceHookNETManaged)

# Luau (luau-lang/luau, MIT) for VISE's Luau scripts (row L3): its VM and compiler, built here, nothing else of it.
FetchContent_Declare(luau
  URL https://github.com/luau-lang/luau/archive/refs/tags/0.750.tar.gz
  URL_HASH SHA256=a9606cd79527923a1c9fb05678e81bee8fa4b3acc7e15085b965ebfbec2bf99c)
FetchContent_GetProperties(luau)
if(NOT luau_POPULATED)
  FetchContent_Populate(luau)
endif()
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${luau_SOURCE_DIR} ${luau_BINARY_DIR} EXCLUDE_FROM_ALL)
# ViceLuau.asi: VISE's .luau scripts in scripts\ (lua/luauhost.cpp). Its own DLL: Luau and Lua 5.4 share C names.
add_library(ViceLuau SHARED lua/viceluau.cpp lua/luauhost.cpp)
target_link_libraries(ViceLuau PRIVATE ViceHook Luau.VM Luau.Compiler)
set_target_properties(ViceLuau PROPERTIES SUFFIX ".asi")
target_compile_options(ViceLuau PRIVATE /W4 /bigobj /utf-8)
target_compile_definitions(ViceLuau PRIVATE _CRT_SECURE_NO_WARNINGS)
# The Luau host without the game: build/Release/luautest.exe [folder of .luau scripts to load]
add_executable(luautest tests/luautest.cpp lua/luauhost.cpp)
target_link_libraries(luautest PRIVATE Luau.VM Luau.Compiler)
target_compile_options(luautest PRIVATE /W4 /bigobj /utf-8)
target_compile_definitions(luautest PRIVATE _CRT_SECURE_NO_WARNINGS)

# Release zip layout: bin/ (drop-in files) and SDK/ (headers + import library)
install(TARGETS ViceHook RUNTIME DESTINATION bin ARCHIVE DESTINATION SDK/lib)
install(TARGETS ViceMenu RUNTIME DESTINATION bin)
install(TARGETS ViceLua RUNTIME DESTINATION bin)
install(TARGETS ViceLuau RUNTIME DESTINATION bin)
install(TARGETS ViceModSdk RUNTIME DESTINATION bin)
install(TARGETS ViceJS RUNTIME DESTINATION bin)
install(FILES js/types/vh.d.ts DESTINATION SDK/js)
install(DIRECTORY sdk/inc/ DESTINATION SDK/inc)
install(DIRECTORY sdk/sim/ DESTINATION SDK/sim)
install(FILES README.md CHANGELOG.md LICENSE NOTICE.md STABILITY.md DESTINATION .)
# The manual the README links to, under the same docs/ paths
install(FILES docs/INSTALL.md docs/TROUBLESHOOTING.md docs/lua-api.md docs/VICEMENU.md docs/CONSOLE.md docs/PLUGINS.md docs/SHIPPING.md docs/BUILDING.md
              docs/TEST-LOG.md docs/COMPAT.md docs/NEW-BUILD.md docs/LAUNCHERS.md docs/luau.md docs/rust.md docs/csharp.md
              docs/javascript.md docs/cookbook.md docs/PACKAGE.md docs/NATIVE-NAMES.md docs/SPAWNING.md docs/PAINT.md DESTINATION docs)
install(DIRECTORY docs/porting/ DESTINATION docs/porting FILES_MATCHING PATTERN "*.md")
install(DIRECTORY docs/wiki/ DESTINATION docs/wiki FILES_MATCHING PATTERN "*.md")
install(FILES installer/install.ps1 installer/install.bat installer/install.sh DESTINATION .)  # finds each layer's mods folder
# vh (tools/vh.ps1, docs/vh.md): new, test, package and deploy a mod, with the templates vh new copies
install(FILES tools/vh.ps1 tools/vh.bat DESTINATION .)
# the Lua that vh test runs a Lua mod's tests with, so a new modder downloads nothing else (its licence: NOTICE.md)
install(TARGETS lua RUNTIME DESTINATION .)
install(FILES docs/vh.md docs/lua-api.md DESTINATION docs)  # vh.md and the README link to docs/lua-api.md
install(DIRECTORY template-lua/ DESTINATION templates/lua PATTERN dist EXCLUDE PATTERN build EXCLUDE)
install(DIRECTORY template/ DESTINATION templates/cpp PATTERN build EXCLUDE)
install(DIRECTORY template-rust/ DESTINATION templates/rust PATTERN target EXCLUDE PATTERN Cargo.lock EXCLUDE)
install(FILES examples/js/spawn-car.js DESTINATION templates/js)
install(FILES examples/csharp/SpawnCar.cs DESTINATION templates/cs)
# The loader stays out of this zip: install.ps1 copies every .dll in bin\ into each mods folder, and a layer that loads
# mods itself must not get it. Last, so it sees everything installed above.
install(CODE [[
  file(GLOB_RECURSE vh_loader "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/xinput1_4.dll")
  if(vh_loader)
    message(FATAL_ERROR "${vh_loader}: the loader must not be in the main release; it ships as a file of its own")
  endif()
]])

# ViceHook's sources without core.cpp, which each of these tests includes itself: compiled once for selftest, reloadtest,
# visetest and shvitest. A new src/*.cpp goes here and in ViceHook above, which compiles its own with the shipped flags.
add_library(vhsrc OBJECT src/loadreport.cpp src/events.cpp src/menuapi.cpp src/hooks.cpp src/modfiles.cpp src/crash.cpp src/modguard.cpp src/culprit.cpp src/pipe.cpp src/overlay.cpp src/console.cpp src/bundle.cpp src/rpfmods.cpp src/trace.cpp src/input.cpp src/hidpad.cpp src/spawn.cpp src/route.cpp src/radio.cpp src/flow.cpp src/patterns.cpp src/vehparts.cpp src/gamefields.cpp src/keyclaims.cpp src/entityowners.cpp src/visehost.cpp src/visedraw.cpp src/shvihost.cpp src/audio.cpp src/present.cpp src/textlabel.cpp src/pause.cpp src/textures.cpp src/pose.cpp src/tickcall.cpp src/camview.cpp src/raycast.cpp src/weaponstats.cpp src/iteminfo.cpp src/awards.cpp src/costs.cpp src/heatfields.cpp src/wheels.cpp src/pedal.cpp src/speech.cpp src/gravity.cpp src/ammo.cpp src/peddress.cpp src/handling.cpp src/animscene.cpp src/plate.cpp src/platemod.cpp src/modules.cpp src/updates.cpp src/picture.cpp src/catalog.cpp src/thumbs.cpp src/gameatlas.cpp src/savebackup.cpp src/gamestate.cpp src/addoncars.cpp src/addonpeds.cpp src/addonnames.cpp)
target_link_libraries(vhsrc PUBLIC minhook psapi gamepictures)
target_compile_options(vhsrc PUBLIC /EHa)
target_include_directories(vhsrc PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)

# Offline check against a game dump: build/Release/selftest.exe <game_scarlett_master.exe>
# (without an argument: the console's argument parser only)
add_executable(selftest tests/selftest.cpp)
target_link_libraries(selftest PRIVATE vhsrc)

# Plugin loading and hot reload with a stand-in plugin: build/Release/reloadtest.exe build/Release/testplugin.asi
# The SDK header as plain C (tests/capi.c): it compiles as C11 and links against ViceHook.lib. Built, never run.
add_library(capi SHARED tests/capi.c)
set_target_properties(capi PROPERTIES SUFFIX ".asi" C_STANDARD 11 C_STANDARD_REQUIRED ON)
target_link_libraries(capi PRIVATE ViceHook)
add_library(testplugin SHARED tests/testplugin.cpp)
# Plugins for ViceMenu's in-game self-test (part lua2): slow, faulting, crashing on request (tests/gameplug.cpp)
foreach(kind slow fault crash)
  add_library(vh-${kind} SHARED tests/gameplug.cpp)
  string(TOUPPER ${kind} KIND)
  target_compile_definitions(vh-${kind} PRIVATE GAMEPLUG_${KIND})
  target_link_libraries(vh-${kind} PRIVATE ViceHook)
  set_target_properties(vh-${kind} PROPERTIES SUFFIX ".asi")
endforeach()
# Adds menu pages and swaps them, with ViceMenu loaded beside it, for tests/pluginpages.py. Never in the zip.
add_library(pluginpages SHARED tests/pluginpages.cpp)
target_link_libraries(pluginpages PRIVATE ViceHook)
set_target_properties(pluginpages PROPERTIES SUFFIX ".asi")
# Gives models' 64-bit keys to the natives, for tests/modelkeys.py and for a run in the game. Never in the zip.
add_library(modelkeys SHARED tests/modelkeys.cpp)
target_link_libraries(modelkeys PRIVATE ViceHook)
set_target_properties(modelkeys PROPERTIES SUFFIX ".asi")
target_compile_options(modelkeys PRIVATE /W4 /utf-8)
target_compile_definitions(modelkeys PRIVATE _CRT_SECURE_NO_WARNINGS)
# A plugin that leaves a thread of its own running, for a run in the game (B109). Never in the zip.
add_library(leftthread SHARED tests/leftthread.cpp)
target_link_libraries(leftthread PRIVATE ViceHook)
set_target_properties(leftthread PROPERTIES OUTPUT_NAME zz-left SUFFIX ".asi")
target_compile_options(leftthread PRIVATE /W4 /utf-8)
# ViceHook's in-game self-test without a menu (tests/vhtest.cpp), for runs without ViceMenu. Never in the zip.
# vhsim, the plugin simulator, in build/vhsim: built here against this commit's headers (sdk/sim/README.md)
add_subdirectory(sdk/sim)
add_library(ViceHookTest SHARED tests/vhtest.cpp)
target_link_libraries(ViceHookTest PRIVATE ViceHook)
set_target_properties(ViceHookTest PROPERTIES SUFFIX ".asi")
target_compile_options(ViceHookTest PRIVATE /W4 /utf-8)
target_compile_definitions(ViceHookTest PRIVATE _CRT_SECURE_NO_WARNINGS)
# The phone app example's plugin, built here too so the part phoneapp can load it: build/extra-phoneapp/PhoneApp.asi (rt.ps1 -Extra)
add_library(PhoneAppExample SHARED examples/phone-app/src/plugin.cpp)
target_include_directories(PhoneAppExample PRIVATE sdk/inc)
target_link_libraries(PhoneAppExample PRIVATE ViceHook)
set_target_properties(PhoneAppExample PROPERTIES OUTPUT_NAME PhoneApp SUFFIX ".asi" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/extra-phoneapp"
                      RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/extra-phoneapp" RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/extra-phoneapp")
target_compile_definitions(PhoneAppExample PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(PhoneAppExample PRIVATE /W4 /WX /utf-8)
# The crash report in a child process that dies: build/Release/crashtest.exe build/Release/testplugin.asi
add_executable(crashtest tests/crashtest.cpp src/crash.cpp src/modguard.cpp src/culprit.cpp)
# The culprit search's halving (B67), no game and no Windows in it
add_executable(culprittest tests/culprittest.cpp src/culprit.cpp)
set_target_properties(testplugin PROPERTIES SUFFIX ".asi")
add_executable(reloadtest tests/reloadtest.cpp)
target_link_libraries(reloadtest PRIVATE vhsrc)
add_library(failstub SHARED tests/failstub.cpp)
set_target_properties(failstub PROPERTIES SUFFIX ".asi")
add_library(hookstub SHARED tests/hookstub.cpp)
set_target_properties(hookstub PROPERTIES SUFFIX ".asi")
# Its mods for VISE's plugins folder: a ViceHook mod, one with VISE's entry point and one with ScriptHook VI's (tests/viseplug.cpp)
foreach(plug viseplug viseplug_vise viseplug_shvi)
  add_library(${plug} SHARED tests/viseplug.cpp)
  target_link_libraries(${plug} PRIVATE ViceHook)
  set_target_properties(${plug} PROPERTIES SUFFIX ".asi")
endforeach()
target_compile_definitions(viseplug_vise PRIVATE VISEPLUG_VISE)
target_compile_definitions(viseplug_shvi PRIVATE VISEPLUG_SHVI)
add_dependencies(reloadtest testplugin failstub hookstub viseplug viseplug_vise viseplug_shvi fakehook_lean fakehook_vise)

# Module swaps (src/modules.cpp): build/Release/moduletest.exe build/extra-modules/ViceHookModuleTest. The same files are for
# the in-game part modplates (rt.ps1 -Extra build/extra-modules). Never in the zip.
function(module_file kind source)
  add_library(module-${kind} SHARED ${source})
  target_include_directories(module-${kind} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
  target_compile_definitions(module-${kind} PRIVATE VH_MODULE_FILE "VH_MODULE_BUILD=\"${kind}\"" ${ARGN})
  target_compile_options(module-${kind} PRIVATE /W4 /WX /utf-8 /EHa)
  set(to "${CMAKE_BINARY_DIR}/extra-modules/ViceHookModuleTest")
  set_target_properties(module-${kind} PROPERTIES OUTPUT_NAME ${kind} SUFFIX ".asi" RUNTIME_OUTPUT_DIRECTORY "${to}"
                        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${to}" RUNTIME_OUTPUT_DIRECTORY_DEBUG "${to}")
endfunction()
module_file(first src/platemod.cpp)
module_file(second src/platemod.cpp)
module_file(oldversion tests/platevariant.cpp VARIANT_VERSION)
module_file(othertable tests/platevariant.cpp VARIANT_TABLE)
module_file(faults tests/platevariant.cpp VARIANT_FAULTS)
module_file(testmodule tests/testmodule.cpp)
add_executable(moduletest tests/moduletest.cpp)
target_link_libraries(moduletest PRIVATE vhsrc)
add_dependencies(moduletest module-first module-second module-oldversion module-othertable module-faults module-testmodule)

# DLLs for its load report cases (tests/loadfix.cpp): fixchain needs fixneed, fixneed needs fixdep. fixhook is only there
# to link fixnew, as a newer ViceHook would be. The links below are in the order the files name their DLLs.
foreach(kind dep need chain hook new use task sys two)
  add_library(fix${kind} SHARED tests/loadfix.cpp)
  string(TOUPPER ${kind} KIND)
  target_compile_definitions(fix${kind} PRIVATE FIX_${KIND})
  # Not beside the test: Windows looks there too, and the DLL a case leaves out would be found
  set_target_properties(fix${kind} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/loadfix")
  add_dependencies(reloadtest fix${kind})
endforeach()
target_link_libraries(fixneed PRIVATE fixdep)
target_link_libraries(fixchain PRIVATE fixneed)
set_target_properties(fixhook PROPERTIES OUTPUT_NAME ViceHook ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/loadfix")
target_link_libraries(fixnew PRIVATE fixhook fixdep)
target_link_libraries(fixuse PRIVATE fixnew)
# By its name, as the reason needs one to show: the SDK's comctl32.lib asks for the function by its number
file(WRITE "${CMAKE_BINARY_DIR}/taskname.def" "LIBRARY COMCTL32.dll\nEXPORTS\n  TaskDialogIndirect\n")
add_custom_command(OUTPUT taskname.lib COMMAND "${CMAKE_AR}" /nologo /machine:x64 /def:taskname.def /out:taskname.lib)
add_custom_target(taskname DEPENDS taskname.lib)
add_dependencies(fixtask taskname)
target_link_libraries(fixtask PRIVATE "${CMAKE_BINARY_DIR}/taskname.lib" fixdep)
target_link_libraries(fixsys PRIVATE cabinet fixdep)
# By its path: by its name, CMake puts fixneed in front of it
target_link_libraries(fixtwo PRIVATE $<TARGET_LINKER_FILE:fixdep> fixneed)
add_dependencies(fixtwo fixdep)

# The C example plugin (examples/c/spawn-car.c): main.h alone, in C11
add_library(spawn-car-c SHARED examples/c/spawn-car.c)
target_include_directories(spawn-car-c PRIVATE sdk/inc)
target_link_libraries(spawn-car-c PRIVATE ViceHook)
set_target_properties(spawn-car-c PROPERTIES SUFFIX ".asi" C_STANDARD 11 C_STANDARD_REQUIRED ON)

# The VISE plugin host without the game: build/Release/visetest.exe build/Release/visestub.asi
add_library(visestubcore SHARED tests/visestubcore.cpp)
add_library(visestub SHARED tests/visestub.cpp)
set_target_properties(visestub PROPERTIES SUFFIX ".asi")
# The same plugin built for an older and for a newer interface than ours: the header with another minor version
file(READ sdk/compat/vise/vise.h VISE_H)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS sdk/compat/vise/vise.h)
foreach(minor 8 11)
  string(REGEX REPLACE "(#define VISE_ABI_MINOR) [0-9]+" "\\1 ${minor}" VISE_H_OTHER "${VISE_H}")
  file(CONFIGURE OUTPUT vise1${minor}/vise.h CONTENT "${VISE_H_OTHER}" @ONLY)
  add_library(visestub1${minor} SHARED tests/visestub.cpp)
  target_compile_definitions(visestub1${minor} PRIVATE VISE_HEADER="${CMAKE_CURRENT_BINARY_DIR}/vise1${minor}/vise.h")
  set_target_properties(visestub1${minor} PROPERTIES SUFFIX ".asi")
endforeach()
add_executable(visetest tests/visetest.cpp)
target_link_libraries(visetest PRIVATE vhsrc)
add_dependencies(visetest visestub visestub18 visestub111 visestubcore)
# The draw calls of that host in the game, for tests/shots/vise-*.json. Never in the zip.
add_library(visegame SHARED tests/visegame.cpp)
set_target_properties(visegame PROPERTIES SUFFIX ".asi")
add_library(shvistub SHARED tests/shvistub.cpp)
set_target_properties(shvistub PROPERTIES SUFFIX ".asi")
add_executable(shvitest tests/shvitest.cpp)
target_link_libraries(shvitest PRIVATE vhsrc)
add_dependencies(shvitest shvistub)

# The game's frame (src/present.cpp) on a WARP swap chain: presentRegister, the overlay in the frame, a resize
add_executable(presenttest tests/presenttest.cpp src/present.cpp)
# PlayStation pads' HID reports to XInput (src/hidpad.h): build/Release/hidpadtest.exe
add_executable(hidpadtest tests/hidpadtest.cpp)
target_link_libraries(presenttest PRIVATE minhook)
target_compile_options(presenttest PRIVATE /EHa)

# Spawning experiments in game (docs/SPAWNING.md): copy build/Release/SpawnLab.asi into the mods folder, then reload
add_library(SpawnLab SHARED tests/spawnlab.cpp)
target_link_libraries(SpawnLab PRIVATE ViceHook)
set_target_properties(SpawnLab PROPERTIES SUFFIX ".asi")

# ViceMenu's ini, key names and search (menu/settings.h): build/Release/settingstest.exe
add_executable(settingstest tests/settingstest.cpp)
target_compile_options(settingstest PRIVATE /W4)
target_link_libraries(settingstest PRIVATE gamepictures)  # the zip reader's inflate (menu/zipread.h)

# Renders a sample draw list (rects, text, an image, notifications) to overlaytest.png
add_executable(overlaytest tests/overlaytest.cpp menu/luahost.cpp)
target_include_directories(overlaytest PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(overlaytest PRIVATE lua54 gamepictures)
target_compile_options(overlaytest PRIVATE /EHa)

# The overlay's changed-part logic on its own (src/overlay_dirty.h), on random draw lists: build/Release/dirtytest.exe
add_executable(dirtytest tests/dirtytest.cpp)
# The table of changed bones and the counter of its free slots (src/bonetable.h, tests/bonecount.h): build/Release/bonetest.exe
add_executable(bonetest tests/bonetest.cpp)
target_compile_options(bonetest PRIVATE /W4 /EHsc /utf-8)

# Animated GIFs' frames and timing (src/overlay_anim.h) and font files' names (src/fontfile.h) on their own:
# build/Release/animtest.exe [font files]
add_executable(animtest tests/animtest.cpp)

# The game's glyphs and button icons drawn into one picture (src/gameatlas.h) from a movie made in the test; with the
# two game movies given, the real one to atlastest.png: build/Release/atlastest.exe [[game folder] fonts.gfx icons.gfx]
# It also checks the reader that gets those movies out of the game's archives (src/rpfread.h), on archives made in the test.
add_executable(atlastest tests/atlastest.cpp)
target_link_libraries(atlastest PRIVATE gamepictures)

# Native preview lookup and both overlay backends. An optional game folder enables the full catalog check.
# The vicerpf mod exports (src/rpfmods.cpp) against a stand-in vicerpf.exe: rpfmodtest build\Release\fakevicerpf.exe
add_executable(fakevicerpf tests/fakevicerpf.cpp)
add_executable(rpfmodtest tests/rpfmodtest.cpp src/rpfmods.cpp)
target_compile_options(rpfmodtest PRIVATE /EHsc /utf-8)
# catalogGet (src/catalog.cpp) against the same stand-in: catalogtest build\Release\fakevicerpf.exe
add_executable(catalogtest tests/catalogtest.cpp src/catalog.cpp src/addoncars.cpp src/addonpeds.cpp src/addonnames.cpp src/rpfmods.cpp src/thumbs.cpp)
target_link_libraries(catalogtest PRIVATE gamepictures minhook)
target_compile_options(catalogtest PRIVATE /EHsc /utf-8)
# The start-up copy of the saves (src/savebackup.cpp), on made-up folders in temp
add_executable(savebackuptest tests/savebackuptest.cpp src/savebackup.cpp)
target_compile_options(savebackuptest PRIVATE /W4 /EHsc /utf-8)
# glbthumb (src/glbthumb.h) on its own: thumbtest [model.glb]
add_executable(thumbtest tests/thumbtest.cpp)
target_compile_options(thumbtest PRIVATE /EHsc /utf-8)

add_executable(picturetest tests/picturetest.cpp)
target_link_libraries(picturetest PRIVATE gamepictures)
target_compile_options(picturetest PRIVATE /EHa /utf-8)

# Lua mods without the game (menu/luahost.cpp with a stand-in game): load, reload, a failing mod, the sandbox.
# build/Release/luatest.exe
add_executable(luatest tests/luatest.cpp menu/luahost.cpp)
target_include_directories(luatest PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(luatest PRIVATE lua54)
target_compile_options(luatest PRIVATE /W4 /utf-8)
target_compile_definitions(luatest PRIVATE _CRT_SECURE_NO_WARNINGS)

# ViceMenu under ViceHook 0.2.0's 19 exports (plus two test hooks, to run its script and press keys), under a DLL
# that isn't ViceHook, and with no ViceHook.dll: build/Release/oldhost.exe
# The stand-ins are not named ViceHook here (a second ViceHook.lib in build/Release would replace the real one):
# oldhost.exe copies each in as ViceHook.dll. oldhostvh_nolog lacks logLine as well. oldhostvh_vise has
# the exports of VISE's own ViceHook.dll; selftest loads it too. oldhostvh_other is another project's.
add_library(oldhostvh SHARED tests/oldhostvh.cpp)
add_library(oldhostvh_nolog SHARED tests/oldhostvh.cpp)
target_compile_definitions(oldhostvh_nolog PRIVATE OLDHOST_NO_LOGLINE)
add_library(oldhostvh_vise SHARED tests/oldhostvh.cpp)
target_compile_definitions(oldhostvh_vise PRIVATE OLDHOST_VISE)
add_library(oldhostvh_other SHARED tests/oldhostvh.cpp)
target_compile_definitions(oldhostvh_other PRIVATE OLDHOST_OTHER)
add_dependencies(selftest oldhostvh_vise)
add_executable(oldhost tests/oldhost.cpp)
# ViceModSdk.asi without the game, on a stand-in ViceHook.dll (copied in under that name, as oldhost does), with a
# test mod and one that faults: build/Release/modsdktest.exe
add_library(modsdkvh SHARED tests/modsdkvh.cpp)
add_library(modsdkmod SHARED tests/modsdkmod.cpp)
add_library(modsdkbad SHARED tests/modsdkmod.cpp)
target_compile_definitions(modsdkbad PRIVATE MODSDK_BAD)
add_library(modsdkgame SHARED tests/modsdkgame.cpp)  # the in-game check: put it in mods\gta6-mod-sdk\
add_executable(modsdktest tests/modsdktest.cpp)
# ViceHook.NET.asi without the game, on the same stand-in with each native logged: build/Release/nettest.exe
add_library(netvh SHARED tests/modsdkvh.cpp)
target_compile_definitions(netvh PRIVATE STANDIN_NATIVES)
add_executable(nettest tests/nettest.cpp)
add_dependencies(nettest netvh ViceHookNET)
add_dependencies(modsdktest modsdkvh modsdkmod modsdkbad ViceModSdk)
# The reverse: plugins built against 0.1.0's and 0.6.0's SDK (tests/oldsdk, copied from those tags) on the ViceHook.dll
# built here: build/Release/oldpluginhost.exe
foreach(old 0_1_0 0_6_0)
  add_library(oldplugin_${old} SHARED tests/oldplugin.cpp)
  string(REPLACE "_" "." dotted ${old})
  set_target_properties(oldplugin_${old} PROPERTIES SUFFIX ".asi")
  target_include_directories(oldplugin_${old} PRIVATE tests/oldsdk/${dotted})
  target_compile_definitions(oldplugin_${old} PRIVATE OLD_SDK_${old})
  target_link_libraries(oldplugin_${old} PRIVATE ViceHook)
endforeach()
add_executable(oldpluginhost tests/oldpluginhost.cpp)
add_dependencies(oldpluginhost ViceHook oldplugin_0_1_0 oldplugin_0_6_0)
target_compile_options(oldhost PRIVATE /W4)

# The installer against made-up mods folders, with these stand-ins for other projects' ViceHook.dll:
# powershell -NoProfile -ExecutionPolicy Bypass -File tests/installtest.ps1 build/Release
foreach(fake fork lean newer other vise)
  add_library(fakehook_${fake} SHARED tests/fakehook.c)
endforeach()
target_compile_definitions(fakehook_fork PRIVATE FAKE_VERSION=0x304 FAKE_KEROSENE FAKE_PADSTATE)
target_compile_definitions(fakehook_lean PRIVATE FAKE_VERSION=0x302 FAKE_PADSTATE)
target_compile_definitions(fakehook_newer PRIVATE FAKE_VERSION=0x7F0000)
target_compile_definitions(fakehook_other PRIVATE FAKE_OTHER)
target_compile_definitions(fakehook_vise PRIVATE FAKE_VERSION=0x600 FAKE_VISE)

# The loader with a host that imports xinput1_4.dll, as larp.exe does, and fakehook_lean as the stand-in ViceHook.dll:
# build/Release/loadertest.exe build/loader/Release/xinput1_4.dll build/Release/fakehook_lean.dll
add_executable(loaderhost tests/loaderhost.cpp)
target_link_libraries(loaderhost PRIVATE xinput)
target_compile_options(loaderhost PRIVATE /W4)
add_executable(loadertest tests/loadertest.cpp)
target_compile_options(loadertest PRIVATE /W4)
add_executable(proxyhost tests/proxyhost.cpp)
add_library(proxynext SHARED tests/proxynext.cpp)
add_dependencies(loadertest loaderhost ViceHookLoader fakehook_lean proxyhost proxynext
  ViceHookLoader_version ViceHookLoader_winmm ViceHookLoader_dinput8 ViceHookLoader_dxgi)

# ViceHook loaded before the game, as under VODKA and larp, with no game: build/Release/earlyhost.exe
# build/Release/ViceHook.dll [vise_core.dll]. CI also runs it on 0.26.0's ViceHook.dll, which must fail (#87).
add_executable(earlyhost tests/earlyhost.cpp)
target_compile_options(earlyhost PRIVATE /W4)
add_dependencies(earlyhost ViceHook testplugin)

# The site's native database page, build/natives.html: made again whenever the NativeDB or the script changes.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/natives.html
  COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/nativedb_page.py ${CMAKE_BINARY_DIR}/natives.html
  DEPENDS ${CMAKE_SOURCE_DIR}/data/natives-1794606036.json ${CMAKE_SOURCE_DIR}/tools/nativedb_page.py
  COMMENT "Native database page")
add_custom_target(nativedb_page ALL DEPENDS ${CMAKE_BINARY_DIR}/natives.html)
