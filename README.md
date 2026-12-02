# Xenia

**Loot. Build. Raid. Conquer a planet.**

A third-person frontier shooter. Mine ore, hunt Rattlers, loot guns, claim a plot and hold your base against night raids. Everybody plays together in one always-on world.

This page is for playing the game. The download below is the current playable build (v0.6, Windows).

## Download Xenia v0.6

**[Download Xenia-v0.6.zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.6/Xenia-v0.6.zip)** (Windows 10 or 11, 64-bit)

Or open the [v0.6 release page](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/tag/v0.6) if you want the notes and checksum.

1. Download the zip and right-click it → **Extract All…** → pick a folder (for example `C:\Games`) → Extract.
2. Open the `Xenia-v0.6` folder and double-click **Xenia.exe**.
3. If Windows says “Windows protected your PC”, click **More info**, then **Run anyway**. The game isn’t signed by a big studio yet, so Windows doesn’t know it.

You need a gaming graphics card. Keyboard and mouse, or an Xbox-style controller.

## How to play

Everybody plays on the Xenia server, in the same world. There’s nothing to host and nothing to set up.

1. Open Xenia.
2. Click **JOIN XENIA** (the big button on the main menu).
3. The first time, it asks you to sign in: type your email, click **SEND CODE**, then type the 6-digit code from the email (it comes from noreply@thinkcore.io) and pick a player name. There’s no password, and your PC stays signed in after that.

After that it’s one click. Playing with a friend? You both click **JOIN XENIA** and you’re in the same world.

The world is always on: your base keeps producing ore while you’re away, and the Rattler horde keeps raiding it, so build walls and turrets before you log off. The server keeps your stockpile, gear, rounds and progress on your account, so they follow you to any PC.

To change your name or email, see your signed-in PCs, or sign out everywhere: **SETTINGS** → **ACCOUNT**.

When the server gets an update, players online see a short countdown (60 seconds) and the world saves before it restarts. Just join again a minute later.

Everyone needs the same version (it’s under the XENIA title on the main menu). If the server says your version is different, download the newest zip from this page.

### If it doesn’t connect

- Try again in a minute (the server restarts itself after an update).
- Check that you have the newest version.

## In the game

- **H** shows the controls. **Esc** opens the menu.
- Follow the **OBJECTIVE** box (top left): mine ore, clear a Rattler camp, claim a plot, build walls and a turret, then survive a Rattler night together.
- Mined ore is carried until you walk back onto the base. If you go down it drops in a bag (an orange light pillar): run back and grab it within 5 minutes. Quitting is safe — the bag waits for you next time.
- **Right click** (or the left trigger) aims down sights; **R** (or **X** on a controller) reloads. The mag and reserve counter sits next to your health bar. Rattlers and cleared camps drop rounds, and the Workbench (**F** at your base) crafts more and repairs your mining beam.
- **SETTINGS** → **CONTROLS** has separate look / aim / scope sensitivity, controller curves and deadzones, look acceleration, invert Y and raw mouse. **RANGE** on the main menu is a small offline target range for trying them out.
- Controllers work too (Xbox layout): see **H** in the game.

## For developers

This repository is an Unreal Engine 5.8 C++ project. Playing does not require the engine: use the [v0.6 zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.6/Xenia-v0.6.zip) above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes live in [`docs/`](docs/). The always-on server is described in [`Tools/server/`](Tools/server/README.md).
