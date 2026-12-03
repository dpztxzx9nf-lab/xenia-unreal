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
| M | Map (rocket pads, the vault, camps, caves, your loot capsule; other players aren’t shown) |
| B | Build mode (first click claims a plot) |
| Mouse wheel / Q (in build mode) | Pick a build piece |
| R (in build mode) | Rotate a piece |
| X | Remove a piece you’re aiming at |
| F | Base menu on your plot (upgrades, repair, forge) |
| L | Lamp on / off (it helps you see in the dark, and others see you) |
| H | Controls card |
| Esc | Menu (loadout, settings, main menu, quit) |
| Controller | RT shoot, LT aim, X reload, RB beam / use, LB melee, B crouch, A jump, L3 sprint, Y interact, Start menu |

## What’s new in the latest release

The current playable build is **v0.13: the new world**. Highlights:

- **A much bigger world.** The home planet is now 64 km round. The old walls are gone: walk out past the landing rim into 10 km of open ground, with mountains and a sea all the way to the horizon.
- **Eight new regions, each with its own look.** Ash Dunes, Rust Badlands, Salt Flats, Basalt Highlands, Shale Fen, Glass Barrens, Bone Isles and Ember Steppe. A banner tells you when you walk into one, and the map (M) lists which way each is and how far.
- **A real sea and coastlines.** The southern sea now wraps the land, with beaches, islands and black pools in the fen.
- **Something to find out there.** Every region has a ruin and a field of richer ore. The farther you go, the better the ore.
- **The art pass.** Real sand, rock and cracked-ground textures in muted colours, a dark glossy sea, grey haze and better-looking base pieces.
- **Your stuff stays put.** Bases, plots, stashes, pads and the vault are exactly where you left them.
- **Ammo fix.** Rejoining no longer turns the gun in your hands into a "light ammo" rifle. If you run dry, press reload for a small emergency supply (every 2 minutes), and every raid wave tops up defenders near the base.
- Earlier: Sleeping Bag respawns, raid alerts, gun feel (v0.12) and the loot run (v0.11). See [docs/loot-run.md](docs/loot-run.md).

[Full release notes](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest)

## Stay safe

Download Xenia only from [this repository’s releases](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest). Never share the sign-in code from your email.

<details>
<summary>For developers</summary>

This is an Unreal Engine 5.8 C++ project. You don’t need the engine to play — use the Download button above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes are in [`docs/`](docs/). The scripts that run the live server are kept private (see [`Tools/server/`](Tools/server/README.md)).

If you find a security issue, please report it privately — see [SECURITY.md](SECURITY.md).

</details>
