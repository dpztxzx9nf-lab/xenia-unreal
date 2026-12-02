# Xenia

**Loot. Build. Raid. Conquer a planet.**

A third-person frontier shooter. Mine ore, hunt Rattlers, loot guns, claim a plot and hold your base against night raids. Play solo, or invite a friend.

This page is for playing the game. The download below is the current playable build (v0.5, Windows).

## Download Xenia v0.5

**[Download Xenia-v0.5.zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.5/Xenia-v0.5.zip)** (Windows 10 or 11, 64-bit)

Or open the [v0.5 release page](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/tag/v0.5) if you want the notes and checksum.

1. Download the zip and right-click it → **Extract All…** → pick a folder (for example `C:\Games`) → Extract.
2. Open the `Xenia-v0.5` folder and double-click **Xenia.exe**.
3. If Windows says “Windows protected your PC”, click **More info**, then **Run anyway**. The game isn’t signed by a big studio yet, so Windows doesn’t know it.

You need a gaming graphics card. Keyboard and mouse only for now.

## How to play together

### The Xenia server (easiest, any house)

1. Open Xenia.
2. Click **JOIN XENIA SERVER** on the main menu.
3. The first time, it asks you to sign in: type your email, click **SEND CODE**, then type the 6-digit code from the email (it comes from noreply@thinkcore.io) and pick a player name. There’s no password, and your PC stays signed in after that.

After that it’s one click. The server is one shared world that is always on: your base keeps producing ore while you’re away, and the Rattler horde keeps raiding it, so build walls and turrets before you log off. The server keeps your stockpile, gear and progress on your account, so they follow you to any PC.

To change your name or email, see your signed-in PCs, or sign out everywhere: **SETTINGS** → **ACCOUNT**.

When the server gets an update, players online see a short countdown (60 seconds) and the world saves before it restarts. Just join again a minute later.

Everyone needs the same version (it’s under the XENIA title on the main menu). If the server says your version is different, download the newest zip from this page.

### Host on your own PC (same Wi-Fi)

Friends in the same house can still play a private game:

1. The host opens **INVITE FRIEND**, clicks **ALLOW XENIA** the first time (then **Yes** on the Windows prompt), then **HOST CO-OP**.
2. The second player opens **INVITE FRIEND**, types the host’s **Same Wi-Fi** address (it starts with `192.168.` or `10.`) into **JOIN**, and clicks **JOIN GAME**.

### If it doesn’t connect

- Server: try again in a minute (it restarts itself after an update). Check that you have the newest version.
- Your own game: is the host in the match after **HOST CO-OP**? Did the host allow Xenia through the firewall? Did you type the address exactly?

## In the game

- **H** shows the controls. **Esc** opens the menu.
- Follow the **OBJECTIVE** box (top left): mine ore, clear a Rattler camp, claim a plot, build walls and a turret, then survive a Rattler night together.
- Mined ore is carried until you walk back onto the base. If you go down it drops in a bag (an orange light pillar): run back and grab it within 5 minutes. Quitting is safe — the bag waits for you next time.
- On the Xenia server, the server keeps your stockpile and the shared base. In your own games, progress saves on your PC and the base lives on the host’s PC.

## For developers

This repository is an Unreal Engine 5.8 C++ project. Playing does not require the engine: use the [v0.5 zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.5/Xenia-v0.5.zip) above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes live in [`docs/`](docs/). The always-on server is described in [`Tools/server/`](Tools/server/README.md).
