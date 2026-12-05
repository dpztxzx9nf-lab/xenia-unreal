# Xenia Unreal slice (2026-12-02)
Laptop project: <work dir>\Xenia (UE 5.8.4). Pre-slice Source/Config backups: ..\Source-lagtest-backup, ..\Config-lagtest-backup
The owner's build: <install dir>\Xenia.exe (Shipping), Start Menu shortcut "Xenia". Never install or write to the Desktop.
Pipeline (laptop, <work dir>): rebuild.ps1 [-Zip src.zip] -> slice_package.ps1 -Config Development|Shipping [-Out dir] -> play_test.ps1 -Args2 -XeniaDemo (screenshots in shots\) -> measure_slice.ps1 (slice_results.json)
Flags: -XeniaDemo (scripted bot), -XeniaLagTest (100-sample injected-W lag test)
Results (Development, 1920x1080 windowed, VSync off): load 2.11 s median, 339 fps avg (2.95 ms), 1% low 234 fps, input lag 4.19 ms avg (3.54-5.20). Shipping size 618 MB, Development 969 MB.

## Menu release (2026-12-02)
- Menu = C++ Slate (SXeniaMenu), not Common UI: Common UI needs editor-authored widget blueprints + input action data assets;
  Slate in code keeps everything diffable and buildable headless. Same look/flow either way.
- Networking = listen server over IpNetDriver, direct connect IP:7777 (LAN, port forward, or Tailscale/ZeroTier/Radmin).
  EOS invites/lobbies need a free Epic Dev Portal product (ProductId/SandboxId/DeploymentId/ClientId+Secret) that only the owner can create.
- Modes via URL option ?mode=menu|solo|coop|duel (or -XeniaMode=). Default map load = Menu (showcase camera + preview character).
- Scaling: Rattlers 6 + 4 per extra human, health/damage x(1+0.35 per extra human). Duel: first to 5, KESTREL bot fills empty seat.
- Verification without real input:
  - -XeniaMenuTour cycles menu screens every 3 s (logs XeniaMenuTour step=)
  - -XeniaAuto autopilot logs "XeniaAuto t= role= mode= hp ore kills deaths others rattlers fps" each second
  - laptop net.ps1 runs a host (/Game/XeniaSlice?listen?mode=coop|duel) + client (127.0.0.1) pair with -XeniaAuto
  - XeniaFeed / XeniaBanner lines are logged by the server
- Gotchas: don't pass -log to the net pair (console window covers screenshots); FireTrace used to start
  ArmLength+40 in front of the camera, so a Rattler hugging the player was un-hittable -> start at camera, ignore self.
- Public IP hidden on screen by default (the owner streams); SHOW / HIDE toggles it.

## Rattler camps + loot release (Dec 2, 2026)
- AI: AXeniaRattlerAI runs a real UBehaviorTree + UBlackboardData + 3 UEnvQuery assets, all built in C++ at startup
  (UXeniaAIAssets, rooted). Tree: Fleeing -> EQS flee + move; Target -> Alpha attack / Spitter EQS cover + peek-spit /
  Flanker EQS flank + pounce / pounce; else wander. Custom EQS generator (nav-projected rings, ignores camp rock tops)
  and scoring test (cover = hidden + range band, flank = angle off the player's facing, flee = distance + hidden).
- Camps (AXeniaCamp): Burrow (6400,3300), Shelf (-5600,-4300), Dune (1500,-6800). Alpha (2600 HP x co-op scale, head-only
  crits at 60% bonus, telegraphed ground slam, acid volleys) + 3 members solo / 5 co-op (grows if second player joins while
  asleep). Alert by proximity 2600, gunfire within 3200, or being hurt. Alpha death -> pack flees 6-8 s (+50% damage taken).
  Cleared -> cache, refill after 150 s.
- Loot: server rolls per player (co-op: instanced, owner-only relevant, +1 luck). Members 18%, Alpha Rare+, cache Uncommon+,
  roamers 10%. 3 makers x 3 types x 5 rarities x 5 perks. Saved in the profile Armory (max 24). Trust model: client sends its
  equipped loot gun; server clamps the fields (no server-side ownership check yet).
- Test hooks: -XeniaCampTest (autopilot clears camps, 30% damage taken, logs XeniaCampTest/XeniaCampDiag), net.ps1 -HostArgs.

## Caves + ore release (Dec 2, 2026)
- Caves are real walk-in geometry: gen_caves.py builds an SDF (capsule tunnels with a flat floor, ellipsoid chambers,
  shaft) + fbm noise, marching cubes at 0.5 m -> SM_Cave0-2 (complex-as-simple collision, tag XeniaCave), and cuts the
  terrain cells at the mouths. Generator also writes XeniaCaveData.h (mouths, nests, lights, ore spots, plug, updraft,
  tunnel waypoints). Deterministic: rerun and md5-compare the gltfs.
- Underground = DepthBelowSurface > 3 m (trace down from the sky). Ambience (sky/fog fade, exposure, helmet lamp)
  keys off an upward trace hitting a XeniaCave actor.
- Layers: Rattlers only target players in their own layer (surface vs underground); gunfire doesn't cross layers;
  cave nests need line of sight for the proximity alert. Without this, surface camps chased (and bit through the
  rock) a player tunnelling below them - bite now also needs |dz| < 160.
- Ore tier by depth: Ferrite <4 m (1), Cobaltine <13 m (3), Emberite <23 m (8), Voidstone (20). Mined ore banks to the
  save immediately (Stockpile[4], OreValueBanked, throttled 2 s flush).
- Ember Warren plug (AXeniaDigPlug, 700 HP, reseals after 240 s when nobody is near) and updraft vent (jump in ->
  launch 2350 up, then drift out over the lip; the old version zeroed Z speed too early and dropped you back).
- Duels: looted guns forced off on server and client (standard weapons only).
- Test profile: -XeniaProfile=Name -> save slot XeniaProfile_Name; all laptop test scripts use it (the owner's save untouched).
- Test hook: -XeniaCaveTest autopilot walks the tunnel waypoints of each cave, fights the nest, mines, digs the plug,
  rides the updraft (logs XeniaCaveTest/XeniaCaveDiag/XeniaHurt). cavetest.ps1 on the laptop.
- Shipping has no logs, so Invoke-PlayGame's ready-token wait runs its full 90 s before the first screenshot; packaged shot
  times are ~90 s later than their labels.

## Claims, bases + crafting release (Dec 2, 2026)
- AXeniaBase (XeniaBase.h/.cpp): one per Solo/Coop world, spawned in StartPlay, always relevant. Lives in the HOST's save
  (FXeniaBaseSave: center, core tier, pieces with level + stored ore, LastSeenUnix). Saved every 10 s and on changes.
- Grid: 400 cm cells around the core; plot half = 4 + (tier-1)/2 cells (T1 = 9x9). Layers: object (cell), floor, edge
  (walls/doors; edges canonicalised to rot 0/1 so two cells share one wall).
- Claim sites: FindSites probes a 1200 grid FROM THE SKY (Z 40000, 80 km trace - the first version traced from Z 3900 and found
  nothing), rejects edges, underground, <4500 from camps, <2400 from cave mouths, >5.2 m slope over the plot, rocks. Logs a
  reject histogram ("XeniaBase rejects"). Current map: 5 candidates, 2 sites picked (first at -5600, 400).
- Pieces: Floor, Wall, Door (auto-opens), Turret (2600 range, LOS, 16 dmg/0.35 s), Workbench (forge in 900), Drill, Refinery
  (T2), Tandem Rig (T3, pair). Counts capped by core tier. Remove = 50% refund + stored ore.
- Tycoon loop: producers store up to 60 min of output; walking within 5.2 m collects into the stockpile. Upgrades cost
  ceil(rate x (3 + 0.5(L-1)) min) of the building's OWN output, so the next upgrade is always a few minutes away.
  NextGoal() drives the "NEXT:" HUD line. Offline: 50% rate, max 4 h, capped by storage; "WHILE YOU WERE AWAY" banner.
  -XeniaOfflineSim=N adds N seconds of away time (test hook).
- Crafting (server, ServerCraft): guns Uncommon/Rare/Epic/Relic by core tier, Charged Rounds (+20% dmg, 240 s), gear
  (Plating +8 HP/level, Beam +12%/level, Tuning). Gear is zeroed in duels. Server Bank[4] mirrors the client stockpile
  (same trust model as loot: client save is the source, server spends and tells the client via ClientSpend/ClientBankOre).
- Co-op: shared base; Tandem Rig and core T4/T5 need 2 humans in game AND both on the plot (PairPresent).
- Test hooks: -XeniaBaseTest autopilot (claims Sites[0], builds a walled room + door + workbench + 2 turrets + drills +
  refinery, core T2/T3, forges 3 guns, rounds, gear, upgrades, spawns a Rattler at the turrets, waits ~45 s, collects,
  pair steps when a client is in, then a screenshot vantage). Test profiles (XeniaProfile_Test*) get seeded ore; real
  profiles never do. basetest.ps1 (-Keep -Args2 "-XeniaOfflineSim=1800" for the reload/offline run);
  net.ps1 -HostArgs "-XeniaBaseTest" -ShotAt "40,70,100,140" for co-op (host waits up to 75 s for the client).
- Turrets skip Rattlers of a camp that is still asleep: shooting a wandering member woke Shelf Camp (~35 m away) and its
  Alpha hunted the player at the base. Turrets defend; they don't start fights.
- Packaged verification (old, v0.3): ship4 (removed in v0.12) ran menu, camp, cave, base (fresh XeniaProfile_Test.sav) and duel. shiptests.ps1 -Only base,duel
  reruns the packaged tests without repackaging.

## Death bag + raids release (Dec 2, 2026)
- Claim sites: FindSites probes from the sky (800 grid), strict pass then relaxed pass, farthest-point pick (gap 4500/4000), 6 sites. CanClaim uses the relaxed rule within 1600 of a listed site.
- "Pink circle" beside the player in the shipbase shot = Spitter acid-splash Burst core (60 cm unlit sphere). Not a lamp bug; shrunk to 26 cm / 0.18 s.
- Piece HP (XeniaBase::MaxHP), damage only from Rattlers, beam repair 1 Fe / 20 HP, REPAIR ALL, broken piece destroyed; core down = stores looted, core back at 30%.
- Raids (AXeniaBase::TickRaid): warning 30 s, 2-3 waves from radius PlotHalf+9 cells, raiders siege the blocking piece toward the core; ignore players beyond 15 m. Ends when all dead, stragglers quiet 35 s (<=8 left), or 180 s. Pair (RaidHumans()>=2): x1.6 count, 3 waves, mini Alpha, x1.5 payout + better drop. Bug fixed: pair check was counting loot drops.
- Death bag (AXeniaBag): with a base, mined ore + picked-up guns are carried (Carry[], CarryGuns) and auto-bank on the plot (TickDeposit). Death drops a bag (300 s, marker, owner gets contents even if a second player picks it up). Solo respawn at base.
- Test: `basetest.ps1 -Seconds 330 -Tag raid -Args2 "-XeniaRaidTest"` (raiders ignore the player, then beam repair + repair all, then carry/die/recover/deposit). Co-op: `net.ps1 -Seconds 300 -Tag praid -HostArgs "-XeniaBaseTest -XeniaRaidTest"`.
- Editor results: solo 9/10/11 raiders, held, broke 13 pieces, repair 40 Fe; pair 16/wave scale 1.35, payout +210 FE 60 CO 36 EM 18 VO each; bag dropped 40 FE 12 CO 1 gun, recovered, deposited (+40 Fe).

## v0.3 two-player playtest prep (Dec 2, 2026)
- First-session objectives (AXeniaCharacter::Tut, saved per profile as UXeniaSave::Tut): mine 40 -> clear a camp (+12 Co) -> claim (+30 Fe) -> 4 walls + turret -> hold a raid (first raid pulled to ~2 min after defenses). Server drives (TickTut, TutEvent from camp clear / raid held), HUD top-left.
- Controls card: H (HUD, auto-shown 15 s on a fresh profile) and in the Esc menu (Xenia::Controls()).
- Bag saved on quit: owner's save keeps BagOre/BagGuns/BagLoc/BagLeft (updated every 2 s); restored by TickLocal once the base actor exists; server destroys a departed client's bag (it's on their PC).
- Balance: first raid x0.7 raiders and 2 waves below tier 3. Burst core sphere capped at 45 cm (all "pink/flat disc" artifacts: spitter acid, rattler death, ore crack).
- Join: ProjectVersion 0.3.0 (Config/DefaultGame.ini) -> mismatched builds fail with a clear message; IpNetDriver InitialConnectTimeout=20; plain-English errors (OnNetFail); join box accepts a pasted invite message; Tailscale (100.64/10) address shown; firewall rule "Xenia game" check (netsh show) + ALLOW XENIA (elevated .bat); hosting banner with addresses while alone.
- Handoff (old, v0.3): ship5.ps1 (removed in v0.12; use Tools/laptop-scripts/ship.ps1) built the <install dir> install + handoff-out\Xenia-v0.3.zip (no .pdb, with guide, firewall .bat, checklist). Tests: -XeniaJoinTest=10.255.255.1 (timeout message), raid test now also checks the Tut chain, -XeniaBagQuit + basetest -Keep checks the bag restore.

## v0.4 work (Dec 2, 2026, written on the box, NOT yet compiled)
- Crash-safe save (XeniaSave.cpp): memory -> .tmp -> keep .bak -> move over; Get() recovers from .bak.
- Profile seal + host-side checks: UXeniaSave::Seal (SHA-1 keyed, Xenia::SealOf). Joining client sends FXeniaProfileClaim via
  ServerSyncProfile (once per character); host recomputes the seal. LEGACY (v0.3 save) accepted with per-tier cap
  Xenia::LegacyTierCap (set Xenia::AcceptLegacy=false for the public release). Failed seal = empty wallet + stock gun + message.
  Loot guns must be in the sealed armory or issued by the host (NoteKnownGun at both issue sites). Bag restore clamps to the
  vouched bag and works once. ServerSetTut once. Test hook: -XeniaTamperSeal on a client (use -XeniaProfile=TestClient).
- Version 0.4 / ProjectVersion 0.4.0: RPC signatures changed, so v0.3 and v0.4 cannot join each other.
- Docs: docs/epic-early-access.md (checklist), docs/store-page-draft.md (copy, FAQ, system requirements estimate).
- Settings (XeniaSettings.h/.cpp + SXeniaMenu::BuildSettings): stored per PC in GameUserSettings.ini section
  [/Script/Xenia.XeniaSettings] (Sensitivity, Volume, Key_<Action>); quality / window mode / vsync via UGameUserSettings.
  Rebindable: jump, sprint, alt beam, build, interact, rotate, remove, controls card. The character rebinds when
  XeniaSettings::KeysVersion() changes (BindActionKeys). Fixed keys: WASD, Q/wheel, M, Tab, Esc, mouse.
  Likely first compile fixes: FAudioDevice::SetTransientPrimaryVolume name, SSlider lambdas, braced TArray<FString> args.

## v0.6 (Dec 2, 2026)
- ADS (XeniaCharacter: bAds/AdsT, AimFov, AdsSpreadMul, SensH/SensV), magazines + reserve rounds + reload (server-authoritative:
  ServerApplyShots rejects empty-mag / reloading fire, logs "XeniaAmmo ... fire rejected"), beam wear + Workbench repair, ammo box
  craft. Saved in FXeniaLedger (Rounds/MagRounds/BeamWear, -1 = starting kit) on the server.
- XeniaSettings rewrite: Sens_LookH/V, AdsH/V, ScopeH/V, StickCurve, DeadInner_k/DeadOuter_k, LookAccel, AccelStrength, InvertY,
  RawMouse, AdsToggle. Old "Sensitivity" migrates once and is removed. SETTINGS > CONTROLS screen. Gamepad bindings + Pad* axes.
- XeniaFeel: world look, camera post, impact sparks, Rajdhani font (Content/Slate/Fonts staged as UFS).
- XeniaV06Test (was XeniaRange; the AXeniaTarget test range was removed in v0.21): AXeniaV06Test automated checks:
  -XeniaV06Test / -XeniaV06Verify (standalone, -userdir isolated) and -XeniaV06Net (client on a -XeniaServer).
  Laptop: v06test.ps1, srvtest.ps1 + srvtest\mock-accounts.mjs (node stand-in for the accounts Worker on 8799).
- Everybody on the same world: PLAY SOLO, INVITE FRIEND (listen host + direct connect + firewall helper/.bat), the 1v1 duel
  (KESTREL bot, XeniaBotController) and the client profile claim (ServerSyncProfile) are removed. EXeniaMode::Solo now only
  means offline automated tests (the test range was removed in v0.21). -XeniaMode=coop / ?listen still exist for the headless editor server tests.

## v0.7 (Dec 2, 2026)
- Open PvP: GameState bPvP (server world, or -XeniaPvP / -XeniaV07Test). Xenia::InSafeZone (3200 cm round 0,0): neither
  shooter nor target may be inside. AXeniaCharacter::TakeDamage from another character = STOCK damage of the shooter's gun
  type x crit (head = impact Z > actor Z + 52), plating cancelled (x MaxHealth / base). Kill: bPvPDeath -> AXeniaBag::bPvPDrop:
  any player takes the ore, guns go back to the owner (or the taker if the owner left). Respawn never next to another player
  in PvP. HUD: SAFE ZONE / PvP ON line + entering/leaving flash. Logs "XeniaPvP kill ..." (hits too with -XeniaPvPLog).
- Magazines: AXeniaCharacter::GunMags keeps each gun's leftover magazine on a swap; the new gun comes up with what it had
  (0 if never loaded) and starts a timed reload. Stored mags count as reserve in the ledger / local save.
- Automatic updates: XeniaUpdate.cpp (menu: GitHub releases/latest -> Xenia-*.zip + .sha256 pair -> 4 s -> start
  Tools/handoff/XeniaUpdate.ps1 hidden, then quit). Script: curl download, SHA-256 check, tar unzip, wait for the game,
  robocopy /MIR of Engine/ and Xenia/ + top-level files, relaunch. Packaged Shipping only; off with any test flag or
  -XeniaNoUpdate. -XeniaUpdateTest -XeniaUpdateFeed=<url> -XeniaUpdateDryRun for testing (Tools/tests/update-feed-test.json).
  Every release needs BOTH Xenia-vX.zip and Xenia-vX.zip.sha256 attached, or clients ignore it.
- Telemetry: XeniaTelemetry.cpp, JSON lines in Saved/Telemetry (client only, never sent; off on test profiles unless
  -XeniaTelemetryTest). Glitchless (free 5,000 sessions/mo) needs a Cloud sign-up and has no Linux build yet: not used.
- Server: XeniaHealth line every 60 s (players, tick_ms = frame minus t.MaxFPS sleep, frame_ms, mem_mb, rattlers, actors,
  conns). XeniaIdle: empty for 60 s -> t.MaxFPS 10 and roaming Rattlers removed; first login -> 30. Quieter LogCmds in
  run-server.sh.
- Settings: FRAME RATE LIMIT (UGameUserSettings frame rate limit; [/Script/Xenia.XeniaSettings] FpsCap index, default 240).
- Off-site saves: (private server repo) ops/xenia-backup.sh (+ .timer every 15 min) -> r2:<backup bucket>/xenia/ (the box's
  nightly-backup rclone config), 14 days; xenia-restore.sh list|fetch|apply. Restore tested 2 Dec.
- Tests: -XeniaV07Test (22 checks) via v07test.ps1; V06 tests updated (gun_change_no_free_refill).

## v0.8 (Dec 2, 2026)

- Real items (server world and -XeniaV08Test only; solo/co-op unchanged): AXeniaCharacter::Inv = 6 hotbar slots + backpack (4, Gear Bench grows it to 10). Guns, Med Kit, Stim, Shield Cell, Grenade, Deployable Cover; rarities Common..Legendary; gun attachments (scope, ext mag, grip, suppressor).
- Keys 1-6 / wheel pick a slot; click uses heals and gadgets; Tab opens the inventory screen (backpack, Storage Crate, Gear Bench, players).
- Death: carried items drop in the loot capsule (AXeniaBag). Slot 1 is insured. Unclaimed capsules seal and go home to the owner's Storage Crate (also before a server restart).
- Storage Crate (P_Crate) and Gear Bench (renamed Workbench) are physical base pieces. Gear Bench: craft items, rarity up, attachments, save hotbar as a blueprint, restock, backpack +2.
- New-player protection: first 60 min of play, ends if they attack. Pre-v0.8 accounts start without it.
- Every item create/move/drop is logged with a uid to Saved/ItemLog/items.log. Admin console (server): players, kick, ban/unban/bans (account id, saved in the world save), give, remove, restore login|death, announce. Reliable RPCs are rate-limited.
- Updater only accepts files from this repo's official release URLs; -XeniaUpdateFeed is dev-build only; XeniaUpdate.ps1 needs -DevLocal for local files.
- Server scripts moved to a private repo (Tools/server/README.md explains).
- Tests: -XeniaV08Test 40/40, -XeniaV07Test 22/22, -XeniaV06Test 26/26. Not yet covered: a networked two-client item test; rarity-up with a real placed base.

## v0.8.1 (Dec 2, 2026): hands-free updates
- XeniaUpdate.cpp: a core ticker keeps checking the official releases feed every ~4 min (and right away when the server announces a restart or a newer version, or the connection drops), then runs XeniaUpdate.ps1 -Mode Prefetch (download + SHA-256 check + unpack to Saved/Update/stage-<tag>). The release installs (-Mode Apply) when the game is on its menu, the server is down, announces a restart <= 3 s away, or runs a newer version; never mid-game otherwise. The game shows the "Updating Xenia" screen, quits, the script swaps the files and starts Xenia with -XeniaRejoin (args file Saved/Update/relaunch-args.txt).
- Rejoin: -XeniaRejoin or a lost server connection starts the auto-reconnect (XeniaUpdate::OnMenuReady): waits 2, 3, 5, 8, 12, 20, 30 s between tries for 15 minutes, with a CANCEL button (explicit MAIN MENU also cancels). Sign-in uses the saved device session (DPAPI-protected refresh token, never the password). A server restart with no new version: the game leaves at 0 s and reconnects in the same process.
- AXeniaGameState replicates ServerVersion + RestartSecs. A newer ServerVersion than the client makes the client update itself. Outdated* network failures are treated as "server updating": update or wait, no error.
- Safety: a release is installed only from the official repo's download links (IsOfficialUrl, also enforced in the script); a build that doesn't take after 2 tries stops retrying and the menu points at the releases page. Dev-only switches (-XeniaUpdateFeed, -XeniaUpdateTest, -XeniaUpdateEvery, -XeniaTestVersion, -XeniaUpdateDryRun) do nothing in Shipping.
- Tests: -XeniaV081Test (9 checks, pure logic) and Tools/tests/e2e-update.ps1 (local server + local feed + packaged Development game: join, same-version restart reconnect, new-version install + relaunch + rejoin, old client vs newer server).

## gemini-work rebuild: planned world reset (Dec 4, 2026)
- The rebuild is a NEW WORLD (one procedural planet generator, Step 1 of PLAN-gemini.md). The next release that ships it needs a
  planned world reset on the live server: announce it to players before deploying.
- UXeniaSave::WorldVersion / CurrentWorldVersion (=1). A save written for an older world drops its world-tied data on first load:
  VoxelWorld (digs and builds in the ground), WorldObjects (broken rocks/trees), Bedrolls (Sleeping Bags) and Base (the plot and
  its pieces). Kept: player accounts, Ledger (every player's items, stash, gear, protection), Bans, LastSeen, the local stockpile.
  Logged as "XeniaSave: world-tied data from an older world dropped". Bump CurrentWorldVersion again for any later change that
  moves the ground under existing saves.
- Take an off-site backup of the server's XeniaWorld.sav before the reset release goes out.
