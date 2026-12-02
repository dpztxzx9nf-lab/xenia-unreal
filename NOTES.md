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
