# Installs or updates ViceHook in the mods folder of every layer on this PC: VIctory (and its forks), darner, larp
# and VODKA. Double-click install.bat, or run: powershell -ExecutionPolicy Bypass -File install.ps1
#
# It copies the .dll and .asi files from the bin folder beside it (ViceHook.dll, ViceMenu.asi) into each mods folder.
# An older vicerpf_mods.dll of ours there is replaced with the zip's (Update-ModLoaders). Nothing else in the folder
# is touched: ViceMenu.ini (your settings) and other mods stay. A layer that isn't
# installed is skipped. At the end it lists the folders it changed.
#
# The ViceHook.dll already in a folder is read (never loaded) and known by its SHA-256 or by its exports:
#   an older official ViceHook   replaced
#   another project's build      replaced (ACDevkit's fork, which Kerosene and others ship; a rebuild), naming the
#                                mod that probably put it there
#   a newer ViceHook             kept, and the ViceMenu.asi beside it too
#   not ViceHook at all          the folder is left as it is (another mod with the same file name)
#   another project's build,     the folder is left as it is: Leonida Undead needs that ViceHook.dll. A ZombieMode.asi
#   beside ZombieMode.asi        that knows getTextWidthFont runs on this one, so it is replaced there
#   VISE's own ViceHook.dll      the folder is left as it is: VISE runs its plugins (and its Kerosene) on it
# -Replace replaces those last four too. With VISE beside a layer's program (vise_core.dll), install.bat asks first.
# On larp, where the two were tested together, Enter installs ViceHook and N skips the layer. On any other layer Enter
# skips it and Y installs. A run that can't ask skips it. VISE's files are never touched. A replaced file that isn't an
# official build (an unknown ViceMenu.asi too) is first copied to the ViceHook-backup folder beside the mods folder, and left as it is when that copy can't be
# made. A file turned off in VODKA's launcher (<file>.disabled or <file>.off beside it) is not added again.
#
# Where it looks:
#   VIctory  %LOCALAPPDATA%\victory\mods (once the game has run under VIctory)
#   darner   %LOCALAPPDATA%\darner\mods, or %DARNER_HOME%\mods when darner.exe is in %DARNER_HOME% or in a folder right
#            in it
#   larp     %LOCALAPPDATA%\larp\mods, %LARP_MODS_DIR%, and the mods folders beside each larp.exe it finds and
#            beside its bin folder
#   VODKA    %LARP_MODS_DIR%, %LOCALAPPDATA%\VODKA\mods, the launcher's extra mods folder (in
#            %APPDATA%\app.skuza.vodka\launcher-config.json), and the mods folder beside each vodka.exe it finds
#            and beside the one AmericasLauncher builds or installs (its config.json says where)
#   others   ReVIctory, Bogdy's VIctory, Nerr, Kovak, MiniXS, EngineHook, Vodka-RDNA, CNF 2.0 (cnf.exe) and the builds
#            VILauncher makes: see Add-Runner and "The runners in AppData" below, and docs\INSTALL.md
# A runner that loads no mods, or that needs a step by hand first, is named with what to do. Nothing goes in it.
# larp and VODKA run the first ViceHook.dll in those folders, so of one larp's or VODKA's folders only those that
# already hold ViceHook (or a ViceMenu.ini) are updated; with none, a new install goes to the first larp loads, or to
# the one beside vodka.exe.
# The runners' programs are looked for on every fixed drive and in your user folder, up to -Depth folders deep (it can
# take a minute); one with no mods folder beside it (or beside its bin folder) is named, and nothing goes beside it.
#
# The menu: Kerosene (github.com/ACDevkit/Kerosene) by default, or ViceMenu, or none. A new install asks once (Enter
# picks Kerosene; -NoPrompt picks it without asking); -Menu Kerosene|ViceMenu|None picks for every folder. Without
# -Menu a folder that has ViceMenu.asi keeps ViceMenu (Lua mods' pages show only there), and one with Kerosene.asi gets
# the latest Kerosene. Kerosene is the latest full release on GitHub: its zip is checked against the release's
# SHA256SUMS file, and only Kerosene.asi and the Kerosene folder are copied (never its ViceHook.dll or xinput1_4.dll).
# One menu stays on: Kerosene turns ViceMenu off (ViceMenu.asi.off), ViceMenu turns Kerosene off (Kerosene.asi.off), and
# -Menu or an answer to the question turns the one you pick back on. With -NoPrompt a Kerosene you turned off stays off.
# When Kerosene can't be downloaded or checked, the Kerosene here stays; with none, ViceMenu is installed instead (one
# you turned off stays off, unless you picked a menu).
#
# Lua mods: install.bat -Mod <mod.zip>[,<other.zip>] puts each mod (a zip made by a mod's tools\package.ps1:
# every file under scripts/<id>/) into scripts\<id>\ of every mods folder, and nothing else. Files the mod saved
# there (its settings, a garage) stay; the mod's own files are replaced. A zip dropped on install.bat in Explorer (or
# several at once) goes in the same way.
#
# Mod packages (docs/PACKAGE.md): a zip with vicemod.json on top and up to three folders. -Mod installs it into every
# mods folder: asi\ files beside ViceHook (not checked by ViceHook: their SHA-256 is shown; a file turned off in
# VODKA's launcher stays off; a different file of the same name is backed up first), scripts\<id>\ as for a Lua mod,
# and data\ through vicerpf (vicerpf mod install, with vicerpf_mods.dll put beside it when missing). For data\ it needs
# vicerpf (-Vicerpf, else on PATH, else the newer of the one beside this script and the last installed release's; else it
# offers to download the release pinned below and checks its SHA-256), the game folder (-GameDir, asked once and remembered), and free space on the mods folder's drive
# (-MinFreeGB, 40 by default: a rebuild can write tens of GB). A package is refused while the game runs. What a
# package put in a folder is listed in ViceHook-mods\<id>.json there; -RemoveMod <id> takes it out again.
#
# What an install put in a folder is listed in ViceHook-installed.json there, with each file's SHA-256. When a file
# can't be copied after another of the same folder was (the game holds it), the ones already copied are put back as
# they were, so the folder keeps a pair that runs together.
#
# Options:
#   -Update                  download the latest release from GitHub, check its SHA-256 against the release's
#                            .sha256 file, and install that (-UpdateUrl <zip> for another zip, with <zip>.sha256)
#   -Uninstall               remove what this installer put in each folder (ViceHook-installed.json; before 0.12.0,
#                            the official builds there), turned-off files too. A file changed since is kept and stays
#                            listed; ViceMenu.ini and scripts\ are kept. A list that can't be read removes nothing
#   -Doctor                  check each folder and say what is wrong: a missing or unknown ViceHook.dll, a ViceMenu.asi
#                            from another release, a second ViceHook, the loader in a mods folder, files turned off,
#                            and a plugin whose manifest (<name>.manifest.ini) asks for an export, a newer ViceHook or
#                            a tool that isn't here
#   -ListFolders             only find the mods folders an install would go into and return them, one path each: nothing
#                            is written (vh deploy asks for them this way)
#   -Toggle <files>          turn these files off in each folder (<file>.off, as VODKA's launcher does), or back on
#   -Menu <name>             Kerosene, ViceMenu or None, for every folder (see above)
#   -Mod <zips>              install these Lua mods or mod packages instead of ViceHook (VISE's .vmod too)
#   -RemoveMod <ids>         remove these mod packages instead (a mod from the list too)
#   -ListMods                show the mod list (projects.ethanaldrich.net/vicehook/mods/): links to each author's own
#                            release, each entry approved, not checked by ViceHook
#   -FromList <ids>          install these mods from the list: each author's release is downloaded and must have the
#                            size and SHA-256 the list approved, then it goes in as -Mod would, or by the entry's copy
#                            rules; -RemoveMod <id> takes it out again
#   -ListUrl <list>          another list (a web address, a path or file://; a list on this PC may name files beside it)
#   -Vicerpf <exe>, -GameDir <folder>, -MinFreeGB <n>   for a package's data\ (see above)
#   -GetVicerpf              download the pinned vicerpf without asking; -NoPrompt never asks (refuses instead)
#   -DryRun                  only say what it would do: the same lines and exit code as a real run, unless a copy
#                            fails there for a reason it can't see without writing (no access, a full disk, a
#                            read-only file in use)
#   -Replace                 also replace a newer ViceHook, a ViceHook.dll that isn't ViceHook, and Leonida Undead's
#   -ModsFolder <folders>    also install into these folders
#   -SearchRoot <folders>    look for larp.exe and vodka.exe here instead
#   -Depth <n>               how deep to look (default 5)
#   -LocalAppData, -AppData, -DarnerHome, -LarpModsDir, -VictoryHome   in place of those variables
#
# The ViceHook loader (xinput1_4.dll, loader\LOADER.md), only for a layer with no mods loader of its own (GIMZZY's
# larp build). It is never copied into a mods folder, and these do nothing else:
#   -Loader <folder>         put it beside the layer's program in that folder (from the loader folder beside this
#                            script). An older ViceHook loader there is replaced after a backup; another mod's
#                            xinput1_4.dll is kept, unless -Replace is given too (then it is backed up first).
#                            Refused beside larp-more-better 0.9, with -Replace too
#   -LoaderFrom <folder>     take the loader from this folder instead
#   -RemoveLoader <folder>   remove it from that folder, only if it is the ViceHook loader
[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Zips = @(),  # files dropped on install.bat: as -Mod
    [string[]]$Mod = @(),
    [string[]]$FromList = @(),
    [switch]$ListMods,
    [string]$ListUrl = 'https://projects.ethanaldrich.net/vicehook/mods/list.json',
    [switch]$DryRun,
    [switch]$Update,
    [string]$UpdateUrl,
    [ValidateSet('Kerosene', 'ViceMenu', 'None')][string]$Menu,
    [string]$KeroseneUrl = 'https://api.github.com/repos/ACDevkit/Kerosene/releases/latest',  # a release, as GitHub's API gives it
    [switch]$Uninstall,
    [switch]$Doctor,
    [switch]$ListFolders,
    [string[]]$Toggle = @(),
    [switch]$Replace,
    [string[]]$ModsFolder = @(),
    [string[]]$SearchRoot,
    [int]$Depth = 5,
    [string]$LocalAppData = $env:LOCALAPPDATA,
    [string]$AppData = $env:APPDATA,
    [string]$DarnerHome = $env:DARNER_HOME,
    [string]$LarpModsDir = $env:LARP_MODS_DIR,
    [string]$Loader,
    [string]$LoaderFrom,
    [string]$RemoveLoader,
    [string]$From,  # the release's bin folder; default: the one beside this script
    [string[]]$RemoveMod = @(),
    [string]$Vicerpf,
    [string]$GameDir,
    [int]$MinFreeGB = 40,
    [switch]$GetVicerpf,
    [switch]$NoPrompt,
    [string]$VictoryHome = $env:VICTORY_HOME,
    [string]$VicerpfUrl = 'https://github.com/0x000NULL/vicerpf/releases/download/v0.19.1/vicerpf-v0.19.1-windows-x64.zip',
    [string]$VicerpfLoaderUrl = 'https://github.com/0x000NULL/vicerpf-modloader/releases/download/v0.2.11/vicerpf_mods.dll',
    [string[]]$GameProcess = @('game_scarlett_master', 'victory', 'larp', 'vodka', 'vodka-continued', 'darner', 'enginehook')  # a package waits for these to close
)
$ErrorActionPreference = 'Stop'
# The vicerpf release a package's data\ is installed with when none is on this PC, and its zip's SHA-256. Since 0.4.0
# its zip has no loader: vicerpf_mods.dll comes from vicerpf-modloader (signed since 0.2.5). When the loader's pin
# moves on, add the old one to $oldLoaders.
$vicerpfPin = @{ Version = '0.19.1'; Sha256 = 'b9e4b0091b2127a4ec14efc3f43783f47a92c0e2df8a0cf45cf4c87e160a3025' }
$loaderPin = @{ Version = '0.2.11'; Sha256 = '370269e2224170ffc938f8f1208add88ef3a5d6c2191f100a62bd75782cbf560' }
if (-not $From) { $From = Join-Path $PSScriptRoot 'bin' }  # Windows PowerShell 5.1 has no $PSScriptRoot in param defaults

# bin\ViceHook.dll and bin\ViceMenu.asi of every official release zip, by SHA-256
$official = @{
    '9b435f17e553fa431327961f1673b3838f9caf12c49714b34029a0fd33cd3ee2' = 'ViceHook.dll 0.1.0'
    'fc8b3e9a375aa49236413c5a85a8488235b365f9908f0713873936ffcdf027b1' = 'ViceMenu.asi 0.1.0'
    'ba0123aa4eeb9c6dc11f0a5864d8af26f2da8e8da6649bec1eae2dd69b02ec80' = 'ViceHook.dll 0.2.0'
    'f5f500cc64ac0322c7205643188ea15aa93c76a62dcaa310742c4356727ac2cd' = 'ViceMenu.asi 0.2.0'
    '068737807e3f01cc96bb34fc6aaede4d74f26557ef607dcc5355ce078e39aab8' = 'ViceHook.dll 0.3.0'
    '9e52f76ec8842bfad2e73bed20b36011ca909554e0db19803b4b505c3d894205' = 'ViceMenu.asi 0.3.0'
    '2e711999c30252f9b89c1d08c594db6b117650cb01f24e6a6bda2b07908edfc9' = 'ViceHook.dll 0.3.1'
    'b74c134420d2214f0e2d90fa9bb057aa7ba90d399a028d4e0dcea40799ac7246' = 'ViceMenu.asi 0.3.1'
    'a3baf57ebe495979ee49126096110a0f1bd1db4a056108f329834700ab0981c3' = 'ViceHook.dll 0.3.2'
    '71e12e224199881fa0dd58a142f7ac21f846f71077acde598cf4995b1c917ebe' = 'ViceMenu.asi 0.3.2'
    'c6e9af5eed1462cee1ee4cd086648869287497785a5ddd7ceb9e34a8d808770e' = 'ViceHook.dll 0.4.0'
    'ea6ef1aa0879337c329e9fa2e2e4ae07ad7f7f12feb2e89dae9cf5928063ad68' = 'ViceMenu.asi 0.4.0'
    'd6ac27e0499e0d890aaaa472f610ef471f5fbc3597494dbae69de6dba922e868' = 'ViceHook.dll 0.5.0'
    '0bc6e7d77250ef271e96346ba71739b916635ed8e7039ca6a33136667c8dea52' = 'ViceMenu.asi 0.5.0'
    '6b2a1ce4b299d6d0c012e007afc63cbc9e0bde237807f15c5b7e0c86d772c8f0' = 'ViceHook.dll 0.5.1'
    'e7235e86a3f2018db7eaff2f883f46c1f36a8a548168e54cdd4feab9c3451739' = 'ViceMenu.asi 0.5.1'
    'd571aabb9c8a4484b10b4f12c00e023dba1fb975e47dbe9b6ac34bfc93e2c284' = 'ViceHook.dll 0.6.0'
    'f8f5d88bf899ed2e661047bb20d49787efb8695ca543e9d066da4fa7761ac7bb' = 'ViceMenu.asi 0.6.0'
    '81adb1532212907b597b9acc150198626749b0fdee0d7ed48809e774a687f86c' = 'ViceHook.dll 0.6.1'
    'f89b8c04c1fa81b3ed71c918becbfe9962d768bb1b6d5c6a065e4e4a6119d5dc' = 'ViceMenu.asi 0.6.1'
    '09a195f4ca558cf93ac284f2efb161a5bd6958c11a4fde89c2e689f049151541' = 'ViceHook.dll 0.9.0'
    '79bcddb8c42eddfab84b9ce0a6b821bde4d10cd8086d9486314fc03469899492' = 'ViceMenu.asi 0.9.0'
    'c9ae4e5ced8bfedee8fc0d67368f4afb9c897617d7a53eb7aa0c94e45fbcf7ea' = 'ViceHook.dll 0.9.1'
    '426dd66b044658fd442bd3ede30814c69459650349499201bbd20327bbdf79de' = 'ViceMenu.asi 0.9.1'
    'cff9d6d2a8a3e9999db6e93fe8c7d5f8e27f4dbb9f1ccacd666eaac42fa960bf' = 'ViceHook.dll 0.10.0'
    'a3ba4a9fc2ba8653cb9dd162f6d7d61c78aabeb86baa28b32fe8c7b4d1ff9552' = 'ViceMenu.asi 0.10.0'
    '12ac223233cce38eee97a0dc7c6c48bf5e71544c02b370b1b7abf786e55c2e32' = 'ViceHook.dll 0.10.1'
    '659bb6c4c77180221fc17cf387d4f323c910ef39299521c6c76aab950f0f8ee7' = 'ViceMenu.asi 0.10.1'
    'c586a3315f80a2dfc5789ca1ea329fdd1f96e6852af6744dad48ea8e5dee64a1' = 'ViceHook.dll 0.11.0'
    '859e7da16dbd94d1afd0d1c416a25d9ce6ee848e4b17b250b7b453801c160359' = 'ViceMenu.asi 0.11.0'
    '16746888a07ffd1794960957131b22395408c18358c8df1c7836c319b00e7f7d' = 'ViceHook.dll 0.12.0'
    '978ea1b82a0913e2cb4f5b82e510857f282563873fe0129f0e2ccf3d197d623d' = 'ViceMenu.asi 0.12.0'
    # 0.13.0 was built twice from the same source: the first build was on the release page for an hour on
    # 2026-12-17, so both are official
    '0b316c85b3cd36aca827510235d914546a1233a048107ab2984a365e3b28b0c3' = 'ViceHook.dll 0.13.0'
    '1372e4b93107c5b777c9a3487138db979b9ed206b645b4c93629211f5aae9a91' = 'ViceMenu.asi 0.13.0'
    '4bfb5c67614bfe3fec5e1b5da1c352cfd3c5c7eded48dd2e4204508f92c68402' = 'ViceHook.dll 0.13.0'
    '16badea83e360f43e26145fd1cc6352df958c4a32f386ba8c74852adcce494eb' = 'ViceMenu.asi 0.13.0'
    'db1dd0e7248a0ffa6cf22029a7b07bd73363ca6309f4d92b6ab5569efecaf8bc' = 'ViceHook.dll 0.14.0'
    'e627abaf4e553a9cfe54137c98b36c74e31efe78e32aad26a40fc3b53aa02a21' = 'ViceMenu.asi 0.14.0'
    '48f5215d116c32734857488be31939f8078da29715a8c74aead255017aeb018b' = 'ViceHook.dll 0.14.2'
    '6117da2c748f8b54a7ff1621b74d3d54a522243587fd71f9d61e1e58fc31ffba' = 'ViceMenu.asi 0.14.2'
    '99c7584c4381bf463f88f0ce6383a20e886876a850101d4ae8f1b9108a49a8ef' = 'ViceHook.dll 0.15.0'
    '696515500c8caf64f6768a4aa1e544e73565aa9ff064b941abfa22aa9e7878a3' = 'ViceMenu.asi 0.15.0'
    'ea74e546445708fda0ff6e2e033a631b95e57891275e1d9d680488c04504acde' = 'ViceHook.dll 0.16.0'
    '90be3ed5f1af560953f3a7a39920c6b580384e4e004500a3e8cf9f8bc1301984' = 'ViceMenu.asi 0.16.0'
    '8d80252a8afabdb74e67cd1a5cebd384278a1b4f42485e7d0d3d976c1b71f404' = 'ViceHook.dll 0.17.0'
    '5f234b64faa80f009cf1da25aa61e920b8283fc9dec2b2aa3a6207ceeec3c1f6' = 'ViceMenu.asi 0.17.0'
    '70a7f0c6e589ae377051515c7a808461e6fd84297f98fac8ba2aca4f19060629' = 'ViceHook.dll 0.18.0'
    'd273893bd0c229dca991299a7cc8a32e2259a0c02d15f4f0fdadd2985845cc15' = 'ViceMenu.asi 0.18.0'
    '94ca6b73cba2758458484b5ae694b5912fc593fcf9daee14d278188276925c95' = 'ViceHook.dll 0.19.0'
    'cead51835f0a6145f8a903b8f0990af1637ce55f1ae8cf2fd893d2ac776ebb1e' = 'ViceMenu.asi 0.19.0'
    'f16a03e7bd13735acb4af59456485b8a8000900180034a5053b4ad982c46e681' = 'ViceHook.dll 0.20.0'
    '776124cf4debfac84401d4dd68f134149568a7a5a08ceba1e670c29d945bb406' = 'ViceMenu.asi 0.20.0'
    '5dd41587d97260af4be7daf5b0b491b25cae72ca09d2dda0dfa56dc504cd2b17' = 'ViceHook.dll 0.21.0'
    '417f0fef523fd481452a6fd26dc19bad5b96911f1b47838c9822487c5922257a' = 'ViceMenu.asi 0.21.0'
    'cd519c078012dac337229508ae917533e37f1762e4fa85199edf04ef9b22cf90' = 'ViceHook.dll 0.21.1'
    '49c0d365bef3c60ab57b6ee93a8dc041a7eb937156a20608461d8013788dbe03' = 'ViceMenu.asi 0.21.1'
    '89ef936661d8b86cdb10eff9716e91d8ad9b599ad12d68fa0cccf08dfc2536e9' = 'ViceHook.dll 0.22.0'
    'e915dcfc40d1e54d52c92103146424277350d242b05cbb10e1084d789e9bbcb5' = 'ViceMenu.asi 0.22.0'
    '30ff39265c84a909d1c6bac1f4067eb90e9ae11631fd5b9db6d762da1514224b' = 'ViceHook.dll 0.23.0'
    '91afaf6641c64432444cca5ef5966146f980751783753843e07b6664e08a9bcc' = 'ViceMenu.asi 0.23.0'
    'bd273938460b5717cbfe666119913b0a3a0713dc3504029b7fa80a3f3e9ef16c' = 'ViceHook.dll 0.24.0'
    '4b735d3e5d8354b87d520e6448312b0b60c6958cbf4910633edf47623162ff80' = 'ViceMenu.asi 0.24.0'
    '522cc3fda58973da3fcd277a20b66008f09cb92fcc9fe3f63b3e99c3539626e7' = 'ViceHook.dll 0.25.0'
    'ba003d9bc6fa8ddcfabb3df7a0f1f509da91b28916cec577c45687faf4d877e2' = 'ViceMenu.asi 0.25.0'
    '7fa334ed8c5074491f20e02967de9ca5b97489c12d2c0473b1195c2a40698596' = 'ViceHook.dll 0.26.0'
    '797ef733bedb4e4574fe4882c2a0f8b90517c31849cd9aaf9803ff854102a250' = 'ViceMenu.asi 0.26.0'
    'd4c4d6c1fcb475333e0c69ca615f4578bce6fbd7fb050ddc78d6c392b7152f97' = 'ViceHook.dll 0.27.0'
    '373dfbf3a567db8f0d9e17dd4f159b856d2e6bc18e130ebc500eb1baf4594d45' = 'ViceMenu.asi 0.27.0'
    'a14609433e11a1ed94643b05dbdca4d6532ffb1a6c8bb3133f79d75ada842acf' = 'ViceHook.dll 0.27.1'
    'ca2f38dbd937b4e5ec127f63491cb07be1b4f42890af0a657a176c2b9bcd04a0' = 'ViceMenu.asi 0.27.1'
    'da4a5764db08ca018e5f50c747fec3d836994f03fd14404fa42aca9a755d5ad4' = 'ViceHook.dll 0.28.1'
    '16a8d026483c51e9a2d2f133d8690190ce1d77a815e4bbb84b9c38a7abb8529c' = 'ViceMenu.asi 0.28.1'
    '46392d8109bb86ebf2135725b2ad0a5aefc13c855d362841b74a8f68cbeb6db0' = 'ViceHook.dll 0.29.2'
    '9c2341c313ea049d875b67561889d152b2dec3a143d783273701208ea7eda835' = 'ViceMenu.asi 0.29.2'
    '0b8416fbcf78ddceace2c2ef60ddd261437c609666d1826975e29f41b9caa17c' = 'ViceHook.dll 0.30.0'
    '0ef6d514f45cd4b30e95f32f44be08cb3fb354299f5d4c65d886cd2e25e762c6' = 'ViceMenu.asi 0.30.0'
    '81faa8379dff5af0fbd7de00aa120a9d9850e8a6c6912f29d3ba2862ac433adc' = 'ViceHook.dll 0.31.0'
    '70635db9961df160e433fb4684884271099dccd2faa967a7b2664d231f9f7342' = 'ViceMenu.asi 0.31.0'
    'c2bd4413f96243a32a7fdda116161ba47634e6c64f2e7fb02129cb95c71c1623' = 'ViceHook.dll 0.32.0'
    'f3408d3d477002e361740c422b23516cd32659c50811baf9bcf2ca02d865f865' = 'ViceMenu.asi 0.32.0'
    '5e119d75f41d8a36635056b25cb0cbff9c8e3d8ea0dbd563ce858852ae57df7d' = 'ViceHook.dll 0.33.0'
    'cf472f9b18658975a16a42084c9ab96ef735d3cf8ea508d887640db4548fdad1' = 'ViceMenu.asi 0.33.0'
    '4fc23278bb75732f2dc8d54505fb02d4192cb61f18b0711edace2d9cd7df5868' = 'ViceHook.dll 0.33.2'
    '343e22b01a8c7d410497c3c2122dfd00fb49b5f9f31b9f28ad0cddbeeec6a411' = 'ViceMenu.asi 0.33.2'
    'f5eb35aa9129bcfc2d0f89075ed2a00321270aec248fcb8d2fef77f749b9cbd8' = 'ViceHook.dll 0.34.0'
    '9ace9d5415f2cc0593a29c26ec26d3eb6e978112d6e610d8b43c87c90d9959ca' = 'ViceMenu.asi 0.34.0'
    '8a23190bd840d741e31838d3c08adbee7949986533a022630ef1b0b9851df192' = 'ViceHook.dll 0.35.0'
    '890d49788d710643b15caf06361f5093c5accef64666d18316a861ef7d504bb3' = 'ViceMenu.asi 0.35.0'
    '89f57942e101234732946901a0f1a494d11836335d24a78bf91e06b7d124819a' = 'ViceHook.dll 0.36.0'
    '628f2d6a8e73d474cd24245517f493727632ee76d4dd1825f398669feea1daff' = 'ViceMenu.asi 0.36.0'
    '0f8e94565573e6675d1315b8487fab5bedc7c9ff3195f48776d9f9f5d62a5daf' = 'ViceHook.dll 0.37.0'
    '9822b92e7d44a4df3596f708e62beb0f471d3f78852feaaa4a4b5ebfd7b5697c' = 'ViceMenu.asi 0.37.0'
    '89b513c2fdaa6e4a1632a5340db2f8309a53c61a458447e35f874f2c0eb50ffa' = 'ViceHook.dll 0.38.0'
    '5cc68ba094616e06e11a01416d38e55367321706bfaef93d7ff67d41b1f3b4fd' = 'ViceMenu.asi 0.38.0'
    '6a316d709d0207e884f69c271c27beea58dcdbaa067037e064df015cda14ca65' = 'ViceHook.dll 0.38.1'
    '62788c54cdac605c74b19efd140937affeeee6bcdd93d3f9a803bf4885212210' = 'ViceMenu.asi 0.38.1'
    '62aefe6398d4cea8d434c9cf444b223e2a0092863db89e4b0afe928199e09233' = 'ViceHook.dll 0.39.0'
    'bd4476bb1a91f14e6bb72993980b7f6128dcb72dc786efd39ba654c69a76c74e' = 'ViceMenu.asi 0.39.0'
    '6a14f531326d4b0910343a8d5d6e9420f7afc578ae25a2a54c421bcc9c7f5725' = 'ViceHook.dll 0.40.0'
    '5e5e262d75020a45db2927650ac8df0b78b406ac851eaf263c2939a7adaaa184' = 'ViceMenu.asi 0.40.0'
    'f63636b4cf37bcbc15b392ff9400a3a277fbf5bec4a74b4394291bdcaa6745d2' = 'ViceHook.dll 0.40.1'
    '9fb442ac5b4d0fd65f3b3b2bcdda559942f98cff7fc67ff53885e8f78904be08' = 'ViceMenu.asi 0.40.1'
    '3cf391c8beaf992051246671c435909bafb5084ece82bad7a93b3a8d9bd1b597' = 'ViceHook.dll 0.40.2'
    'd38074643287ccd80f595f603b5a96d86ef3769a7ab033ccfcd422f72a4574a1' = 'ViceMenu.asi 0.40.2'
}

# Mods that ship their own ViceHook.dll, by the plugin they put beside it
$owners = @{
    'Kerosene.asi' = 'Kerosene'; 'Riptide.asi' = 'Riptide'; 'CookieTrainer.asi' = 'Cookie Trainer'
    'LeonidaTools.asi' = 'LeonidaTools'; 'MangoMenu.asi' = 'MangoMenu'; 'SunBurn.asi' = 'SunBurn'
    'ZombieMode.asi' = 'Leonida Undead'; 'vimp.asi' = 'VI-MP'; 'WorkshopTrainer.asi' = 'WorkshopVI Trainer'
    'DopeMod.asi' = 'DopeMOD'; 'radio-subtitles.asi' = 'radio-subtitles'; 'ViceHA.asi' = 'ViceHA'
}

# Uppercase hex, as Get-FileHash gives it. Not Get-FileHash itself: Windows PowerShell started from a PowerShell 7
# prompt inherits 7's module path, and then has no Get-FileHash.
function Get-Sha256([byte[]]$bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '') } finally { $sha.Dispose() }
}

# A file's bytes; $null when it isn't there or can't be read
function Read-Bytes([string]$path) { try { , [IO.File]::ReadAllBytes($path) } catch { $null } }

function Test-Dir([string]$path) { $path -and (Test-Path -LiteralPath $path -PathType Container) }

# The export names of a 64-bit DLL, and the version its getHookVersion returns when that is mov eax, imm32; ret, as in
# every ViceHook build (else 'unknown'). Read from the bytes, since loading a ViceHook.dll starts it. $null when the
# bytes aren't such a DLL; never throws.
function Get-PeInfo([byte[]]$b) {
    function U32($at) { [BitConverter]::ToUInt32($b, $at) }
    function Off($rva) {  # where an RVA is in the file, through the section table
        for ($s = $sections; $s -lt $sections + 40 * [BitConverter]::ToUInt16($b, $pe + 6); $s += 40) {
            $va = U32 ($s + 12)
            if ($rva -ge $va -and $rva -lt $va + [Math]::Max((U32 ($s + 8)), (U32 ($s + 16)))) { return $rva - $va + (U32 ($s + 20)) }
        }
        throw "RVA $rva is in no section"
    }
    try {
        $pe = U32 0x3C
        if ([BitConverter]::ToUInt16($b, 0) -ne 0x5A4D -or (U32 $pe) -ne 0x4550 -or [BitConverter]::ToUInt16($b, $pe + 24) -ne 0x20B) { return $null }
        $sections = $pe + 24 + [BitConverter]::ToUInt16($b, $pe + 20)
        $info = [pscustomobject]@{ Names = @(); Version = 'unknown' }
        if (-not (U32 ($pe + 136))) { return $info }  # no export table
        $dir = Off (U32 ($pe + 136))
        $funcs = Off (U32 ($dir + 28)); $names = Off (U32 ($dir + 32)); $ords = Off (U32 ($dir + 36))
        for ($i = 0; $i -lt (U32 ($dir + 24)); $i++) {
            $at = Off (U32 ($names + 4 * $i))
            $info.Names += [Text.Encoding]::ASCII.GetString($b, $at, [Array]::IndexOf($b, [byte]0, $at) - $at)
            if ($info.Names[-1] -ne 'getHookVersion') { continue }
            $code = Off (U32 ($funcs + 4 * [BitConverter]::ToUInt16($b, $ords + 2 * $i)))
            if ($b[$code] -eq 0xB8 -and $b[$code + 5] -eq 0xC3) {
                $v = U32 ($code + 1)
                $info.Version = '{0}.{1}.{2}' -f ($v -shr 16), (($v -shr 8) -band 255), ($v -band 255)
            }
        }
        $info
    } catch { $null }
}

# Keeps a copy of a file about to be replaced in the backup folder $bak. A file kept there before is not copied again;
# another file of the same name gets the time in its name, then -2, -3... It never writes over a file there (mods
# folders can share a backup folder), and throws when it can't make the copy, which a dry run checks as far as it can
# without writing. Returns where the copy is.
$backedUp = @{}  # backup folder -> SHA-256 -> file: each folder is read once a run
function Backup-File([string]$bak, [string]$name, [byte[]]$bytes) {
    $hash = Get-Sha256 $bytes
    if (Test-Dir $bak) {
        if (-not $backedUp.ContainsKey($bak)) {
            $backedUp[$bak] = @{}
            foreach ($k in @(Get-ChildItem -LiteralPath $bak -File)) {
                $kb = Read-Bytes $k.FullName
                if ($null -ne $kb) { $backedUp[$bak][(Get-Sha256 $kb)] = $k.FullName }
            }
        }
        $was = $backedUp[$bak][$hash]
        if ($was -and [IO.File]::Exists($was)) { return $was }
    }
    elseif (Test-Path -LiteralPath $bak) { throw "$bak is a file" }
    $to = Join-Path $bak $name
    $stem = '{0}-{1:yyyyMMdd-HHmmss}' -f [IO.Path]::GetFileNameWithoutExtension($name), [DateTime]::Now
    for ($n = 1; Test-Path -LiteralPath $to; $n++) {
        $to = Join-Path $bak ('{0}{1}{2}' -f $stem, $(if ($n -gt 1) { "-$n" }), [IO.Path]::GetExtension($name))
    }
    if (-not $DryRun) {
        if (-not (Test-Dir $bak)) { New-Item -ItemType Directory -Path $bak | Out-Null }
        $s = [IO.File]::Open($to, 'CreateNew', 'Write')  # throws, rather than write over a file made since
        try { $s.Write($bytes, 0, $bytes.Length) } finally { $s.Dispose() }
        if ($backedUp.ContainsKey($bak)) { $backedUp[$bak][$hash] = $to }
    }
    $to
}

# Our own older vicerpf_mods.dll, by SHA-256: Update-ModLoaders replaces these and no other build.
# The numbers are vicerpf-modloader's. vicerpf 0.3 had one of its own in its zip.
$oldLoaders = @{
    'ebce460600a07ed0efec0e7220fad242899e0127394312e7cd2858bcc2740f0d' = 'from vicerpf 0.3.0'
    '531d2093e8612ae07903bd1e1cc1f15b80b4b32041ff2009146378efd896e396' = 'from vicerpf 0.3.1'
    '981c9a3402d25f3f2697ff60573576ac12ee40cccf22200f9b46eb63f33c2b2e' = 'from vicerpf 0.3.3'
    'c43ca84a588084a69473dbc3c9eac19ab47a9ff41f4df845ac2d98999abda084' = 'from vicerpf 0.3.4'
    '0d09b392b65ce32cadcd727a5a9a7bc158ed28572deb2f0e100a0cea0310ea69' = '0.1.0'
    '7914c16d3349c9a123355cc4f73e91dd1a6ff98d6b621649fe9865c31ba44de2' = '0.1.1'
    '6e7fdf778cfdf6bfda37163cb4cfe75550572338e2643a6ba6164bf11c8a008f' = '0.2.0'
    '342c9e718b0dc9620e2ac4603783f467f84d5818d8e1c18af46782f7485c58bb' = '0.2.1'
    '2726fcc232bed54659b34a2b39702d8ca5a6cbfeb3ddfaee63c2ecf7b0229473' = '0.2.2'
    '525e9577c5acf8c3c684839bbc1cc7c98d0941414545eeddd3ce821baecc4062' = '0.2.3'
    'e4d6ed852ab97eef9cec891f29a19dd342445b5a404b7e5f0015e3ff0d7bd7c5' = '0.2.4'
    '345c13d16087f68435574a35525fad9b110b6db51bbcfe0513bc300c277df789' = '0.2.5'
    '39d4168ec53962440be1646e64f3c86f225d43780ff1a9c368ae4d6e8a11580a' = '0.2.6'
    '16e38cc67bef19b324ff9493ecbf9af4e2be0d38d78164de951ebe27ca143424' = '0.2.7'
    '2058b03cee703940027b28994cbcc8c28d365dc3576b9fdfe6df20137be81024' = '0.2.8'
    'dabc568192277fb67c71fe68d9835ce3d312624f3eeff28b7544f095da2c2b97' = '0.2.10'
}
# Puts the zip's vicerpf_mods.dll ($zipped) over an older one of ours in each mods folder. A build it doesn't know
# stays, and a folder without one gets none. The layers load every .dll in the folder, so the backup goes beside it,
# and the new file is written under a name they don't load, then swapped in: a copy that fails leaves the old one whole.
# The one this script is pinned to counts as older when the zip has another: -Update runs the installed script on a newer zip.
function Update-ModLoaders([string]$zipped) {
    $want = Read-Bytes $zipped
    if ($null -eq $want) { return }  # a zip without the loader
    $wantHash = Get-Sha256 $want
    if ($oldLoaders[$wantHash]) { return }  # an old zip's loader could be older than the one in the folder
    foreach ($dir in @($targets.Keys)) {
        $to = Join-Path $dir 'vicerpf_mods.dll'
        $temp = "$to.new"
        if (-not [IO.File]::Exists($to)) {
            # An earlier run that could neither swap nor move left only the new file: the zip's, or an older one of ours
            if ($kept -contains $dir -or -not [IO.File]::Exists($temp)) { continue }
            $older = $false
            try {
                $left = Read-Bytes $temp
                if ($null -eq $left) { throw 'unreadable' }
                $hash = Get-Sha256 $left
                if ($hash -notin $wantHash, $loaderPin.Sha256 -and -not $oldLoaders[$hash]) {
                    Write-Host "vicerpf_mods.dll.new in ${dir}: kept, it is a build this installer doesn't know"
                    continue
                }
                $say = 'would be put in place, an earlier run stopped halfway'
                if (-not $DryRun) {
                    [IO.File]::Move($temp, $to)
                    $say = 'put in place, an earlier run stopped halfway'
                    if ($script:changed -notcontains $dir) { $script:changed += $dir }
                    $older = $hash -ne $wantHash
                }
            } catch {
                $script:failed++
                $say = "NOT in place: vicerpf_mods.dll.new could not be renamed (in use? close the game and run this again)"
            }
            if (-not $older) { Write-Host "vicerpf_mods.dll in ${dir}: $say"; continue }
        }  # an older one: replaced below, as if it had been there
        $say = 'NOT replaced (in use? close the game and run this again)'
        try {
            $have = Read-Bytes $to
            if ($null -eq $have) { throw 'unreadable' }
            $hash = Get-Sha256 $have
            if ($hash -eq $wantHash) { continue }
            $was = if ($hash -eq $loaderPin.Sha256) { $loaderPin.Version } else { $oldLoaders[$hash] }
            if (-not $was) { Write-Host "vicerpf_mods.dll in ${dir}: kept, it is a build this installer doesn't know"; continue }
            if ($kept -contains $dir) { Write-Host "vicerpf_mods.dll in ${dir}: an older one ($was), kept with the rest of the folder"; continue }
            # In use? Probed in a dry run too, as for ViceHook.dll above
            if (-not ([IO.File]::GetAttributes($to) -band [IO.FileAttributes]::ReadOnly)) { [IO.File]::Open($to, 'Open', 'ReadWrite', 'None').Dispose() }
            $parent = [IO.Path]::GetDirectoryName($dir)
            $bak = Join-Path $(if ($parent) { $parent } else { $LocalAppData }) 'ViceHook-backup'
            $say = "NOT replaced: it could not be backed up to $bak"
            $say = "replaced (was $was); backup: $(Backup-File $bak 'vicerpf_mods.dll' $have)"
            if ($DryRun) { $say = "would be $say" }
            else {
                $done = $say
                $say = 'NOT replaced (in use? close the game and run this again)'
                [IO.File]::WriteAllBytes($temp, $want)
                [IO.File]::SetAttributes($to, 'Normal')  # Replace refuses a read-only file
                try { [IO.File]::Replace($temp, $to, [NullString]::Value) }
                catch { if ([IO.File]::Exists($to)) { throw }; [IO.File]::Move($temp, $to) }  # it can fail with the old one gone already
                $say = $done
                if ($script:changed -notcontains $dir) { $script:changed += $dir }
            }
        } catch {
            $script:failed++
            if (-not $DryRun -and [IO.File]::Exists($to) -and [IO.File]::Exists($temp)) { try { [IO.File]::Delete($temp) } catch { } }
        }
        Write-Host "vicerpf_mods.dll in ${dir}: $say"
    }
}

# The ViceHook loader, by the name of the log it writes (UTF-16): ours, an older one, and the one Kerosene ships
function Test-Loader([byte[]]$b) { $null -ne $b -and [Text.Encoding]::Unicode.GetString($b).Contains('ViceHookLoader.log') }
# larp-more-better 0.9, by the DLL it has beside larp.exe. It may not start with the ViceHook loader there.
function Test-LarpRuntime([string]$dir) { [IO.File]::Exists((Join-Path $dir 'larp_runtime.dll')) }
# VISE's xinput1_4.dll: it loads vise_core.dll, by that name
function Test-ViseLoader([byte[]]$b) { $null -ne $b -and [Text.Encoding]::Unicode.GetString($b).Contains('vise_core.dll') }

# A Leonida Undead (ZombieMode.asi) that runs on this ViceHook, by the name of the call it looks up. One that can't be
# read counts as an older one, which needs its own ViceHook.dll.
function Test-NewUndead([byte[]]$b) { $null -ne $b -and [Text.Encoding]::ASCII.GetString($b).Contains('getTextWidthFont') }

$unknown = @($Zips | Where-Object { $_ -like '-*' })
if ($unknown) { Write-Host "$($unknown[0]) is not an option of install.bat. docs\INSTALL.md lists them. Nothing was changed."; exit 1 }

# -Loader and -RemoveLoader: one file beside a layer's program, and nothing else
if ($Loader -and $RemoveLoader) { Write-Host 'Give -Loader or -RemoveLoader, not both.'; exit 1 }
if ($Loader -or $RemoveLoader) {
    # Of the other options only -Replace, -DryRun, -LoaderFrom and -LocalAppData (where a backup goes with no folder above
    # the program) mean something here; a refused one would otherwise be dropped with a success line
    if ($Zips) { Write-Host "$($Zips[0]) can't be given with -$(if ($Loader) { 'Loader' } else { 'RemoveLoader' }). A path with a space in it needs quotes around it. Nothing was changed."; exit 1 }
    $refused = @('Mod', 'RemoveMod', 'ModsFolder', 'SearchRoot', 'Depth', 'From', 'DarnerHome', 'LarpModsDir', 'AppData') | Where-Object { $PSBoundParameters.ContainsKey($_) }
    if ($refused) {
        Write-Host "-$($refused -join ', -') can't be given with -$(if ($Loader) { 'Loader' } else { 'RemoveLoader' }): it only $(if ($Loader) { 'puts the loader beside' } else { 'removes the loader from' }) the program. Run install.bat again without -$(if ($Loader) { 'Loader' } else { 'RemoveLoader' }) for the rest."
        exit 1
    }
    $dir = if ($Loader) { $Loader } else { $RemoveLoader }
    if (-not (Test-Dir $dir) -or -not (Get-ChildItem -LiteralPath $dir -Filter *.exe -File)) {
        Write-Host "No program (.exe) in $dir`: name the folder the layer's program (larp.exe) is in."; exit 1
    }
    $dir = (Resolve-Path -LiteralPath $dir).ProviderPath.TrimEnd('\')
    $parent = [IO.Path]::GetDirectoryName($dir)  # larp's package folder, for a program in bin\
    $to = Join-Path $dir 'xinput1_4.dll'
    $have = Read-Bytes $to
    $would = if ($DryRun) { 'would be ' } else { '' }
    # The game maps the DLLs it runs: they can be read, not written. Probed in a dry run too; not a read-only file,
    # which -Force replaces or removes.
    $inUse = [IO.File]::Exists($to) -and -not ([IO.File]::GetAttributes($to) -band [IO.FileAttributes]::ReadOnly) -and $(try { [IO.File]::Open($to, 'Open', 'ReadWrite', 'None').Dispose(); $false } catch { $true })
    if ($RemoveLoader) {
        if (-not [IO.File]::Exists($to)) { Write-Host "No xinput1_4.dll in $dir`: nothing to remove."; exit 0 }
        if ($null -eq $have) { Write-Host "Kept as it is: $to could not be read (in use? no access?), so it was not removed."; exit 1 }
        if (-not (Test-Loader $have)) { Write-Host "Kept as it is: $to is not the ViceHook loader but another mod's file."; exit 1 }
        if ($inUse) { Write-Host "$to was NOT removed (in use? close the game and run this again)"; exit 1 }
        if (-not $DryRun) {
            try { Remove-Item -LiteralPath $to -Force } catch { Write-Host "$to was NOT removed: $_"; exit 1 }
        }
        Write-Host "$to, the ViceHook loader, ${would}removed."
        exit 0
    }
    if (Test-LarpRuntime $dir) {
        Write-Host "The ViceHook loader was not put in $dir`: larp-more-better is there (larp_runtime.dll). It loads mods itself, and with the loader beside larp.exe it may not start. Nothing was changed."
        if (Test-Loader $have) { Write-Host "The loader is there already. To take it off: install.bat -RemoveLoader `"$dir`"" }
        exit 1
    }
    $from = if ($LoaderFrom) { $LoaderFrom } else { Join-Path $PSScriptRoot 'loader' }
    $ours = Read-Bytes (Join-Path $from 'xinput1_4.dll')
    if (-not (Test-Loader $ours)) {
        Write-Host "No ViceHook loader in $from`: it is xinput1_4.dll in the release's ViceHook-loader-<version>-x64.zip. Unzip that into a folder named loader beside install.bat, or name its folder with -LoaderFrom."
        exit 1
    }
    $state = 'added'
    if ([IO.File]::Exists($to)) {
        if ($null -eq $have) { Write-Host "Kept as it is: $to could not be read (in use? no access?), so it was not replaced."; exit 1 }
        if ((Get-Sha256 $have) -eq (Get-Sha256 $ours)) { Write-Host "$to is already this ViceHook loader."; exit 0 }
        $older = Test-Loader $have
        if ((Test-ViseLoader $have) -and -not $Replace) {
            Write-Host "Kept as it is: $to is VISE's file, which VISE starts through, and only one xinput1_4.dll can sit beside the program. install.bat -Loader `"$dir`" -Replace puts the ViceHook loader there anyway, after a backup, but then VISE may not start."
            exit 1
        }
        if (-not $older -and -not $Replace) {
            Write-Host "Kept as it is: $to is another mod's file, and only one xinput1_4.dll can sit beside the program. install.bat -Loader `"$dir`" -Replace puts the ViceHook loader there anyway, after a backup."
            exit 1
        }
        if ($inUse) { Write-Host "$to was NOT replaced (in use? close the game and run this again)"; exit 1 }
        # Beside the program's folder, as for a mods folder
        $bak = if ($parent) { Join-Path $parent 'ViceHook-backup' } else { Join-Path $LocalAppData 'ViceHook-backup' }
        try { $state = "replaced: it was $(if ($older) { 'an older ViceHook loader' } elseif (Test-ViseLoader $have) { "VISE's file" } else { "another mod's file" }); backup: $(Backup-File $bak 'xinput1_4.dll' $have)" }
        catch { Write-Host "$to was NOT replaced: it could not be backed up to $bak"; exit 1 }
    }
    if (-not $DryRun) {
        try { Copy-Item -LiteralPath (Join-Path $from 'xinput1_4.dll') -Destination $to -Force }
        catch { Write-Host "$to was NOT copied: $_"; exit 1 }
    }
    Write-Host "$to, the ViceHook loader, $would$state"
    if (-not ([IO.File]::Exists("$dir\mods\ViceHook.dll") -or ($parent -and [IO.File]::Exists("$parent\mods\ViceHook.dll")))) {
        Write-Host "It loads mods\ViceHook.dll, and there is none beside $dir yet: install.bat -ModsFolder `"$dir\mods`" puts it there."
    }
    exit 0
}

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
# A zip to read. Explorer writes a name with an accent in the PC's OEM code page and doesn't say so, other programs write
# UTF-8: UTF-8 first, and the code page when a name isn't that. entryName in menu/modfiles.h is the same rule.
function Open-Zip([string]$path) {
    $zip = [IO.Compression.ZipFile]::Open($path, 'Read', [Text.Encoding]::UTF8)
    try { $odd = @($zip.Entries | Where-Object { $_.FullName.Contains([string][char]0xFFFD) }).Count } catch { $zip.Dispose(); throw }
    if (-not $odd) { return $zip }
    $zip.Dispose()
    $oem = 437
    try { $oem = [int](Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Nls\CodePage').OEMCP } catch { }
    if ($oem -eq 65001) { $oem = 437 }  # Windows set to UTF-8 everywhere
    [IO.Compression.ZipFile]::Open($path, 'Read', [Text.Encoding]::GetEncoding($oem))
}
# Unpacks every file of an open zip to nowhere and throws on one that isn't whole. Windows PowerShell doesn't check the
# CRC-32 a zip has for each file, and has no CRC-32 of its own: a gzip stream ends with the one of what went in.
function Test-Unpack($zip) {
    $field = [IO.Compression.ZipArchiveEntry].GetField('_crc32', 'NonPublic,Instance')
    $buf = New-Object byte[] 1048576
    foreach ($e in $zip.Entries) {
        $out = New-Object IO.MemoryStream
        $gz = New-Object IO.Compression.GZipStream($out, [IO.Compression.CompressionLevel]::NoCompression, $true)
        $size = [long]0
        $st = $e.Open()
        try { while (($n = $st.Read($buf, 0, $buf.Length)) -gt 0) { $out.SetLength(0); $gz.Write($buf, 0, $n); $size += $n } }
        finally { $st.Dispose(); $gz.Dispose() }
        $crc = if ($size) { [BitConverter]::ToUInt32($out.ToArray(), $out.Length - 8) } else { 0 }
        if ($size -ne $e.Length -or ($field -and $crc -ne $field.GetValue($e))) {
            throw (New-Object IO.InvalidDataException "$($e.FullName) is not whole (its size or CRC-32 is wrong).")
        }
    }
}
function Read-ZipText([string]$zipPath, [string]$entry) {
    $zip = Open-Zip $zipPath
    try {
        $e = $zip.GetEntry($entry)
        $r = New-Object IO.StreamReader($e.Open())
        try { $r.ReadToEnd() } finally { $r.Dispose() }
    } finally { $zip.Dispose() }
}
# A file's SHA-256 read as a stream (a loose file can be a whole archive of gigabytes); $null when it can't be read
function Get-FileSha256([string]$path) {
    try {
        $sha = [Security.Cryptography.SHA256]::Create(); $st = [IO.File]::OpenRead($path)
        try { [BitConverter]::ToString($sha.ComputeHash($st)).Replace('-', '') } finally { $st.Dispose(); $sha.Dispose() }
    } catch { $null }
}
# True when FILE, a path from a record, names a place inside DIR. DIR at the top of a drive comes as D:, which on its own
# is the folder that drive was last on: with the \ it is the top.
function Test-Inside([string]$dir, [string]$file) {
    if (-not $file -or $file -match '(^|[\\/])\.\.([\\/]|$)|:|^[\\/]') { return $false }
    try {
        $top = [IO.Path]::GetFullPath("$dir\").TrimEnd('\') + '\'; $path = [IO.Path]::GetFullPath("$dir\$file")
        $path.Length -gt $top.Length -and $path.StartsWith($top, [StringComparison]::OrdinalIgnoreCase)
    } catch { $false }
}
# True for a name vicerpf gives a mod: one word or more, no path in it, and never read as an option
function Test-DataName([string]$name) { $name -match '^[A-Za-z0-9_][A-Za-z0-9_. -]*\z' }
function Test-Link([string]$path) { [bool]([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) }
# The folder TOP and the folders in it, each removed when it is empty. A folder that is a link to another place stays,
# with everything in it, and one that can't be removed is left for the player.
function Remove-EmptyDirs([string]$top) {
    try {
        if (-not (Test-Dir $top) -or (Test-Link $top)) { return }
        foreach ($d in @(Get-ChildItem -LiteralPath $top -Directory -Force -ErrorAction Stop)) { Remove-EmptyDirs $d.FullName }
        if (-not @(Get-ChildItem -LiteralPath $top -Force -ErrorAction Stop)) { Remove-Item -LiteralPath $top -Force -ErrorAction Stop }
    } catch { }
}
# The folders FILE (a path in DIR, just removed) was in, from the inside out, for as long as they are empty
function Remove-EmptyUp([string]$dir, [string]$file) {
    try {
        $up = @(); $d = Split-Path $file
        while ($d) { $up += "$dir\$d"; $d = Split-Path $d }
        foreach ($d in $up) { if ((Test-Dir $d) -and (Test-Link $d)) { return } }
        foreach ($d in $up) {
            if (-not (Test-Dir $d)) { continue }
            if (@(Get-ChildItem -LiteralPath $d -Force -ErrorAction Stop)) { return }
            Remove-Item -LiteralPath $d -Force -ErrorAction Stop
        }
    } catch { }
}
# The loose files a record lists under DIR\loose\ID, removed when they are still the ones put there (SKIP: paths kept
# for the update that follows), and the folders left empty. The loose folder itself stays: vicerpf_mods.dll watches it
# while the game runs. Returns $false when one could not be removed.
function Remove-LooseFiles([string]$dir, [string]$id, $files, [string[]]$skip = @()) {
    $root = Join-Path $dir "loose\$id"
    $ok = $true; $kept = 0; $gone = 0
    foreach ($f in @($files | Where-Object { $_ })) {
        $name = "$($f.file)"
        if ($skip -contains $name) { continue }
        if (-not (Test-Inside $root $name)) { Write-Host ("  loose\{0,-18} {1}: left alone, it is not in this package's folder" -f $id, $(if ($name) { $name } else { 'a line with no file name' })); continue }
        $to = Join-Path $root ($name.Replace('/', '\'))
        if (-not [IO.File]::Exists($to)) { continue }
        $h = Get-FileSha256 $to
        if (-not $h -or $h -ne $f.sha256) { $kept++; continue }
        try { if (-not $DryRun) { Remove-Item -LiteralPath $to -Force }; $gone++ } catch { $ok = $false }
    }
    if (-not $DryRun) { Remove-EmptyDirs $root }
    if ($kept) { Write-Host ("  loose\{0,-18} {1} changed since the package put them there: kept" -f $id, $kept) }
    [pscustomobject]@{ Ok = $ok; Removed = $gone }
}
function Get-EntryBytes($zip, [string]$name) {
    $ms = New-Object IO.MemoryStream
    $st = $zip.GetEntry($name).Open()
    try { $st.CopyTo($ms) } finally { $st.Dispose() }
    , $ms.ToArray()
}
# ViceHook's own files and the names loaders go by: a package never carries one. menu/modlist.h (pluginFile),
# tools/vh.ps1 and tools/vicemod.ps1 have the same list.
$NotInPackage = 'ViceHook.dll', 'ViceMenu.asi', 'ViceLua.asi', 'ViceLuau.asi', 'ViceModSdk.asi', 'ViceJS.asi',
    'vicerpf_mods.dll', 'xinput1_1.dll', 'xinput1_2.dll', 'xinput1_3.dll', 'xinput1_4.dll', 'xinput9_1_0.dll',
    'version.dll', 'winmm.dll', 'dinput8.dll', 'dxgi.dll', 'dsound.dll', 'winhttp.dll', 'wininet.dll', 'd3d9.dll',
    'd3d10.dll', 'd3d11.dll', 'd3d12.dll', 'bink2w64.dll'
# The first of a zip's entry names with a part Windows doesn't keep as it is written, or $null. The same rule as
# plainPart in menu/modlist.h and Test-PartName in tools/vh.ps1.
function Get-BadName([string[]]$names) {
    foreach ($n in $names) {
        foreach ($part in ($n -replace '/\z').Split('/')) {
            if ($part -match '^\z|[. ]\z|[\x00-\x1f\\:*?"<>|]|^(con|prn|aux|nul|conin\$|conout\$|(com|lpt)[0-9\u00b9\u00b2\u00b3]) *(\.|\z)|^[^.~]{1,6}~[0-9]{1,6}(\.[^.]{0,3})?\z') { return $n }
        }
    }
}
# A mod package (docs/PACKAGE.md): vicemod.json, then asi/, scripts/<id>/ and data/, each optional. Exits on a bad one.
function Read-Package([string]$path, [string[]]$names) {
    try { $m = Read-ZipText $path 'vicemod.json' | ConvertFrom-Json } catch { Write-Host "$path`: vicemod.json is not valid JSON"; exit 1 }
    if (-not ($m.id -match '^[A-Za-z0-9_-]{1,64}$') -or (Get-BadName $m.id) -or -not $m.name -or -not $m.version) {
        Write-Host "$path`: vicemod.json needs an id (letters, digits, - and _), a name and a version"; exit 1
    }
    $id = $m.id
    $other = @($names | Where-Object { $_ -ne 'vicemod.json' -and $_ -notmatch "^(asi/[^/]+|scripts/$id/.+|data/.+)$" })
    if ($other) { Write-Host "$path`: $($other[0]) is outside asi/, scripts/$id/ and data/"; exit 1 }
    $asi = @($names | Where-Object { $_ -like 'asi/*' } | ForEach-Object { $_.Substring(4) })
    $notAsi = @($asi | Where-Object { [IO.Path]::GetExtension($_) -notin '.asi', '.dll' })
    if ($notAsi) { Write-Host "$path`: asi/$($notAsi[0]) is not an .asi or .dll"; exit 1 }
    $ours = @($asi | Where-Object { $_ -in $NotInPackage })
    if ($ours) { Write-Host "$path`: a package never carries $($ours[0]) (ViceHook and the loaders come from their own releases)"; exit 1 }
    $scripts = [bool]@($names | Where-Object { $_ -like "scripts/$id/*" })
    if ($scripts -and $names -notcontains "scripts/$id/main.lua") { Write-Host "$path`: scripts/$id/ has no main.lua"; exit 1 }
    $data = $null; $loose = @()
    $dataNames = @($names | Where-Object { $_ -like 'data/*' })
    if ($dataNames -and $names -contains 'data/vicerpf-mod.json') {  # a vicerpf mod folder: rebuilt by vicerpf
        try { $data = (Read-ZipText $path 'data/vicerpf-mod.json' | ConvertFrom-Json).name } catch { }
        if (-not $data) { Write-Host "$path`: data/vicerpf-mod.json has no name"; exit 1 }
        if (-not (Test-DataName $data)) { Write-Host "$path`: data/vicerpf-mod.json: the name can have letters, digits, spaces and - _ . in it, and starts with a letter, a digit or _"; exit 1 }
    } elseif ($dataNames) {  # loose files, data/<mount>/<path>: read in place of the game's by vicerpf_mods.dll
        $notMount = @($dataNames | Where-Object { $_ -notmatch '^data/[A-Za-z][A-Za-z0-9_]{0,14}/.' })
        if ($notMount) {
            Write-Host "$path`: $($notMount[0]) is not under data/<mount>/ (common, platform, update or g), and data/ has no vicerpf-mod.json"
            exit 1
        }
        $loose = @($dataNames | ForEach-Object { $_.Substring(5) })
    }
    if (-not ($asi -or $scripts -or $data -or $loose)) { Write-Host "$path`: the package has nothing in asi/, scripts/$id/ or data/"; exit 1 }
    [pscustomobject]@{ Path = $path; Id = $id; Name = $m.name; Version = $m.version; Count = $names.Count; Package = $true
                       Scripts = $scripts; Asi = $asi; Data = $data; Loose = $loose }
}
# Other launchers' packages (docs/PACKAGE.md, "Other formats"): Keystone's mod.json, VISE's mods.json and VISE's
# one-folder package (vise.mod.json). Their .asi files go into the mods folder, read from where they are in the zip; a
# mods.json Luau mod's scripts/*.luau and scripts/lib/*.luau go into scripts\ for ViceLuau; a vise.mod.json package
# goes whole into packages\<id>\, where ViceLuau loads its entry. What ViceHook can't run is refused, with why.
function Read-OtherPackage([string]$path, [string[]]$names) {
    $ks = @($names | Where-Object { $_ -match '^([^/]+/)?mod\.json$' })
    $vise = @($names | Where-Object { $_ -match '^([^/]+/)?mods\.json$' })
    $one = @($names | Where-Object { $_ -match '^([^/]+/)?vise\.mod\.json$' })
    $file = if ($ks.Count -eq 1) { $ks[0] } elseif ($vise.Count -eq 1) { $vise[0] } elseif ($one.Count -eq 1) { $one[0] } else { return $null }
    $top = $file.Substring(0, $file.Length - $file.Split('/')[-1].Length)  # '' or '<folder>/'
    if ($top -and @($names | Where-Object { -not $_.StartsWith($top) })) { return $null }
    $what = $file.Substring($top.Length)
    try { $m = Read-ZipText $path $file | ConvertFrom-Json } catch { Write-Host "$path`: $what is not valid JSON"; exit 1 }
    $plain = @($names | Where-Object { $_ -ne $file -and $_.Substring($top.Length) -notmatch '^(README|LICENSE|CHANGELOG)[^/]*$|\.(md|txt)$' })
    $files = [ordered]@{}  # where in the mods folder -> its zip entry: files other than the .asi
    if ($what -eq 'vise.mod.json') { return (Read-ViseFolder $path $names $file $top $m) }
    if ($what -eq 'mod.json') {  # Keystone (dazacode/keystone, docs/spec/mod-json.md)
        if ($m.spec -ne 1 -or $m.id -notmatch '^[a-z0-9-]+\.[a-z0-9-]+$' -or -not $m.name -or -not $m.version) {
            Write-Host "$path`: mod.json needs spec 1, an id (author.name), a name and a version"; exit 1
        }
        $fw = "$($m.framework.id)"
        $why = switch ("$($m.kind)") {
            'plugin' { if ($fw -notin 'vicehook', 'scripthook-vi', 'vise') { "a plugin for $(if ($fw) { $fw } else { 'no framework' }), which needs Keystone's own loader" } }
            'script' { "a script for $fw, and ViceHook runs only Lua scripts (as its own mods)" }
            'framework' { 'a mod framework itself, and ViceHook is one already' }
            default { "a $($m.kind) mod, for a framework that serves files" }
        }
        if ($why) { Write-Host "$path`: $($m.id) is $why. Not installed."; exit 1 }
        $entries = @("$top$($m.entry)")
        $id = $m.id.Replace('.', '_')
        if (Get-BadName $id) { Write-Host "$path`: $($m.id) is a name Windows keeps for itself. Not installed."; exit 1 }
    } else {  # VISE (letilav0/VISE, docs/luau-cookbook.md: mods.json)
        if ($m.schema -ne 'vise.mod_package.v1' -or $m.id -notmatch '^[A-Za-z0-9_-]{1,64}$' -or (Get-BadName $m.id) -or -not $m.name -or -not $m.version) {
            Write-Host "$path`: mods.json needs schema vise.mod_package.v1, an id, a name and a version"; exit 1
        }
        # A Luau mod (docs/luau-cookbook.md: files lists scripts/<name>.luau and scripts/lib/<module>.luau): ViceLuau runs
        # it from scripts\, the same place
        $listed = @($m.files | Where-Object { $_ } | ForEach-Object { "$_" })
        $luau = @($listed | Where-Object { $_ -like '*.luau' })
        $odd = @($luau | Where-Object { $_ -notmatch '^scripts/(lib/)?[A-Za-z0-9_.-]+\.luau$' -or $_ -match '\.\.' -or $names -notcontains "$top$_" })
        if ($odd) { Write-Host "$path`: $($odd[0]) is not a scripts/<name>.luau or scripts/lib/<name>.luau in the zip. Not installed."; exit 1 }
        foreach ($l in $luau) { $files[$l.Replace('/', '\')] = "$top$l" }
        $entries = @($listed | Where-Object { $_ -notlike '*.luau' } | ForEach-Object { "$top$_" })
        $id = $m.id
    }
    $bad = @($entries | Where-Object { [IO.Path]::GetExtension($_) -notin '.asi', '.dll' -or $names -notcontains $_ })
    if ((-not $entries -and -not $files.Count) -or $bad) { Write-Host "$path`: $(if ($bad) { "$($bad[0]) is not an .asi or .dll in the zip" } else { 'no plugin file is named' })"; exit 1 }
    $rest = @($plain | Where-Object { $_ -notin $entries -and $_ -notin @($files.Values) })
    if ($rest) { Write-Host "$path`: $($rest[0]) is beside the plugin, and this installer places only the plugin. Not installed."; exit 1 }
    $from = @{}
    foreach ($e in $entries) { $from[$e.Split('/')[-1]] = $e }
    $ours = @($from.Keys | Where-Object { $_ -in $NotInPackage })
    if ($ours) { Write-Host "$path`: a package never carries $($ours[0]) (ViceHook and the loaders come from their own releases)"; exit 1 }
    [pscustomobject]@{ Path = $path; Id = $id; Name = $m.name; Version = $m.version; Count = $names.Count; Package = $true
                       Scripts = $false; Asi = @($from.Keys); AsiFrom = $from; Data = $null; Files = $files }
}
# VISE's one-folder package (docs/modding-guide.md, "One-folder packages"): vise.mod.json (schema vise.mod.v1) on top of
# a folder named by its id, an entry .luau, and plugins it lists. The folder goes to packages\<id>\ as it is, but for
# the listed .asi files, which go into the mods folder as every plugin does (.so files are for Linux and stay out).
function Read-ViseFolder([string]$path, [string[]]$names, [string]$file, [string]$top, $m) {
    $id = "$($m.id)"
    $stem = $id.Split('.')[0].ToLower()
    if ($m.schema -ne 'vise.mod.v1' -or $id -cnotmatch '^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$' -or $id -match '\.\.|\.$' -or
        $stem -in 'lib', 'examples', 'con', 'prn', 'aux', 'nul' -or $stem -match '^(com|lpt)[1-9]$') {
        Write-Host "$path`: vise.mod.json needs schema vise.mod.v1 and an id VISE takes (letters, digits, ., _ and -)"; exit 1
    }
    if ($top -and $top -ne "$id/") { Write-Host "$path`: the folder is $($top.TrimEnd('/')) and vise.mod.json's id is ${id}: VISE needs them the same. Not installed."; exit 1 }
    $entry = "$($m.entry)"
    if ($entry -notmatch '\.luau$' -or $entry -match '\.\.|:|^[/\\]' -or $names -notcontains "$top$entry") {
        Write-Host "$path`: its entry, $entry, is not a .luau file in the package. Not installed."; exit 1
    }
    $plugins = @($m.plugins | Where-Object { $_ } | ForEach-Object { "$_" })
    $bridge = @($plugins | Where-Object { [IO.Path]::GetFileNameWithoutExtension($_).ToLower() -replace '^lib' -in 'vise-menu', 'vise-luau', 'vise-vfs', 'vise-mnk' })
    if ($bridge) { Write-Host "$path`: $($bridge[0]) has the name of one of VISE's own bridges, which VISE refuses too. Not installed."; exit 1 }
    $from = @{}; $files = [ordered]@{}
    foreach ($p in $plugins) {
        if ($p -match '\.\.|:|^[/\\]' -or [IO.Path]::GetExtension($p) -notin '.asi', '.so') { Write-Host "$path`: $p in plugins is not an .asi or .so in the package. Not installed."; exit 1 }
        if ($names -notcontains "$top$p") { Write-Host "  $p is in vise.mod.json's plugins but not in the package: left out, as VISE does"; continue }
        if ($p -like '*.asi') { $from[$p.Split('/')[-1]] = "$top$p" }
    }
    foreach ($n in $names) {
        $rel = $n.Substring($top.Length)
        if (-not $rel -or $n.EndsWith('/') -or $rel -in $plugins) { continue }
        if ($rel -match '\.\.|:') { Write-Host "$path`: $n is not a plain path in the package. Not installed."; exit 1 }
        $files["packages\$id\$($rel.Replace('/', '\'))"] = $n
    }
    $ours = @($from.Keys | Where-Object { $_ -in $NotInPackage })
    if ($ours) { Write-Host "$path`: a package never carries $($ours[0]) (ViceHook and the loaders come from their own releases)"; exit 1 }
    [pscustomobject]@{ Path = $path; Id = $id; Name = $(if ($m.name) { $m.name } else { $id }); Version = "$($m.version)"; Count = $names.Count
                       Package = $true; Scripts = $false; Asi = @($from.Keys); AsiFrom = $from; Data = $null; Files = $files }
}
# VISE's .vmod (schema vise.vmod.v1, letilav0/VISE scripts/vise-manage.py): a zip with vmod.json on top, whose files
# list gives every other file's SHA-256. Only plugins\<file>.asi or .dll become a package here; the rest needs VISE.
function Read-Vmod([string]$path, [string[]]$names) {
    try { $m = Read-ZipText $path 'vmod.json' | ConvertFrom-Json } catch { Write-Host "$path`: vmod.json is not valid JSON"; exit 1 }
    if ($m.schema -ne 'vise.vmod.v1') { return $null }
    if ($m.id -notmatch '^[a-z0-9]+(-[a-z0-9]+)*$' -or $m.id.Length -gt 64 -or (Get-BadName $m.id) -or -not $m.name -or -not $m.version -or -not $m.files) {
        Write-Host "$path`: vmod.json needs an id (lowercase letters, digits and -), a name, a version and its files"; exit 1
    }
    $payload = @($names | Where-Object { $_ -ne 'vmod.json' })
    $listed = @($m.files.PSObject.Properties | ForEach-Object Name)
    $odd = @($payload | Where-Object { $_ -notin $listed }) + @($listed | Where-Object { $_ -notin $payload })
    if ($odd) { Write-Host "$path`: $($odd[0]) is in the zip or in vmod.json's files, not both. Not installed."; exit 1 }
    $zip = Open-Zip $path
    try { $bad = @($payload | Where-Object { (Get-Sha256 (Get-EntryBytes $zip $_)) -ne $m.files.$_ }) } finally { $zip.Dispose() }
    if ($bad) { Write-Host "$path`: $($bad[0])'s SHA-256 is not the one vmod.json gives. Not installed."; exit 1 }
    $deps = @($m.depends | Where-Object { $_ })
    if ($deps) { Write-Host "$path`: $($m.id) needs $($deps -join ', ') first, which this installer can't check. Not installed."; exit 1 }
    foreach ($p in $payload) {
        $why = if ($p -like 'scripts/*') { "a Luau script, which needs VISE's Luau runtime" }
               elseif ($p -like 'mods/stream/*') { "a file for VISE's file overlay (vise-vfs)" }
               elseif ($p -like 'plugins/locales/*') { "a VISE menu translation" }
               elseif ($p -notmatch '^plugins/[^/]+\.(asi|dll)$') { 'not a plugin' }
        if ($why) { Write-Host "$path`: $p is $why. Not installed."; exit 1 }
    }
    $from = @{}
    foreach ($p in $payload) { $from[$p.Split('/')[-1]] = $p }
    $ours = @($from.Keys | Where-Object { $_ -in ($NotInPackage + 'vise_core.dll') })
    if ($ours) { Write-Host "$path`: a package never carries $($ours[0]) (ViceHook and the loaders come from their own releases)"; exit 1 }
    [pscustomobject]@{ Path = $path; Id = $m.id; Name = $m.name; Version = $m.version; Count = $names.Count; Package = $true
                       Scripts = $false; Asi = @($from.Keys); AsiFrom = $from; Data = $null }
}
# install.bat starts this script with -File, which hands -Mod a.zip,b.zip over as one string
$Mod = @($Mod | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
# Files dropped on install.bat: one full path each, commas and all. cmd cuts a path Explorer didn't quote at an & and
# takes a ^ out, so install.bat hands its whole command line over too: when all of it after install.bat is full paths,
# those are the files. Only for that install.bat: another mod's may call it. With an & (VICEHOOK_CUT) the paths come from
# here alone, so a name typed without its folder counts too: the & can be in install.bat's own folder, like C:\R&D.
$paths = @()
if ("$env:VICEHOOK_CMDLINE" -match '(?i)\s/c\s+""([^"]*\\install\.bat)"\s+(.*)"\s*$' -and $Matches[1] -eq $env:VICEHOOK_BAT) {
    $paths = @([regex]::Matches($Matches[2], '"([^"]*)"|([^"\s]+)') | ForEach-Object { $_.Groups[1].Value + $_.Groups[2].Value })
    if ($env:VICEHOOK_CUT) {
        if (@($paths | Where-Object { $_ -like '-*' })) { Write-Host 'With an & in the command, the options go first: install.bat -Menu None -Mod mod.zip. Nothing was changed.'; exit 1 }
    }
    elseif (@($paths | Where-Object { $_ -notmatch '^([A-Za-z]:\\|\\\\)' })) { $paths = @() }
}
if ($paths) { $Zips = $paths }
elseif ($env:VICEHOOK_CUT) { Write-Host 'A file name with an & in it can''t be read here. Rename the zip without the &, then drop it on install.bat again. Nothing was changed.'; exit 1 }
$Mod = @($Mod) + @($Zips | Where-Object { $_ })
$FromList = @($FromList | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$RemoveMod = @($RemoveMod | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

# The mod list (docs/PACKAGE.md, "From the mod list"): link-only entries, each its author's own release with the size
# and SHA-256 approved. -ListMods shows it; -FromList <ids> downloads each entry, checks it and installs it as -Mod
# would. A list on this PC (a path or file:// address) may name files on this PC too; one from the web, only GitHub
# release downloads.
$listEntries = @()
if ($ListMods -or $FromList) {
    $local = $ListUrl -notmatch '^https?://'
    try {
        if ($local) {
            $listPath = if ($ListUrl -match '^file:') { ([Uri]$ListUrl).LocalPath } else { (Resolve-Path -LiteralPath $ListUrl).ProviderPath }
            $listText = [IO.File]::ReadAllText($listPath)
        } else {
            $wc = New-Object Net.WebClient; $wc.Headers['User-Agent'] = 'ViceHook'; $wc.Encoding = [Text.Encoding]::UTF8
            $listText = $wc.DownloadString($ListUrl)
        }
        $list = $listText | ConvertFrom-Json
    } catch { Write-Host "The mod list could not be read from $ListUrl ($($_.Exception.Message)). Nothing was changed."; exit 1 }
    if ($list.schema -ne 1 -or $null -eq $list.mods) { Write-Host "$ListUrl is not a mod list (schema 1). Nothing was changed."; exit 1 }
    $listDir = if ($local) { Split-Path $listPath } else { $null }
    if ($ListMods) {
        Write-Host "Mod list ($ListUrl): links to each author's own release, not checked by ViceHook."
        foreach ($e in @($list.mods)) { Write-Host ("  {0,-24} {1} {2} by {3}: {4}" -f $e.id, $e.name, $e.version, $e.author, $e.summary) }
        if (-not $FromList) { exit 0 }
    }
    $never = $NotInPackage + 'Kerosene.asi', 'ViceHook-installed.json', 'ViceHook-installed.json.new'
    foreach ($id in $FromList) {
        $e = @($list.mods | Where-Object { $_.id -eq $id })[0]
        if (-not $e) { Write-Host "$id is not in the mod list. Nothing was changed. (-ListMods shows it.)"; exit 1 }
        if ($id -notmatch '^[A-Za-z0-9_-]{1,64}\z' -or (Get-BadName $id)) { Write-Host "$id is not a package id. Nothing was changed."; exit 1 }
        $url = "$($e.url)"
        $okUrl = $url -match '^https://github\.com/[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+/releases/download/[^/?#]+/[^/?#]+$'
        if (-not $okUrl -and $local -and $url -notmatch '^[a-z]+://' -and $url -notmatch '\.\.') { $okUrl = $true; $url = Join-Path $listDir $url }
        if (-not $okUrl) { Write-Host "$id`: its download is not a GitHub release file ($($e.url)). Nothing was changed."; exit 1 }
        if ("$($e.sha256)" -notmatch '^[0-9a-f]{64}$' -or [long]$e.size -lt 1) { Write-Host "$id`: the list gives no size and SHA-256 for it. Nothing was changed."; exit 1 }
        try {
            $bytes = if ($url -match '^https://') { $wc = New-Object Net.WebClient; $wc.Headers['User-Agent'] = 'ViceHook'; $wc.DownloadData($url) } else { [IO.File]::ReadAllBytes($url) }
        } catch { Write-Host "$id`: $($e.url) could not be downloaded ($($_.Exception.Message)). Nothing was changed."; exit 1 }
        $got = (Get-Sha256 $bytes).ToLower()
        if ($bytes.Length -ne [long]$e.size -or $got -ne $e.sha256) {
            Write-Host "$id`: the download is not the file the list approved ($($bytes.Length) bytes, SHA-256 $got; the list has $($e.size) and $($e.sha256)). Nothing was changed."; exit 1
        }
        $tmpDir = Join-Path ([IO.Path]::GetTempPath()) "ViceHook-list-$PID"
        New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
        $zipPath = Join-Path $tmpDir "$id.zip"
        [IO.File]::WriteAllBytes($zipPath, $bytes)
        Write-Host "$($e.name) $($e.version) by $($e.author), from the mod list: $($e.url) (size and SHA-256 checked; not checked by ViceHook)"
        if (-not @($e.copy)) { $Mod += $zipPath; continue }  # a Lua mod zip or a mod package: -Mod reads it
        # Copy rules, as the list gives them: a file to a name, or a folder (from ending in /) to a folder
        # some zips made on Windows store \ between folders: matched as /, read by their own name
        $byName = [ordered]@{}
        try {
            $zip = Open-Zip $zipPath
            try {
                Test-Unpack $zip
                foreach ($x in @($zip.Entries | Where-Object { $_.Name })) { $byName[$x.FullName.Replace('\', '/')] = $x.FullName }
            } finally { $zip.Dispose() }
        } catch { Write-Host "$id`: its zip can't be unpacked: $($_.Exception.GetBaseException().Message) Nothing was changed."; exit 1 }
        $names = @($byName.Keys)
        if (@($names | Where-Object { $_ -match '(^|/)\.\.(/|$)|:|^/' }).Count) { Write-Host "$id`: its zip has a path that leaves its folder. Nothing was changed."; exit 1 }
        $files = [ordered]@{}  # path in the mods folder -> entry
        foreach ($c in @($e.copy)) {
            $from, $to = "$($c.from)", "$($c.to)"
            $hits = if ($from.EndsWith('/')) { @($names | Where-Object { $_.StartsWith($from) } | ForEach-Object { @{ e = $_; t = $to + $_.Substring($from.Length) } }) }
                    elseif ($names -contains $from) { @(@{ e = $from; t = $to }) } else { @() }
            if (-not $hits) { Write-Host "$id`: $from is not in its zip. Nothing was changed."; exit 1 }
            foreach ($h in $hits) {
                $t2 = $h.t.Replace('/', '\')
                if (-not $t2 -or $t2 -match '(^|\\)\.\.(\\|$)|:|^\\' -or $t2.EndsWith('\')) { Write-Host "$id`: $($h.t) leaves the mods folder. Nothing was changed."; exit 1 }
                # The path as Windows writes it: .\x, x\\y and a dot at the end name the same place
                $full = try { [IO.Path]::GetFullPath("C:\m\$t2") } catch { '' }
                if (-not $full.StartsWith('C:\m\') -or $full.EndsWith('\')) { Write-Host "$id`: $($h.t) is not a file name. Nothing was changed."; exit 1 }
                $t2 = $full.Substring(5)
                # VICEHO~1.DLL is the short name Windows gives a file that has a longer one
                if (@($t2.Split('\') -match '^[^.~]{1,6}~[0-9]{1,6}(\.[^.]{0,3})?\z')) { Write-Host "$id`: $($h.t) is a short name Windows makes for another file. Nothing was changed."; exit 1 }
                if ($t2 -match '^ViceHook-mods(\\|$)') { Write-Host "$id`: it would put $t2 in the mods folder. Only install.bat writes in ViceHook-mods. Nothing was changed."; exit 1 }
                if ($t2.Split('\')[-1] -in $never) { Write-Host "$id`: it would put $($t2.Split('\')[-1]) in the mods folder, which comes from its own release. Nothing was changed."; exit 1 }
                if (Get-BadName $t2.Replace('\', '/')) { Write-Host "$id`: $($h.t) is not a name Windows can keep. Nothing was changed."; exit 1 }
                $files[$t2] = $byName[$h.e]
            }
        }
        $asi = [ordered]@{}; $other = [ordered]@{}
        foreach ($k in $files.Keys) { if ($k -notmatch '\\' -and $k -match '\.(asi|dll)$') { $asi[$k] = $files[$k] } else { $other[$k] = $files[$k] } }
        $listEntries += [pscustomobject]@{ Path = $zipPath; Id = $id; Name = "$($e.name)"; Version = "$($e.version)"; Count = $names.Count; Package = $true
                                        Scripts = $false; Asi = @($asi.Keys); AsiFrom = $asi; Files = $other; Data = $null }
    }
}
$mods = @($listEntries)
foreach ($z in $Mod) {
    if (Test-Path -LiteralPath $z -PathType Container) { Write-Host "$z is a folder. Give install.bat the mod's zip as you downloaded it, not the unzipped folder. Nothing was changed."; exit 1 }
    if (-not (Test-Path -LiteralPath $z -PathType Leaf)) { Write-Host "No file $z. Check the path, or drop the zip on install.bat. Nothing was changed."; exit 1 }
    $full = (Resolve-Path -LiteralPath $z).ProviderPath  # .Path of a \\server\share one starts with the provider's name
    # Nerr's .vmod has the same name as VISE's but no published format: only VISE's is read
    $nerr = "$z is a .vmod that isn't VISE's (no vmod.json with schema vise.vmod.v1), as Nerr's are. Those can't be installed yet."
    $unpacking = $false
    try {
        $zip = Open-Zip $full
        try {
            $all = @($zip.Entries | ForEach-Object { $_.FullName })
            # Unpack every file to nowhere first: a file that can't be unpacked empties the one it replaces
            $unpacking = $true
            Test-Unpack $zip
        } finally { $zip.Dispose() }
    } catch {
        $e = $_.Exception.GetBaseException()
        if ($unpacking) { Write-Host "$z can't be unpacked: $($e.Message) Download it again. If that doesn't help, unzip it, zip the same files again in Explorer (Compress to, ZIP File), and give install.bat that one. Nothing was changed."; exit 1 }
        Write-Host $(if ($z -like '*.vmod') { $nerr }
            elseif ($z -match '\.(asi|dll)$') { "$z is a plugin, not a zip. If you trust who made it, copy it into the mods folder yourself (docs\INSTALL.md says where that is). Nothing was changed." }
            elseif ($z -notlike '*.zip') { "$z is not a zip, and install.bat only takes zips. Look on the mod's page for a zip, or for its own install steps. Nothing was changed." }
            elseif ($e -is [IO.InvalidDataException]) { "$z is not a zip, or only part of one: the download probably stopped early. Download it again. Nothing was changed." }
            else { "$z could not be opened: $($e.Message) Nothing was changed." })
        exit 1
    }
    $names = @($all | Where-Object { $_ -notmatch '/\z' })
    if (@($names | Where-Object { $_ -match '(^|[/\\])\.\.([/\\]|$)|:|^[/\\]' }).Count) { Write-Host "$z has a path that leaves its folder: refused. Don't use this zip. Nothing was changed."; exit 1 }
    if (@($names | Where-Object { $_ -match '\\' }).Count) { Write-Host "$z has \ between its folder names, where a zip has /. Unzip it, zip the same files again in Explorer (Compress to, ZIP File), and give install.bat that one. Nothing was changed."; exit 1 }
    if ($null -ne ($odd = Get-BadName $all)) { Write-Host "$z has a file name that doesn't belong in a mod: $($odd -replace '[\x00-\x1f]', '?'). Nothing was changed."; exit 1 }
    if (@($names | Where-Object { $_ -match '(^|/)bin/ViceHook\.dll$' }).Count) { Write-Host "$z is ViceHook itself, not a mod. Unzip it to a folder and double-click the install.bat in there. Nothing was changed."; exit 1 }
    if ($names -contains 'vicemod.json') { $mods += Read-Package $full $names; continue }
    if ($names -contains 'vmod.json' -and ($o = Read-Vmod $full $names)) { $mods += $o; continue }
    if ($z -like '*.vmod') { Write-Host $nerr; exit 1 }
    if ($o = Read-OtherPackage $full $names) { $mods += $o; continue }
    $ids = @($names | ForEach-Object { if ($_ -match '^scripts/([A-Za-z0-9_-]+)/[^:\\]+$') { $Matches[1] } else { '' } } | Sort-Object -Unique)
    $bad = $ids.Count -ne 1 -or -not $ids[0] -or ($names -notcontains "scripts/$($ids[0])/main.lua")
    if ($bad) {
        Write-Host "$z is not a mod install.bat knows. A Lua mod zip has every file under scripts/<id>/, with scripts/<id>/main.lua. A mod package has vicemod.json, mod.json, mods.json or vise.mod.json on top."
        $plugin = @($names | Where-Object { $_ -like '*.asi' })
        $lua = @($ids | Where-Object { $_ -and $names -contains "scripts/$_/main.lua" })
        Write-Host $(if ($plugin) { "It has a plugin in it, $($plugin[0]). If you trust who made it, unzip it and copy that file into the mods folder yourself (docs\INSTALL.md says where that is)." }
            elseif ($lua.Count -gt 1) { "It has $($lua.Count) Lua mods in it, $($lua[0..($lua.Count - 2)] -join ', ') and $($lua[-1]), and install.bat takes one mod a zip. Get each mod's own zip, or unzip this one and copy the folders in scripts into the mods folder's scripts folder yourself (docs\INSTALL.md says where that is)." }
            elseif (@($names | Where-Object { $_ -match '/(main\.lua|vicemod\.json)$' }).Count) { "It looks like a mod's source, or a mod in a folder of its own. Get the zip from the mod's release page." }
            else { "Look on the mod's page for another zip, or for its own install steps." })
        Write-Host 'Nothing was changed.'
        exit 1
    }
    $mods += [pscustomobject]@{ Path = $full; Id = $ids[0]; Count = $names.Count; Package = $false; Scripts = $true; Asi = @(); Data = $null }
}

if (($Mod -or $FromList) -and $RemoveMod) { Write-Host 'Give -Mod or -RemoveMod, not both.'; exit 1 }
$modes = @(@{ Mod = [bool]($Mod -or $FromList); RemoveMod = [bool]$RemoveMod; Update = [bool]($Update -or $UpdateUrl); Uninstall = [bool]$Uninstall
              Doctor = [bool]$Doctor; Toggle = [bool]$Toggle; ListFolders = [bool]$ListFolders }.GetEnumerator() | Where-Object { $_.Value } | ForEach-Object { "-$($_.Key)" })
if ($modes.Count -gt 1) { Write-Host "Give one of $($modes -join ', '), not more."; exit 1 }
foreach ($n in $Toggle) {
    if ($n -notmatch '^[^\\/:*?"<>|]+\.(asi|dll)$') { Write-Host "$n is not a .asi or .dll file name"; exit 1 }
}
foreach ($r in $RemoveMod) { if ($r -notmatch '^[A-Za-z0-9_-]{1,64}$') { Write-Host "$r is not a package id"; exit 1 } }
$packages = @($mods | Where-Object { $_.Package })
if ($packages -or $RemoveMod) {
    $running = @(Get-Process -Name $GameProcess -ErrorAction SilentlyContinue | ForEach-Object { "$($_.ProcessName).exe" } | Sort-Object -Unique)
    if ($running) { Write-Host "The game is running ($($running -join ', ')): close it, then run this again. Nothing was changed."; exit 1 }
}
$ask = -not $NoPrompt -and -not $DryRun -and [Environment]::UserInteractive -and -not [Console]::IsInputRedirected
$settingsFile = Join-Path $LocalAppData 'ViceHook\installer.json'  # the game folder, once given
$vicerpfExe = $null
$vicerpfHome = Join-Path $LocalAppData 'ViceHook\vicerpf'     # the last installed release's vicerpf (see the end)
function Get-FileVersion([string]$path) {  # 0.0.0 for a file without one
    $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($path)
    [version]::new($v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart)
}
# vicerpf and the game folder, for a package's data\ (installing it, or removing a package that has one).
# -Update puts the new vicerpf in $vicerpfHome only, so the newer of that one and the one beside this script is used.
function Get-Vicerpf {
    if ($script:vicerpfExe) { return $script:vicerpfExe }
    $beside = @((Join-Path $PSScriptRoot 'vicerpf\vicerpf.exe'), (Join-Path $PSScriptRoot 'vicerpf.exe')) |
        Where-Object { [IO.File]::Exists($_) } | Select-Object -First 1
    $newest = @($beside, (Join-Path $vicerpfHome 'vicerpf.exe')) | Where-Object { $_ -and [IO.File]::Exists($_) } |
        Sort-Object { Get-FileVersion $_ }, { $_ -eq $beside } -Descending |
        Select-Object -First 1
    $found = if ($Vicerpf) { $Vicerpf }
             elseif ($c = Get-Command vicerpf -CommandType Application -ErrorAction SilentlyContinue) { $c[0].Source }
             else { $newest }
    if ($found -and [IO.File]::Exists($found)) { return ($script:vicerpfExe = $found) }
    if ($Vicerpf) { Write-Host "No vicerpf at $Vicerpf"; exit 1 }
    if ($DryRun -and $GetVicerpf) { Write-Host "vicerpf $($vicerpfPin.Version) would be downloaded"; return ($script:vicerpfExe = 'vicerpf.exe') }
    $get = $GetVicerpf -or ($ask -and (Read-Host "A package's data\ needs vicerpf, which isn't on this PC. Download vicerpf $($vicerpfPin.Version) from GitHub? (y/n)") -match '^y')
    if (-not $get) {
        Write-Host "A package's data\ needs vicerpf, and none was found: give it with -Vicerpf <vicerpf.exe>, or add -GetVicerpf to download vicerpf $($vicerpfPin.Version). Nothing was changed."
        exit 1
    }
    $zip = Join-Path ([IO.Path]::GetTempPath()) "vicerpf-$($vicerpfPin.Version)-$PID.zip"
    try { (New-Object Net.WebClient).DownloadFile($VicerpfUrl, $zip) } catch { Write-Host "vicerpf could not be downloaded from $VicerpfUrl`: $_"; exit 1 }
    $h = Get-Sha256 ([IO.File]::ReadAllBytes($zip))
    if ($h -ne $vicerpfPin.Sha256) {
        Remove-Item -LiteralPath $zip -Force
        Write-Host "The vicerpf download's SHA-256 is $h, not the $($vicerpfPin.Sha256) of vicerpf $($vicerpfPin.Version): not used. Nothing was changed."
        exit 1
    }
    $to = Join-Path $PSScriptRoot 'vicerpf'
    if (Test-Dir "$to.new") { Remove-Item -LiteralPath "$to.new" -Recurse -Force }
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, "$to.new")  # not Expand-Archive (see -Update)
    Remove-Item -LiteralPath $zip -Force
    $exe = Get-ChildItem -LiteralPath "$to.new" -Recurse -Filter vicerpf.exe | Select-Object -First 1
    # The loader goes in beside vicerpf.exe before the folder takes its place, so a failed download changes nothing
    $dll = Join-Path $exe.DirectoryName 'vicerpf_mods.dll'
    if (-not [IO.File]::Exists($dll)) {
        $bad = $null
        try { (New-Object Net.WebClient).DownloadFile($VicerpfLoaderUrl, $dll) } catch { $bad = "vicerpf_mods.dll could not be downloaded from ${VicerpfLoaderUrl}: $_" }
        if (-not $bad) {
            $h = Get-Sha256 ([IO.File]::ReadAllBytes($dll))
            if ($h -ne $loaderPin.Sha256) { $bad = "The vicerpf_mods.dll download's SHA-256 is $h, not the $($loaderPin.Sha256) of vicerpf-modloader $($loaderPin.Version): not used" }
        }
        if ($bad) {
            Remove-Item -LiteralPath "$to.new" -Recurse -Force -ErrorAction SilentlyContinue
            Write-Host "$bad. Nothing was changed."
            exit 1
        }
    }
    if (Test-Dir $to) { Remove-Item -LiteralPath $to -Recurse -Force }
    Move-Item -LiteralPath $exe.DirectoryName -Destination $to
    Remove-Item -LiteralPath "$to.new" -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "vicerpf $($vicerpfPin.Version) and its loader downloaded to $to (SHA-256 checked)"
    return ($script:vicerpfExe = Join-Path $to 'vicerpf.exe')
}
function Get-GameDir {
    $dir = $GameDir
    if (-not $dir -and [IO.File]::Exists($settingsFile)) { try { $dir = ([IO.File]::ReadAllText($settingsFile) | ConvertFrom-Json).gameDir } catch { } }
    if (-not $dir -and $ask) { $dir = Read-Host 'The game folder (the one with game_scarlett_master.exe)' }
    # Quotes come with a pasted path. A \ at the end would take the closing quote with it when vicerpf gets a path with a space
    $dir = "$dir".Trim('"', ' ')
    if ($dir.Length -gt 3) { $dir = $dir.TrimEnd('\') }
    if (-not $dir) { Write-Host "A package's data\ needs the game folder: give it with -GameDir <folder>. Nothing was changed."; exit 1 }
    if (-not [IO.File]::Exists((Join-Path $dir 'game_scarlett_master.exe'))) { Write-Host "No game_scarlett_master.exe in $dir`: that is not the game folder. Nothing was changed."; exit 1 }
    if (-not $DryRun) {
        New-Item -ItemType Directory -Force -Path (Split-Path $settingsFile) | Out-Null
        [IO.File]::WriteAllText($settingsFile, (@{ gameDir = $dir } | ConvertTo-Json))
    }
    $dir
}
if (@($packages | Where-Object { $_.Data })) { $null = Get-Vicerpf; $GameDir = Get-GameDir }

# -Update: the release zip, checked against its .sha256 before anything is changed; then installed as from bin\
if ($Update -or $UpdateUrl) {
    $url = $UpdateUrl
    if (-not $url) {
        try {
            $rel = Invoke-RestMethod -Uri 'https://api.github.com/repos/0x000NULL/vicehook/releases/latest' -Headers @{ 'User-Agent' = 'ViceHook' }
            $url = @($rel.assets | Where-Object { $_.name -match '^ViceHook-[\d.]+-windows-x64\.zip$' } | ForEach-Object browser_download_url)[0]
        } catch { }
        if (-not $url) { Write-Host 'GitHub did not answer with the latest release. Nothing was changed.'; exit 1 }
    }
    $tmp = Join-Path ([IO.Path]::GetTempPath()) "vicehook-update-$PID"
    if (Test-Dir $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
    New-Item -ItemType Directory -Path $tmp | Out-Null
    $zipFile = Join-Path $tmp 'release.zip'
    try {
        $wc = New-Object Net.WebClient
        $wc.DownloadFile($url, $zipFile)
        $sumText = $wc.DownloadString("$url.sha256")
    } catch { Write-Host "The release could not be downloaded from $url`: $_. Nothing was changed."; exit 1 }
    $want = if ($sumText -match '([0-9A-Fa-f]{64})') { $Matches[1].ToUpper() }
    $got = Get-Sha256 ([IO.File]::ReadAllBytes($zipFile))
    if (-not $want -or $got -ne $want) {
        Write-Host "The download's SHA-256 is $got, not the $want its .sha256 file gives: not installed. Nothing was changed."
        Remove-Item -LiteralPath $tmp -Recurse -Force
        exit 1
    }
    try {
        $zip = Open-Zip $zipFile
        try {
            $odd = Get-BadName @($zip.Entries | ForEach-Object { $_.FullName.Replace('\', '/') })
            if ($null -ne $odd) { throw "$odd is not a file name for a release." }
            Test-Unpack $zip
        } finally { $zip.Dispose() }
    } catch {
        Write-Host "The download can't be unpacked: $($_.Exception.GetBaseException().Message) Nothing was changed."
        Remove-Item -LiteralPath $tmp -Recurse -Force
        exit 1
    }
    # Not Expand-Archive: Windows PowerShell started from PowerShell 7 gets 7's Archive module, which fails here
    [IO.Compression.ZipFile]::ExtractToDirectory($zipFile, "$tmp\release")
    $From = Join-Path "$tmp\release" 'bin'
    Write-Host "Downloaded $url (SHA-256 checked): installing it"
}

$files = @()
$new = @{}         # file name -> SHA-256 of the file in bin\
$mine = 'unknown'  # the version of bin\ViceHook.dll
if (-not $mods -and -not $RemoveMod -and -not $Uninstall -and -not $Toggle -and -not $ListFolders -and -not ($Doctor -and -not (Test-Dir $From))) {
    # ViceHook.dll first: the files built for it wait when it can't be replaced
    # Never the loader (xinput1_4.dll): it goes beside a layer's program, and only with -Loader
    $files = @(Get-ChildItem -LiteralPath $From -File -ErrorAction SilentlyContinue |
               Where-Object { $_.Extension -in '.dll', '.asi' -and $_.Name -ne 'xinput1_4.dll' } |
               Sort-Object { $_.Name -ne 'ViceHook.dll' })
    if (-not ($files | Where-Object { $_.Name -eq 'ViceHook.dll' })) {
        Write-Host "No ViceHook.dll in $From`: run this from the unzipped ViceHook release."
        exit 1
    }
    foreach ($f in $files) {
        $b = [IO.File]::ReadAllBytes($f.FullName)
        $new[$f.Name] = Get-Sha256 $b
        if ($f.Name -eq 'ViceHook.dll' -and ($pe = Get-PeInfo $b)) { $mine = $pe.Version }
    }
}
# The versions ViceHook was released as, and this one: a build reporting one of them with another hash is a rebuild
$versions = @($official.Values | ForEach-Object { ($_ -split ' ')[1] }) + $mine

$targets = [ordered]@{}  # mods folder -> the layers that use it
function Add-Target([string]$layer, [string]$mods) {
    $full = [IO.Path]::GetFullPath($mods).TrimEnd('\')
    if (-not $targets.Contains($full)) { $targets[$full] = @() }
    if ($targets[$full] -notcontains $layer) { $targets[$full] += $layer }
}

# One larp's or VODKA's mods folders, the one a new install goes to first. It runs the first ViceHook.dll it meets, so
# only the folders that already hold ViceHook are updated: a new copy in a folder it loads earlier would run instead,
# without the ViceMenu.ini, scripts\ and ViceHook.ini beside the user's.
function Add-Order([string]$layer, [string[]]$order) {
    $order = @($order | Where-Object { $_ })
    if (-not $order) { return }
    $has = @($order | Where-Object { Test-HasHook $_ })
    foreach ($m in @(if ($has) { $has } else { $order[0] })) {
        $label = if ($m -eq $extra) { "VODKA (launcher's extra mods folder)" } elseif ($m -eq $lmd) { 'larp / VODKA (LARP_MODS_DIR)' } else { $layer }
        Add-Target $label $m
    }
}
# A layer with VISE beside its program (vise_core.dll). The two ran together on larp (one start per setup), so Enter
# installs there. No other layer was tested, and one player's game crashes with both on VODKA (#90), so there it
# takes a Y. TRUE to install. A run that can't ask skips the layer. Uninstall and
# -Doctor always go on (they only remove or read ViceHook's own files), and -ListFolders does too (it only looks).
# VICEHOOK_INSTALL_TEST_ANSWER stands in for the typed answer in tests/installtest.ps1.
$viseAnswers = @{}  # folder -> the answer already given, so a folder is asked once
$viseDirs = [ordered]@{}  # the folders VISE is in, for -Doctor
function Test-Vise([string]$dir) {
    if (-not [IO.File]::Exists((Join-Path $dir 'vise_core.dll'))) { return $true }
    $viseDirs[[IO.Path]::GetFullPath($dir).TrimEnd('\')] = $true
    if ($Uninstall -or $Doctor -or $ListFolders) { return $true }
    if ($viseAnswers.Contains($dir)) { return $viseAnswers[$dir] }
    $larp = [IO.File]::Exists((Join-Path $dir 'larp.exe'))
    $q = if ($larp) { "VISE is in $dir. Enter installs ViceHook beside it, or type N to skip this layer" }
         else { "VISE is in $dir. ViceHook beside VISE is only tested on larp. Enter skips this layer, or type Y to install ViceHook" }
    $a = if ($null -ne $env:VICEHOOK_INSTALL_TEST_ANSWER) { Write-Host "$q`: $env:VICEHOOK_INSTALL_TEST_ANSWER"; $env:VICEHOOK_INSTALL_TEST_ANSWER }
         elseif ($ask) { Read-Host $q }
    if ("$a" -match '^\s*y' -or ($larp -and $null -ne $a -and "$a" -notmatch '^\s*n')) {
        Write-Host "Installing ViceHook beside VISE in $dir. Put mods made for ViceHook in the mods folder, and leave VISE's own plugins in VISE's plugins folder. Run install.bat -Uninstall to take ViceHook out again."
        return ($viseAnswers[$dir] = $true)
    }
    Write-Host "Skipped $dir`: VISE is there. $(if ($null -eq $a) { 'To add ViceHook beside it, run install.bat in a window where it can ask.' } else { 'To add ViceHook beside it, run install.bat again.' }) Nothing there was changed."
    ($viseAnswers[$dir] = $false)
}
function Write-LoaderNote([string]$dir) {
    if (-not (Test-Loader (Read-Bytes (Join-Path $dir 'xinput1_4.dll')))) { return }
    if (Test-LarpRuntime $dir) {
        Write-Host "Warning: $dir has the ViceHook loader (xinput1_4.dll). larp-more-better loads mods itself, and with the loader beside larp.exe it may not start. To take the loader off: install.bat -RemoveLoader `"$dir`""
    } else {
        Write-Host "$dir has the ViceHook loader (xinput1_4.dll). It loads mods\ViceHook.dll, so it starts this ViceHook as well; a layer that loads its own mods doesn't need it (install.bat -RemoveLoader `"$dir`")."
    }
}

# What the user is told about runners that load no mods, or need a step by hand: each line once, after the search
$notes = New-Object 'System.Collections.Generic.List[string]'
function Add-Note([string]$text) { if (-not $notes.Contains($text)) { $notes.Add($text) } }
# <dir>\mods is Keystone's when it has a .keystone folder: it loads only mods with a mod.json, so never a target.
# With ViceHook in it already, it is one, to update it or take it out.
$keystones = @()
function Test-Keystone([string]$mods) {
    if (-not (Test-Dir (Join-Path $mods '.keystone'))) { return $false }
    if (@('ViceHook.dll', 'ViceMenu.ini', 'ViceHook-installed.json', 'ViceHook-installed.json.new' | Where-Object { [IO.File]::Exists("$mods\$_") })) {
        $script:keystones += $mods
        return $false
    }
    Add-Note "Found Keystone at $mods. It only loads mods with a ``mod.json``, so nothing was installed there."
    $true
}
# -Uninstall takes a folder with only the list too: ViceHook.dll can be gone or turned off while other files are left
function Test-HasHook([string]$mods) {
    [IO.File]::Exists("$mods\ViceHook.dll") -or [IO.File]::Exists("$mods\ViceMenu.ini") -or
        ($Uninstall -and ([IO.File]::Exists("$mods\ViceHook-installed.json") -or [IO.File]::Exists("$mods\ViceHook-installed.json.new")))
}
# DARNER_HOME moves darner's data, not its mods. By its code darner loads the mods folder beside darner.exe and the one
# beside that folder, then the one in LocalAppData. So DARNER_HOME\mods counts only with darner.exe there or one folder down.
function Test-DarnerHome {
    if (-not (Test-Dir $DarnerHome)) { return $false }
    foreach ($dir in @($DarnerHome) + @(try { [IO.Directory]::GetDirectories($DarnerHome) } catch { })) {
        if ([IO.File]::Exists((Join-Path $dir 'darner.exe'))) { return $true }
    }
    $false
}
# A folder named in another program's JSON config, or nothing: a missing file, a broken one, or a value that isn't a
# folder on a drive of this PC (never a network path or drive) is the same as no value.
function Get-ConfigDir([string]$file, [string]$key) {
    try {
        if (-not [IO.File]::Exists($file)) { return }
        $v = ([IO.File]::ReadAllText($file) | ConvertFrom-Json).$key
        if ($v -isnot [string] -or $v -notmatch '^[A-Za-z]:[\\/]') { return }
        if (([IO.DriveInfo]$v.Substring(0, 1)).DriveType -eq 'Network') { return }
        $v = [IO.Path]::GetFullPath($v).TrimEnd('\')
        if ($v.Length -gt 2 -and (Test-Dir $v)) { $v }
    } catch { }
}

# The programs of the runners ViceHook knows -> the runner's name. The original CNF-Larp, GIMZZY's build and the larps
# that load mods are all named larp.exe: only a mods folder tells them apart.
$runners = @{
    'larp.exe' = 'larp'; 'larp-nerr.exe' = 'larp (Nerr)'; 'vodka.exe' = 'VODKA'; 'kovak.exe' = 'Kovak'; 'MiniXS.exe' = 'MiniXS'
    'victory-amd.exe' = "Bogdy's VIctory"; 'victory-nvidia.exe' = "Bogdy's VIctory"; 'victory-intel.exe' = "Bogdy's VIctory"
    'vesper.exe' = 'Vesper'; 'kelvaroq-engine.exe' = 'Kelvaroq'; 'leonida.exe' = 'Leonida'; 'cnf.exe' = 'CNF'; 'enginehook.exe' = 'EngineHook'
}
$kelvaroqNote = "Found Kelvaroq. It needs ViceHook's adapter: open its Mods page, choose Add a script hook, and pick ``ViceHookKelvaroq.dll`` from the loader zip."
$skipped = @()
$larps = @()     # the folders a larp.exe is in
$vodkas = 0
$gameMods = @()  # mods folders with ViceHook beside a victory.exe: ReVIctory loads the one in the game folder first
$handled = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
# One runner's program: adds its mods folder, or the note that says why there is none. $kind is for the folders checked
# by name: 'loads' is a runner known to load mods (its mods folder is made), 'none' one known not to.
function Add-Runner([string]$dir, [string]$name, [string]$kind = '', [string]$layer = $runners[$name]) {
    $exe = Join-Path $dir $name
    if (-not $handled.Add($exe)) { return }
    if ($layer -eq 'Vesper') { Add-Note "Found Vesper at $exe. It has no mod loader, so nothing was installed there."; return }
    if ($layer -eq 'Kelvaroq') { Add-Note $kelvaroqNote; return }
    if ($layer -eq 'Leonida') { Add-Note "Found Leonida at $exe. It only loads mods with a ``mod.json``, so nothing was installed there."; return }
    if (-not (Test-Vise $dir)) { return }
    # EngineHook loads the mods folder beside it, and doesn't make one. Its settings file or data there: it is the one that is played
    if ($layer -eq 'EngineHook' -and ([IO.File]::Exists("$dir\enginehook.toml") -or (Test-Dir "$dir\data"))) { $kind = 'loads' }
    $isLarp = $layer -like 'larp*'
    $lmb = $isLarp -and (Test-LarpRuntime $dir)  # it loads mods, so no word about the loader
    # The mods folder beside the exe and, for a larp in bin\, the one beside bin\, which larp loads first. A larp in a
    # folder of another name loads the one above it too: taken when larp's launcher is there or ViceHook already is.
    # Only a mods folder that exists: copies of the exe (backups, build folders) have none.
    $own = Join-Path $dir 'mods'
    $beside = @($own)
    if (($parent = Split-Path $dir)) {
        $above = Join-Path $parent 'mods'
        if ((Split-Path $dir -Leaf) -eq 'bin' -or ($isLarp -and ([IO.File]::Exists((Join-Path $parent 'larp-launcher.exe')) -or
            (-not (Test-Dir $own) -and (Test-HasHook $above))))) { $beside = @($above, $own) }
    }
    $beside = @($beside | Where-Object { -not (Test-Keystone $_) })
    $there = @($beside | Where-Object { Test-Dir $_ })
    if ($kind -eq 'loads' -and -not $there -and $beside) { $there = @($beside[0]) }
    $usesHome = $false  # larp gets its own mods folder in AppData
    if ($layer -eq 'VODKA') { Add-Order $layer ($there + $extra + $lmd); $script:vodkas++ }
    elseif (-not $isLarp) { Add-Order $layer $there }
    # The original CNF-Larp doesn't load larp's own mods folder either, so that one is not made for it
    elseif ($kind -eq 'none' -and -not $there -and -not (Test-Dir "$larpHome")) { }
    else {
        # larp-more-better and larp's own launcher set LARP_MODS_DIR themselves
        $shared = if (-not "$dir\".StartsWith("$LocalAppData\larp-more-better\", 'OrdinalIgnoreCase') -and
            -not ($parent -and [IO.File]::Exists((Join-Path $parent 'larp-launcher.exe')))) { $lmd }
        Add-Order $layer ($there + $larpHome + $shared)
        $usesHome = [bool]$larpHome
    }
    if (-not $beside) { }  # only Keystone's, which has its own note
    elseif (-not $there) {
        if ($layer -eq 'VODKA') { $script:skipped += "$layer at $exe (no mods folder beside it)" }
        elseif ($usesHome) { Add-Note "Found larp at $exe. It has no ``mods`` folder beside it, so larp uses its own, $larpHome.$(if (-not $lmb) { " If your build loads no mods (GIMZZY, the original CNF-Larp), make a ``mods`` folder beside it, run this again, and put ViceHook's ``xinput1_4.dll`` beside ``larp.exe``. That is not tested on the original CNF-Larp." })" }
        elseif ($isLarp) { Add-Note "Found larp at $exe, with no mods folder. Make a ``mods`` folder beside it and run this again.$(if (-not $lmb) { " If your build loads no mods (GIMZZY, the original CNF-Larp), also put ViceHook's ``xinput1_4.dll`` beside ``larp.exe``. That is not tested on the original CNF-Larp." })" }
        elseif ($layer -eq 'Kovak') {
            if (-not (Test-Dir "$AppData\app.kovak\mods")) { Add-Note "Found Kovak at $exe, with no mods folder. Its mods folder is ``%APPDATA%\app.kovak\mods``: if yours loads mods, make it and run this again." }
        }
        elseif ($layer -eq 'CNF') { Add-Note "Found CNF at $exe, with no mods folder. To try ViceHook there, make a ``mods`` folder beside ``cnf.exe``, run this again, and put ViceHook's ``xinput1_4.dll`` beside ``cnf.exe``. ViceHook's release notes say what we tried on CNF." }
        else { Add-Note "Found $layer at $exe, with no mods folder. If yours loads mods, make a ``mods`` folder beside it and run this again." }
    }
    elseif ($layer -eq 'CNF') {
        if (-not (Test-Loader (Read-Bytes (Join-Path $dir 'xinput1_4.dll')))) { Add-Note "Found CNF at $exe. If there is no new ``ViceHook.log`` in the ``mods`` folder after a start, put ViceHook's ``xinput1_4.dll`` beside ``cnf.exe``. ViceHook's release notes say what we tried on CNF." }
    }
    elseif ($layer -eq 'EngineHook') { Add-Note "EngineHook keeps all mods off after a game that crashed or was force-closed. Its Mods page turns them on again." }
    elseif ($name -eq 'larp-nerr.exe') { Add-Note "Nerr loads mods only with LARP_LOAD_MODS=1. Its Mods page turns that on (Load local DLL and ASI mods)." }
    elseif ($layer -eq "Bogdy's VIctory" -and $files -and ($b = Read-Bytes "$($there[0])\ViceHook.dll") -and -not $official[($h = Get-Sha256 $b)] -and $h -ne $new['ViceHook.dll']) {
        Add-Note "Bogdy's VIctory comes with its own ViceHook.dll, in $($there[0]). When this install replaces it, the old one is kept in ViceHook-backup beside that mods folder."
    }
    Write-LoaderNote $dir
    if ($isLarp) {
        $script:larps += $dir
        if ([IO.File]::Exists((Join-Path $dir 'ViceHook.dll')) -and -not [IO.File]::Exists((Join-Path $dir 'vise_core.dll'))) {
            Write-Host "Warning: $dir\ViceHook.dll, beside larp.exe (where Riptide puts it), can load instead of the one in mods: move it out of that folder."
        }
    }
}
# Every runner's program in one folder
function Add-RunnersIn([string]$dir, [string]$kind = '') {
    # listed first: a folder this user can't read has none, and an error in Add-Runner still shows
    $exes = @(try { [IO.Directory]::GetFiles($dir, '*.exe') | Split-Path -Leaf } catch { })
    foreach ($name in $exes) {
        if ($runners.ContainsKey($name)) { Add-Runner $dir $name $kind }
        # without the game beside it, it is another VIctory, unzipped
        elseif ($name -eq 'victory.exe' -and [IO.File]::Exists("$dir\game_scarlett_master.exe") -and (Test-HasHook "$dir\mods")) { $script:gameMods += "$dir\mods" }
    }
}
# VODKA as AmericasLauncher has it: built in sources\ of its own folder or of CustomRunnersDir, and the release it
# installs in VodkaInstallDir. VODKA always loads mods beside its exe. AmericasLauncher 3.5.4 and later also has it load
# the mods folder of the installed one, first, and a second file of the same name is skipped: ViceHook there is updated too.
function Add-AmericasLauncher([string]$root) {
    $config = Join-Path $root 'config.json'
    $installed = Get-ConfigDir $config 'VodkaInstallDir'
    if ($installed -and [IO.File]::Exists("$installed\vodka.exe")) { Add-Runner $installed 'vodka.exe' 'loads' }
    foreach ($r in $root, (Get-ConfigDir $config 'CustomRunnersDir')) {
        $release = "$r\sources\vodka\target\release"
        if (-not $r -or -not [IO.File]::Exists("$release\vodka.exe") -or -not $handled.Add("$release\vodka.exe") -or -not (Test-Vise $release)) { continue }
        $script:vodkas++
        Add-Target 'VODKA (built by AmericasLauncher)' "$release\mods"
        foreach ($m in $(if ($installed) { "$installed\mods" }), "$LocalAppData\VODKA\mods", $extra, $lmd) {
            if ($m -and (Test-HasHook $m)) { Add-Order 'VODKA' $m }
        }
        Write-LoaderNote $release
    }
}

# VODKA's launcher gives the vodka.exe it starts an extra mods folder (as LARP_MODS_DIR), which VODKA loads first
$extra = $null
$config = if (Test-Dir $AppData) { Join-Path $AppData 'app.skuza.vodka\launcher-config.json' }
if ($config -and [IO.File]::Exists($config)) {
    try {
        $extra = ([IO.File]::ReadAllText($config) | ConvertFrom-Json).paths.modsDir
        if (-not ($extra -and [IO.Path]::IsPathRooted($extra) -and (Test-Dir $extra))) { $extra = $null }
    } catch { $extra = $null; Write-Host "Could not read $config, so VODKA's extra mods folder (if it has one) is left out." }
}
$lmd = if (Test-Dir $LarpModsDir) { $LarpModsDir }  # larp and VODKA load it too
$darnerHere = Test-DarnerHome
$larpHome = $null  # larp's own mods folder, the last in every larp.exe's order
if (Test-Dir $LocalAppData) {
    # VIctory keeps its data in VICTORY_HOME when that is set
    if (-not (Test-Dir $VictoryHome) -and (Test-Dir (Join-Path $LocalAppData 'victory')) -and (Test-Vise (Join-Path $LocalAppData 'victory'))) {
        Add-Target 'VIctory' (Join-Path $LocalAppData 'victory\mods')
        Write-LoaderNote (Join-Path $LocalAppData 'victory')
    }
    if (-not $darnerHere -and ((Test-Dir $DarnerHome) -or (Test-Dir (Join-Path $LocalAppData 'darner')))) {
        Add-Target 'darner' (Join-Path $LocalAppData 'darner\mods')
    }
    if (Test-Dir (Join-Path $LocalAppData 'larp')) { $larpHome = Join-Path $LocalAppData 'larp\mods' }
    # VODKA's setup installs it here, where the search below doesn't look (it skips AppData). VODKA loads the extra
    # folder first; a new install goes beside vodka.exe, where Kerosene's loader looks too.
    if ([IO.File]::Exists((Join-Path $LocalAppData 'VODKA\vodka.exe'))) { Add-Runner (Join-Path $LocalAppData 'VODKA') 'vodka.exe' 'loads' }
    # The runners in AppData, by name: the search skips it. larp-more-better and LarpCity's larp are known to load mods, the
    # next two only by AmericasLauncher's word, and the last two are known not to. larp-more-better 0.9 has no bin folder.
    foreach ($n in 'larp-more-better', 'larp-more-better\bin', 'CNF-Larp-Community\bin') { Add-RunnersIn "$LocalAppData\$n" 'loads' }
    foreach ($n in 'CNF-Larp-AMD\bin', 'minixs') { Add-RunnersIn "$LocalAppData\$n" }
    foreach ($n in 'CNF-Larp', 'gimzzylarp') { Add-RunnersIn "$LocalAppData\$n\bin" 'none' }
    # Bogdy's launcher keeps each version in a folder of its own, some with only a victory.exe
    foreach ($dir in @("$LocalAppData\VIctoryBogdy") + @(try { [IO.Directory]::GetDirectories("$LocalAppData\VIctoryBogdy\launcher\versions") } catch { })) {
        foreach ($name in 'victory-amd.exe', 'victory-nvidia.exe', 'victory-intel.exe', 'victory.exe') {
            if ([IO.File]::Exists("$dir\$name")) { Add-Runner $dir $name '' "Bogdy's VIctory"; break }
        }
    }
    Add-AmericasLauncher "$LocalAppData\AmericasLauncher"
    # VILauncher builds a runner in target\<owner>_<repo> of its own folder or of the one set in it
    $settings = if (Test-Dir $AppData) { Get-ConfigDir "$AppData\VILauncher\settings.json" 'install_dir' }
    foreach ($root in "$LocalAppData\VILauncher", "$LocalAppData\Mandyhub", "$LocalAppData\VI Launcher", $settings) {
        if (-not $root) { continue }
        foreach ($build in @(try { [IO.Directory]::GetDirectories("$root\target") } catch { })) {
            foreach ($sub in '', '\bin', '\Larp', '\Larp\bin', '\target\release') { Add-RunnersIn "$build$sub" }
        }
    }
}
if (Test-Dir $AppData) {
    foreach ($n in @('Vodka-RDNA', 'app.vglalala.vodka-rdna'), @('Kovak', 'app.kovak')) {
        if ((Test-Dir "$AppData\$($n[1])\mods") -and -not (Test-Keystone "$AppData\$($n[1])\mods")) { Add-Order $n[0] "$AppData\$($n[1])\mods" }
    }
}
foreach ($r in $LocalAppData, $AppData) { if ($r -and (Test-Dir "$r\Kelvaroq")) { Add-Note $kelvaroqNote } }
if ($darnerHere) { Add-Target 'darner' (Join-Path $DarnerHome 'mods') }
if ((Test-Dir $VictoryHome) -and (Test-Vise $VictoryHome)) { Add-Target 'VIctory' (Join-Path $VictoryHome 'mods') }

# The runners elsewhere: a breadth-first walk, skipping system folders and links.
if (-not $SearchRoot) {
    $SearchRoot = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady } |
                    ForEach-Object { $_.RootDirectory.FullName }) + @($env:USERPROFILE)
}
$skip = @('Windows', '$Recycle.Bin', 'System Volume Information', 'ProgramData', 'AppData', 'node_modules', '.git')
Write-Host "Looking for the runners' programs in $($SearchRoot -join ', ') (up to $Depth folders deep; this can take a minute)..."
$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
$queue = New-Object 'System.Collections.Generic.Queue[object]'
foreach ($r in $SearchRoot) { if (Test-Dir $r) { $queue.Enqueue(@([IO.Path]::GetFullPath($r), 0)) } }
$dirs = New-Object 'System.Collections.Generic.List[string]'
while ($queue.Count) {
    $dir, $d = $queue.Dequeue()
    if (-not $seen.Add($dir)) { continue }
    if ((Split-Path $dir -Leaf) -eq 'AmericasLauncher') { Add-AmericasLauncher $dir }  # beside a portable AmericasLauncher
    $dirs.Add($dir)
    if ((Split-Path $dir -Leaf) -eq 'mods') { [void](Test-Keystone $dir) }
    if ($d -ge $Depth) { continue }
    try {
        foreach ($sub in [IO.Directory]::EnumerateDirectories($dir)) {
            $leaf = Split-Path $sub -Leaf
            # cargo's own copies of a program it built: never the one that is started (-Uninstall still looks)
            if ($leaf -eq 'deps' -and $dir -match '\\(release|debug)$' -and -not $Uninstall) { continue }
            if ($skip -contains $leaf -or ([IO.File]::GetAttributes($sub) -band [IO.FileAttributes]::ReparsePoint)) { continue }
            $queue.Enqueue(@($sub, ($d + 1)))
        }
    } catch { }  # a folder this user can't read
}
# After every launcher was read: a VODKA that one names is known to load mods, so it is not skipped
foreach ($dir in $dirs) { Add-RunnersIn $dir }
# ReVIctory: mods in the game folder first, then its own
if ((Test-Dir $LocalAppData) -and (Test-Dir "$LocalAppData\revictory")) {
    Add-Order 'ReVIctory' ($gameMods + "$LocalAppData\revictory\mods")
    Add-Note 'ReVIctory loads mods only with VICTORY_MODS=1: set it under Launch Overrides in its launcher.'
}
if ($larpHome -and -not $larps) { Add-Order 'larp' $larpHome, $lmd }
if ($extra -and -not $vodkas) { Add-Order 'VODKA' $extra, $lmd }
if ($lmd -and -not ($larpHome -or $larps -or $extra -or $vodkas)) { Add-Target 'larp / VODKA (LARP_MODS_DIR)' $lmd }
foreach ($m in $keystones) {  # no runner beside it named this one
    if (@($targets.Keys) -notcontains [IO.Path]::GetFullPath($m).TrimEnd('\') -and (Test-Vise (Split-Path $m))) { Add-Target 'Keystone' $m }
}
foreach ($m in $ModsFolder) { Add-Target 'given' $m }
# An older install.ps1 put ViceHook in DARNER_HOME\mods, wherever darner.exe was
if (-not $darnerHere -and (Test-Dir $DarnerHome)) {
    $old = [IO.Path]::GetFullPath((Join-Path $DarnerHome 'mods')).TrimEnd('\')
    if ((Test-HasHook $old) -and -not $targets.Contains($old)) {
        Write-Host "There is a ViceHook in $old too. darner doesn't load mods from there, so it was left as it is. To take it out, run install.bat -Uninstall -ModsFolder `"$old`"."
    }
}
foreach ($s in $skipped) { Write-Host "Skipped ${s}: make that folder, or name it with -ModsFolder" }
if (-not $Uninstall) { foreach ($n in $notes) { Write-Host $n } }
if ($files -and -not $larps -and (Test-Dir $LocalAppData) -and (Test-Dir (Join-Path $LocalAppData 'larp'))) {
    Write-Host "No larp.exe found. larp loads the mods folders beside its program first: if a mod put a ViceHook.dll there, run install.bat -ModsFolder <that folder>."
}

if ($ListFolders) { $targets.Keys; exit 0 }
if (-not $targets.Count -and @($viseAnswers.Values | Where-Object { -not $_ }).Count) {
    Write-Host ""
    Write-Host "Nothing installed: the layers found have VISE, and they were skipped (see above)."
    exit 0
}
if (-not $targets.Count) {
    Write-Host ""
    if ($notes.Count -and -not $Uninstall) {
        Write-Host "Nothing installed: the runners found load no mods, or need the step above first."
        exit 1
    }
    Write-Host "No layer found. Run the game once under your layer, or name the mods folder: install.bat -ModsFolder <folder>"
    exit 1
}

$row = '  {0,-16} {1}'
# The latest full release of Kerosene: its zip, checked against the release's SHA256SUMS, read into memory once.
# Returns the version and the files a mods folder gets (Kerosene.asi and Kerosene\...), or $null after saying why.
$kerosene = $null
function Get-Kerosene {
    if ($script:kerosene) { return $script:kerosene }
    if ($script:kerosene -eq $false) { return $null }
    $why = $null
    try {
        $wc = New-Object Net.WebClient
        $wc.Headers['User-Agent'] = 'ViceHook'
        $rel = $wc.DownloadString($KeroseneUrl) | ConvertFrom-Json
        # Two zips per release (larp, victory-darner) whose Kerosene files are the same; they differ in Ashton's installers
        $asset = @($rel.assets | Where-Object { $_.name -match '^Kerosene-(.+)-(victory-darner|larp)\.zip$' } | Sort-Object { $_.name -notlike '*-victory-darner.zip' })[0]
        $sums = @($rel.assets | Where-Object { $_.name -match '^Kerosene-.+-SHA256SUMS\.txt$' })[0]
        if ($rel.prerelease -or $rel.draft) { $why = "release $($rel.tag_name) is not a full release" }
        elseif (-not $asset -or -not $sums) { $why = "release $($rel.tag_name) has no Kerosene zip and SHA256SUMS file by the names this installer knows" }
        else {
            $ver = $asset.name -replace '^Kerosene-(.+)-(victory-darner|larp)\.zip$', '$1'
            $bytes = $wc.DownloadData($asset.browser_download_url)
            $want = @($wc.DownloadString($sums.browser_download_url) -split "`n" | ForEach-Object {
                if ($_.Trim() -match '^([0-9A-Fa-f]{64}) +\*?(.+)$' -and $Matches[2] -eq $asset.name) { $Matches[1].ToUpper() } })[0]
            $got = Get-Sha256 $bytes
            if ($got -ne $want) { $why = "$($asset.name)'s SHA-256 is $got, not the $want of its SHA256SUMS file" }
            else {
                $zip = New-Object IO.Compression.ZipArchive (New-Object IO.MemoryStream (, $bytes))
                try {
                    $names = @($zip.Entries | ForEach-Object FullName)
                    $files = [ordered]@{}  # path in the mods folder -> bytes
                    if ($null -ne (Get-BadName $names)) { $why = "$($asset.name) has a file name that doesn't belong in it" }
                    else { try { Test-Unpack $zip } catch { $why = "$($asset.name) can't be unpacked ($($_.Exception.GetBaseException().Message))" } }
                    if (-not $why) {
                        foreach ($e in @($zip.Entries | Where-Object { $_.Name -and ($_.FullName -eq 'mods/Kerosene.asi' -or $_.FullName -like 'mods/Kerosene/*') })) {
                            $files[$e.FullName.Substring(5).Replace('/', '\')] = Get-EntryBytes $zip $e.FullName
                        }
                        if (-not $files.Contains('Kerosene.asi')) { $why = "$($asset.name) has no mods/Kerosene.asi" }
                    }
                } finally { $zip.Dispose() }
            }
        }
    } catch { $why = "it could not be downloaded from $KeroseneUrl ($($_.Exception.Message))" }
    if ($why) {
        $script:noKerosene = $why  # the caller says it, with what the folder gets instead
        $script:kerosene = $false
        return $null
    }
    Write-Host "Kerosene v$ver from github.com/ACDevkit/Kerosene ($($asset.name), SHA-256 checked)"
    $script:kerosene = [pscustomobject]@{ Version = $ver; Files = $files }
    $script:kerosene
}
# Kerosene's files into the mods folder DIR. Returns the ones placed (file, sha256) for ViceHook-installed.json, or
# $null when one was not. A Kerosene that is turned off stays as it is, but not with $on (a dry run that would turn it on).
# A file here that isn't in $k and isn't what this installer put there ($was, from Read-Installed) goes to $bak first: the
# player changed it.
function Install-Kerosene([string]$dir, $k, [bool]$on, [string]$bak, $was) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    $to = Join-Path $dir 'Kerosene.asi'
    if (-not $on -and -not [IO.File]::Exists($to) -and ([IO.File]::Exists("$to.disabled") -or [IO.File]::Exists("$to.off"))) { Write-Host ($row -f 'Kerosene.asi', "kept off (turned off here), Kerosene not updated"); return , @() }
    $placed = @(); $count = 0; $kept = 0
    $listed = @{}  # file and SHA-256 of what this installer put here
    foreach ($f in @($was.files | Where-Object { $_ })) { $listed["$($f.file)|$($f.sha256)"] = $true }
    try {
        foreach ($n in $k.Files.Keys) {
            $b = $k.Files[$n]
            $h = Get-Sha256 $b
            $out = Join-Path $dir $n
            $old = Read-Bytes $out
            if ($null -eq $old -or ($o = Get-Sha256 $old) -ne $h) {
                if ($null -ne $old -and -not $listed["$n|$o"]) { $null = Backup-File $bak $n.Replace('/', '_').Replace('\', '_') $old; $kept++ }
                if (-not $DryRun) {
                    New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                    [IO.File]::WriteAllBytes($out, $b)
                }
                $count++
            }
            $placed += [ordered]@{ file = $n; sha256 = $h }
        }
    } catch { Write-Host ($row -f 'Kerosene', "NOT installed (in use? close the game and run this again): $_"); return $null }
    Write-Host ($row -f 'Kerosene', $(if ($count) { "v$($k.Version): $count of its $($k.Files.Count) files ${would}copied" } else { "v$($k.Version), already this version" }))
    if ($kept) { Write-Host ($row -f 'Kerosene', "$kept of the files here ${would}copied to $bak first (changed, or from another version)") }
    , $placed
}

# The record of package ID in the mods folder DIR, as its last install wrote it; an empty one when there is none to read
function Read-Record([string]$dir, [string]$id) {
    $r = try { [IO.File]::ReadAllText((Join-Path $dir "ViceHook-mods\$id.json")) | ConvertFrom-Json } catch { $null }
    if ($r -is [pscustomobject]) { $r } else { [pscustomobject]@{} }
}
$script:wouldGo = @()  # the packages a dry run has taken out so far, as DIR|ID
# The files that the records of the other packages in DIR name, each with that package's id. LINES of ID's own record are
# the ones it gives up: where the file there is the one ID put there, the others' records get its SHA-256, so the last
# package that has it can take it out. A dry run with more than one package doesn't see that part.
function Get-OthersFiles([string]$dir, [string]$id, $lines) {
    $of = @{}; $ours = @{}
    foreach ($l in @($lines | Where-Object { $_ })) { if (Test-Inside $dir "$($l.file)") { $ours["$($l.file)"] = "$($l.sha256)" } }
    foreach ($r in @(Get-ChildItem -Path (Join-Path ([Management.Automation.WildcardPattern]::Escape($dir)) 'ViceHook-mods\*.json') -File -ErrorAction SilentlyContinue)) {
        if ($r.BaseName -eq $id -or $script:wouldGo -contains "$dir|$($r.BaseName)") { continue }
        $x = Read-Record $dir $r.BaseName
        $new = $false
        foreach ($l in @(@($x.asi) + @($x.files) | Where-Object { $_ -and $_.file })) {
            $f = "$($l.file)"; $of[$f] = $r.BaseName; $h = $ours[$f]
            if (-not $h -or $h -eq "$($l.sha256)") { continue }
            if (@(Get-OnOrOff (Join-Path $dir $f) | Where-Object { (Get-FileSha256 $_) -eq $h })) { $l | Add-Member sha256 $h -Force; $new = $true }
        }
        if (-not $new -or $DryRun) { continue }
        try { Write-Whole $r.FullName ($x | ConvertTo-Json -Depth 4) }
        catch { Write-Host "  ViceHook-mods\$($r.Name) NOT updated (in use?): -RemoveMod $($r.BaseName) will leave a file this package has too" }
    }
    $of
}
# The files that LINES of the last version's record name and the new version ($KEEP) doesn't have, taken out when they
# are still the ones it put there, turned off or not, and no other package has them ($OTHERS, from Get-OthersFiles).
# Gives back the lines of those that are in use.
function Remove-OldFiles([string]$dir, $lines, [string[]]$keep, $others) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    foreach ($x in @($lines | Where-Object { $_ })) {
        $f = "$($x.file)"
        if ($keep -contains $f -or -not (Test-Inside $dir $f)) { continue }
        if ($others[$f]) { Write-Host ($row -f $f, "kept: $($others[$f]) has it too"); continue }
        $left = $false
        foreach ($p in @(Get-OnOrOff (Join-Path $dir $f))) {
            $h = Get-FileSha256 $p
            if ($h -and $h -ne "$($x.sha256)") { Write-Host ($row -f $f, "kept: the new version doesn't have it, but it changed since the package put it there"); continue }
            try {
                if (-not $h) { throw 'in use' }
                if (-not $DryRun) { Remove-Item -LiteralPath $p -Force }
                Write-Host ($row -f $f, "${would}removed: the new version doesn't have it")
            } catch { Write-Host ($row -f $f, "NOT removed (in use?): the new version doesn't have it"); $left = $true }
        }
        if ($left) { [ordered]@{ file = $f; sha256 = "$($x.sha256)" } } elseif (-not $DryRun) { Remove-EmptyUp $dir $f }
    }
}
# Runs vicerpf with ARGUMENTS and gives its lines; the exit code is in $LASTEXITCODE. vicerpf writes its warnings to the
# error output, and Windows PowerShell 5.1 with 'Stop' ends this script and vicerpf at the first one. A vicerpf that can't
# start (a virus scanner took it) leaves the last program's exit code, so that is set to -1 first. An empty line there turns
# into the name of a .NET class as text, so the message is taken.
function Invoke-Vicerpf([string[]]$arguments) {
    $ErrorActionPreference = 'Continue'
    $global:LASTEXITCODE = -1
    try { & (Get-Vicerpf) @arguments 2>&1 | ForEach-Object { if ($_ -is [Management.Automation.ErrorRecord]) { $_.Exception.Message } else { "$_" } } } catch { "$_" }
}
# Why "vicerpf mod VERB" with exit code CODE did not work
function Get-VicerpfFault([string]$verb, [int]$code) {
    if ($code -eq -1) { "vicerpf couldn't start" } else { "vicerpf mod $verb failed (exit $code)" }
}
# The data mod NAME, taken out of the mods folder DIR by vicerpf. Returns $false when it could not be.
function Remove-Data([string]$dir, [string]$name) {
    if ($DryRun) { Write-Host ($row -f 'data', "would be removed by vicerpf mod uninstall ($name)"); return $true }
    $out = Invoke-Vicerpf 'mod', 'uninstall', $GameDir, $name, '--mods', $dir
    $code = $LASTEXITCODE
    foreach ($l in $out) { Write-Host "    $l" }
    if ($code -ne 0) { Write-Host ($row -f 'data', "NOT removed: $(Get-VicerpfFault 'uninstall' $code)"); return $false }
    Write-Host ($row -f 'data', "removed by vicerpf ($name)")
    $true
}
# A package's three parts into the mods folder DIR, and its record ViceHook-mods\<id>.json there. Returns $false when a
# part was not installed.
function Install-Package([string]$dir, $m) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    $ok = $true
    $parent = [IO.Path]::GetDirectoryName($dir)
    $bak = if ($parent) { Join-Path $parent 'ViceHook-backup' } else { Join-Path $LocalAppData 'ViceHook-backup' }
    Write-Host "  $($m.Name) $($m.Version) ($($m.Id)):"
    $record = [ordered]@{ id = $m.Id; name = $m.Name; version = $m.Version; asi = @(); scripts = $m.Scripts; data = $m.Data; loose = @() }
    $prev = Read-Record $dir $m.Id
    # What the last install wrote about FILE, for a file this one can't write: -RemoveMod still has to know it
    function Get-OldLine($lines, [string]$file) { foreach ($x in $lines) { if ($x -and "$($x.file)" -eq $file) { return [ordered]@{ file = $file; sha256 = "$($x.sha256)" } } } }
    $zip = Open-Zip $m.Path
    try {
        foreach ($a in $m.Asi) {
            $to = Join-Path $dir $a
            $b = Get-EntryBytes $zip $(if ($m.AsiFrom) { $m.AsiFrom[$a] } else { "asi/$a" })
            $h = Get-Sha256 $b
            $was = Get-OldLine $prev.asi $a
            if ([IO.File]::Exists("$to.disabled") -or [IO.File]::Exists("$to.off")) {
                Write-Host ($row -f $a, "kept off (turned off in VODKA's launcher)")
                $record.asi += $(if ($was) { $was } else { [ordered]@{ file = $a; sha256 = $h } })
                continue
            }
            $old = Read-Bytes $to
            $state = 'added'
            try {
                if ($null -ne $old -and (Get-Sha256 $old) -eq $h) { $state = 'already this file' }
                else {
                    if ($null -ne $old) { $state = "replaced; backup: $(Backup-File $bak $a $old)" }
                    if (-not $DryRun) { [IO.File]::WriteAllBytes($to, $b) }
                    $state = "$would$state"
                }
                $record.asi += [ordered]@{ file = $a; sha256 = $h }
            } catch { $state = 'NOT installed (in use? no access?)'; $ok = $false; if ($was) { $record.asi += $was } }
            Write-Host ($row -f $a, "$state (not checked by ViceHook; SHA-256 $h)")
        }
        if ($m.Files -and $m.Files.Count) {
            # a mod-list entry's other files (its config folder beside the plugin), each recorded so -RemoveMod takes it out
            $record.files = @()
            $n = 0; $changedFiles = 0
            foreach ($f in $m.Files.Keys) {
                $to = Join-Path $dir $f
                $b = Get-EntryBytes $zip $m.Files[$f]
                $h = Get-Sha256 $b
                $old = Read-Bytes $to
                try {
                    if ($null -eq $old -or (Get-Sha256 $old) -ne $h) {
                        if ($null -ne $old) { $null = Backup-File $bak $f.Replace('\', '_') $old }
                        if (-not $DryRun) { New-Item -ItemType Directory -Force -Path (Split-Path $to) | Out-Null; [IO.File]::WriteAllBytes($to, $b) }
                        $changedFiles++
                    }
                    $record.files += [ordered]@{ file = $f; sha256 = $h }
                    $n++
                } catch {
                    Write-Host ($row -f $f, 'NOT installed (in use? no access?)'); $ok = $false
                    $was = Get-OldLine $prev.files $f
                    if ($was) { $record.files += $was }
                }
            }
            $top = @($m.Files.Keys | ForEach-Object { $_.Split('\')[0] } | Sort-Object -Unique) -join ', '
            Write-Host ($row -f $top, "$would$changedFiles of $n $(if ($n -eq 1) { 'file' } else { 'files' }) written$(if ($changedFiles -lt $n) { ' (the rest already these files)' })")
        }
        if ($m.Scripts) {
            $to = Join-Path $dir "scripts\$($m.Id)"
            $state = if (Test-Dir $to) { 'updated (its saved files kept)' } else { 'added' }
            if (-not $DryRun) {
                try {
                    foreach ($e in @($zip.Entries | Where-Object { $_.Name -and $_.FullName -like "scripts/$($m.Id)/*" })) {
                        $out = Join-Path $dir ($e.FullName.Replace('/', '\'))
                        if ($e.FullName -in "scripts/$($m.Id)/store.json", "scripts/$($m.Id)/config.ini" -and (Test-Path -LiteralPath $out)) { continue }  # the player's saved values and settings
                        New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                        [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $out, $true)
                    }
                } catch { $state = "NOT installed (a file in use?): $($_.Exception.GetBaseException().Message)"; $ok = $false }
            }
            Write-Host ("  scripts\{0,-18} {1}" -f $m.Id, $(if ($state -like "NOT*") { $state } else { "$would$state" }))
            if (-not (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.asi')) -and -not (Test-Path -LiteralPath (Join-Path $dir 'ViceLua.asi'))) { Write-Host "  No ViceMenu.asi or ViceLua.asi here: double-click install.bat to install ViceHook too, or the Lua part won't run" }
        }
        $here = Test-Dir (Join-Path $dir "loose\$($m.Id)")
        if ($m.Loose) {
            # loose files: copied to loose\<id>\<mount>\<path>; vicerpf_mods.dll reads them in place of the game's, nothing
            # rebuilt
            $to = Join-Path $dir "loose\$($m.Id)"
            $state = if ($here) { 'updated' } else { 'added' }
            try {
                foreach ($f in $m.Loose) {
                    $out = Join-Path $to ($f.Replace('/', '\'))
                    if (-not $DryRun) {
                        New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                        [IO.Compression.ZipFileExtensions]::ExtractToFile($zip.GetEntry("data/$f"), $out, $true)
                        $record.loose += [ordered]@{ file = $f; sha256 = (Get-FileSha256 $out) }
                    }
                }
            } catch {
                $state = "NOT installed (a file in use?): $($_.Exception.GetBaseException().Message)"; $ok = $false
                $done = @($record.loose | ForEach-Object { "$($_.file)" })
                $record.loose += @($prev.loose | Where-Object { $_ -and $done -notcontains "$($_.file)" -and $m.Loose -contains "$($_.file)" })
            }
            $what = if ($state -like 'NOT*') { $state } else { "$would$state, $($m.Loose.Count) files read in place of the game's" }
            Write-Host ("  loose\{0,-18} {1}" -f $m.Id, $what)
            if (-not [IO.File]::Exists((Join-Path $dir 'vicerpf_mods.dll'))) {
                Write-Host "  No vicerpf_mods.dll here: loose files need vicerpf's mod loader, 0.2.0 or newer (github.com/0x000NULL/vicerpf-modloader)"
            }
        }
        # An update takes out what the last version put here and this one doesn't have, once all of this one is in. Until
        # then the old parts stay, and stay in the record.
        $root = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($dir))
        $free = if ($m.Data) { [math]::Floor((New-Object IO.DriveInfo $root).AvailableFreeSpace / 1GB) } else { 0 }
        $noRoom = $m.Data -and $free -lt $MinFreeGB
        $allIn = $ok -and -not $noRoom
        $now = @($m.Asi) + @(if ($m.Files) { $m.Files.Keys })
        $oldAsi, $oldFiles = foreach ($lines in $prev.asi, $prev.files) { , @($lines | Where-Object { $_ -and $now -notcontains "$($_.file)" }) }
        $oldLoose = @($prev.loose | Where-Object { $_ -and $m.Loose -notcontains "$($_.file)" })
        $oldScripts = -not $m.Scripts -and $prev.scripts -and (Test-Dir (Join-Path $dir "scripts\$($m.Id)"))
        if (-not $allIn) {
            if ($oldAsi -or $oldFiles -or $oldLoose -or $oldScripts) { Write-Host "  What the last version had and this one doesn't stays, because not all of this one went in$(if (-not $noRoom) { ': close the game and run this again' })" }
            if ($oldAsi) { $record.asi += $oldAsi }
            if ($oldFiles) { $record.files = @($record.files | Where-Object { $_ }) + $oldFiles }
            if ($oldLoose) { $record.loose += $oldLoose }
            if ($oldScripts) { $record.scripts = $true }
        } else {
            $others = Get-OthersFiles $dir $m.Id (@($oldAsi) + @($oldFiles))
            $left = @(Remove-OldFiles $dir $oldAsi $now $others)
            if ($left) { $record.asi += $left; $ok = $false }
            $left = @(Remove-OldFiles $dir $oldFiles $now $others)
            if ($left) { $record.files = @($record.files | Where-Object { $_ }) + $left; $ok = $false }
            if ($oldScripts) {
                # with what the mod saved, so it is moved to the backups and not deleted
                $aside = Join-Path $bak ('scripts-{0}-{1:yyyyMMdd-HHmmss}' -f $m.Id, [DateTime]::Now)
                try {
                    if (-not $DryRun) { New-Item -ItemType Directory -Force -Path $bak | Out-Null; [IO.Directory]::Move((Join-Path $dir "scripts\$($m.Id)"), $aside) }
                    Write-Host ("  scripts\{0,-18} {1}moved to {2}: the new version doesn't have it" -f $m.Id, $would, $aside)
                } catch { Write-Host ("  scripts\{0,-18} NOT moved (a file in use?): the new version doesn't have it" -f $m.Id); $record.scripts = $true; $ok = $false }
            }
            if ($oldLoose) {
                $res = Remove-LooseFiles $dir $m.Id $oldLoose
                if ($res.Removed) { Write-Host ("  loose\{0,-18} {1}{2} of the last version's files removed: the new version doesn't have them" -f $m.Id, $would, $res.Removed) }
                if (-not $res.Ok) { Write-Host ("  loose\{0,-18} NOT all of the last version's files removed (a file in use?)" -f $m.Id); $ok = $false; $record.loose += $oldLoose }
            }
        }
        # The last version's data, when this one has none or another one. While it can't be taken out it stays in the
        # record, and nothing else goes in beside it.
        $dataWas = if ("$($prev.data)" -and (Test-DataName "$($prev.data)")) { "$($prev.data)" }
        $dataLeft = $dataWas -and $dataWas -ne $m.Data -and (-not $allIn -or -not (Remove-Data $dir $dataWas))
        if ($dataLeft -and -not $noRoom -and -not $allIn) { Write-Host ($row -f 'data', "the last version's stays ($dataWas), because not all of this one went in") }
        if ($dataLeft) { $ok = $false } elseif ($dataWas -ne $m.Data) { $dataWas = $null }
        if ($dataLeft) { $record.data = $dataWas }
        if ($m.Data -and ($noRoom -or -not $dataLeft)) {
            if ($noRoom) {
                Write-Host ($row -f 'data', "NOT installed: $free GB free on $root, and a rebuild can need $MinFreeGB GB (-MinFreeGB)")
                $record.data = $dataWas
                $ok = $false
            } elseif ($DryRun) { Write-Host ($row -f 'data', "would be installed by vicerpf mod install ($($m.Data))") }
            else {
                $tmp = Join-Path ([IO.Path]::GetTempPath()) "vicemod-$($m.Id)-$PID"
                $why = $null
                try {
                    if (Test-Dir $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
                    foreach ($e in @($zip.Entries | Where-Object { $_.Name -and $_.FullName -like 'data/*' })) {
                        $out = Join-Path $tmp ($e.FullName.Substring(5).Replace('/', '\'))
                        New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                        [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $out, $true)
                    }
                    $loader = Join-Path (Split-Path (Get-Vicerpf)) 'vicerpf_mods.dll'
                    if (-not [IO.File]::Exists((Join-Path $dir 'vicerpf_mods.dll')) -and [IO.File]::Exists($loader)) {
                        Copy-Item -LiteralPath $loader -Destination $dir
                        Write-Host ($row -f 'vicerpf_mods.dll', "added (vicerpf's mod loader, from $(Split-Path $loader))")
                    }
                } catch { $why = $_.Exception.GetBaseException().Message }  # a full disk: the record is still written
                if (-not $why) {
                    $out = Invoke-Vicerpf 'mod', 'install', $GameDir, $tmp, '--mods', $dir
                    if ($LASTEXITCODE -ne 0) { $why = Get-VicerpfFault 'install' $LASTEXITCODE }
                    foreach ($l in $out) { Write-Host "    $l" }
                }
                Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
                if ($why) { Write-Host ($row -f 'data', "NOT installed: $why"); $record.data = $dataWas; $ok = $false }
                else { Write-Host ($row -f 'data', "installed by vicerpf ($($m.Data))") }
            }
        }
    } finally { $zip.Dispose() }
    if (-not $DryRun) {
        $rec = Join-Path $dir 'ViceHook-mods'
        New-Item -ItemType Directory -Force -Path $rec | Out-Null
        Write-Whole (Join-Path $rec "$($m.Id).json") ($record | ConvertTo-Json -Depth 4)
    }
    $ok
}
# What package ID put in the mods folder DIR, taken out again. Returns $false when a part was not removed.
function Remove-Package([string]$dir, [string]$id) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    $file = Join-Path $dir "ViceHook-mods\$id.json"
    if (-not [IO.File]::Exists($file)) { Write-Host "  $id`: not installed here"; return $true }
    $r = try { [IO.File]::ReadAllText($file) | ConvertFrom-Json } catch { $null }
    if ($r -isnot [pscustomobject] -or -not $r.version) { Write-Host "  ViceHook-mods\$id.json can't be read: nothing removed"; return $false }
    $ok = $true
    $dataName = "$($r.data)"
    $dataOk = $dataName -and (Test-DataName $dataName)
    if ($dataOk) { $null = Get-Vicerpf; $script:GameDir = Get-GameDir }  # before anything is removed
    Write-Host "  $($r.name) $($r.version) ($id):"
    # A line that names a place outside the mods folder is not one an install wrote: said, and passed over
    $asi, $files = foreach ($lines in $r.asi, $r.files) {
        , @(foreach ($x in @($lines | Where-Object { $_ })) {
            $x = [pscustomobject]@{ file = "$($x.file)"; sha256 = "$($x.sha256)" }
            if (Test-Inside $dir $x.file) { $x }
            elseif ($x.file) { Write-Host ($row -f $x.file, 'left alone: it is not in this mods folder') }
            else { Write-Host ($row -f '(no name)', 'left alone: the record names no file here') }
        })
    }
    $others = Get-OthersFiles $dir $id (@($asi) + @($files))
    foreach ($a in $asi) {
        if ($others[$a.file]) { Write-Host ($row -f $a.file, "kept: $($others[$a.file]) has it too"); continue }
        $there = @(Get-OnOrOff (Join-Path $dir $a.file))
        if (-not $there) { Write-Host ($row -f $a.file, 'already gone'); continue }
        foreach ($to in $there) {
            $name = Split-Path $to -Leaf
            $h = Get-FileSha256 $to
            if ($h -and $h -ne $a.sha256) { Write-Host ($row -f $name, 'kept: it changed since the package put it there'); continue }
            try { if (-not $h) { throw 'in use' }; if (-not $DryRun) { Remove-Item -LiteralPath $to -Force }; Write-Host ($row -f $name, "${would}removed") }
            catch { Write-Host ($row -f $name, 'NOT removed (in use?)'); $ok = $false }
        }
    }
    if ($files) {
        $gone = 0; $kept = 0; $shared = 0
        foreach ($f in $files) {
            if ($others[$f.file]) { $shared++; continue }
            $to = Join-Path $dir $f.file
            $b = Read-Bytes $to
            if ($null -eq $b) { continue }
            if ((Get-Sha256 $b) -ne $f.sha256) { $kept++; continue }  # changed since: the player's own edit
            try { if (-not $DryRun) { Remove-Item -LiteralPath $to -Force }; $gone++ } catch { $ok = $false; continue }
            if (-not $DryRun) { Remove-EmptyUp $dir $f.file }
        }
        $top = @($files | ForEach-Object { $_.file.Split('\')[0] } | Sort-Object -Unique) -join ', '
        Write-Host ($row -f $top, "$would$gone $(if ($gone -eq 1) { 'file' } else { 'files' }) removed$(if ($kept) { ", $kept kept (changed since)" })$(if ($shared) { ", $shared kept (another mod has them too)" })")
    }
    if ($r.scripts -and (Test-Dir (Join-Path $dir "scripts\$id"))) {
        try { if (-not $DryRun) { Remove-Item -LiteralPath (Join-Path $dir "scripts\$id") -Recurse -Force }; Write-Host ("  scripts\{0,-18} {1}" -f $id, "${would}removed, with what the mod saved there") }
        catch { Write-Host ("  scripts\{0,-18} NOT removed (a file in use?)" -f $id); $ok = $false }
    }
    if (@($r.loose)) {
        $res = Remove-LooseFiles $dir $id $r.loose
        if (-not $res.Ok) { Write-Host ("  loose\{0,-18} NOT all removed (a file in use?)" -f $id); $ok = $false }
        else { Write-Host ("  loose\{0,-18} {1}{2} files removed" -f $id, $would, $res.Removed) }
    }
    if ($dataName -and -not $dataOk) { Write-Host ($row -f 'data', "left alone: vicerpf has no mod named $dataName") }
    if ($dataOk -and -not (Remove-Data $dir $dataName)) { $ok = $false }
    if ($ok) { if ($DryRun) { $script:wouldGo += "$dir|$id" } else { Remove-Item -LiteralPath $file -Force } }
    $ok
}
# The file TO as it is there: on, or turned off (.off here, .disabled in VODKA's launcher)
function Get-OnOrOff([string]$to) { @($to, "$to.off", "$to.disabled") | Where-Object { [IO.File]::Exists($_) } }

# Where the list of the mods folder DIR is. When Write-Installed is stopped in its swap, only ViceHook-installed.json.new
# can be left: a whole one is moved into place (read where it is with -DryRun or -Doctor), and half of one is passed over.
function Find-Installed([string]$dir) {
    $at = Join-Path $dir 'ViceHook-installed.json'
    if (-not [IO.File]::Exists($at) -and [IO.File]::Exists("$at.new")) {
        $whole = try { @(([IO.File]::ReadAllText("$at.new") | ConvertFrom-Json).files | Where-Object { $_ }).Count } catch { 0 }
        if ($whole -and ($DryRun -or $Doctor)) { return "$at.new" }
        if ($whole) { [IO.File]::Move("$at.new", $at) }
    }
    $at
}
# The ViceHook-installed.json of the mods folder DIR. For a folder installed before 0.12.0 (no list), one of the official
# builds there. Throws when the file can't be read, or names no file: an install never writes one like that, so it is
# what a write that stopped halfway left. A line that names a place outside DIR is left out (outside:
# how many), and it throws "$onlyOutside" when that leaves none.
$onlyOutside = 'names only files outside this mods folder'
function Read-Installed([string]$dir) {
    $recFile = Find-Installed $dir
    if ([IO.File]::Exists($recFile)) {
        $rec = [IO.File]::ReadAllText($recFile) | ConvertFrom-Json
        $list = @($rec.files | Where-Object { $_.file -and $_.sha256 -and (Test-Inside $dir "$($_.file)") })
        if (-not $list) { throw $(if (@($rec.files | Where-Object { $_.file -and $_.sha256 })) { $onlyOutside } else { 'no files listed' }) }
        return [pscustomobject]@{ version = $rec.version; menu = $rec.menu; kerosene = $rec.kerosene; files = $list; outside = @($rec.files | Where-Object { $_ }).Count - $list.Count }
    }
    $list = @(foreach ($n in 'ViceHook.dll', 'ViceMenu.asi') {
        foreach ($at in Get-OnOrOff (Join-Path $dir $n)) {
            $b = Read-Bytes $at
            if ($null -ne $b -and $official[($h = Get-Sha256 $b)]) { [pscustomobject]@{ file = $n; sha256 = $h } }
        }
    })
    [pscustomobject]@{ version = $null; menu = $null; kerosene = $null; files = $list; outside = 0 }
}
# TEXT in the file TO: written to a file beside it, then swapped in, so a write that stops halfway leaves the old one
# whole. A virus scanner or a sync program can hold a file for a moment, so the swap is tried five times within a second.
# Throws when TO can't be replaced (read-only, still in use).
function Write-Whole([string]$to, [string]$text) {
    $bytes = [Text.Encoding]::UTF8.GetBytes($text)
    $temp = "$to.new"
    $had = [IO.File]::Exists($to)
    try {
        $out = [IO.File]::Create($temp)
        try { $out.Write($bytes, 0, $bytes.Length); $out.Flush($true) } finally { $out.Dispose() }
        for ($try = 1; ; $try++) {
            try {
                # A Replace that failed can leave the old one gone and the new one not there yet: then the next try moves it
                if ([IO.File]::Exists($to)) { [IO.File]::Replace($temp, $to, [NullString]::Value) } else { [IO.File]::Move($temp, $to) }
                break
            } catch {
                if ($try -ge 5 -or ([IO.File]::Exists($to) -and (Get-Item -LiteralPath $to -Force).IsReadOnly)) { throw }
                Start-Sleep -Milliseconds 200
            }
        }
    } catch {
        # The new one stays when it is the only one left
        if (-not $had -or [IO.File]::Exists($to)) { try { [IO.File]::Delete($temp) } catch { } }
        throw
    }
}
function Write-Installed([string]$dir, $version, $menu, $kerosene, $list) {
    $rec = [ordered]@{ version = $version; menu = $menu; files = @($list) }
    if ($kerosene) { $rec.kerosene = $kerosene }
    Write-Whole (Join-Path $dir 'ViceHook-installed.json') ($rec | ConvertTo-Json -Depth 3)
}

# What this installer put in the mods folder DIR, taken out again: the files Read-Installed lists, on or turned off, whose
# SHA-256 still matches. A name can be there twice, with the SHA-256 of our copy that is on and of our older one that is
# off. The list stays with the files that were kept, so a later -Uninstall can finish. Settings stay.
function Uninstall-Here([string]$dir) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    $recFile = Join-Path $dir 'ViceHook-installed.json'
    try { $rec = Read-Installed $dir }
    catch { Write-Host "  ViceHook-installed.json $(if ("$_" -eq $onlyOutside) { $onlyOutside } else { "can't be read" }): nothing removed"; return $false }
    if (-not $rec.files -and -not [IO.File]::Exists($recFile)) { Write-Host '  Nothing of ViceHook here (no ViceHook-installed.json, and no official build)'; return $true }
    if ($rec.outside) { Write-Host "  ViceHook-installed.json: $($rec.outside) $(if ($rec.outside -eq 1) { 'line names' } else { 'lines name' }) no file of this mods folder, passed over" }
    $ok = $true
    $left = @()
    foreach ($f in @($rec.files | Group-Object -Property file)) {
        $there = @(Get-OnOrOff (Join-Path $dir $f.Name))
        if (-not $there) { Write-Host ($row -f $f.Name, 'already gone'); continue }
        $keep = $false
        foreach ($to in $there) {
            $name = $f.Name + $to.Substring((Join-Path $dir $f.Name).Length)
            try {
                if (@($f.Group | ForEach-Object { $_.sha256 }) -notcontains (Get-Sha256 ([IO.File]::ReadAllBytes($to)))) { Write-Host ($row -f $name, 'kept: it changed since this installer put it there'); $keep = $true; continue }
                if (-not $DryRun) { Remove-Item -LiteralPath $to -Force }
                Write-Host ($row -f $name, "${would}removed")
            } catch { Write-Host ($row -f $name, 'NOT removed (in use? close the game and run this again)'); $ok = $false; $keep = $true }
        }
        if ($keep) { $left += $f.Group }
    }
    if (-not $DryRun -and [IO.File]::Exists($recFile)) {
        try {
            if ($left) { Write-Installed $dir $rec.version $rec.menu $rec.kerosene $left }
            else { foreach ($old in $recFile, "$recFile.new") { if ([IO.File]::Exists($old)) { Remove-Item -LiteralPath $old -Force } } }
        } catch {
            Write-Host "  ViceHook-installed.json NOT $(if ($left) { 'updated' } else { 'removed' }) (read-only or in use? close the game and run this again)"
            $ok = $false
        }
    }
    if (-not $DryRun) { Remove-EmptyDirs "$dir\Kerosene" }  # once empty (Kerosene's own settings stay)
    if (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.ini')) { Write-Host ($row -f 'ViceMenu.ini', 'kept (your settings), and scripts\: delete them by hand to start over') }
    $ok
}

# Files NAMES turned off (<file>.off) in DIR, or back on from .off or VODKA's .disabled. Returns $false when a rename failed.
function Toggle-Here([string]$dir, [string[]]$names) {
    $would = if ($DryRun) { 'would be ' } else { '' }
    $ok = $true
    foreach ($n in $names) {
        $to = Join-Path $dir $n
        $off = @("$to.off", "$to.disabled") | Where-Object { [IO.File]::Exists($_) } | Select-Object -First 1
        try {
            if ([IO.File]::Exists($to)) {
                if ([IO.File]::Exists("$to.off")) { Write-Host ($row -f $n, "NOT turned off: $n.off is there too"); $ok = $false; continue }
                if (-not $DryRun) { Move-Item -LiteralPath $to -Destination "$to.off" }
                Write-Host ($row -f $n, "${would}turned off ($n.off)")
            } elseif ($off) {
                if (-not $DryRun) { Move-Item -LiteralPath $off -Destination $to }
                Write-Host ($row -f $n, "${would}turned on")
            } else { Write-Host ($row -f $n, 'not here') }
        } catch { Write-Host ($row -f $n, 'NOT renamed (in use? close the game and run this again)'); $ok = $false }
    }
    $ok
}

# Turns off the menu NAME of the mods folder DIR, since the other one is on there. One turned off before (NAME.off) makes
# way for it, after a copy in $bak. Returns $false when it could not.
function Stop-Menu([string]$dir, [string]$name, [string]$bak) {
    $to = Join-Path $dir $name
    if (-not [IO.File]::Exists($to)) { return $true }
    if (-not $DryRun) {
        try {
            if ([IO.File]::Exists("$to.off")) {
                $null = Backup-File $bak "$name.off" ([IO.File]::ReadAllBytes("$to.off"))
                Remove-Item -LiteralPath "$to.off" -Force
            }
            [IO.File]::Move($to, "$to.off")
        } catch { Write-Host ($row -f $name, 'NOT turned off, so two menus are on (in use? close the game and run this again)'); return $false }
        $script:did = $true
    }
    Write-Host ($row -f $name, "$(if ($DryRun) { 'would be ' })turned off ($name.off)")
    $true
}

# One line of -Doctor
function Say([string]$what, [string]$text, [bool]$problem = $false) {
    Write-Host ('  {0,-7} {1,-16} {2}' -f $(if ($problem) { 'PROBLEM' } else { 'ok' }), $what, $text)
    if ($problem) { $script:doctorProblems++ }
}

# What is wrong in the mods folder DIR, one line each; returns how many problems.
function Doctor-Here([string]$dir) {
    $script:doctorProblems = 0
    $ver = @{}
    foreach ($n in 'ViceHook.dll', 'ViceMenu.asi') {
        $b = Read-Bytes (Join-Path $dir $n)
        if ($null -eq $b) {
            if ([IO.File]::Exists((Join-Path $dir "$n.off")) -or [IO.File]::Exists((Join-Path $dir "$n.disabled"))) { Say $n 'turned off' ($n -eq 'ViceHook.dll'); continue }
            Say $n 'missing' ($n -eq 'ViceHook.dll')
            continue
        }
        $h = Get-Sha256 $b
        if ($official[$h]) { $ver[$n] = ($official[$h] -split ' ')[1]; Say $n "official $($ver[$n])" }
        elseif ($new.Count -and $new[$n] -eq $h) { $ver[$n] = $mine; Say $n "this release ($mine)" }
        elseif ($n -eq 'ViceHook.dll') {
            $pe = Get-PeInfo $b
            if (-not $pe -or $pe.Names -notcontains 'getHookVersion') { Say $n "not ViceHook (another mod's file of the same name)" $true }
            else { Say $n "another build (it says $($pe.Version)): install.bat puts the official one back" }
        } else { Say $n 'another build: install.bat puts the official one back' }
    }
    if ($ver['ViceHook.dll'] -and $ver['ViceMenu.asi'] -and $ver['ViceHook.dll'] -ne $ver['ViceMenu.asi']) {
        Say 'the pair' "ViceHook.dll $($ver['ViceHook.dll']) and ViceMenu.asi $($ver['ViceMenu.asi']) are from different releases: run install.bat" $true
    }
    foreach ($d in @(Get-ChildItem -LiteralPath $dir -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -eq '.dll' -and $_.Name -ne 'ViceHook.dll' })) {
        $names = (Get-PeInfo (Read-Bytes $d.FullName)).Names
        if ($names -contains 'scriptRegister' -and $names -contains 'getHookVersion') { Say $d.Name 'a second ViceHook: the layer loads every .dll here. Move it out of this folder.' $true }
        if ($d.Name -eq 'xinput1_4.dll') { Say $d.Name 'the loader goes beside the layer''s program, not in a mods folder' $true }
    }
    $recFile = Find-Installed $dir
    if ([IO.File]::Exists((Join-Path $dir 'Kerosene.asi'))) {
        $kv = $(try { ([IO.File]::ReadAllText($recFile) | ConvertFrom-Json).kerosene } catch { $null })
        Say 'Kerosene.asi' $(if ($kv) { "Kerosene v$kv (install.bat put it here)" } else { 'Kerosene (not from install.bat)' })
    }
    if ([IO.File]::Exists($recFile)) {
        try {
            foreach ($f in @((Read-Installed $dir).files | Group-Object -Property file)) {
                $b = Read-Bytes (Join-Path $dir $f.Name)
                if ($null -ne $b -and @($f.Group | ForEach-Object { $_.sha256 }) -notcontains (Get-Sha256 $b)) { Say $f.Name 'changed since install.bat put it there' }
            }
        } catch { Say 'ViceHook-installed.json' $(if ("$_" -eq $onlyOutside) { $onlyOutside } else { "can't be read" }) $true }
    }
    foreach ($o in @(Get-ChildItem -LiteralPath $dir -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '\.(asi|dll)\.(off|disabled)$' })) {
        Say $o.Name 'turned off'
    }
    # A plugin's manifest (<name>.manifest.ini beside <name>.asi): what it needs, as ViceHook checks it before it loads one
    $hookPe = $(if (($hb = Read-Bytes (Join-Path $dir 'ViceHook.dll'))) { Get-PeInfo $hb })
    foreach ($m in @(Get-ChildItem -LiteralPath $dir -File -Filter '*.manifest.ini' -ErrorAction SilentlyContinue)) {
        $asi = $m.Name -replace '\.manifest\.ini$', '.asi'
        if (-not [IO.File]::Exists((Join-Path $dir $asi))) { continue }
        $vals = @{}
        $inPlugin = $false
        foreach ($line in [IO.File]::ReadAllLines($m.FullName)) {
            if ($line -match '^\s*\[(.+)\]\s*$') { $inPlugin = $Matches[1].Trim() -eq 'plugin'; continue }
            if ($inPlugin -and $line -match '^\s*([A-Za-z_]+)\s*=\s*(.*?)\s*$') { $vals[$Matches[1].ToLower()] = $Matches[2] }
        }
        $why = @()
        if ($vals.min_vicehook -and $hookPe -and $hookPe.Version -ne 'unknown') {
            if ([version]($vals.min_vicehook) -gt [version]($hookPe.Version)) { $why += "needs ViceHook $($vals.min_vicehook) or newer (this is $($hookPe.Version))" }
        }
        $missing = @(@($vals.exports -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ }) | Where-Object { $hookPe -and $hookPe.Names -notcontains $_ })
        if ($missing) { $why += "needs $(if ($missing.Count -gt 1) { 'exports' } else { 'the export' }) $($missing -join ', '), which this ViceHook doesn't have" }
        foreach ($t in @($vals.tools -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })) {
            $at = @((Join-Path $dir $t))
            if ($t -eq 'vicerpf.exe') { $at += @((Join-Path $env:LOCALAPPDATA 'ViceHook\vicerpf\vicerpf.exe'), (Join-Path $dir 'vicerpf\vicerpf.exe')) }
            if (-not (@($at | Where-Object { [IO.File]::Exists($_) }) -or (Get-Command $t -CommandType Application -ErrorAction SilentlyContinue))) {
                $why += "needs $t, which isn't here (the mods folder, beside ViceHook.dll or on PATH)"
            }
        }
        if ($why) { Say $asi "won't load: it $($why -join '; it ')" $true } else { Say $asi 'has what its manifest needs' }
    }
    $script:doctorProblems
}

# The folder DIR that VISE is in: whose loader and ViceHook.dll are there, and which ViceHook mods sit in VISE's plugins
# folder. ViceHook loads those that VISE didn't (0.9.8 skips them while ViceHook runs), but not when it is too old for that,
# when vise_folder=0 is set, when VISE's own ViceHook.dll is loaded too, or when it is a VISE or ScriptHook VI plugin. Only
# reads; returns how many problems.
function Doctor-Vise([string]$dir) {
    $script:doctorProblems = 0
    Say 'vise_core.dll' 'VISE is here'
    $x = Join-Path $dir 'xinput1_4.dll'
    $b = Read-Bytes $x
    if (-not [IO.File]::Exists($x)) { Say 'xinput1_4.dll' 'none. VISE usually starts through its own' }
    elseif ($null -eq $b) { Say 'xinput1_4.dll' "can't be read" }
    elseif (Test-ViseLoader $b) { Say 'xinput1_4.dll' "VISE's own" }
    else { Say 'xinput1_4.dll' "$(if (Test-Loader $b) { 'the ViceHook loader' } else { "another mod's file" }), not VISE's, so VISE may not start" $true }
    $ours = ''    # the mods folder with a ViceHook of ours, as shown
    $theirs = $looks = $false  # $looks: that ViceHook loads the mods in VISE's folder
    $places = @('', 'plugins\', 'mods\') + $(if ((Split-Path $dir -Leaf) -eq 'bin') { '..\mods\' })
    foreach ($p in $places) {
        $f = Join-Path $dir "$($p)ViceHook.dll"
        if (-not [IO.File]::Exists($f)) { continue }
        $b = Read-Bytes $f
        $pe = if ($null -ne $b) { Get-PeInfo $b }
        if ($null -eq $b) { Say "$($p)ViceHook.dll" "can't be read" }
        elseif (-not $pe -or $pe.Names -notcontains 'getHookVersion') { Say "$($p)ViceHook.dll" "not ViceHook (another mod's file of the same name)" }
        elseif ($pe.Names -like 'vise_compat*') { $theirs = $true; Say "$($p)ViceHook.dll" "VISE's own (it says $($pe.Version))" }
        else {
            if ($p -like '*mods\' -and -not $ours) {
                $ours = $p.TrimEnd('\')
                $ini = Read-Bytes (Join-Path $dir "$($p)ViceHook.ini")
                $looks = [Text.Encoding]::ASCII.GetString($b).Contains('vise_folder=0') -and
                    -not ($null -ne $ini -and [Text.Encoding]::ASCII.GetString($ini) -match '(?mi)^[ \t]*vise_folder[ \t]*=[ \t]*0')
            }
            Say "$($p)ViceHook.dll" "ViceHook $($pe.Version)"
        }
    }
    if ($ours -and $theirs) { Say 'two ViceHooks' 'only the one that loads first runs. ViceHook.log says which' }
    if ($ours) {
        # VISE keeps its own ViceHook.dll away when there is one in mods\ beside it, but it doesn't look in ..\mods\
        if ($theirs -and $ours -ne 'mods') { $looks = $false }
        # A ViceHook mod has the DLL's name in it
        foreach ($a in @(Get-ChildItem -LiteralPath (Join-Path $dir 'plugins') -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -eq '.asi' })) {
            $b = Read-Bytes $a.FullName
            if ($null -ne $b -and [Text.Encoding]::ASCII.GetString($b).IndexOf('ViceHook.dll', [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                $pe = Get-PeInfo $b
                if ($looks -and -not ($pe -and ($pe.Names -contains 'vise_plugin_init' -or $pe.Names -contains 'shvi_plugin_load'))) { Say "plugins\$($a.Name)" "a ViceHook mod. It runs from here, unless $ours has it too" }
                else { Say "plugins\$($a.Name)" "a ViceHook mod in VISE's folder. ViceHook is in $ours, so this may not start: move it to $ours" $true }
            }
        }
    }
    $script:doctorProblems
}

# The menu of a folder that has none on: asked once, Kerosene by default. An answer ($answer) picks as -Menu does.
$default = if ($Menu) { $Menu } else { 'Kerosene' }
$answer = ''
if (-not $Menu -and $files -and $ask -and @($targets.Keys | Where-Object { -not ([IO.File]::Exists("$_\ViceMenu.asi") -or [IO.File]::Exists("$_\Kerosene.asi")) })) {
    $answer = switch -Regex (Read-Host 'Menu: Kerosene (default) / ViceMenu / none') { '^\s*v' { 'ViceMenu' } '^\s*n' { 'None' } default { 'Kerosene' } }
    $default = $answer
}

$changed = @()
$failed = 0
$problems = 0
$newer = $false  # a folder keeps a newer ViceHook
$kept = @()      # folders kept as they are, with a ViceHook.dll the new ViceMenu.asi can't run on
# A package whose last version had data that this one doesn't: vicerpf takes it out, so it's found before anything changes
$oldData = @(foreach ($m in @($mods | Where-Object { $_.Package })) {
    foreach ($dir in @($targets.Keys)) { $d = "$((Read-Record $dir $m.Id).data)"; if ($d -and $d -ne $m.Data -and (Test-DataName $d)) { $d } }
})
if ($oldData) { $null = Get-Vicerpf; $GameDir = Get-GameDir }
foreach ($dir in @($targets.Keys)) {
    Write-Host ""
    Write-Host "$($targets[$dir] -join ', '): $dir"
    $did = $false
    if ($Uninstall -or $Toggle -or $Doctor) {
        if (-not (Test-Dir $dir)) { Write-Host '  no such folder yet'; continue }
        if ($Doctor) { $problems += Doctor-Here $dir; continue }
        $ok = if ($Uninstall) { Uninstall-Here $dir } else { Toggle-Here $dir $Toggle }
        if (-not $ok) { $failed++ } elseif (-not $DryRun) { $changed += $dir }
        continue
    }
    if (-not (Test-Dir $dir) -and -not $DryRun) { New-Item -ItemType Directory -Path $dir | Out-Null }
    foreach ($id in $RemoveMod) {
        if (-not (Remove-Package $dir $id)) { $failed++ }
        elseif (-not $DryRun) { $did = $true }
    }
    foreach ($m in $mods) {
        if ($m.Package) {
            if (-not (Install-Package $dir $m)) { $failed++ }
            if (-not $DryRun) { $did = $true }
            continue
        }
        $to = Join-Path $dir "scripts\$($m.Id)"
        $state = if (Test-Dir $to) { 'updated (its saved files kept)' } else { 'added' }
        if ($DryRun) { $state = "would be $state" }
        else {
            $zip = Open-Zip $m.Path
            try {
                foreach ($e in $zip.Entries) {
                    if (-not $e.Name) { continue }
                    $out = Join-Path $dir ($e.FullName.Replace('/', '\'))
                    if ($e.FullName -in "scripts/$($m.Id)/store.json", "scripts/$($m.Id)/config.ini" -and (Test-Path -LiteralPath $out)) { continue }  # the player's saved values and settings
                    New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
                    [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $out, $true)
                }
                $did = $true
            } catch { $state = "NOT installed (a file in use?): $($_.Exception.GetBaseException().Message)"; $failed++ } finally { $zip.Dispose() }
        }
        Write-Host ("  scripts\{0,-18} {1} ({2} files)" -f $m.Id, $state, $m.Count)
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.asi')) -and -not (Test-Path -LiteralPath (Join-Path $dir 'ViceLua.asi'))) { Write-Host "  No ViceMenu.asi or ViceLua.asi here: double-click install.bat to install ViceHook too, or the mod won't run" }
    }

    # This folder's menu (-Menu; else the one it has on, ViceMenu first, so an update keeps Lua mods running; else the
    # default) and the files of bin\ it gets. $picked: the player chose it, so one that is turned off gets turned on.
    $vOn = [IO.File]::Exists("$dir\ViceMenu.asi")
    $kOn = [IO.File]::Exists("$dir\Kerosene.asi")
    $vOff = -not $vOn -and ([IO.File]::Exists("$dir\ViceMenu.asi.off") -or [IO.File]::Exists("$dir\ViceMenu.asi.disabled"))
    $kOff = -not $kOn -and ([IO.File]::Exists("$dir\Kerosene.asi.off") -or [IO.File]::Exists("$dir\Kerosene.asi.disabled"))
    $picked = [bool]($Menu -or (-not $vOn -and -not $kOn -and $answer))
    $menuHere = if ($Menu) { $Menu } elseif ($vOn) { 'ViceMenu' } elseif ($kOn) { 'Kerosene' } else { $default }
    $k = $null
    $leftOff = $files -and $menuHere -eq 'Kerosene' -and $kOff -and -not $picked  # nobody was asked: no menu then
    if ($leftOff) { $menuHere = 'None' }
    if ($files -and $menuHere -eq 'Kerosene' -and -not ($k = Get-Kerosene)) {
        if ($kOn) { Write-Host "Kerosene was not updated: $noKerosene. The one here stays." }
        elseif ($vOn) { Write-Host "Kerosene was not installed: $noKerosene. ViceMenu stays on."; $menuHere = 'ViceMenu' }
        elseif ($kOff) { Write-Host "Kerosene was not updated: $noKerosene. The one here is used." }
        elseif ($vOff -and -not $picked) { Write-Host "Kerosene was not installed: $noKerosene. ViceMenu is turned off here, so no menu is on. install.bat -Menu ViceMenu turns it on."; $menuHere = 'ViceMenu' }
        else { Write-Host "Kerosene was not installed: $noKerosene. ViceMenu is installed instead."; $menuHere = 'ViceMenu' }
    }
    # A ViceMenu.asi that stays on goes with the ViceHook.dll beside it, so it is updated with -Menu None too
    $here = @($files | Where-Object { $_.Name -ne 'ViceMenu.asi' -or $menuHere -eq 'ViceMenu' -or ($menuHere -eq 'None' -and $vOn) })

    # What the ViceHook.dll here is, when it is neither this one nor an official build: $kind names it, $guess says
    # whose it probably is, and $hold, when set, keeps the folder as it is (its $held files count as not installed)
    $have = @{}  # file name -> the bytes of the file of that name here
    foreach ($f in $here) { $have[$f.Name] = Read-Bytes (Join-Path $dir $f.Name) }
    $old = $have['ViceHook.dll']
    $kind = $guess = $who = $hold = $null
    if ($null -ne $old -and ($h = Get-Sha256 $old) -ne $new['ViceHook.dll'] -and -not $official[$h]) {
        $pe = Get-PeInfo $old
        $v = if ($pe) { $pe.Version }
        if (-not $pe) { $kind = 'damaged (empty, or not a DLL)' }
        elseif ($pe.Names -notcontains 'getHookVersion') {  # mimilopa's VIceHook.dll, for one: on NTFS the same name
            $kind = "not ViceHook but another mod's file of the same name"
            $hold = "Kept as it is: the ViceHook.dll here is not ViceHook but another mod's file of the same name. install.bat -Replace installs ViceHook here anyway."
            $held = $here.Count
        }
        # shortcut: trusts the version a build reports, so a build claiming a higher one is kept until -Replace
        elseif ($v -ne 'unknown' -and $mine -ne 'unknown' -and [version]$v -gt [version]$mine) {
            $kind = "ViceHook $v, newer than this $mine"
            $hold = "ViceHook $v is already there, newer than this ${mine}: kept (install.bat -Replace replaces it)"
            $held = 0
            $newer = $true
        }
        else {
            # Official 0.3.2 has no getPadState; the fork's 0.3.2 builds do. Official never had 0.3.3 to 0.3.5 (Kerosene 0.12's is 0.3.5)
            $kind = if ($v -in '0.3.3', '0.3.4', '0.3.5' -or ($v -eq '0.3.2' -and $pe.Names -contains 'getPadState')) { "a build of ACDevkit's fork (ViceHook $v)" }
                    elseif ($pe.Names -like 'vise_compat*') { "VISE's own ViceHook" }
                    elseif ($v -ne 'unknown' -and $versions -contains $v) { "a rebuild of ViceHook $v" }
                    elseif ($v -ne 'unknown') { "an unofficial ViceHook $v" }
                    else { 'an unofficial ViceHook (version unknown)' }
            $asi = @(Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Extension -eq '.asi' -and -not $new.Contains($_.Name) } | ForEach-Object Name)
            $offs = @(Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Name -match '\.asi\.(off|disabled)$' } | ForEach-Object { $_.Name -replace '\.(off|disabled)$' })
            $who = @(@($asi) + $offs | Where-Object { $owners[$_] } | Select-Object -Unique | ForEach-Object { "$($owners[$_])'s" }) -join ' or '
            if ($who) { $guess = "probably $who" }
            elseif ($asi) { $guess = "probably from the mod with $($asi -join ', ')"; $who = "that mod's" }
            else { $guess = 'left by a mod you removed?'; $who = "a mod's" }
            if ($asi -contains 'ZombieMode.asi' -and -not (Test-NewUndead (Read-Bytes (Join-Path $dir 'ZombieMode.asi')))) {
                $hold = "Kept as it is: ZombieMode.asi (Leonida Undead) needs its own ViceHook.dll, which ViceMenu can't run on. install.bat -Replace installs ViceHook here anyway, and ZombieMode then stops loading."
                $held = $here.Count
            }
            elseif ($pe.Names -like 'vise_compat*') {
                $hold = "Kept as it is: the ViceHook.dll here is VISE's own, which VISE runs its plugins on. install.bat -Replace installs ViceHook here anyway, after a backup."
                $held = $here.Count
            }
        }
    }
    if ($hold -and -not $Replace) {
        Write-Host "  $hold"
        if ($picked -and (($menuHere -eq 'ViceMenu' -and ($kOn -or -not $vOn)) -or ($menuHere -eq 'Kerosene' -and ($vOn -or -not $kOn)))) {
            Write-Host '  The menu here was not changed either. install.bat -Toggle ViceMenu.asi or -Toggle Kerosene.asi turns one on or off.'
        }
        $failed += $held; if ($held) { $kept += $dir }; continue
    }
    if ($leftOff) {
        Write-Host ($row -f 'Kerosene.asi', 'kept off (turned off here), Kerosene not updated')
        Write-Host '  No menu is on here. install.bat -Menu Kerosene turns Kerosene back on, and -Menu ViceMenu puts ViceMenu on.'
    }
    $vUp = $false  # ViceMenu.asi was off and is turned on now (or would be)
    if ($files -and $menuHere -eq 'ViceMenu' -and $vOff -and $picked) {
        if (Toggle-Here $dir 'ViceMenu.asi') { $vUp = $true; if (-not $DryRun) { $did = $true } } else { $failed++ }
        $have['ViceMenu.asi'] = Read-Bytes (@(Get-OnOrOff "$dir\ViceMenu.asi")[0])
    }

    # Backups go to ViceHook-backup beside the mods folder (in $LocalAppData for one at a drive root), never inside it:
    # the layers load every .dll there
    $parent = [IO.Path]::GetDirectoryName($dir)
    $bak = if ($parent) { Join-Path $parent 'ViceHook-backup' } else { Join-Path $LocalAppData 'ViceHook-backup' }
    # Set when this folder's ViceHook.dll can't be replaced (the game may be running it): the new ViceMenu.asi can't
    # run on the one left here, so the files after it wait too
    $noHook = $false
    $placed = @()        # files copied here this run, with what was there before ($null: nothing): put back if a later one fails
    $broke = $false      # a file of this folder could not be copied
    # The new files go on the list before the first one is copied, beside what the list had: an install that is stopped
    # halfway can still be uninstalled. The list of what is really here replaces it at the end.
    $was = try { Read-Installed $dir } catch { $null }
    $early = $false
    if ($here -and -not $DryRun -and (Test-Dir $dir)) {
        $hadList = [IO.File]::Exists((Join-Path $dir 'ViceHook-installed.json'))
        $listed = @{}
        $list = @(foreach ($f in @($was.files | Where-Object { $_ })) { $listed["$($f.file)|$($f.sha256)"] = $true; $f })
        $more = @(foreach ($f in $here) { [ordered]@{ file = $f.Name; sha256 = $new[$f.Name] } })
        if ($k) { $more += @($k.Files.Keys | ForEach-Object { [ordered]@{ file = $_; sha256 = Get-Sha256 $k.Files[$_] } }) }
        $more = @($more | Where-Object { -not $listed["$($_.file)|$($_.sha256)"] })
        if ($more) { try { Write-Installed $dir $was.version $was.menu $was.kerosene ($list + $more); $early = $true } catch { } }  # said at the end
    }
    foreach ($f in $here) {
        $to = Join-Path $dir $f.Name
        $bytes = $have[$f.Name]
        $note = $null
        $isHook = $f.Name -eq 'ViceHook.dll'
        if ($null -ne $bytes -and ($h = Get-Sha256 $bytes) -eq $new[$f.Name]) { Write-Host ($row -f $f.Name, 'already this version'); continue }
        if ($noHook) { Write-Host ($row -f $f.Name, 'NOT copied: it needs the new ViceHook.dll, which was not copied'); $failed++; continue }
        if (-not [IO.File]::Exists($to)) {
            # VODKA's launcher turns a mod off by renaming it: adding the file again would turn it back on
            if (([IO.File]::Exists("$to.disabled") -or [IO.File]::Exists("$to.off")) -and -not ($vUp -and $f.Name -eq 'ViceMenu.asi')) {
                Write-Host ($row -f $f.Name, "is turned off here (in VODKA's launcher), not installed"); $failed++; $noHook = $isHook; continue
            }
            $state = 'added'
        }
        else {
            # The game maps the DLLs it runs: they can be read, not written. Probed in a dry run too, for its exit code.
            # Not a read-only file, which refuses it either way: Copy-Item -Force clears that and replaces it.
            # shortcut: a read-only file in use is found only by the copy, after its backup (a dry run misses it);
            # fine while read-only copies stay rare.
            try {
                if ($null -eq $bytes) { throw 'unreadable' }
                if (-not ([IO.File]::GetAttributes($to) -band [IO.FileAttributes]::ReadOnly)) { [IO.File]::Open($to, 'Open', 'ReadWrite', 'None').Dispose() }
            }
            catch { Write-Host ($row -f $f.Name, 'NOT copied (in use? close the game and run this again)'); $failed++; $noHook = $isHook; $broke = $true; continue }
            if ($official[$h]) { $state = "replaced (was $(($official[$h] -split ' ')[1]))" }
            else {
                # The table has only ViceHook.dll and ViceMenu.asi: the list says which other files an earlier install put here
                $state = if (@($was.files | Where-Object { $_.file -eq $f.Name -and $_.sha256 -eq $h })) { 'replaced: it came from an earlier install' } else { 'replaced: it was not an official build' }
                if ($f.Name -eq 'ViceHook.dll') {
                    $state = "replaced: it was $kind$(if ($guess) { ", $guess" })"
                    if ($guess) { $note = "If $who installer or updater puts its own copy back, ViceMenu says so in game: run install.bat again." }
                }
                try { $state += "; backup: $(Backup-File $bak $f.Name $bytes)" }
                catch { Write-Host ($row -f $f.Name, "NOT replaced: it could not be backed up to $bak"); $failed++; $noHook = $isHook; $broke = $true; continue }
            }
        }
        if ($DryRun) { $state = "would be $state" }
        else {
            try { Copy-Item -LiteralPath $f.FullName -Destination $to -Force; $did = $true; $placed += , @($to, $bytes) }
            catch { $state = 'NOT copied (in use? close the game and run this again)'; $note = $null; $failed++; $noHook = $isHook; $broke = $true }
        }
        Write-Host ($row -f $f.Name, $state)
        if ($note) { Write-Host ($row -f '', $note) }
    }
    # A way back: a file that couldn't be copied after others were puts those back as they were, so this folder keeps
    # the pair it had (a new ViceHook.dll with the old ViceMenu.asi would not run together)
    if ($broke -and $placed) {
        foreach ($p in $placed) {
            try {
                if ($null -eq $p[1]) { Remove-Item -LiteralPath $p[0] -Force } else { [IO.File]::WriteAllBytes($p[0], $p[1]) }
                Write-Host ($row -f (Split-Path $p[0] -Leaf), 'put back as it was, since a file after it failed')
            } catch { Write-Host ($row -f (Split-Path $p[0] -Leaf), 'NOT put back: it is the new one now') }
        }
    }
    # One menu on: two would both open. Kerosene, once ViceHook.dll is in place, then ViceMenu.asi off, but only when
    # Kerosene.asi is really there; or Kerosene off, once ViceMenu.asi is.
    $kfiles = @()
    if ($files -and $menuHere -eq 'Kerosene' -and -not $broke -and -not $noHook) {
        $kUp = $kOff -and (Toggle-Here $dir 'Kerosene.asi')
        if ($kUp -and -not $DryRun) { $did = $true }
        if ($kOff -and -not $kUp) { $failed++ }
        elseif ($k) {
            $kfiles = Install-Kerosene $dir $k $kUp $bak $was
            if ($null -eq $kfiles) { $failed++; $broke = $true }
            elseif ($kfiles -and -not $DryRun) { $did = $true }
        }
        if (-not $broke -and ($DryRun -or [IO.File]::Exists("$dir\Kerosene.asi")) -and -not (Stop-Menu $dir 'ViceMenu.asi' $bak)) { $failed++ }
    }
    if ($files -and $menuHere -eq 'ViceMenu' -and ([IO.File]::Exists("$dir\ViceMenu.asi") -or ($DryRun -and -not $broke -and -not $noHook))) {
        if (-not (Stop-Menu $dir 'Kerosene.asi' $bak)) { $failed++ }
    }
    # What is here now, for -Uninstall: each file of bin\ (and Kerosene's) that is this release's, and what the list had
    # before for one that isn't (turned off, in use, the other menu's), while that file is here. A name can be listed twice:
    # this release's copy that is on, and our older one that is off beside it.
    if ($here -and -not $DryRun -and (Test-Dir $dir)) {
        $want = @($here | ForEach-Object { [ordered]@{ file = $_.Name; sha256 = $new[$_.Name] } })
        if ($null -ne $kfiles) { $want += $kfiles }
        else { $want += @($k.Files.Keys | ForEach-Object { [ordered]@{ file = $_; sha256 = Get-Sha256 $k.Files[$_] } }) }  # it failed part way
        $list = @($want | Where-Object { $null -ne ($b = Read-Bytes (Join-Path $dir $_.file)) -and (Get-Sha256 $b) -eq $_.sha256 })
        $names = @{}  # file -> SHA-256: a Kerosene can have a thousand files
        foreach ($f in $list) { if (-not $names.ContainsKey($f.file)) { $names[$f.file] = $f.sha256 } }
        $list += @(foreach ($f in @($was.files | Where-Object { $_ })) {
            $there = @(Get-OnOrOff (Join-Path $dir $f.file))
            if (-not $names.ContainsKey($f.file)) { if ($there) { $f } }
            elseif ($f.sha256 -ne $names[$f.file] -and
                @($there | Where-Object { $null -ne ($b = Read-Bytes $_) -and (Get-Sha256 $b) -eq $f.sha256 })) { $f }
        })
        $kv = if ($k -and $names.ContainsKey('Kerosene.asi')) { $k.Version } else { $was.kerosene }
        if ($list) {
            try { Write-Installed $dir $(if ($names.ContainsKey('ViceHook.dll')) { $mine } else { $was.version }) $menuHere $kv $list }
            catch {
                Write-Host '  ViceHook-installed.json NOT written, so -Uninstall won''t know these files (read-only or in use? fix that and run this again)'
                $failed++
            }
        }
        elseif ($early) {  # nothing went in: the list as it was
            try { if ($hadList -and $was) { Write-Installed $dir $was.version $was.menu $was.kerosene $was.files } else { [IO.File]::Delete((Join-Path $dir 'ViceHook-installed.json')) } } catch { }
        }
    }
    # The layers load every .dll in a mods folder, a second ViceHook too
    if ($files -and (Test-Dir $dir)) {
        foreach ($d in @(Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Extension -eq '.dll' -and -not $new.Contains($_.Name) })) {
            $names = (Get-PeInfo (Read-Bytes $d.FullName)).Names
            if ($names -contains 'scriptRegister' -and $names -contains 'getHookVersion') {
                Write-Host ($row -f $d.Name, 'a second ViceHook: the layer loads every .dll here. Move it out of this folder.')
            }
        }
    }
    if (-not $mods -and -not $RemoveMod -and (Test-Path -LiteralPath (Join-Path $dir 'ViceMenu.ini'))) { Write-Host ($row -f 'ViceMenu.ini', 'kept (your settings)') }
    if ($did) { $changed += $dir }
}

# larp loads <exe folder>\..\mods, then <exe folder>\mods, then %LOCALAPPDATA%\larp\mods, runs the first ViceHook.dll
# it meets and skips later files of that name: one in a folder before the first that got this one runs instead. That
# includes a folder kept as it is above, and then larp loads the ViceMenu.asi of a later folder on its ViceHook.dll.
if ($files) {
    foreach ($l in $larps) {
        $first = $null  # the first folder kept as it is in this larp's order
        foreach ($m in "$l\..\mods", "$l\mods", "$LocalAppData\larp\mods") {
            $m = [IO.Path]::GetFullPath($m).TrimEnd('\')
            if ($kept -contains $m) { if (-not $first) { $first = $m } }
            elseif ($targets.Contains($m)) {
                if ($first) { Write-Host "`nWarning: larp loads $first first, where ViceHook.dll was kept as it is: ViceMenu.asi in $m can't run on it." }
                break
            }
            else {
                $other = Read-Bytes (Join-Path $m 'ViceHook.dll')
                if ($null -ne $other -and (Get-Sha256 $other) -ne $new['ViceHook.dll']) {
                    Write-Host "`nWarning: larp loads $m first, and the ViceHook.dll there, another one, runs instead of this one. install.bat -ModsFolder $m installs there too."
                }
            }
        }
    }
}

# vicerpf.exe and its loader, which the release zip carries in vicerpf\: a copy goes to %LOCALAPPDATA%\ViceHook\vicerpf,
# where ViceHook finds them for the plugins that install vicerpf mods from in game (rpfModInstall). With -Update the
# zip's vicerpf\ is the downloaded one's. A newer vicerpf that is already there stays: only its loader is replaced, and
# only when it is an older one of ours. -Uninstall takes the copy out once no mods folder has ViceHook.dll.
$bundled = @((Join-Path (Split-Path $From) 'vicerpf'), (Join-Path $PSScriptRoot 'vicerpf')) |
    Where-Object { [IO.File]::Exists((Join-Path $_ 'vicerpf.exe')) } | Select-Object -First 1
$installing = $bundled -and $files -and -not ($mods -or $RemoveMod -or $Uninstall -or $Toggle -or $Doctor)
if ($installing -and -not $failed) {
    $there = Join-Path $vicerpfHome 'vicerpf.exe'
    $newer = $null
    if ([IO.File]::Exists($there)) {
        $newer = Get-FileVersion $there
        if ($newer -le (Get-FileVersion (Join-Path $bundled 'vicerpf.exe'))) { $newer = $null }
    }
    if ($newer) {
        Write-Host "vicerpf in ${vicerpfHome}: kept, $newer is newer than the one in this zip"
        $zipLoader = Join-Path $bundled 'vicerpf_mods.dll'
        $homeLoader = Join-Path $vicerpfHome 'vicerpf_mods.dll'
        try {
            if ([IO.File]::Exists($zipLoader) -and [IO.File]::Exists($homeLoader)) {
                $zipHash = Get-Sha256 (Read-Bytes $zipLoader)
                $homeHash = Get-Sha256 (Read-Bytes $homeLoader)
                $was = if ($homeHash -eq $loaderPin.Sha256) { $loaderPin.Version } else { $oldLoaders[$homeHash] }
                if ($was -and $homeHash -ne $zipHash -and -not $oldLoaders[$zipHash]) {
                    if (-not $DryRun) { Copy-Item -LiteralPath $zipLoader -Destination $homeLoader -Force }
                    Write-Host "vicerpf_mods.dll in ${vicerpfHome}: $(if ($DryRun) { 'would be replaced' } else { 'replaced' }) (was $was)"
                }
            }
        } catch { Write-Host "vicerpf_mods.dll in ${vicerpfHome}: NOT replaced: $_ (close the game and run this again)" }
    }
    elseif ($DryRun) { Write-Host "vicerpf would be copied to $vicerpfHome" }
    else {
        try {
            New-Item -ItemType Directory -Force -Path (Split-Path $vicerpfHome) | Out-Null
            if (Test-Dir "$vicerpfHome.new") { Remove-Item -LiteralPath "$vicerpfHome.new" -Recurse -Force }
            Copy-Item -LiteralPath $bundled -Destination "$vicerpfHome.new" -Recurse
            if (Test-Dir $vicerpfHome) { Remove-Item -LiteralPath $vicerpfHome -Recurse -Force }
            Move-Item -LiteralPath "$vicerpfHome.new" -Destination $vicerpfHome
            Write-Host "vicerpf copied to $vicerpfHome (for vicerpf mods installed from in game)"
        } catch { Write-Host "vicerpf could not be copied to ${vicerpfHome}: $_ (plugins can't install vicerpf mods until it is; close the game and run this again)" }
    }
}
# Also when a folder failed above: the others still get theirs, and one in use says so itself
if ($installing) { Update-ModLoaders (Join-Path $bundled 'vicerpf_mods.dll') }
$stillUsed = @($targets.Keys | Where-Object { [IO.File]::Exists((Join-Path $_ 'ViceHook.dll')) })
if ($Uninstall -and -not $DryRun -and -not $failed -and -not $stillUsed -and [IO.File]::Exists((Join-Path $vicerpfHome 'vicerpf.exe'))) {
    try { Remove-Item -LiteralPath $vicerpfHome -Recurse -Force; Write-Host "Removed $vicerpfHome" }
    catch { Write-Host "${vicerpfHome} could not be removed: $_" }
}

Write-Host ""
if ($Doctor) {
    # A folder given with -ModsFolder is no layer that was looked for: VISE is beside it, or in bin\ beside it
    foreach ($m in @($targets.Keys)) {
        if (($p = Split-Path $m)) { foreach ($d in $p, (Join-Path $p 'bin')) { $null = Test-Vise $d } }
    }
    foreach ($d in @($viseDirs.Keys)) {
        Write-Host "VISE: $d"
        $problems += Doctor-Vise $d
        Write-Host ""
    }
    if ($problems) { Write-Host "$problems problem(s) found: see above."; exit 1 }
    Write-Host 'No problems found.'
    exit 0
}
if ($Uninstall -or $Toggle) {
    if ($DryRun) { Write-Host 'Dry run: nothing was changed.' }
    elseif ($changed) { Write-Host 'Changed:'; $changed | ForEach-Object { Write-Host "  $_" } }
    if ($failed) { Write-Host "$failed folder(s) not done: see above."; exit 1 }
    exit 0
}
if ($DryRun) { Write-Host "Dry run: nothing was changed." }
elseif ($changed) { Write-Host "Changed:"; $changed | ForEach-Object { Write-Host "  $_" } }
if ($changed -and -not $DryRun -and -not $failed) {
    Write-Host "`nLike ViceHook? A star on GitHub helps other players find it: https://github.com/0x000NULL/vicehook"
}
elseif (-not $failed -and $RemoveMod) { Write-Host "Nothing changed: no folder has $($RemoveMod -join ', ')." }
elseif (-not $failed -and -not $DryRun) { Write-Host "Nothing changed: every folder already has this version$(if ($newer) { ' or a newer one' })." }
if ($failed) { Write-Host "$failed file(s) not installed: see above."; exit 1 }
