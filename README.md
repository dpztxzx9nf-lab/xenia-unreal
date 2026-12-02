# Xenia

**Loot. Build. Raid. Conquer a planet.**

A third-person frontier shooter. Mine ore, hunt Rattlers, loot guns, claim a plot and hold your base against night raids. Everybody plays together in one always-on world.

This page is for playing the game. The download below is the current playable build (v0.7, Windows).

## Download Xenia v0.7

**[Download Xenia-v0.7.zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.7/Xenia-v0.7.zip)** (Windows 10 or 11, 64-bit)

Or open the [v0.7 release page](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/tag/v0.7) if you want the notes and checksum.

1. Download the zip and right-click it → **Extract All…** → pick a folder (for example `C:\Games`) → Extract.
2. Open the `Xenia-v0.7` folder and double-click **Xenia.exe**.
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

**Xenia updates itself.** From v0.7 on, when a new version is out the main menu says so, Xenia closes, installs it and opens again on its own (a minute or two). You only download the zip once. If you're still on v0.6 or older, download v0.7 above one last time.

### If it doesn’t connect

- Try again in a minute (the server restarts itself after an update).
- Check that you have the newest version (restart Xenia: it updates itself from the main menu).

## In the game

- **H** shows the controls. **Esc** opens the menu.
- Follow the **OBJECTIVE** box (top left): mine ore, clear a Rattler camp, claim a plot, build walls and a turret, then survive a Rattler night together.
- **PvP is on outside the safe zone** (about 32 m around the landing site; the top of the screen always says which side you're on). Other players can shoot you out there. If one of them gets you, anyone can take the ore in your bag, but your guns always come back to you. Fights are fair: guns hit with their normal numbers in PvP, whatever loot rarity, Charged Rounds or plating anyone has.
- Mined ore is carried until you walk back onto the base. If you go down it drops in a bag (an orange light pillar): run back and grab it within 5 minutes. Quitting is safe — the bag waits for you next time.
- **Right click** (or the left trigger) aims down sights; **R** (or **X** on a controller) reloads. Each gun keeps what's left in its magazine when you switch, so switching guns is never a free reload. The mag and reserve counter sits next to your health bar. Rattlers and cleared camps drop rounds, and the Workbench (**F** at your base) crafts more and repairs your mining beam.
- **SETTINGS** → **CONTROLS** has separate look / aim / scope sensitivity, controller curves and deadzones, look acceleration, invert Y and raw mouse. **SETTINGS** also has a **FRAME RATE LIMIT** (60 to 240, or unlimited; 240 by default) for smoother, steadier frames. **RANGE** on the main menu is a small offline target range for trying them out.
- Controllers work too (Xbox layout): see **H** in the game.

## For developers

This repository is an Unreal Engine 5.8 C++ project. Playing does not require the engine: use the [v0.7 zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.7/Xenia-v0.7.zip) above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes live in [`docs/`](docs/). The always-on server is described in [`Tools/server/`](Tools/server/README.md).
