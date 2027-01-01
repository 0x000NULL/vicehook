# ViceHook : script hook, chargeur .asi et trainer pour GTA VI

![ViceHook : un script hook et un menu de mods pour le mode histoire de GTA VI](assets/social-preview.png)

[![Release](https://img.shields.io/github/v/release/0x000NULL/vicehook?color=ff3e9a)](https://github.com/0x000NULL/vicehook/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/0x000NULL/vicehook/total?color=2ee6d6)](https://github.com/0x000NULL/vicehook/releases)
[![Build](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml/badge.svg)](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml)

<p>
<img src="assets/menu.png" width="49%" alt="ViceMenu ouvert dans le jeu">
<img src="assets/spawn.png" width="49%" alt="La page Créer de ViceMenu">
<img src="assets/lua.png" width="49%" alt="La page Mods Lua, avec Garage dans la liste">
<img src="assets/console.png" width="49%" alt="La console de ViceHook">
</p>

[English](README.md) | **Français** | [Türkçe](README.tr.md) | [中文说明](README.zh-CN.md)

> Cette page est la traduction française du [README anglais](README.md). En cas de différence, c'est le texte anglais qui compte.
> Les pages liées ici sont en anglais.

ViceHook est un script hook pour GTA VI. Il fait ce que Script Hook V fait pour GTA V. Il charge des plugins `.asi` et
des mods Lua dans le jeu, et donne aux auteurs de plugins l'accès aux natives du jeu. Il est livré avec ViceMenu, un
menu de mods. [Kerosene](https://github.com/ACDevkit/Kerosene) est construit dessus, et ViceHook fait aussi tourner les
plugins et les scripts faits pour VISE.

**Jouer :** [installe-le](#installation) (télécharge, lance `install.bat`), puis suis
[tes dix premières minutes](docs/wiki/first-ten-minutes.md).
**Écrire un mod :** [le démarrage rapide en Lua](docs/wiki/quick-lua-mod.md), [du Lua, sans compilateur](#mods-lua) ou
[un plugin](#écrire-des-plugins). **Le wiki :** [docs/wiki/home.md](docs/wiki/home.md) a une page pour chaque sujet.
**Ce qui tourne dessus :** [docs/COMPAT.md](docs/COMPAT.md).

Il ne marche qu'en mode histoire, hors ligne. La version du jeu est la Xbox Series v1.0.2.1
(`game_scarlett_master.exe`, horodatage PE `1794606036`). Tu fais tourner cette version sur un PC avec une couche de
compatibilité Xbox. Rien ici ne touche au jeu en ligne.

Télécharge-le uniquement depuis les [Releases](https://github.com/0x000NULL/vicehook/releases) de ce dépôt ou depuis le
miroir [vicehook.com](https://vicehook.com/). Chaque zip a un fichier `.sha256` à côté de lui
([comment vérifier un téléchargement](docs/wiki/check-your-download.md)). Je ne fais pas et je ne vérifie pas les copies
publiées ailleurs. Je ne vérifie pas non plus les menus construits sur ViceHook. Pour un problème avec l'un d'eux,
adresse-toi à la personne qui l'a publié.

Ton antivirus t'alerte ? ViceHook se greffe sur le code du jeu et y charge d'autres DLL, comme le font aussi les
logiciels malveillants. Ses fichiers sont signés depuis la 0.29.2, les téléchargements plus anciens ne le sont pas.
Vérifie d'abord l'empreinte du fichier. [docs/INSTALL.md](docs/INSTALL.md#why-does-my-antivirus-complain) dit quoi faire
ensuite.

## Installation

1. Lance le jeu une fois avec ta couche (larp, VODKA, darner ou une autre couche de la famille VIctory), puis ferme-le.
2. Ouvre la [dernière version](https://github.com/0x000NULL/vicehook/releases/latest), télécharge
   `ViceHook-<version>-windows-x64.zip` et décompresse-le dans un dossier. La plupart des joueurs n'ont besoin que de ce
   fichier. Les autres zips sont pour les développeurs, sauf `garage`, qui est un mod, `ViceHook-loader`, pour une couche
   qui ne charge pas de mods elle-même, et `ViceHook-dotnet`, pour les mods en C#.
3. Lance `install.bat`. Il trouve le dossier de mods de chaque couche du PC et y copie `ViceHook.dll`. Il te demande quel
   menu tu veux : Kerosene (appuie sur Entrée), ViceMenu ou aucun. Kerosene est téléchargé depuis
   [sa dernière version](https://github.com/ACDevkit/Kerosene/releases/latest) et vérifié avant.
4. Lance le jeu et ouvre le menu. ViceMenu s'ouvre avec F4. Kerosene s'ouvre avec F4 sous larp et VODKA, F5 sous Nerr, F6
   sous darner et F7 sous VIctory.

Pour ajouter un mod, dépose son zip sur `install.bat` dans ce dossier. Ne décompresse pas le mod avant. Tu peux en déposer
plusieurs à la fois. Si un zip n'est pas un mod qu'il peut installer, il dit pourquoi et quoi faire, et ne change rien.
Depuis la 0.30.0. [Ajouter des mods](docs/wiki/add-mods.md) présente tous les types de mods.

Les mods Lua tournent aussi avec Kerosene, grâce à `ViceLua.asi`, mais leurs pages ne s'affichent que dans ViceMenu.
Quand tu mets à jour un dossier qui contient déjà ViceMenu, ViceMenu y reste.

Pour l'installer à la main, copie `ViceHook.dll` et les fichiers `.asi` du dossier `bin` du zip dans le dossier de mods de
la couche. Pour VIctory, c'est `%LOCALAPPDATA%\victory\mods`. Crée le dossier s'il n'existe pas.
[Installer à la main](docs/wiki/install.md#install-by-hand) dit à quoi sert chaque fichier.

Sous Linux, lance `sh install.sh` à la place de l'étape 3. Il trouve les préfixes Wine et Proton.

Sur un Mac, ViceHook tourne avec [WinMac](https://github.com/sahib453/WinMac) (aperçu, nous ne l'avons pas testé sur un
Mac). Lance aussi `sh install.sh`, puis démarre le jeu avec `WINMAC_MODS=1`. [Linux et Mac](docs/wiki/linux-mac.md) donne
les étapes.

Pour le désinstaller, lance `install.bat -Uninstall`. Si quelque chose ne marche pas, regarde d'abord `ViceHook.log` dans
le même dossier, puis cherche le problème dans [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md). Après un plantage,
`ViceHook-crash.txt`, au même endroit, nomme le mod dans lequel il s'est produit.

Si un mod te pose problème :

- Maintiens F8 pendant que le jeu démarre. Tous les plugins et mods Lua restent désactivés, le menu aussi. Les mods qui
  changent les fichiers du jeu restent actifs. Depuis la 0.32.0.
- Quand le code d'un plugin fait planter le jeu, le démarrage suivant le laisse de côté. Un message dit lequel, et tu peux
  le réactiver. Depuis la 0.32.0.
- Tape `culprit start` dans la console pour trouver le mod à l'origine d'un problème. Chaque démarrage laisse de côté
  environ la moitié des mods, et tu tapes `culprit good` ou `culprit bad`. Un plantage avec un rapport compte tout seul.
  Depuis la 0.32.0. [Les étapes](docs/wiki/add-mods.md#find-the-mod-behind-a-problem) sont dans le wiki.
- F8, le message après un plantage et `culprit` n'ont pas encore été vérifiés en jeu.
- ViceHook copie tes sauvegardes à chaque démarrage et garde les 10 dernières copies. Depuis la 0.31.0. Tu peux en
  restaurer une depuis ViceMenu ou la console. Depuis la 0.32.0. C'est testé en jeu sous larp seulement, et sous darner et
  la version de GIMZZY tu le fais à la main. [Les copies de tes sauvegardes](docs/wiki/files-and-logs.md#copies-of-your-saves)
  dit quels lanceurs il connaît.

[Lanceurs](docs/wiki/launchers.md) donne le dossier de mods de chaque couche. [Installation](docs/wiki/install.md) donne
les options de l'installateur, et ce qu'il fait quand un autre mod a déjà mis un `ViceHook.dll` à cet endroit.
[docs/COMPAT.md](docs/COMPAT.md) liste ce qui a été essayé sous chaque couche. Pour une version plus récente du jeu, vois
[docs/NEW-BUILD.md](docs/NEW-BUILD.md).

## ViceMenu

ViceMenu est le menu de mods livré avec ViceHook. Il marche au clavier ou avec une manette Xbox. Le clavier n'a pas besoin
de pavé numérique. Il est en anglais et dans 12 autres langues, dont le français.

| Clavier | Sans pavé numérique | Manette Xbox | |
|---|---|---|---|
| F4 | F4 | RB + croix droite | ouvrir / fermer |
| Num 8 / Num 2 | Haut / Bas | croix haut / bas | se déplacer |
| Num 4 / Num 6 | Gauche / Droite | croix gauche / droite | changer une valeur |
| Num 5 | Entrée | A | choisir |
| Num 0 | Retour arrière | B | retour |
| Num * | Fin | Y | ajouter ou retirer un favori |
| Num / | Origine | | donner un raccourci à l'option |

Ce qu'il contient :

- Joueur : mode dieu, soin, niveau de recherche, score de recherche, sans ragdoll, invisible, course rapide, super saut,
  marcher sur l'eau, ajouter de l'argent, régénération de la santé, concentration, endurance, portefeuille, planque et
  banque, changer de personnage, changer le modèle de ton joueur, et 1 212 animations (les scénarios du jeu) et 37 525
  clips d'animation
- Armes : 117 armes par catégorie, équipements enregistrés et préréglages, munitions infinies, balles explosives
- Véhicule : peinture, teinte des vitres, néon, roues et 475 styles de jantes, réparation, puissance du moteur et pièces
  de performance, vol, conduite automatique, modes de sirène
- Créer : 325 véhicules, 26 566 objets et 2 715 piétons (dont 260 animaux), avec recherche, favoris, éditeur de props et
  gardes du corps
- Un garage, des positions enregistrées, 149 points de repère, les 1 086 régions de la carte, 2 190 lieux d'activité
  (sauts acrobatiques, magasins, stations-service...) et environ 2 590 intérieurs où te téléporter
- Histoire : passer une mission proposée
- Heure, météo (167 types, 4 591 préréglages de cycle horaire, vision thermique et nocturne) et réglages du monde
- Mods : un interrupteur par mod, la raison quand l'un d'eux n'a pas chargé, et les copies de tes sauvegardes
- Un raccourci pour n'importe quelle option ou action, et toutes les touches du menu peuvent être changées
- Des images de chaque prop et véhicule, dessinées depuis tes propres fichiers du jeu par `tools/previews.py` (avec Blender)

[Les pages ViceMenu du wiki](docs/wiki/vicemenu.md) contiennent tout : chaque page, les raccourcis, le fichier de réglages
et les images d'aperçu facultatives. [docs/TEST-LOG.md](docs/TEST-LOG.md) dit ce qui a été essayé en jeu pour chaque version.

## Mods Lua

Depuis la 0.9.0, ViceMenu fait tourner des mods en Lua 5.4. La plupart des mods n'ont pas besoin de compilateur. Un mod est
un dossier `scripts\<mod>\` à côté de `ViceMenu.asi`, avec un `main.lua` dedans. Depuis la 0.16.0, `ViceLua.asi` les fait
tourner quand ViceMenu n'est pas là, donc ils marchent aussi avec Kerosene ou sans menu. Leurs pages ne s'affichent que dans
ViceMenu ([docs/lua-api.md](docs/lua-api.md#without-vicemenu)).

Un mod peut :

- appeler les natives par leur nom
- ajouter des pages et des options au menu
- définir des raccourcis, et lire les touches, la manette et la souris (0.12.0)
- exécuter du code à chaque image, après un délai ou à intervalle régulier, et attendre au milieu d'une tâche en plusieurs
  étapes (0.12.0)
- réagir aux événements du jeu (mort du joueur, entrée dans une voiture, niveau de recherche, début de mission) et parler
  aux autres mods et plugins par des événements (0.12.0)
- garder des fichiers dans son propre dossier, et des réglages conservés d'une session à l'autre (0.12.0)
- avoir un `config.ini` que le joueur peut modifier, et son propre log. Depuis la 0.32.0.
- faire apparaître des choses
- trouver les voitures, les gens ou les objets près d'un point, et ce qu'il y a entre deux points. Il rate une partie de la
  circulation et la plupart des objets du monde lui-même. Depuis la 0.32.0.
- lire et changer les pièces des véhicules
- dessiner à l'écran : cadres, lignes, formes, texte et images de son propre dossier (0.12.0)
- jouer des fichiers son de son propre dossier, aussi à un endroit du monde, moins fort de loin (0.14.0)
- jouer les clips d'animation du jeu sur le joueur ou n'importe qui, et dessiner avec ses propres polices et images (0.16.0)

Il est isolé. Il n'a pas accès aux fichiers hors de son dossier. Il n'a pas `os.execute`, et `require` ne charge que des
modules de son propre dossier ou du dossier partagé `scripts\lib` (0.12.0). Les mods peuvent appeler les fonctions les uns
des autres (0.12.0). Si un mod échoue, lui seul est désactivé. Le fichier et la ligne sont dans `ViceHook.log`.

Pour en installer un, dépose son zip sur `install.bat` (depuis la 0.30.0), lance `install.bat -Mod <mod.zip>`, ou
décompresse-le dans le dossier de mods. ViceMenu > Mods Lua en donne la liste.
`install.bat -ListMods` affiche [nos propres mods](https://vicehook.com/mods/), et `install.bat -FromList <id>` en installe
un depuis sa version publiée sur GitHub, après avoir vérifié son SHA-256.
Un mod qui a aussi un plugin ou des données du jeu modifiées peut venir en un seul paquet zip, que `install.bat -Mod` accepte
aussi et que `install.bat -RemoveMod <id>` retire. Les données modifiées peuvent aussi être des fichiers séparés, que le
chargeur de mods de vicerpf lit à la place de ceux du jeu, sans rien reconstruire. [docs/PACKAGE.md](docs/PACKAGE.md) dit
comment en faire un.
Recharger les mods Lua les recharge tous sans relancer le jeu. Depuis la 0.12.0, un mod se recharge aussi tout seul quand tu
enregistres un de ses fichiers `.lua`, et une modification avec une erreur laisse tourner l'ancienne version.

Pour en écrire un, suis le [démarrage rapide en Lua](docs/wiki/quick-lua-mod.md) et
[ton premier mod Lua](docs/wiki/first-lua-mod.md), puis pars de [template-lua/](template-lua/). Il est aussi sur GitHub sous
le nom [vicehook-lua-template](https://github.com/0x000NULL/vicehook-lua-template). Il a des tests hors ligne qui tournent
avec un faux jeu. L'API est dans [docs/lua-api.md](docs/lua-api.md).
[docs/cookbook.md](docs/cookbook.md) a 76 petits mods à copier. `.\vh.bat`, dans le zip de la version, crée, teste, emballe
et déploie un mod en ligne de commande ([docs/vh.md](docs/vh.md)). Un mod Lua n'a besoin d'aucun autre téléchargement. Depuis
la 0.31.0. Dans VS Code, l'extension ViceHook (`vicehook-<version>.vsix` dans chaque version,
[vscode/README.md](vscode/README.md)) complète les noms des natives, affiche le log du jeu à côté de ton code et exécute du
Lua dans le jeu.

[examples/](examples/) contient 33 mods Lua, chacun avec des tests. [examples/garage/](examples/garage/) est un mod complet.
Il enregistre les véhicules avec toutes leurs pièces. Il a un favori sur F11 et « Keep my last car » (garder ma dernière
voiture). [examples/position-recorder/](examples/position-recorder/) est un petit mod. Il enregistre ta position dans un
fichier.

Depuis la 0.17.0, `ViceLuau.asi` fait aussi tourner, sans les modifier, les scripts `.luau` écrits pour VISE : mets-les aussi
dans `scripts\`. [docs/luau.md](docs/luau.md) dit ce qui marche et ce qui ne marche pas encore.

## Écrire des plugins

Un plugin C++ sert à ce que Lua ne peut pas atteindre : l'overlay, l'accès direct au moteur ou tes propres threads. Le SDK,
c'est `sdk/inc` plus `ViceHook.lib`. Les deux sont dans le zip de la version, sous `SDK/`.

[Ton premier plugin](docs/wiki/first-plugin.md) explique tout étape par étape. Commence par copier [template/](template/). Il
est aussi sur GitHub sous le nom [vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template). C'est un
projet CMake. Il compile `MyPlugin.asi` et ouvre un menu d'une seule option avec F12.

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

Compile-le en DLL x64 nommée `*.asi`. Lie-le à `ViceHook.lib`. [docs/PLUGINS.md](docs/PLUGINS.md) a toutes les fonctions du
SDK. Il explique aussi en quoi la VM de scripts de GTA VI est différente de celle de GTA V.

[Jouer un clip d'animation en C++](docs/research/animation-clips.md) montre comment charger un dictionnaire, jouer un clip du
jeu sur le joueur et vérifier s'il a démarré.

Tu viens de VISE, ScriptHook VI ou Menyoo DX12 ? [docs/porting/](docs/porting/) a un guide pour chacun, avec un portage
d'exemple que la CI compile : [depuis VISE](docs/porting/from-vise.md) (C et Luau),
[depuis ScriptHook VI](docs/porting/from-scripthook-vi.md) et [depuis un plugin Menyoo](docs/porting/from-menyoo.md).

Chaque export est listé dans [sdk/abi/exports.txt](sdk/abi/exports.txt) avec sa première version. Un export listé n'est
jamais retiré ni modifié, et la CI le vérifie. `main.h` est aussi du C simple : [docs/rust.md](docs/rust.md) a une crate et un
modèle Rust, et des exemples en C et en Zig. `getHookFeature(name)` dit si un export marche dans le jeu en cours, pas
seulement s'il est présent. Le plugin de conformité compare, en jeu, n'importe quel ViceHook.dll à cette liste
([sdk/conformance/README.md](sdk/conformance/README.md)).

## Rechargement à chaud

Appuie sur Inser, ou tape `reload` dans la console. Tous les plugins sont déchargés puis rechargés. Les plugins sont chargés
depuis des copies dans `%TEMP%\ViceHook`. Tu peux donc recompiler un `.asi` directement dans le dossier de mods pendant que
le jeu tourne. La suite est dans [docs/PLUGINS.md](docs/PLUGINS.md#hot-reload).

## Console des natives

En jeu, appuie sur la touche à gauche du 1. C'est `` ` `` sur un clavier américain et `²` sur un clavier français. Tape le nom d'une native et ses
arguments. Le résultat s'affiche en dessous. Chaque appel et son résultat vont aussi dans `ViceConsole.log`. Ça aide à
comprendre les natives qui n'ont pas encore de nom.

```
SET_CLOCK_TIME 12 0 0
GET_ENTITY_COORDS me false          -> $1 = (123.40, -456.70, 21.03)
SET_ENTITY_COORDS me $1 false false false false -1.0
GET_ENTITY_MODEL me                 -> $2 = 0x6B13B6B43F959856   (model keys are 64-bit)
```

Elle a aussi des commandes `flow` qui lisent et pilotent l'histoire. Elles ne marchent qu'avec la version 1.0.2.1 du jeu.
[docs/CONSOLE.md](docs/CONSOLE.md) a toutes les commandes.

## Suivi des appels de natives

Dans la console, `trace NAME` note les appels que les scripts du jeu font à une native. Il note chaque appel différent, avec
les arguments et le résultat. Le log est `ViceTrace.log`. `trace count 10` compte les appels à toutes les natives pendant 10
secondes. Tu peux donc faire quelque chose en jeu et voir quelles natives ça utilise. La suite est dans
[docs/CONSOLE.md](docs/CONSOLE.md#native-call-tracer).

## ViceHook.ini

`ViceHook.ini`, à côté de `ViceHook.dll`, est facultatif. Il a été ajouté dans la 0.9.1. Il change les deux touches de
ViceHook. Il règle aussi quelques options, comme le log des temps, la recherche de mise à jour et l'endroit où l'overlay est
dessiné.

```ini
; ViceHook.ini, beside ViceHook.dll
[keys]
console_key=F12
reload_key=Insert
[debug]
perf_log=1
```

Sans ces lignes, la console est sur la touche à gauche du 1 et le rechargement sur `Insert` (la touche Inser). Sur
[certains claviers](docs/wiki/vicehook-ini.md#the-console-key-on-other-keyboards), la console a une autre touche. Les noms des
touches et le reste sont dans [ViceHook.ini](docs/wiki/vicehook-ini.md).

## Livrer ViceHook avec ton mod

ViceHook est sous licence MIT, donc ton mod peut le contenir. Je pense que le mieux est de ne pas le faire. Un dossier de
mods n'a qu'un seul `ViceHook.dll`, et tous les plugins qui s'y trouvent utilisent celui-là. Dis de quelle version ton mod a
besoin et mets un lien vers la [page des versions](https://github.com/0x000NULL/vicehook/releases).

Si tu le livres quand même :

1. Utilise le `bin\ViceHook.dll` officiel sans le modifier.
2. Garde `LICENSE` et `NOTICE.md` avec lui.
3. N'écrase pas une version plus récente.

[docs/SHIPPING.md](docs/SHIPPING.md) parle des installateurs, des versions modifiées et des plugins. Les mods Lua n'ont besoin
de rien de tout ça. Les lanceurs peuvent utiliser le `vicehook-bundle.json` de chaque version.
[docs/LAUNCHERS.md](docs/LAUNCHERS.md) dit comment.

Si tu mets le tag `vicehook` sur ton dépôt GitHub, il apparaît sur
[github.com/topics/vicehook](https://github.com/topics/vicehook).

## Compiler

Il te faut Visual Studio 2022 (MSVC, x64), CMake 3.21+ et Python 3. MinHook et Lua 5.4.7 sont téléchargés au moment de la
configuration.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

[docs/BUILDING.md](docs/BUILDING.md) décrit les tests hors ligne, le script de publication et les générateurs. Les tests n'ont
pas besoin du jeu. [CONTRIBUTING.md](CONTRIBUTING.md) donne les étapes pour une pull request.

## Comment ça marche

1. La couche charge `ViceHook.dll` depuis son dossier `mods` avant que le jeu démarre.
2. ViceHook attend que la couche ait chargé le jeu en mémoire. Il cherche le plus gros module dont l'entrée de débogage nomme
   `game_scarlett_master.pdb`. Un module nommé `victory-image-*`, `darner-image-*`, `larp-image-*` ou `cnf-image-*`
   compte aussi. Si aucun nom ne correspond, il commence après 5 secondes à chercher une image de 64 Mo ou plus avec au moins
   1 000 fonctions de natives du jeu, même si elle n'est pas dans la liste des modules de Windows.
   Puis il parcourt la table des exceptions de cette image pour trouver les fonctions des natives et lit l'identifiant de chacune.
3. Il détourne la fonction de `PLAYER_PED_ID`. Presque tous les scripts du jeu appellent cette native à chaque image. Il y a
   environ 100 000 appels dans 722 programmes. Une fois par image du jeu, il fait avancer les scripts des plugins depuis cet
   appel. Ils tournent donc dans la mise à jour du jeu, avec un thread de script du jeu actif.
4. Il charge tous les `.asi` à côté de lui. Il les charge depuis des copies dans `%TEMP%\ViceHook` pour que le rechargement à
   chaud marche. Chacun enregistre ses scripts depuis `DllMain`.

Chaque appel de native est protégé. Si l'un plante, l'erreur est interceptée et notée une seule fois pour cette native et ce
mod. L'appel renvoie des zéros. Une native qui plante sur 3 appels de plugin de suite n'est plus appelée jusqu'au prochain
lancement du jeu.

Le code ne contient aucune adresse de la version du jeu. Les natives sont reliées par un identifiant que chaque fonction
possède. 6 820 des 6 829 identifiants connus sont reliés sur la 1.0.2.1. Les fonctions du moteur qui ne sont pas des natives
sont trouvées par motif d'octets. Il y a une version plus longue sur mon blog :
[How a GTA VI script hook works](https://ethanaldrich.org/blog/vicehook-script-hook) (en anglais).

## Liens

- Page du projet, historique des changements et miroir avec sommes de contrôle : [vicehook.com](https://vicehook.com/)
- La suite prévue : [ROADMAP.md](ROADMAP.md)
- Les 6 829 natives, à chercher par nom ou par hash : [page des natives](https://vicehook.com/natives.html)
- Chaque export pour plugins et chaque fonction Lua, une page chacun, et le livre de recettes Lua :
  [référence de l'API](https://vicehook.com/api.html)
- Comment marche la VM de scripts de GTA VI : [NATIVES.txt](https://vicehook.com/NATIVES.txt.html)
- Mods et outils avec le tag `vicehook` : [github.com/topics/vicehook](https://github.com/topics/vicehook). Je ne les vérifie
  pas. Certains livrent leur propre `ViceHook.dll`.
- [Kerosene](https://github.com/ACDevkit/Kerosene) ([kerosene.gg](https://kerosene.gg)), un menu de mods et trainer pour le
  mode histoire, construit sur le SDK de ViceHook
- Des questions, des idées, ou ton mod à montrer : [Discussions](https://github.com/0x000NULL/vicehook/discussions)
- Aide, discussion et annonces des versions : le [serveur Discord](https://discord.gg/JMUHz5CDF3)
- Si tu veux aider :
  [les bonnes premières issues](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22)
  et [CONTRIBUTING.md](CONTRIBUTING.md)

## Aussi pour GTA VI

- [Les outils de modding pour GTA 6](https://vicehook.com/start/) dit quel outil fait quoi. Il a un guide d'installation pour
  chaque couche.
- [vicerpf](https://github.com/0x000NULL/vicerpf) est un outil dans le style d'OpenIV pour les archives RPF9 de GTA VI. Il
  peut lister, extraire, chercher, monter, convertir et reconstruire. [Page du projet](https://vicehook.com/vicerpf/)
- L'[éditeur de sauvegardes GTA VI](https://vicehook.com/save-editor/) modifie les sauvegardes du mode histoire dans ton
  navigateur. Il n'y a rien à installer.
- Descriptions des formats : [NATIVES.txt](https://vicehook.com/NATIVES.txt.html) (les natives et la VM de scripts de GTA VI),
  [les archives RPF9](https://vicehook.com/vicerpf/FORMAT.txt.html) et
  [les fichiers de sauvegarde](https://vicehook.com/save-editor/FORMAT.txt.html)

Si ViceHook t'est utile, une [étoile](https://github.com/0x000NULL/vicehook/stargazers) aide d'autres joueurs à le trouver.

## Remerciements

- letilav0 : l'en-tête de plugins de VISE et son en-tête pour les plugins ScriptHook VI, à partir desquels sont construits les
  hôtes de ViceHook pour ces plugins (MIT).
- ACDevkit : la prise en charge de darner (#3) ; la lecture des manettes SDL 3 de larp et `getPadState` (#6, repris pour la
  0.6.0) ; `getHookKey`, `setHookKey`, `requestPluginReload`, `setPerfLog` et le format de `ViceHook.ini`, portés depuis la
  version de ViceHook de Kerosene pour la 0.9.1 ; le travail sur l'overlay de cette même version (pas de fenêtre
  propriétaire, le jeu bien visible, DPI par écran, hors de la capture des outils de mise à l'échelle, redessin partiel),
  l'étalement des nouveaux essais XInput et les informations de version (#51 à #54, 0.10.0) ; le chargeur facultatif
  `xinput1_4.dll` (0.11.0).
- XandarNull : l'overlay au-dessus d'un jeu en plein écran sans bordure avec le pilote X11 de Wine (#60, 0.10.1).
- DeVerino-DVR : a trouvé pourquoi le jeu devenait gris, « ne répond pas », sous le menu (issue #47 de Kerosene).
- NicolaiVdS : `getFlowState`, `setFlowRunning`, `getFlowActiveNodes`, `keyToText`, `unloadHandlerRegister`, `getTextWidth`,
  `nativeWatch`, les tuiles du téléphone et examples/phone-app, les marqueurs de carte, les piétons créés visibles, les
  cellules de pointeurs du suivi et des notes de recherche (#24 à #30, #45 à #47, #49, #50 ; 0.10.0).
- Kabosune : les avertissements de `flow jump` (#21), la cause et la correction de « Donner toutes les armes » (#43),
  examples/position-recorder (#44) ; 0.10.0.
- afkarxyz : les images d'aperçu facultatives et leur pack (#19, 0.10.0), et le signalement #18.
- M-Rocchinotti : marcher sur l'eau (#32, 0.10.0).
- ItsMK1 : les notes de recherche sur la reddition et l'arrestation (#22, 0.10.0).
- acuteflower : VODKA comme couche testée (#14), `pluginsReload`, `getPluginCount`, `getPluginInfo` (#16) et ViceMenu.ini lu
  en direct (#17) ; 0.9.0.
- Cosatal (Leonida Undead) : le nom et le moment de `ViceHookOnLoad` (ssyst3mfr/leonida-undead#4, 0.9.1).
- Woovie : le dessin logiciel là où Direct2D n'a pas de cible DC, pour Wine (#8, repris pour la 0.6.0).
- Geckomacabre : les notes de recherche sur l'argent, l'apparence des véhicules et les déplacements (#10).
- Gamen0ut : les trois identifiants de natives et les numéros d'attributs de la documentation Lua viennent des notes de
  Gamen0ut pour Kerosene.
- YorangSama : la première traduction zh-CN (#2), poursuivie dans vicehook-zh.
- sdelectron : le rapport du plantage du waypoint sous larp (#9).

## Comment c'est fait

La plus grande partie de ce code est écrite par un agent de codage IA. Je fixe les objectifs et les règles, j'écris une partie
du code moi-même et je relis le reste. Je teste les versions en jeu avant leur sortie.

## Licence

MIT pour le code de ViceHook ([LICENSE](LICENSE)). La base de données des natives et `natives.h` sont sous CC BY 4.0. Le
lecteur d'aperçus vient de [Kerosene](https://github.com/ACDevkit/Kerosene) et utilise
[bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) d'Ahmet Dedeler. Vois [NOTICE.md](NOTICE.md). Aucun lien avec Rockstar
Games, Take-Two, VIctory ou Script Hook V.
