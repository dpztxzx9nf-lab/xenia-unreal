# Xenia

**Loot. Build. Raid. Conquer a planet.**

A third-person frontier shooter. Mine ore, hunt Rattlers, loot guns, claim a plot and hold your base against night raids. Play solo, or invite a friend.

This page is for playing the game. The download below is the current playable build (v0.3, Windows).

## Download Xenia v0.3

**[Download Xenia-v0.3.zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.3/Xenia-v0.3.zip)** (Windows 10 or 11, 64-bit, about 278 MB)

Or open the [v0.3 release page](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/tag/v0.3) if you want the notes and checksum.

1. Download the zip and right-click it → **Extract All…** → pick a folder (for example `C:\Games`) → Extract.
2. Open the `Xenia-v0.3` folder and double-click **Xenia.exe**.
3. If Windows says “Windows protected your PC”, click **More info**, then **Run anyway**. The game isn’t signed by a big studio yet, so Windows doesn’t know it.

You need a gaming graphics card. Keyboard and mouse only for now.

## How to play together

Xenia is co-op for two: one player **hosts**, the second player **joins**. Friends in different houses need a free app called [Tailscale](https://tailscale.com/download) so the two PCs can find each other. Friends on the same Wi-Fi can skip Tailscale (see [Same house](#same-house-same-wi-fi) below).

### Different houses (Tailscale)

**(a) Everyone installs Tailscale and signs in**

1. Download Tailscale from [https://tailscale.com/download](https://tailscale.com/download) and install it (it’s free).
2. Sign in when it asks (Google, Microsoft, or another option it offers).
3. Leave Tailscale running (its icon sits by the clock).

**(b) The host invites friends**

1. The host opens [https://login.tailscale.com/admin/users](https://login.tailscale.com/admin/users) and clicks **Invite users**.
2. Send the invite to each friend. They accept it, install Tailscale if they haven’t already, and sign in.
3. In the Tailscale admin page, both computers should show up as connected.

**(c) The host starts the game**

1. Open Xenia → **INVITE FRIEND**.
2. The first time, click **ALLOW XENIA**, then **Yes** on the Windows permission prompt. (You can also double-click `Allow Xenia through firewall.bat` in the game folder.)
3. Click **COPY INVITE** and send that message to your friend, or just tell them the **Tailscale** address (it starts with `100.`).
4. Click **HOST CO-OP**. The top of the screen shows your addresses while you wait.

**(d) The second player joins**

1. Extract the zip and run **Xenia.exe** (same v0.3 download as the host — both players must be on this version).
2. Open **INVITE FRIEND**, paste the host’s Tailscale address (or the whole invite message) into the **JOIN** box, and click **JOIN GAME**.
3. You should be in within a few seconds. If not, the game gives up after 20 seconds and the menu says what to check, in plain words.

### Same house (same Wi-Fi)

Skip Tailscale. The host still clicks **INVITE FRIEND**, **ALLOW XENIA**, **COPY INVITE** and **HOST CO-OP**. The second player pastes the **Same Wi-Fi** address instead (it starts with `192.168.` or `10.`).

### Windows firewall

The first time you host, Windows may ask whether to allow Xenia through the firewall. Click **Yes**. If you missed it, use **ALLOW XENIA** on the Invite Friend screen, or run `Allow Xenia through firewall.bat` from the game folder and click **Yes**.

### If it doesn’t connect

- Is the host in the match after clicking **HOST CO-OP** (not still on the main menu, and not in a solo game)?
- Did you paste the address exactly as the host’s screen shows it? Use the `100.` address for different houses, or the `192.168.` / `10.` address for the same Wi-Fi.
- Is Tailscale running and signed in on **both** PCs (for different houses)?
- Did the host allow Xenia through the firewall?
- Do both of you have this same **v0.3** download? The version is under the XENIA title on the main menu. Different versions can’t join.

## In the game

- **H** shows the controls. **Esc** opens the menu.
- Follow the **OBJECTIVE** box (top left): mine ore, clear a Rattler camp, claim a plot, build walls and a turret, then survive a Rattler night together.
- Mined ore is carried until you walk back onto the base. If you go down it drops in a bag (an orange light pillar): run back and grab it within 5 minutes. Quitting is safe — the bag waits for you next time.
- Your guns, ore and progress save on your own PC. The base lives on the host’s PC, so keep the same host each time.

## For developers

This repository is an Unreal Engine 5.8 C++ project. Playing does not require the engine: use the [v0.3 zip](https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.3/Xenia-v0.3.zip) above.

Building from source needs Unreal Engine 5.8 and a Windows machine. Store-page and Early Access notes live in [`docs/`](docs/).
