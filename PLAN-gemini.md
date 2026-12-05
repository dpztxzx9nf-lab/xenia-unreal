# Xenia World Rebuild Plan (`gemini-work`)

## 1. Guiding Principles & Non-Negotiables
- **Preserve Core Infrastructure:** Keep player accounts (`XeniaAccount`, `XeniaTicket`, `services/accounts/`), always-on server auth/security (`PreLogin`, ticket checks, bans, save seals, RPC rate-limiting, `XeniaItems` logging, admin console, health/idle loops), auto-updater (`XeniaUpdate`), settings, and menu shell intact.
- **Preserve Player Character Look:** Do **not** alter `AXeniaCharacter::ApplyLook()`, character skeletal meshes (`CharMesh`/`CharMeshAlt`), animation blueprint (`CharAnim`), suit/accent material setup, or weapon silhouette attachment.
- **No Secrets / Safe Git Hygiene:** Never commit passwords, keys, IPs, or personal info; never push, create releases, or touch the live server. Keep the project compiling at every commit in small steps on `gemini-work`.

---

## 2. What Is Replaced vs. Kept
- **Keep:** Accounts, ticket verification, save/ledger persistence & sealing, auto-updater, server ops/admin/health ticks, core networking/replication patterns, input/settings, character look, and base combat/inventory/building foundations (adapted to the new rules).
- **Retire / Rebuild:**
  - Baked landing slice (`SM_Terrain` sampling in `XeniaVoxels` / `XeniaPlanet`), legacy `XeniaWorld` flat-slice blending, and hand-authored cave meshes (`XeniaCave` / `XeniaCaveData.h`).
  - Hand-placed points of interest (`XeniaSites` — Marigold, Gilder's Rest, Echo Spire; `XeniaPOI` — Ashfall Vault; fixed landing workshops) and purely visual horizon rings (`FarMesh` / fake backdrop props).
  - Starting safe zone (`SafeZoneOn()`), starter rifle spawn, and spawn-locked Plasma Tool.
  - Static flat full-reveal world map (`DrawWorldMap`).

---

## 3. Target Architecture (Staged Milestones)

### Step 0 — Branch Baseline & Legacy Isolation
- Resolve how to snapshot the existing uncommitted working tree (v0.8–v0.25.1 changes currently on `v0.7`) onto `gemini-work` before making rebuild edits, so there is a clean, compiling rollback point.
- Verify baseline Unreal 5.8 build (`XeniaEditor` and server/client targets).

### Step 1 — One Procedural Planet Generator (Smooth, Non-Blocky, Layered Matter)
- Build a single deterministic seed-driven generator (`XeniaPlanetGen` / unified `AXeniaVoxelField` + `AXeniaPlanet`) that produces the entire curved planet from 3D density + layered `XeniaMatter` materials:
  - **Crust & Strata:** Surface topsoil/sand/ash/salt/basalt per biome, deeper sedimentary/stone strata, and deep bedrock.
  - **Caves & Aquifers:** 3D noise cavern systems, tunnels, overhangs, and underground chambers carved directly in the density field (no separate baked cave meshes).
  - **Ore & Resources:** Rule-driven veins by depth, biome, and rock host (Ferrite, Cobaltine, Emberite, Voidstone, Crystal, etc.).
  - **Water:** Global sea level, basins, lakes, and cave/surface water tables integrated into the same field (real swimming, buoyancy, fire dousing).
  - **Biomes:** Climate rules (latitude/elevation/moisture/temperature) driving surface material, terrain relief, vegetation, and weather.
- **Realistic, Non-Blocky Meshing:** Smooth isosurface extraction (Surface Nets / Marching Cubes with smooth normals and triplanar/vertex-blended realistic materials) over server-authoritative chunks, with LOD streaming around players and creatures so the 2-vCPU Linux server and Windows clients stay fast.
- **Nothing Is Backdrop:** Every visible landmass, cliff, rock, tree, and structure in view is real streamed geometry or real interactive matter.

### Step 2 — Rule-Driven World Objects & Procedural Towns
- Generate trees, boulders, brush, and mineral outcrops purely from biome, slope, soil, and noise rules—all backed by `XeniaMatter` (gatherable, breakable into Chaos physics chunks, flammable/conductive, persistent deltas).
- Replace hand-placed POIs with **procedural settlements/towns & ruins**:
  - Placed by terrain-evaluation rules (coastal flats, river/basin rims, cross-biome corridors) using the seed.
  - Constructed from modular real-matter building pieces (walls, roofs, workbenches, crates, beacons/fires) that can be looted, mined, burned, or collapsed like anything else.

### Step 3 — No Starting Safe Zone & Bare-Hands-to-Plasma Progression
- **True Wild Spawn:** Remove the starting safe zone completely. Players spawn on safe dry land anywhere valid according to planetary spawn rules—immediately part of the living world.
- **Bare Hands First:** New/respawned players start with **bare hands** (no starting gun, no starting plasma tool).
- **One Tool: the Plasma Tool (no picks or axes):**
  - *Bare Hands:* Pull brush, branches and soft earth (dirt and sand come out as stone), fight at close range. Rock and ore are too hard.
  - *Plasma Tool Mk I (early):* Crafted by hand anywhere from what bare hands gather (wood + stone), or found as loot at towns and sites. A weak, short-reach version of the same tool: cuts stone and Ferrite.
  - *Upgrades Mk II–IV:* The same item is upgraded with gathered materials (Mk II by hand from Ferrite; Mk III from Cobaltine and Mk IV from deep Emberite and Voidstone at a Workbench). Each level cuts harder rock (Mk II Cobaltine and metal, Mk III the deep Emberite, Voidstone and crystal strata), reaches farther, and makes **both arcs** stronger.
  - *Exactly two beam modes:* the tight **cutting arc** for mining and the softer **fusing arc** for building; **G** switches. No other modes.
  - *Normal item:* No fixed slot, no spawn grant. It lives in normal inventory, keeps its level on the item, **drops on death** into the player's loot capsule, and can be looted or recovered.

### Step 4 — Simple, Addictive Combat & Systemic Playstyles
- Tighten bare-hands melee, weapon handling, and tool-as-weapon feel on top of the existing ADS/magazine/recoil and damage systems.
- Adapt wildlife, hostile creatures/raiders, and settlement defenders to spawn and navigate purely from biome/cave/town rules on the smooth procedural terrain.
- Support emergent playstyles (miner/builder, cave explorer, scavenger/raider, nomad) through systemic interactions: structural support/collapse, fire spread & water dousing, base claims & raids, and full-loot risk.

### Step 5 — Interactive Globe Map (Pan, Zoom, Fog of War)
- Replace the flat world map overlay with an interactive **Globe Map** (rendered sphere / rotatable globe projection):
  - **Pan & Zoom:** Mouse drag/keyboard pan across the globe and scroll-wheel zoom from orbital view down to local terrain detail.
  - **Explore-to-Reveal Fog of War:** Track each player's visited world cells/regions persistently (saved per account in the server ledger / save). Unvisited areas remain veiled; visited terrain reveals real procedural topography, biome colors, water, and player-discovered towns/markers.

### Step 6 — Incremental Verification & Polish
- Maintain headless C++ self-tests and automated checks for:
  - Deterministic world/chunk generation & server-client parity.
  - Bare-hands start, tool tier gating, and Plasma Tool drop-on-death.
  - Zero safe zone enforcement.
  - Globe map projection, pan/zoom bounds, and fog-of-war persistence.
  - Accounts, ticket auth, updater, and server health/idle ticks remaining unbroken.
