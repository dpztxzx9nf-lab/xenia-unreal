# Server scripts

The scripts that deploy and run the always-on Xenia server (deploy, rollback, systemd units, backups, health,
watchdog and the admin console) are kept in a private repository, so the public repo never shows how the live
server is reached or run.

What stays public: the game code. The game is server-authoritative, so the server checks every shot, pickup,
craft and trade itself; a modified client can't give itself items.

Building a headless server yourself: package the `XeniaServer` target for Linux (see
`Tools/laptop-scripts/package-linux-server.ps1`) and start it with `-XeniaServer`.
