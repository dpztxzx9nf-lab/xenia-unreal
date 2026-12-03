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
| E | Use the station or loot capsule you’re looking at; otherwise the mining beam (also repairs your base) |
| V | Gun-butt melee |
| Left Ctrl | Crouch |
| M | Map (camps, caves, the dig site, claim sites, your loot capsule) |
| B | Build mode (first click claims a plot) |
| Mouse wheel / Q (in build mode) | Pick a build piece |
| R (in build mode) | Rotate a piece |
| X | Remove a piece you’re aiming at |
| F | Base menu on your plot (upgrades, repair, forge) |
| H | Controls card |
| Esc | Menu (loadout, settings, main menu, quit) |
| Controller | RT shoot, LT aim, X reload, RB beam / use, LB melee, B crouch, A jump, L3 sprint, Y interact, Start menu |

## What’s new in the latest release

The current playable build is **v0.10**. Highlights:

- **A curved home world.** From the landing site you can see a real horizon — the ground and the ocean fall away on a 16 km sphere. (A later update grows this toward 64 km.)
- **The coast and a swim.** South of the landing site is a coastline. Wade out, then swim upright (hold Space to rise). A sunken ruin with loot sits just offshore.
- **New places for the first hour.** Inland, a mountain pass runs between two ridges. At the dig site, a cave shaft under the mesa joins Glimmer Hollow.
- **Six guns that each feel different.** Rifle, Scattergun, Longshot bolt rifle, Wasp SMG, Arc Caster and Thumper launcher, each with its own ammo, its own reload and its own sound. See [docs/arsenal.md](docs/arsenal.md).
- **Real ammo.** Light, heavy, shells, energy cells and rockets. Craft them, loot them, and keep an eye on your pouch.
- **Stations you walk up to.** Press E at a Workbench, Weapon bench, Refinery, Storage Crate, Med station or loot capsule.
- **An easy inventory.** Drag and drop, split stacks, sort, take all, and real icons for everything.
- **Simple settings.** Invert look, sensitivity, field of view, volume sliders, subtitles and one graphics preset. Controller look is fixed.
- Plus everything from v0.9 and v0.9.1: digging and ore, and hands-free updates. If you’re already on v0.8.1 or later, you don’t have to close anything — Xenia installs the new version when the server restarts and puts you back in the world.

[Full release notes](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest)

## Stay safe

Download Xenia only from [this repository’s releases](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest). Never share the sign-in code from your email.

<details>
<summary>For developers</summary>

This is an Unreal Engine 5.8 C++ project. You don’t need the engine to play — use the Download button above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes are in [`docs/`](docs/). The scripts that run the live server are kept private (see [`Tools/server/`](Tools/server/README.md)).

If you find a security issue, please report it privately — see [SECURITY.md](SECURITY.md).

</details>
