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

From v0.7 on, **Xenia updates itself**. When a new version is out, the main menu says so; Xenia closes, installs it and opens again on its own (a minute or two). You only download the zip once. If you’re still on v0.6 or older, download the latest release above one last time.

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
| Tab | Inventory: backpack, Storage Crate, Gear Bench, players |
| R | Reload (loot rounds from Rattlers, or craft them at a Gear Bench) |
| E | Mining beam; also repairs your base |
| M | Map (camps, caves, claim sites, your loot capsule) |
| B | Build mode (first click claims a plot) |
| Mouse wheel / Q (in build mode) | Pick a build piece |
| R (in build mode) | Rotate a piece |
| X | Remove a piece you’re aiming at |
| F | Base menu on your plot (upgrades, repair, forge) |
| H | Controls card |
| Esc | Menu (loadout, settings, main menu, quit) |
| Controller | RT shoot, LT aim, X reload, RB beam, A jump, L3 sprint, Y interact, Start menu |

## What’s new in the latest release

The current playable build is **v0.8**. Highlights:

- **A real hotbar.** Six slots for guns, med kits, stims, shield cells, grenades and deployable cover. Switch with 1–6 or the mouse wheel; **Tab** opens your inventory and backpack.
- **Real items with rarities** (common to legendary). What you carry drops in a **loot capsule** when you go down. If nobody takes it, it seals itself and goes back to your Storage Crate.
- **Gear Bench and Storage Crate.** Build them on your plot to craft items, add attachments, upgrade rarity and save your hotbar as a loadout you can restock.
- **New-player protection** for your first hour of play (it ends early if you attack someone), and **slot 1 is insured**: you keep it when you go down.
- **Safer updates.** Xenia only installs updates from this repository’s official releases.

[Full release notes](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest)

## Stay safe

Download Xenia only from [this repository’s releases](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/latest). Never share the sign-in code from your email.

<details>
<summary>For developers</summary>

This is an Unreal Engine 5.8 C++ project. You don’t need the engine to play — use the Download button above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes are in [`docs/`](docs/). The scripts that run the live server are kept private (see [`Tools/server/`](Tools/server/README.md)).

If you find a security issue, please report it privately — see [SECURITY.md](SECURITY.md).

</details>
