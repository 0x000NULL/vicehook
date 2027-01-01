# ViceHook: GTA VI script hook, .asi yükleyici ve trainer

![ViceHook: GTA VI hikâye modu için script hook ve mod menüsü](assets/social-preview.png)

[![Release](https://img.shields.io/github/v/release/0x000NULL/vicehook?color=ff3e9a)](https://github.com/0x000NULL/vicehook/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/0x000NULL/vicehook/total?color=2ee6d6)](https://github.com/0x000NULL/vicehook/releases)
[![Build](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml/badge.svg)](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml)

<p>
<img src="assets/menu.png" width="49%" alt="Oyunda açık ViceMenu">
<img src="assets/spawn.png" width="49%" alt="ViceMenu'nün Oluştur sayfası">
<img src="assets/lua.png" width="49%" alt="Garage'ın listelendiği Lua modları sayfası">
<img src="assets/console.png" width="49%" alt="ViceHook konsolu">
</p>

[English](README.md) | [Français](README.fr.md) | **Türkçe** | [中文说明](README.zh-CN.md)

> Bu belge [İngilizce README](README.md) dosyasının Türkçe çevirisidir. İkisi arasında fark olursa İngilizce metin geçerlidir.

ViceHook, GTA VI için bir script hook'tur. Script Hook V'nin GTA V için yaptığını yapar. `.asi` eklentilerini ve Lua
modlarını oyuna yükler, eklenti yazarlarına oyunun native'lerini sunar. Bir mod menüsü olan ViceMenu ile birlikte gelir.
[Kerosene](https://github.com/ACDevkit/Kerosene) onun üzerine kuruludur; ViceHook, VISE için yapılmış eklenti ve
script'leri de çalıştırır.

**Oynamak için:** [kurulum](#kurulum) (indirin, `install.bat` dosyasını çalıştırın), ardından
[ilk on dakikanız](docs/wiki/first-ten-minutes.md). **Mod yazmak için:** [derleyici gerektirmeyen Lua](#lua-modları) ya
da [bir eklenti](#eklenti-yazma). **Wiki:** [docs/wiki/home.md](docs/wiki/home.md) sayfasında her konu için bir sayfa
vardır. **Üzerinde neler çalışıyor:** [docs/COMPAT.md](docs/COMPAT.md).

Yalnızca çevrimdışı hikâye modunda çalışır. Desteklenen oyun sürümü Xbox Series v1.0.2.1'dir
(`game_scarlett_master.exe`, PE zaman damgası `1794606036`). Bu sürümü bir PC'de Xbox uyumluluk katmanı altında
çalıştırırsınız. İçindeki hiçbir şey çevrimiçi oyuna dokunmaz.

Yalnızca bu deponun [Releases](https://github.com/0x000NULL/vicehook/releases) sayfasından veya
[vicehook.com](https://vicehook.com/) adresindeki yansıdan indirin. Her
zip dosyasının yanında bir `.sha256` dosyası bulunur ([indirmeyi nasıl doğrularsınız](docs/wiki/check-your-download.md)).
Başka yerlerde paylaşılan kopyaları ben hazırlamıyorum ve denetlemiyorum. ViceHook üzerine kurulu menüleri de
denetlemiyorum; onlarla ilgili sorunları yayımlayan kişiye iletin.

Antivirüs uyarısı mı aldınız? ViceHook, kötü amaçlı yazılımların da yaptığı gibi oyunun koduna kanca atar ve oyuna
başka DLL'ler yükler. Dosyaları 0.29.2 sürümünden beri kod imzalıdır; daha eski indirmeler imzalı değildir. Önce
dosyanın hash değerini kontrol edin. Sonrasında ne yapacağınız [docs/INSTALL.md](docs/INSTALL.md#why-does-my-antivirus-complain)
belgesinde anlatılır.

## Kurulum

1. Oyunu katmanınızla (larp, VODKA, darner veya VIctory ailesinden başka bir katman) bir kez çalıştırıp kapatın.
2. [Son sürümü](https://github.com/0x000NULL/vicehook/releases/latest) açın,
   `ViceHook-<version>-windows-x64.zip` dosyasını indirip bir klasöre çıkarın. Oyuncuların çoğuna yalnızca bu dosya
   yeter. Oradaki diğer zip'ler geliştiriciler içindir; istisnalar: bir mod olan `garage`, kendi başına mod yüklemeyen
   katmanlar için `ViceHook-loader` ve C# modları için `ViceHook-dotnet`.
3. `install.bat` dosyasını çalıştırın. Bilgisayardaki her katmanın mods klasörünü bulur ve `ViceHook.dll` dosyasını
   oraya kopyalar. Hangi menüyü istediğinizi sorar: Kerosene (Enter'a basın), ViceMenu veya hiçbiri. Kerosene,
   [kendi son sürümünden](https://github.com/ACDevkit/Kerosene/releases/latest) indirilir ve önce denetlenir.
4. Oyunu başlatıp menüyü açın. ViceMenu F4 ile açılır. Kerosene; larp ve VODKA'da F4, Nerr'de F5, darner'da F6,
   VIctory'de F7 ile açılır.

Mod eklemek için modun zip dosyasını o klasördeki `install.bat` üzerine sürükleyip bırakın. Modu önceden zip'ten
çıkarmayın. Birkaç dosyayı aynı anda bırakabilirsiniz. Bir zip kurabileceği bir mod değilse nedenini ve ne yapmanız
gerektiğini söyler, hiçbir şeyi değiştirmez. 0.30.0 sürümünden beri.
[Mod ekleme](docs/wiki/add-mods.md) sayfasında her mod türü anlatılır.

Lua modları `ViceLua.asi` aracılığıyla Kerosene ile de çalışır, ancak sayfaları yalnızca ViceMenu'de görünür.
İçinde zaten ViceMenu bulunan bir klasör güncellendiğinde ViceMenu korunur.

Elle kurmak için `ViceHook.dll` dosyasını ve zip'in `bin` klasöründeki `.asi` dosyalarını katmanın mods klasörüne
kopyalayın. VIctory için bu klasör `%LOCALAPPDATA%\victory\mods` yoludur. Klasör yoksa oluşturun.
[Elle kurulum](docs/wiki/install.md#install-by-hand) bölümünde her dosyanın görevi yazar.

Linux'ta 3. adım yerine `sh install.sh` komutunu çalıştırın. Wine ve Proton prefix'lerini bulur.

Mac'te ViceHook, [WinMac](https://github.com/sahib453/WinMac) altında çalışır (önizleme, Mac üzerinde denemedik). Yine
`sh install.sh` komutunu çalıştırın, ardından oyunu `WINMAC_MODS=1` ile başlatın. Adımlar
[Linux ve Mac](docs/wiki/linux-mac.md) sayfasındadır.

Kaldırmak için `install.bat -Uninstall` komutunu çalıştırın. Bir şey çalışmazsa önce aynı klasördeki `ViceHook.log`
dosyasına bakın, sonra sorunu [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) belgesinde arayın. Çökme sonrasında
oradaki `ViceHook-crash.txt` dosyası, çökmenin hangi modda olduğunu belirtir.

Bir mod sorun çıkarırsa:

- Oyun başlarken F8 tuşunu basılı tutun. Tüm eklentiler ve Lua modları kapalı kalır, menü de açılmaz. Oyunun dosyalarını
  değiştiren modlar açık kalır. 0.32.0 sürümünden beri.
- Bir eklentinin kendi kodu oyunu çökertirse bir sonraki başlatmada o eklenti yüklenmez. Bir mesaj hangisi olduğunu
  söyler, isterseniz yeniden açabilirsiniz. 0.32.0 sürümünden beri.
- Soruna hangi modun yol açtığını bulmak için konsola `culprit start` yazın. Her başlatmada modların yaklaşık yarısı
  kapalı kalır, siz de `culprit good` veya `culprit bad` yazarsınız. Çökme raporu bırakan bir çökme kendiliğinden sayılır.
  0.32.0 sürümünden beri. [Adımlar](docs/wiki/add-mods.md#find-the-mod-behind-a-problem) wiki'dedir.
- F8, çökmeden sonraki mesaj ve `culprit` henüz oyunda denenmedi.
- ViceHook her başladığında oyun kayıtlarınızı kopyalar ve son 10 kopyayı saklar. 0.31.0 sürümünden beri. Bir
  kopyayı ViceMenu'den veya konsoldan geri yükleyebilirsiniz. 0.32.0 sürümünden beri. Bu, oyunda yalnızca larp ile denendi. darner
  ve GIMZZY'nin sürümünde bunu elle yaparsınız. [Kayıtlarınızın kopyaları](docs/wiki/files-and-logs.md#copies-of-your-saves)
  bölümünde hangi başlatıcıların tanındığı yazar.

[Başlatıcılar](docs/wiki/launchers.md) sayfasında her katmanın mods klasörü yazar. [Kurulum](docs/wiki/install.md)
sayfasında yükleyicinin seçenekleri ve başka bir mod zaten bir `ViceHook.dll` koymuşsa ne yaptığı anlatılır.
[docs/COMPAT.md](docs/COMPAT.md), her katmanda neyin çalıştırıldığını listeler. Daha yeni bir oyun sürümü için
[docs/NEW-BUILD.md](docs/NEW-BUILD.md) belgesine bakın.

## ViceMenu

ViceMenu, ViceHook ile gelen mod menüsüdür. Klavye veya Xbox kumandasıyla çalışır. Klavyede sayısal tuş takımı
gerekmez. İngilizce ve 12 dilde daha kullanılabilir; bunlardan biri Türkçedir. Menü dili Otomatik ayarında Windows
görüntü dilini izler.

| Klavye | Sayısal tuş takımı olmadan | Xbox kumandası | |
|---|---|---|---|
| F4 | F4 | RB + yön tuşu sağ | aç / kapat |
| Num 8 / Num 2 | Yukarı / Aşağı | yön tuşu yukarı / aşağı | gezin |
| Num 4 / Num 6 | Sol / Sağ | yön tuşu sol / sağ | değeri değiştir |
| Num 5 | Enter | A | seç |
| Num 0 | Backspace | B | geri |
| Num * | End | Y | oluşturma favorisi ekle veya kaldır |
| Num / | Home | | öğeye kısayol ata |

İçinde neler var:

- Oyuncu: tanrı modu, iyileştirme, aranma seviyesi, aranma puanı, ragdoll kapatma, görünmezlik, hızlı koşu, süper
  zıplama, suda yürüme, para ekleme, sağlık yenilenmesi, odak, dayanıklılık, cüzdan, zula ve banka, karakter
  değiştirme, oyuncu modelini değiştirme, 1.212 animasyon (oyunun senaryoları) ve 37.525 animasyon klibi
- Silahlar: kategorilere ayrılmış 117 silah, kayıtlı ve hazır donanımlar, sınırsız mermi, patlayıcı mermiler
- Araç: boya, cam filmi, neon, tekerlekler ve 475 jant modeli, onarım, motor gücü ve performans parçaları, uçma,
  otomatik sürüş, siren kademeleri
- Oluştur: arama, favoriler, nesne düzenleyici ve korumalarla 325 araç, 26.566 nesne ve 2.715 yaya (260 hayvan)
- Garaj, kayıtlı konumlar, 149 önemli yer, haritanın 1.086 bölgesi, 2.190 etkinlik noktası (akrobatik atlayışlar,
  mağazalar, benzin istasyonları ...) ve ışınlanabileceğiniz yaklaşık 2.590 iç mekân
- Hikâye: sunulan bir görevi geçme
- Zaman, hava (167 tür, 4.591 zaman döngüsü ön ayarı, termal ve gece görüşü) ve dünya ayarları
- Modlar: her mod için bir açma/kapama seçeneği, yüklenemeyen modun nedeni ve kayıtlarınızın yedekleri
- Her açma/kapama seçeneği veya eylem için kısayol; tüm menü tuşları değiştirilebilir
- Her nesne ve aracın, `tools/previews.py` ile (Blender kullanarak) kendi oyun dosyalarınızdan çizilen resimleri

[Wiki'nin ViceMenu sayfalarında](docs/wiki/vicemenu.md) hepsi anlatılır: her sayfa, kısayollar, ayar dosyası ve isteğe
bağlı önizleme resimleri. [docs/TEST-LOG.md](docs/TEST-LOG.md), her sürümde oyunda neyin çalıştırıldığını listeler.

## Lua modları

ViceMenu, 0.9.0 sürümünden beri Lua 5.4 modlarını çalıştırır. Modların çoğu derleyici gerektirmez. Bir mod,
`ViceMenu.asi` dosyasının yanındaki, içinde `main.lua` bulunan bir `scripts\<mod>\` klasörüdür. 0.16.0 sürümünden beri
ViceMenu yoksa modları `ViceLua.asi` çalıştırır; böylece Kerosene ile veya menüsüz de çalışırlar. Sayfaları yalnızca
ViceMenu'de görünür ([docs/lua-api.md](docs/lua-api.md#without-vicemenu)).

Bir mod şunları yapabilir:

- native'leri adıyla çağırma
- menü sayfaları ve öğeleri ekleme
- kısayol atama; tuşları, kumandayı ve fareyi okuma (0.12.0)
- her karede, bir gecikmeden sonra veya zamanlayıcıyla kod çalıştırma; adım adım ilerleyen bir iş içinde bekleme (0.12.0)
- oyun olaylarına tepki verme (oyuncu öldü, araca bindi, aranma seviyesi, görev başladı); olaylar aracılığıyla diğer
  modlar ve eklentilerle konuşma (0.12.0)
- kendi klasöründe dosya tutma ve oturumlar arasında kalıcı bir depoda ayar saklama (0.12.0)
- oyuncunun düzenleyebileceği bir `config.ini` dosyasına ve kendine ait bir günlüğe sahip olma. 0.32.0 sürümünden beri.
- nesne oluşturma
- bir noktanın yakınındaki araçları, insanları veya nesneleri ve iki nokta arasında ne olduğunu bulma. Trafiğin bir kısmını ve dünyanın kendi nesnelerinin çoğunu kaçırır. 0.32.0 sürümünden beri.
- araç parçalarını okuma ve değiştirme
- ekrana çizim yapma: kutular, çizgiler, şekiller, metin ve kendi klasöründen resimler (0.12.0)
- kendi klasöründen ses dosyası çalma; dünyada belirli bir noktada da çalabilir, uzaklaştıkça ses azalır (0.14.0)
- oyunun animasyon kliplerini oyuncuda veya herhangi birinde oynatma; kendi yazı tipleri ve resimleriyle çizim yapma
  (0.16.0)

Modlar korumalı alanda (sandbox) çalışır. Kendi klasörünün dışındaki dosyalara erişemez. `os.execute` yoktur ve
`require` yalnızca kendi klasöründen veya ortak `scripts\lib` klasöründen modül yükler (0.12.0). Modlar birbirlerinin
fonksiyonlarını çağırabilir (0.12.0). Bir mod hata verirse yalnızca o mod kapatılır. Dosya adı ve satır numarası
`ViceHook.log` dosyasına yazılır.

Bir modu kurmak için zip dosyasını `install.bat` üzerine bırakın (0.30.0 sürümünden beri), `install.bat -Mod <mod.zip>`
komutunu çalıştırın veya mods klasörüne çıkarın. ViceMenu > Lua modları sayfasında listelenir.
`install.bat -ListMods` [kendi modlarımızı](https://vicehook.com/mods/) gösterir;
`install.bat -FromList <id>` ise bunlardan birini, SHA-256 değerini denetledikten sonra GitHub sürümünden
kurar. Eklentisi veya değiştirilmiş oyun verisi de olan bir mod tek bir paket zip'i olarak gelebilir; bunu yine
`install.bat -Mod` alır, `install.bat -RemoveMod <id>` kaldırır. Değiştirilmiş oyun verisi serbest dosyalar olarak da
gelebilir; vicerpf'nin mod yükleyicisi hiçbir şeyi yeniden derlemeden bunları oyun dosyalarının yerine okur. Paket
hazırlama [docs/PACKAGE.md](docs/PACKAGE.md) belgesinde anlatılır.
"Lua modlarını yeniden yükle" seçeneği, oyunu yeniden başlatmadan hepsini tekrar yükler. 0.12.0 sürümünden beri bir
modun `.lua` dosyalarından birini kaydettiğinizde o mod kendiliğinden yeniden yüklenir; hatalı bir düzenleme yapılırsa
eski hâli çalışmaya devam eder.

Mod yazmak için [Lua hızlı başlangıç](docs/wiki/quick-lua-mod.md) ve [ilk Lua modunuz](docs/wiki/first-lua-mod.md)
sayfalarını izleyin, sonra [template-lua/](template-lua/)
ile başlayın. Bu şablon GitHub'da [vicehook-lua-template](https://github.com/0x000NULL/vicehook-lua-template) olarak da
bulunur. Sahte bir oyuna karşı çalışan çevrimdışı testleri vardır. API [docs/lua-api.md](docs/lua-api.md) belgesindedir.
[docs/cookbook.md](docs/cookbook.md) içinde kopyalayabileceğiniz 76 kısa mod vardır. Sürüm zip'indeki `.\vh.bat`,
komut satırından mod oluşturur, test eder, paketler ve dağıtır ([docs/vh.md](docs/vh.md)). Lua modu için başka bir
indirme gerekmez. 0.31.0 sürümünden beri. VS Code'da ViceHook uzantısı (her sürümdeki `vicehook-<version>.vsix`,
[vscode/README.md](vscode/README.md)) native adlarını tamamlar, oyunun günlüğünü kodunuzun yanında gösterir ve oyunda
Lua çalıştırır.

[examples/](examples/) klasöründe, her biri testleriyle birlikte 33 Lua modu vardır.
[examples/garage/](examples/garage/) eksiksiz bir moddur: araçları tüm parçalarıyla kaydeder, F11'de bir favorisi ve
"Keep my last car" seçeneği vardır. [examples/position-recorder/](examples/position-recorder/) ise küçük bir örnektir;
konumunuzu bir dosyaya kaydeder.

0.17.0 sürümünden beri `ViceLuau.asi`, VISE için yazılmış `.luau` script'lerini de değiştirmeden çalıştırır: onları da
`scripts\` klasörüne koyun. Neyin çalıştığı ve neyin henüz çalışmadığı [docs/luau.md](docs/luau.md) belgesinde yazar.

## Eklenti yazma

C++ eklentisi, Lua'nın erişemediği işler içindir: overlay, motora doğrudan erişim veya kendi iş parçacıklarınız. SDK,
`sdk/inc` ve `ViceHook.lib` dosyalarından oluşur. İkisi de sürüm zip'inde `SDK/` altındadır.

[İlk eklentiniz](docs/wiki/first-plugin.md) sayfası adım adım anlatır. [template/](template/) klasörünü kopyalayarak
başlayın. GitHub'da [vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template) olarak da bulunur.
Bir CMake projesidir; `MyPlugin.asi` derler ve F12 ile tek öğeli bir menü açar.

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

`*.asi` adında bir x64 DLL olarak derleyin ve `ViceHook.lib` ile bağlayın. [docs/PLUGINS.md](docs/PLUGINS.md) tüm SDK
fonksiyonlarını içerir; GTA VI'nın script VM'inin GTA V'ninkinden farklarını da anlatır.

[C++'tan animasyon klibi oynatma](docs/research/animation-clips.md) belgesi, bir sözlüğün nasıl yükleneceğini, hazır bir
klibin oyuncuda nasıl oynatılacağını ve başlayıp başlamadığının nasıl denetleneceğini gösterir.

VISE, ScriptHook VI veya Menyoo DX12'den mi geliyorsunuz? [docs/porting/](docs/porting/) klasöründe her biri için,
CI'ın derlediği örnek bir aktarımla birlikte bir rehber vardır: [VISE'den](docs/porting/from-vise.md) (C ve Luau),
[ScriptHook VI'dan](docs/porting/from-scripthook-vi.md) ve [Menyoo eklentisinden](docs/porting/from-menyoo.md).

Her export, ilk yer aldığı sürümle birlikte [sdk/abi/exports.txt](sdk/abi/exports.txt) dosyasında listelenir.
Listelenen bir export asla kaldırılmaz veya değiştirilmez; CI bunu denetler. `main.h` düz C ile de uyumludur:
[docs/rust.md](docs/rust.md) belgesinde bir Rust crate'i ve şablonu ile C ve Zig örnekleri bulunur.
`getHookFeature(name)`, bir export'un yalnızca var olup olmadığını değil, çalışan oyunda işe yarayıp yaramadığını
söyler. Uyumluluk (conformance) eklentisi herhangi bir ViceHook.dll dosyasını oyunda bu listeye karşı denetler
([sdk/conformance/README.md](sdk/conformance/README.md)).

## Çalışırken yeniden yükleme (hot reload)

Insert tuşuna basın veya konsola `reload` yazın. Tüm eklentiler kaldırılıp yeniden yüklenir. Eklentiler
`%TEMP%\ViceHook` içindeki kopyalardan yüklenir; bu yüzden oyun çalışırken `.asi` dosyasını doğrudan mods klasörüne
yeniden derleyebilirsiniz. Ayrıntılar [docs/PLUGINS.md](docs/PLUGINS.md#hot-reload) belgesindedir.

## Native konsolu

Oyunda 1 tuşunun solundaki tuşa basın. ABD klavyesinde bu `` ` `` tuşudur. Bir native'in adını ve argümanlarını yazın;
sonuç altında görünür. Her çağrı ve sonucu `ViceConsole.log` dosyasına da yazılır. Bu, henüz adı olmayan native'leri
çözmeye yardımcı olur.

```
SET_CLOCK_TIME 12 0 0
GET_ENTITY_COORDS me false          -> $1 = (123.40, -456.70, 21.03)
SET_ENTITY_COORDS me $1 false false false false -1.0
GET_ENTITY_MODEL me                 -> $2 = 0x6B13B6B43F959856   (model keys are 64-bit)
```

Hikâyeyi okuyan ve yönlendiren `flow` komutları da vardır. Yalnızca 1.0.2.1 sürümünde çalışırlar. Tüm komutlar
[docs/CONSOLE.md](docs/CONSOLE.md) belgesindedir.

## Native çağrı izleyici

Konsolda `trace NAME` komutu, oyunun kendi script'lerinin bir native'e yaptığı çağrıları kaydeder. Her farklı çağrıyı
argümanları ve sonucuyla birlikte yazar. Günlük dosyası `ViceTrace.log`'dur. `trace count 10`, her native'e yapılan
çağrıları 10 saniye boyunca sayar. Böylece oyunda bir şey yapıp hangi native'leri kullandığını görebilirsiniz. Gerisi
[docs/CONSOLE.md](docs/CONSOLE.md#native-call-tracer) belgesindedir.

## ViceHook.ini

`ViceHook.dll` dosyasının yanındaki `ViceHook.ini` isteğe bağlıdır. 0.9.1 sürümünde eklendi. ViceHook'un iki tuşunu
değiştirir. Zamanlama günlüğü, güncelleme denetimi ve overlay'in nereye çizileceği gibi birkaç seçeneği de ayarlar.

```ini
; ViceHook.ini, beside ViceHook.dll
[keys]
console_key=F12
reload_key=Insert
[debug]
perf_log=1
```

Bu satırlar olmadan konsol, 1 tuşunun solundaki tuştadır; yeniden yükleme ise `Insert` tuşundadır.
[Bazı klavyelerde](docs/wiki/vicehook-ini.md#the-console-key-on-other-keyboards) konsol tuşu farklıdır. Tuş adları ve
diğer ayrıntılar [ViceHook.ini](docs/wiki/vicehook-ini.md) sayfasındadır.

## ViceHook'u modunuzla birlikte dağıtma

ViceHook MIT lisanslıdır, dolayısıyla modunuz onu içinde dağıtabilir. Bence en iyisi dağıtmamaktır. Bir mods
klasöründe yalnızca bir `ViceHook.dll` bulunur ve oradaki tüm eklentiler onu kullanır. Modunuzun hangi sürümü
gerektirdiğini belirtin ve [sürümler sayfasına](https://github.com/0x000NULL/vicehook/releases) bağlantı verin.

Yine de dağıtacaksanız:

1. Resmî `bin\ViceHook.dll` dosyasını değiştirmeden kullanın.
2. `LICENSE` ve `NOTICE.md` dosyalarını yanında bulundurun.
3. Daha yeni bir sürümün üzerine kurmayın.

[docs/SHIPPING.md](docs/SHIPPING.md) yükleyicileri, değiştirilmiş derlemeleri ve eklentileri anlatır. Lua modları için
bunların hiçbiri gerekmez. Başlatıcılar her sürümdeki `vicehook-bundle.json` dosyasını kullanabilir; nasıl yapılacağı
[docs/LAUNCHERS.md](docs/LAUNCHERS.md) belgesinde yazar.

Deponuzu GitHub'da `vicehook` etiketiyle işaretlerseniz
[github.com/topics/vicehook](https://github.com/topics/vicehook) sayfasında görünür.

## Derleme

Visual Studio 2022 (MSVC, x64), CMake 3.21+ ve Python 3 gerekir. MinHook ve Lua 5.4.7 yapılandırma sırasında indirilir.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

[docs/BUILDING.md](docs/BUILDING.md) çevrimdışı testleri, sürüm script'ini ve üreticileri anlatır. Testler için oyun
gerekmez. Pull request açma adımları [CONTRIBUTING.md](CONTRIBUTING.md) dosyasındadır.

## Nasıl çalışır

1. Katman, oyun başlamadan önce `mods` klasöründeki `ViceHook.dll` dosyasını yükler.
2. ViceHook, katmanın oyunu belleğe yerleştirmesini bekler. Hata ayıklama kaydında `game_scarlett_master.pdb` adı geçen
   en büyük modülü arar. `victory-image-*`, `darner-image-*`, `larp-image-*` veya `cnf-image-*` adlı modüller de
   sayılır. Hiçbir ad uymazsa 5 saniye sonra, içinde oyunun 1.000 veya daha fazla native işleyicisi bulunan 64 MB ya da
   daha büyük bir imaj aramaya başlar; bu imaj Windows'un modül listesinde olmayabilir.
   Ardından o imajın istisna tablosunu native işleyicileri için tarar ve her birinin kimliğini okur.
3. `PLAYER_PED_ID` işleyicisine sapma (detour) koyar. Oyun script'lerinin neredeyse tamamı bu native'i her karede
   çağırır. 722 programda yaklaşık 100.000 çağrı noktası vardır. ViceHook, her oyun karesinde bir kez bu çağrının
   içinden eklenti script'lerini işletir. Böylece script'ler, etkin bir oyun script iş parçacığıyla oyunun güncelleme
   yolunda çalışır. Bu çağrının yapılmadığı karelerde ise `IS_THREAD_EXIT_REQUESTED` içinden işletir.
4. Yanındaki tüm `.asi` dosyalarını yükler. Hot reload çalışsın diye bunları `%TEMP%\ViceHook` içindeki kopyalardan
   yükler. Her biri script'lerini `DllMain` içinden kaydeder.

Her native çağrısı koruma altındadır. Biri hata verirse yakalanır ve o native ile mod için bir kez günlüğe yazılır; çağrı sıfır
döndürür. Art arda 3 eklenti çağrısında hata veren bir native, oyun yeniden başlatılana kadar bir daha çağrılmaz.

Kodda oyun sürümüne ait hiçbir adres yoktur. Native'ler her işleyicinin taşıdığı kimlikle bağlanır. 1.0.2.1 sürümünde
bilinen 6.829 kimliğin 6.820'si bağlanır. Native olmayan motor fonksiyonları bayt deseniyle bulunur. Daha ayrıntılı
anlatım blogumda (İngilizce):
[How a GTA VI script hook works](https://ethanaldrich.org/blog/vicehook-script-hook).

## Bağlantılar

- Proje sayfası, değişiklik günlüğü ve sağlama toplamlı yansı:
  [vicehook.com](https://vicehook.com/)
- Projenin yönü: [ROADMAP.md](ROADMAP.md)
- Ada veya hash'e göre aranabilen 6.829 native'in tamamı:
  [native sayfası](https://vicehook.com/natives.html)
- Her eklenti export'u ve Lua fonksiyonu için ayrı sayfalar ve Lua tarif kitabı:
  [API başvurusu](https://vicehook.com/api.html)
- GTA VI script VM'i nasıl çalışır: [NATIVES.txt](https://vicehook.com/NATIVES.txt.html)
- `vicehook` etiketli modlar ve araçlar: [github.com/topics/vicehook](https://github.com/topics/vicehook). Bunları
  denetlemiyorum. Bazıları kendi `ViceHook.dll` dosyasını dağıtıyor.
- [Kerosene](https://github.com/ACDevkit/Kerosene) ([kerosene.gg](https://kerosene.gg)), ViceHook SDK üzerine kurulu bir
  hikâye modu mod menüsü ve trainer
- Sorular, fikirler veya modunuzu göstermek için:
  [Discussions](https://github.com/0x000NULL/vicehook/discussions)
- Yardım, sohbet ve sürüm bildirimleri: [Discord sunucusu](https://discord.gg/JMUHz5CDF3)
- Yardım etmek isterseniz:
  [ilk katkı için uygun issue'lar](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22)
  ve [CONTRIBUTING.md](CONTRIBUTING.md)

## GTA VI için diğer araçlar

- [GTA 6 modlama araçları](https://vicehook.com/start/) hangi aracın ne işe yaradığını anlatır. Her
  katman için bir kurulum rehberi vardır.
- [vicerpf](https://github.com/0x000NULL/vicerpf), GTA VI'nın RPF9 arşivleri için OpenIV tarzı bir araçtır. Listeleyebilir,
  çıkarabilir, arayabilir, bağlayabilir (mount), dönüştürebilir ve yeniden paketleyebilir.
  [Proje sayfası](https://vicehook.com/vicerpf/)
- [GTA VI kayıt düzenleyici](https://vicehook.com/save-editor/), GTA VI hikâye kayıtlarını
  tarayıcınızda düzenler. Kurulum gerekmez.
- Biçim belgeleri: [NATIVES.txt](https://vicehook.com/NATIVES.txt.html) (GTA VI'nın native'leri ve
  script VM'i), [RPF9 arşivleri](https://vicehook.com/vicerpf/FORMAT.txt.html) ve
  [kayıt dosyaları](https://vicehook.com/save-editor/FORMAT.txt.html)

ViceHook işinize yarıyorsa bir [yıldız](https://github.com/0x000NULL/vicehook/stargazers), diğer oyuncuların onu
bulmasına yardımcı olur.

## Teşekkürler

- letilav0: ViceHook'un VISE ve ScriptHook VI eklentilerine yönelik host'larının temel aldığı, VISE'nin eklenti başlık
  dosyası ve ScriptHook VI eklentileri için başlık dosyası (MIT).
- ACDevkit: darner desteği (#3); larp'ın SDL 3 kumandalarını okuma ve `getPadState` (#6, 0.6.0'a alındı);
  0.9.1 için Kerosene'in ViceHook derlemesinden aktarılan `getHookKey`, `setHookKey`, `requestPluginReload`,
  `setPerfLog` ve `ViceHook.ini` biçimi; aynı derlemeden overlay çalışmaları (sahip pencere yok, oyun tam görünür,
  monitör başına DPI, ölçekleyicilerin yakalaması dışında, kısmi yeniden çizim), XInput yeniden deneme aralığı ve sürüm
  bilgisi (#51–#54, 0.10.0); isteğe bağlı `xinput1_4.dll` yükleyicisi (0.11.0).
- XandarNull: Wine'ın X11 sürücüsünde kenarlıksız tam ekran oyunun üstünde overlay (#60, 0.10.1).
- DeVerino-DVR: oyunun menü altında neden "yanıt vermiyor" diye grileştiğini buldu (Kerosene issue #47).
- NicolaiVdS: `getFlowState`, `setFlowRunning`, `getFlowActiveNodes`, `keyToText`, `unloadHandlerRegister`,
  `getTextWidth`, `nativeWatch`, telefon karoları ve examples/phone-app, harita işaretleri, görünür oluşturulan yayalar,
  izleyicinin işaretçi hücreleri ve araştırma notları (#24–#30, #45–#47, #49, #50; 0.10.0).
- Kabosune: `flow jump` uyarıları (#21), "Her silahı ver" sorununun nedeni ve düzeltmesi (#43),
  examples/position-recorder (#44); 0.10.0.
- afkarxyz: isteğe bağlı önizleme resimleri ve paketi (#19, 0.10.0) ile #18 numaralı bildirim.
- M-Rocchinotti: suda yürüme (#32, 0.10.0).
- ItsMK1: teslim olma ve tutuklanma araştırma notları (#22, 0.10.0).
- acuteflower: test edilmiş katman olarak VODKA (#14), `pluginsReload`, `getPluginCount`, `getPluginInfo` (#16) ve
  ViceMenu.ini'nin canlı okunması (#17); 0.9.0.
- Cosatal (Leonida Undead): `ViceHookOnLoad` adı ve zamanlaması (ssyst3mfr/leonida-undead#4, 0.9.1).
- Woovie: Direct2D'nin DC hedefi olmadığı yerlerde, Wine için yazılımla çizim (#8, 0.6.0'a alındı).
- Geckomacabre: para, araç görünümü ve hareket araştırma notları (#10).
- Gamen0ut: Lua belgelerindeki üç native kimliği ve öznitelik numaraları, Gamen0ut'un Kerosene için tuttuğu notlardandır.
- YorangSama: ilk zh-CN çevirisi (#2), vicehook-zh'de sürdürülüyor.
- sdelectron: larp altında harita işareti çökme bildirimi (#9).

## Nasıl geliştiriliyor

Bu kodun büyük kısmını bir yapay zekâ kodlama aracısı yazıyor. Hedefleri ve kuralları ben belirliyorum, kodun bir
kısmını kendim yazıyor, kalanını inceliyorum. Sürümleri yayımlanmadan önce oyunda test ediyorum.

## Lisans

ViceHook'un kodu MIT lisanslıdır ([LICENSE](LICENSE)). Native veritabanı ve `natives.h` CC BY 4.0 lisanslıdır. Önizleme
okuyucu [Kerosene](https://github.com/ACDevkit/Kerosene) projesinden gelir ve Ahmet Dedeler'in
[bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) kütüphanesini kullanır. Bkz. [NOTICE.md](NOTICE.md). Rockstar
Games, Take-Two, VIctory veya Script Hook V ile bir bağlantısı yoktur.
