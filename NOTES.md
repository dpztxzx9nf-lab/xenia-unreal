# Xenia Unreal slice (2026-12-02)
Laptop project: C:\Users\Golf\engine-test\unreal\Xenia (UE 5.8.4). Pre-slice Source/Config backups: ..\Source-lagtest-backup, ..\Config-lagtest-backup
Brock's build: C:\Users\Golf\Desktop\Xenia-Unreal-Slice\Xenia.exe (Shipping) + Desktop shortcut "Play Xenia (Unreal slice)"
Pipeline (laptop, C:\Users\Golf\engine-test\unreal): rebuild.ps1 [-Zip src.zip] -> slice_package.ps1 -Config Development|Shipping [-Out dir] -> play_test.ps1 -Args2 -XeniaDemo (screenshots in shots\) -> measure_slice.ps1 (slice_results.json)
Flags: -XeniaDemo (scripted bot), -XeniaLagTest (100-sample injected-W lag test)
Results (Development, 1920x1080 windowed, VSync off): load 2.11 s median, 339 fps avg (2.95 ms), 1% low 234 fps, input lag 4.19 ms avg (3.54-5.20). Shipping size 618 MB, Development 969 MB.

## Menu release (2026-12-02)
- Menu = C++ Slate (SXeniaMenu), not Common UI: Common UI needs editor-authored widget blueprints + input action data assets;
  Slate in code keeps everything diffable and buildable headless. Same look/flow either way.
- Networking = listen server over IpNetDriver, direct connect IP:7777 (LAN, port forward, or Tailscale/ZeroTier/Radmin).
  EOS invites/lobbies need a free Epic Dev Portal product (ProductId/SandboxId/DeploymentId/ClientId+Secret) that only Brock can create.
- Modes via URL option ?mode=menu|solo|coop|duel (or -XeniaMode=). Default map load = Menu (showcase camera + preview character).
- Scaling: Rattlers 6 + 4 per extra human, health/damage x(1+0.35 per extra human). Duel: first to 5, KESTREL bot fills empty seat.
- Verification without real input:
  - -XeniaMenuTour cycles menu screens every 3 s (logs XeniaMenuTour step=)
  - -XeniaAuto autopilot logs "XeniaAuto t= role= mode= hp ore kills deaths others rattlers fps" each second
  - laptop net.ps1 runs a host (/Game/XeniaSlice?listen?mode=coop|duel) + client (127.0.0.1) pair with -XeniaAuto
  - XeniaFeed / XeniaBanner lines are logged by the server
- Gotchas: don't pass -log to the net pair (console window covers screenshots); FireTrace used to start
  ArmLength+40 in front of the camera, so a Rattler hugging the player was un-hittable -> start at camera, ignore self.
- Public IP hidden on screen by default (Brock streams); SHOW / HIDE toggles it.

## Rattler camps + loot release (Dec 2, 2026)
- AI: AXeniaRattlerAI runs a real UBehaviorTree + UBlackboardData + 3 UEnvQuery assets, all built in C++ at startup
  (UXeniaAIAssets, rooted). Tree: Fleeing -> EQS flee + move; Target -> Alpha attack / Spitter EQS cover + peek-spit /
  Flanker EQS flank + pounce / pounce; else wander. Custom EQS generator (nav-projected rings, ignores camp rock tops)
  and scoring test (cover = hidden + range band, flank = angle off the player's facing, flee = distance + hidden).
- Camps (AXeniaCamp): Burrow (6400,3300), Shelf (-5600,-4300), Dune (1500,-6800). Alpha (2600 HP x co-op scale, head-only
  crits at 60% bonus, telegraphed ground slam, acid volleys) + 3 members solo / 5 co-op (grows if cousin joins while
  asleep). Alert by proximity 2600, gunfire within 3200, or being hurt. Alpha death -> pack flees 6-8 s (+50% damage taken).
  Cleared -> cache, refill after 150 s.
- Loot: server rolls per player (co-op: instanced, owner-only relevant, +1 luck). Members 18%, Alpha Rare+, cache Uncommon+,
  roamers 10%. 3 makers x 3 types x 5 rarities x 5 perks. Saved in the profile Armory (max 24). Trust model: client sends its
  equipped loot gun; server clamps the fields (no server-side ownership check yet).
- Test hooks: -XeniaCampTest (autopilot clears camps, 30% damage taken, logs XeniaCampTest/XeniaCampDiag), net.ps1 -HostArgs.
