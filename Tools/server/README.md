# Xenia always-on server

One shared world that keeps running when nobody is online: bases keep producing, the Rattler horde keeps raiding
(every 30-45 minutes while the world is empty, every 8-10 minutes while someone is on), and every player's
stockpile is kept by the server itself.

## How it runs today

The Epic Games Launcher engine can't build Unreal "Server" targets, so the server is the normal **Linux Game build**
started headless (`run-server.sh`):

```
Xenia.sh "/Game/XeniaSlice?listen" -XeniaServer -port=7777 -nullrhi -nosound -unattended -log
```

`-XeniaServer` switches the game code into server mode (`Xenia::IsServerProcess`): no local player or menu, the world
is saved to `Saved/SaveGames/XeniaWorld.sav` (crash-safe tmp + .bak), player ledgers every 30 s and on logout, world
save on every change and on shutdown (SIGINT).

`Source/XeniaServer.Target.cs` is the true dedicated target for when a source-built engine is available. The game
code needs no change for it.

## Build (laptop, Windows)

1. Epic Games Launcher > Unreal Engine 5.8 > Options > tick **Linux** (target platform support).
2. Install Epic's free Linux cross-compile toolchain **v26_clang-20.1.8-rockylinux8** and set `LINUX_MULTIARCH_ROOT`.
3. `Tools/laptop-scripts/package-linux-server.ps1` (Development, so the server keeps logs).

## Install (Hetzner, Ubuntu)

```
useradd --system --create-home --home-dir /opt/xenia --shell /usr/sbin/nologin xenia
mkdir -p /opt/xenia/server && tar -xzf xenia-server-linux.tgz -C /opt/xenia/server
cp run-server.sh /opt/xenia/server/ && chown -R xenia:xenia /opt/xenia
cp xenia-server.service /etc/systemd/system/ && systemctl daemon-reload && systemctl enable --now xenia-server
journalctl -u xenia-server -f      # look for XeniaServerReady
```

The world file lives in the xenia user's Unreal save folder (`/opt/xenia/.config/Epic/Xenia/Saved/SaveGames/XeniaWorld.sav`).
Back it up before a big update.

Players connect on UDP 7777 (main menu > JOIN XENIA SERVER, address in `Config/DefaultGame.ini` `[/Script/Xenia.Server]`).
