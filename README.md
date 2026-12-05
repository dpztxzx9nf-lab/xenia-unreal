<p align="center">
  <img src=".github/assets/banner.png" alt="Xenia — one living world" width="800">
</p>

<p align="center"><strong>Loot. Build. Raid. Everybody plays in one always-on world.</strong></p>

<p align="center">
  <a href="https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest"><img src="https://img.shields.io/github/v/release/dpztxzx9nf-lab/xenia-unreal?style=flat-square&label=release&color=c9a44a" alt="Latest release"></a>
  <a href="https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest"><img src="https://img.shields.io/github/downloads/dpztxzx9nf-lab/xenia-unreal/total?style=flat-square&label=downloads&color=2a4a7a" alt="Downloads"></a>
  <a href="https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest"><img src="https://img.shields.io/badge/platform-Windows-0078D6?style=flat-square" alt="Windows"></a>
</p>

<p align="center">
  <a href="https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest"><img src="https://img.shields.io/badge/Download-Xenia-c9a44a?style=for-the-badge" alt="Download Xenia"></a>
</p>

## How to play

1. Click **Download Xenia** above and get the zip (Windows 10 or 11, 64-bit).
2. Right-click the zip → **Extract All…** and unzip it anywhere you like.
3. Open the folder and double-click **Xenia.exe**.
4. If Windows says “Windows protected your PC”, click **More info**, then **Run anyway**. The game isn’t signed by a big studio yet, so Windows doesn’t know it.
5. Sign in with your email (a 6-digit code is sent to you — there’s no password), then click **Join Xenia**. You’re in the same world as everyone else.

**Xenia updates itself while you play.** When a new version is out, it downloads in the background. When the server restarts for the update, Xenia installs it, opens again and puts you straight back in the game. You never have to close it or download again. (Still on v0.8 or older? Download the latest release above one last time.)

You need a gaming graphics card. Keyboard and mouse, or an Xbox-style controller, both work.

## Controls

Press **H** in the game to see this list (you can rebind keys in Settings → Controls).

| Key | Action |
| --- | --- |
| WASD | Move |
| Mouse | Aim / look |
| Space | Jump |
| Left Shift | Sprint |
| Left click | Shoot (also chips ore); uses a heal or gadget when you hold one |
| Right click | Aim down sights (hold) |
| 1–6 / Mouse wheel | Hotbar: pick a gun, heal or gadget |
| Tab | Inventory: drag and drop, split, sort, ammo pouch, players |
| R | Reload (each gun reloads its own way; craft ammo at a Workbench) |
| E | Use the station or loot capsule you’re looking at; otherwise gather with bare hands, or use your Plasma Tool (hold) |
| G | Plasma Tool: switch between the cutting arc and the fusing arc |
| V | Gun-butt melee |
| Left Ctrl | Crouch |
| M | Map (rocket pads, the vault, camps, caves, your loot capsule; other players aren’t shown) |
| B | Build mode (first click claims a plot) |
| Mouse wheel / Q (in build mode) | Pick a build piece |
| R (in build mode) | Turn a piece 15° (hold Left Shift to snap it to the pieces next to it) |
| X | Remove a piece you’re aiming at |
| F | Base menu on your plot (upgrades, repair, forge) |
| L | Lamp on / off (it helps you see in the dark, and others see you) |
| H | Controls card |
| Esc | Menu (loadout, settings, main menu, quit) |
| Controller | RT shoot, LT aim, X reload, RB beam / use, LB melee, B crouch, A jump, L3 sprint, Y interact, Start menu |

## What’s new in the latest release

**Coming next: v0.26, a new world.** It's built and goes live as soon as the game server can fit it. Until then the current version is v0.25, the plasma tool.

- **A brand-new planet, built by the world itself.** Hills, shores, caves, ore, water, towns, places, vehicles and creatures are all placed by the planet’s own rules, not by hand.
- **No safe zone.** You land somewhere wild on real, dry ground and you’re part of the world from the first second.
- **You start with bare hands.** Pull up brush, branches and soft ground to get going.
- **One Plasma Tool, and you earn it.** Make a weak Mk I from wood and stone, then upgrade the same tool up to Mk IV. Each level cuts harder rock, reaches farther and makes both arcs stronger. Press **G** to switch between the cutting arc and the fusing arc.
- **It drops when you die**, just like everything else, so guard it. If you already had a Plasma Tool, one is waiting in your stash.
- **Fixes:** no more falling through caves, no more hitch while new ground loads, and mining next to a wall no longer flings you.
- **New world, same you.** Your account, stash and items carry over. Ground you dug or built, your plot and your Sleeping Bags stayed with the old world.

[Full release notes](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest)

## Stay safe

Download Xenia only from [this repository’s releases](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest). Never share the sign-in code from your email.

<details>
<summary>For developers</summary>

This is an Unreal Engine 5.8 C++ project. You don’t need the engine to play — use the Download button above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes are in [`docs/`](docs/). The scripts that run the live server are kept private (see [`Tools/server/`](Tools/server/README.md)).

If you find a security issue, please report it privately — see [SECURITY.md](SECURITY.md).

</details>
