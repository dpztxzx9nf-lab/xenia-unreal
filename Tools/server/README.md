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

## Install (Hetzner, Ubuntu) - first time

```
useradd --system --create-home --home-dir /opt/xenia --shell /usr/sbin/nologin xenia
mkdir -p /opt/xenia/secrets && chmod 700 /opt/xenia/secrets
# the sign-in ticket key: the SAME value as the accounts Worker's TICKET_KEY secret (see services/accounts/README.md)
install -m 600 -o xenia -g xenia /dev/stdin /opt/xenia/secrets/ticket.key < ticket.key
cp xenia-server.service /etc/systemd/system/ && systemctl daemon-reload && systemctl enable xenia-server
./deploy.sh xenia-server-linux.tgz  # unpacks to /opt/xenia/releases/<time>, points /opt/xenia/server at it, starts it
journalctl -u xenia-server -f      # look for XeniaServerReady
```

## Updates

```
sudo ./deploy.sh xenia-server-linux.tgz
```

Players online get a short countdown (default **60 s**, warnings at 60, 30 and 10 s), then the world saves everything
and exits; systemd starts the new build 10 s later. Change the countdown with `XENIA_RESTART_WARN` (5-600 seconds):
`sudo XENIA_RESTART_WARN=30 ./deploy.sh build.tgz`. Under the hood deploy.sh writes the seconds to
`/opt/xenia/control/restart-request`, which the game checks once a second. The newest 3 builds are kept for rollback
(point the `/opt/xenia/server` symlink back and `systemctl restart xenia-server`).

## Accounts

Only signed-in players can join: the game gets a 10-minute ticket from the accounts service
(`services/accounts`, a Cloudflare Worker) and the server checks it offline with `ticket.key`. Stockpile, carried ore,
gear levels, ember ammo and tutorial progress are kept per account in the world save; the local save on a player's PC
isn't trusted or changed by server play.

The world file lives in the xenia user's Unreal save folder (`/opt/xenia/.config/Epic/Xenia/Saved/SaveGames/XeniaWorld.sav`).
Back it up before a big update.

Players connect on UDP 7777 (main menu > JOIN XENIA SERVER, address in `Config/DefaultGame.ini` `[/Script/Xenia.Server]`).
