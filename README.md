# This fork: Vita3K+ RomM

Vita3K+ RomM adds [RomM](https://github.com/rommapp/romm) to the Android app of [Vita3K+](https://github.com/nckstwrt/Vita3K-Plus). Sign in to your RomM server with "RomM" in the menu, and the PS Vita games in your RomM library show up in the app list. A game streams through [RomM-On-Demand](https://github.com/ThePrismSystem/RomM-On-Demand) while you play, so it starts before all of it has arrived, and nothing gets installed.

- It plays `.vpk`, `.zip` and `.pkg` files, encrypted dumps included. `.7z` and `.rar` archives don't work.
- An encrypted game needs its license. The app looks for a `work.bin` or `.rif` inside the archive, next to the game in RomM and on the device. If it finds none, it asks for a file or a zRIF key.
- Put updates and add-ons in the `update` and `dlc` folders of the game in RomM. The app uses the newest update and all add-ons.
- What was downloaded stays in a cache, and the next start uses that.
- A game that is both installed and in RomM shows once, as the installed one.
- A game's title ID and version are read when you first start it. Until then you see RomM's name and cover, and the game has fewer options.
- Saves sync with RomM, for installed games too. RomM's save comes down before the game starts and the device's save goes up when you quit. When RomM has a save this device hasn't seen, you pick which one to play with; "RomM saves" in a game's menu opens the same choice at any time.
- Trophies stay on the device.
- "Show RomM Streaming Stats" in the RomM settings shows the download speed and how much of the game is cached.

It installs beside Vita3K+ as its own app (`io.github.theprismsystem.vita3kromm`) and needs the Vita's firmware installed again. Release tags name the Vita3K+ version they are based on, such as `v1.4-Corrected-romm.1`. Please don't report problems with this fork to Vita3K or Vita3K+.

Other apps start a game in RomM with the activity `org.vita3k.emulator.romm.RomMStartActivity` and the address `romm://<file ID>/<name>`.

To build it on Linux, install NDK 29.0.14206865, CMake, Ninja and [vcpkg](https://github.com/microsoft/vcpkg), set `ANDROID_HOME`, `ANDROID_NDK_HOME` and `VCPKG_ROOT`, then:

```sh
git submodule update --init --recursive
external/RomM-On-Demand/android/build-libromm.sh arm64-v8a romm/sdk
mkdir -p android/app/assets
cp -r data vita3k/shaders-builtin android/app/assets/
cd android
sh ./gradlew :app:assembleRelease
```

# Vita3K

[![C/C++ CI](https://github.com/Vita3K/Vita3K/actions/workflows/c-cpp.yml/badge.svg)](https://github.com/Vita3K/Vita3K/actions/workflows/c-cpp.yml)
[![Release](https://img.shields.io/github/v/release/Vita3K/Vita3K-builds?include_prereleases)](https://github.com/Vita3K/Vita3K/releases)
[![Vita3K discord server](https://img.shields.io/discord/408916678911459329?color=5865F2&label=Vita3K%20&logo=discord&logoColor=white)](https://discord.gg/6aGwQzh)

## Introduction

Vita3K is an experimental PlayStation Vita emulator for Windows, Linux, macOS and Android.

* [Website](https://vita3k.org/) (information for users)
* [Wiki](https://github.com/Vita3K/Vita3K/wiki) (information for developers)
* [Discord server](https://discord.gg/MaWhJVH) (recommended)

## Compatibility

The emulator currently runs most homebrew programs and commercial games.

- [Homebrew compatibility page](https://vita3k.org/compatibility-homebrew.html)
- [Commercial compatibility page](https://vita3k.org/compatibility.html)

## Gallery

|               **Persona 4 Golden** by Atlus                   |                     **A Rose in the Twilight** by Nippon Ichi Software                         |
| :-----------------------------------------------------------: | :--------------------------------------------------------------------------------------------: |
| ![Persona 4 Golden screenshot](./_readme/screenshots/P4G.png) | ![A Rose in the Twilight screenshot](./_readme/screenshots/A%20Rose%20in%20the%20Twilight.png) |

|                  **Alone with You** by Benjamin Rivers                     |                 **VA-11 HALL-A** by Sukeban Games                    |
| :------------------------------------------------------------------------: | :------------------------------------------------------------------: |
| ![Alone with You screenshot](./_readme/screenshots/Alone%20With%20You.png) | ![VA-11 HALL-A screenshot](./_readme/screenshots/VA-11%20HALL-A.png) |

|              **Fruit Ninja** by Halfbrick Studios                  |                **Jetpack Joyride** by Halfbrick Studios                    |
| :----------------------------------------------------------------: | :------------------------------------------------------------------------: |
| ![Fruit Ninja Screenshot](./_readme/screenshots/Fruit%20Ninja.png) | ![Jetpack Joyride Screenshot](./_readme/screenshots/Jetpack%20Joyride.png) |

## License

Vita3K is licensed under the **GPLv2** license. This is largely dictated by external dependencies, most notably Unicorn.

## Downloads

You can download the latest builds from [here](https://github.com/Vita3K/Vita3K/releases/tag/continuous).

* Windows
  * Requirements:
    * [Microsoft Visual C++ 2015-2022 Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe)
* Linux
  * Arch based:
    * [vita3k-bin](https://aur.archlinux.org/packages/vita3k-bin)<sup><small>AUR</small></sup>
    * [vita3k-git](https://aur.archlinux.org/packages/vita3k-git)<sup><small>AUR</small></sup>
  * Requirements:
    * xdg-desktop-portal
* Android
    * [Adreno drivers](https://github.com/K11MCH1/AdrenoToolsDrivers/releases/)
* Others
  * [Download Artifact](https://github.com/Vita3K/Vita3K/actions?query=event%3Apush+is%3Asuccess+branch%3Amaster)
  * [Old builds](https://github.com/Vita3K/Vita3K-builds/releases)

## Building

Please see [`building.md`](./building.md).

## Running
Check our [quickstart guide](https://vita3k.org/quickstart) to make sure your computer meets the minimum requirements to run Vita3K.  
Don't forget to have your graphics driver up to date and to install the [Visual C++ 2015-2022 Redistributable](https://aka.ms/vs/17/release/VC_redist.x64.exe) if you are a Windows user.  

## Bugs and issues
The project is in an early stage, so please be mindful when opening new issues. Expect crashes, glitches, low compatibility and poor performance.

## Thanks
Thanks go out to people who offered advice or otherwise made this project possible, such as Davee, korruptor, Rinnegatamante, ScHlAuChi, Simon Kilroy, TheFlow, xerpi, xyz, Yifan Lu and many others.

## Donations
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/vita3k)
<br>
Thank you to the supporters and to all those who support us on our [ko-fi](https://ko-fi.com/vita3K).
* Among them, those who subscribed to the Nibble Tier and upper: **j0hnnybrav0, Mored4u, TacoOblivion, Undeadbob and uplush**

## Note
The purpose of this emulator is not to enable illegal activity. You can dump games from a Vita by using [NoNpDrm](https://github.com/TheOfficialFloW/NoNpDrm) or [FAGDec](https://github.com/CelesteBlue-dev/PSVita-RE-tools/tree/master/FAGDec/build). You can get homebrew programs from [VitaDB](https://www.rinnegatamante.eu/vitadb/#/).

PlayStation, PlayStation Vita and PlayStation Network are all registered trademarks of Sony Interactive Entertainment Inc. This emulator is not related to or endorsed by Sony, or derived from confidential materials belonging to Sony.
