# Nightsweep

A purple and black PC optimiser for Windows. It finds junk, big files and games you've stopped playing, then lets you choose what goes.

**[Download the latest version](https://github.com/bmxx2500/Nightsweep/releases/latest)** for 64-bit Windows 10 and 11. Unzip it and open `Nightsweep.exe`. There's nothing to install.

> Windows may say it doesn't recognise the app, because it isn't code-signed. Each release has a `SHA256.txt` so you can check your download.

![The Overview page, showing free space and how much junk was found](docs/images/overview.png)

## What it does

| Page | What it's for |
|---|---|
| **Overview** | Free space, processor and memory use, what the scan found and what's worth doing |
| **System info** | Your Windows version, processor, graphics, memory, drives and screens |
| **Clean-up** | Temporary files, crash reports, logs, and browser, app and game caches |
| **Debloat** | Remove built-in Windows apps, Edge, antivirus and preinstalled programs |
| **Storage** | Big files, copies, folder sizes, old downloads, empty folders and broken shortcuts |
| **USB drives** | Drive health, speed test and faster settings, virus and error scans, clean-up, defragmenting, backups and formatting |
| **Games and apps** | Steam, Epic and GOG games by size, and when you last played your Steam games |
| **Startup** | Choose which apps open with Windows |
| **Boost** | Laptop game mode, Windows' Game Mode, power plan and other settings you can switch back, plus restore points and Windows repair |
| **Upgrades** | Parts that fit your PC, an FPS graph for eight games, and links to buy them new |
| **Misc** | Animated wallpaper with filters by game and style: live clips from official game trailers, free online wallpapers, your Steam games, built-in scenes or your own videos, with rain, snow and other effects. A custom Discord status, Windows tweaks, a turn-off timer, a battery health report, a connection test and quick fixes |
| **Logs** | Everything it has cleared, moved or changed |

![The Debloat page listing built-in apps with their sizes](docs/images/debloat.png)

![The USB drives page showing a healthy drive, with example data](docs/images/usb.png)

![The Upgrades page comparing FPS for an i5-9400F with an RTX 2060 and an RTX 5060](docs/images/upgrades.png)

![The Misc page with animated gaming wallpapers](docs/images/misc.png)

FPS figures are estimates worked out from [TechSpot](https://www.techspot.com/bestof/cpu-value-24-25/) and [Tom's Hardware](https://www.tomshardware.com/reviews/gpu-hierarchy,4388.html) tests. The numbers and how they're used are in [`src/core/parts.cpp`](src/core/parts.cpp).

| Boost | Logs (example data) |
|---|---|
| ![The Boost page](docs/images/boost.png) | ![The Logs page](docs/images/logs.png) |

## How it keeps your files safe

- Nothing is deleted until you tick it and confirm.
- If a file is important, it tells you why and asks again before deleting or moving it.
- Clean-up can only touch a fixed list of cache folders, and never follows links out of them. What it clears is gone for good.
- Your own files go to the Recycle Bin instead.
- Temporary files from the last day are always kept.
- It never offers to format the drive Windows runs from. Before formatting any other, it asks twice, offers a backup, and checks the drive hasn't been swapped.
- It won't turn off Windows Security.
- Nothing about you or your PC is sent anywhere. If you choose to show online wallpapers, the app downloads them from Xbox's website, and saves the ones you pick in `C:\NightSweep`. Live game wallpapers come from Steam's store, and searches go there too. The Discord status is sent only to the Discord app on your PC, which shows it to other people. The connection test sends pings to your router, Cloudflare and Google. The log stays on your PC, in `%LOCALAPPDATA%\Nightsweep`.

![The warning shown for an important file: its name, why it matters, and buttons to keep or delete it](docs/images/warning.png)

## Build it yourself

You need Visual Studio 2026 with **Desktop development with C++**.

1. Open `Nightsweep.sln`.
2. Choose **Release** and **x64**.
3. Press **F5**.

The app is saved as `build-vs\Release\Nightsweep.exe`. If you'd rather not open Visual Studio, run `build.bat` instead, which saves it in `build`.

To run the tests, give them an empty folder to work in. They only use dummy files:

```
mkdir C:\nightsweep-test
build-vs\Release\Tests.exe C:\nightsweep-test
```

## Find your way around

```
src/core/         Scanning, cleaning, games, startup and settings. No interface code.
src/wallpaper/    Animated wallpaper: scenes, videos, GIFs, game artwork and the online list
src/app/          The window, menu and purple and black controls
src/app/pages/    One file for each page
tests/            Safety tests
res/              Icon and Windows app details
vs/               Visual Studio project files
docs/             Pictures and release notes
third_party/      Dear ImGui 1.93.1, which draws the interface (MIT licence)
```

Every change is built and tested on GitHub by [`test.yml`](.github/workflows/test.yml). To change which built-in apps can be removed, see [`src/core/debloat.cpp`](src/core/debloat.cpp).

To add a wallpaper scene, add it to `kScenes` in [`src/wallpaper/painter.cpp`](src/wallpaper/painter.cpp).

To change what Clean-up can clear, start with the `kSpots` table in [`src/core/clean.cpp`](src/core/clean.cpp). The reasons a file counts as important are in [`src/core/important.cpp`](src/core/important.cpp).

## Publish a new version

Update `docs/release-notes.md` and the version in `res/app.rc`, `CMakeLists.txt` and `src/core/util.h`, then push a tag such as `v1.10.1`. GitHub builds the app, runs the tests and publishes the release.

## Licence

Nightsweep is free to use, change and share under the [MIT licence](LICENSE). Dear ImGui has its own [MIT licence](third_party/imgui/LICENSE.txt).
