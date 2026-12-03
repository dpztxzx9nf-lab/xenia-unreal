# Home planet (v0.10)

## v0.13: the new world (current)

- **Radius 64 km** (`AXeniaPlanet::RadiusCm = 6400000`). The landing slice (300 m baked terrain, bases, plots, pads, vault, lagoon) is unchanged; inside 130 m the planet height is exactly the v0.10 formula.
- **Walkable ground:** one 10 x 10 km ProceduralMesh grid (50 m cells, ~40k vertices, collision on server and clients). Vertices on the slice edge copy the baked terrain height (a trace on `SM_Terrain`), so the two meet without a step. The hidden v0.9 boundary walls lose their collision at runtime.
- **Horizon:** a visual ring from 5 to 40 km (clients only, no collision). The sea is one mesh at sea level out to 40 km, with rings every 100 m inside 6 km so the flat triangles follow the curve.
- **Regions** (`Source/Xenia/XeniaWorld.*`): eight biome sites blended by inverse distance with a domain warp: Ash Dunes, Rust Badlands, Salt Flats, Basalt Highlands, Shale Fen, Glass Barrens, Bone Isles, Ember Steppe. Each has a height shape, a terrain palette (vertex rgb, read x1.5 by `M_XTerrain`; vertex alpha = wet to dry) and rock colours. Pure maths: the server and every client build the same ground.
- **Coast:** straight by the landing (the v0.10 beach), bending 1.6 km south on both flanks. South of it the seabed deepens to ~25 m; the Bone Isles rise out of it.
- **Landmarks:** ~1,300 rocks, mesas and spires (instanced, colliding) inside 5 km, plus big far silhouettes out to 24 km on clients. Fixed seed.
- **POIs:** a ruin and four ore nodes per region (`XeniaRegionRuin` tag); ore tier 1 within 3 km, tier 2 beyond.
- **Water:** `WaterDepthAt` keeps the v0.10 rule inside 230 m; beyond it, water is wherever the ground is under sea level.
- **Sky:** the sky planet and moon were 3 to 6 km out; they are pushed 60x farther and made 60x bigger so they look the same.
- Next: World Partition / streaming if the 10 km grid gets too heavy, real roads between regions, a map texture for the whole world.


This is the first slice of a real curved home world. The playable landing patch from earlier releases is still a local Z-up tangent so claims, voxels, camps and nav keep working. Around and beyond that patch, the ground and the ocean follow a sphere, so you can see a horizon and watch the world fall away.

## What v0.10 ships

- **Radius:** 16 km (the sphere’s centre sits 16 km under the landing site, so the tangent at the origin is still Z-up).
- **Visible curvature:** a spherical-cap mesh (Unreal’s built-in ProceduralMeshComponent) from just outside the existing slice out to a few kilometres, with coarser rings farther away. The ocean uses the same sphere, so the waterline drops with the horizon.
- **Gameplay gravity:** still Z-down on the home patch. Players do not walk “around” the globe yet.
- **Ocean:** a coastline just south of the landing site, a stable water surface, buoyancy, wading in the shallows, and an upright swim in deeper water. This is a small custom water volume, not Epic’s Water plugin (see below).
- **First-hour places:** a sunken ruin with loot offshore, a mountain pass inland (north of the landing site), and a cave shaft under the mesa that opens at the v0.9 dig site and joins Glimmer Hollow.

## Why this approach (UE 5.8, free only)

Researched against Unreal Engine 5.8 on this project’s hardware: a 16 GB Windows laptop for the player, and a shared Linux dedicated server (2 vCPU, about 3.7 GB) for the always-on world.

| Option | Verdict for v0.10 |
| --- | --- |
| Full spherical world + `UCharacterMovementComponent::SetGravityDirection` | The API is real in 5.4+ and works in 5.8. Using it for the whole world this slice would mean rewriting movement, claims, voxels, nav and replication in one release. Too much risk on this host. It is the right tool once players leave the home tangent. |
| World Partition (or World Composition) | The right way to *stream* a growing patch. It does not itself curve Landscape tiles. Use it when the playable disk no longer fits in memory. |
| Large World Coordinates (64-bit) | Already in UE 5.x. Reduces how often we need an origin rebase as the radius grows. Keep it in mind; no extra plugin. |
| Georeferencing plugin | Useful later for lat/long and ECEF. Not required to *show* a horizon. |
| Epic Water plugin | Free, but it has a history of dedicated-server crashes (including editor `-server`). This world’s server is a Linux headless process on a small shared host. v0.10 does not enable it. Revisit when we can prove a packaged Linux server build is stable on this machine. |
| Paid ocean / planet plugins (Oceanology, Dynamic Real Water, and similar) | Not used. Anything that costs money needs Brock’s yes first. |

**The high-confidence pick:** keep the existing Z-up gameplay on the landing patch, ship a real spherical-cap planet and ocean with custom buoyancy, and document the steps to a ~64 km radius (about a 400 km equator, as in the Game-plan Page).

## Path to the ~64 km target

Each step should stay playable. Do not jump straight to a planet-centred world.

1. **v0.10 (this release) — 16 km radius.** Curved cap, visible horizon, local ocean, three first-hour places. Gravity still Z-down. Budget: one ProceduralMeshComponent planet actor, coarse far rings, collision only on the near shell, the basin, the pass and the mesa shaft.
2. **Grow the cap — 16 → 32 → 64 km.** Same centre and tangent. Push the outer rings out and drop their vertex density. When the live disk is too big for the laptop or the server, turn on **World Partition** (or an equivalent streaming grid) for the far rings and for any new Landscape. Large World Coordinates stay on; add origin rebase only if precision noise shows up far from the landing site.
3. **True spherical walking.** When a player leaves the home tangent (the first long trip around the curve), switch that pawn to `SetGravityDirection` toward the planet centre. Nav, claims and voxels on that trip need a local tangent frame. The landing patch can stay Z-up until it is itself streamed as a tangent tile.
4. **Planet-centred coordinates, then orbit.** Move the world origin to the planet centre only when craft leave the surface. Other planets in the same session come after the home globe feels solid.

A 64 km radius already shows a clear horizon: from eye height the geometric horizon is only a few hundred metres away; from a mesa it is a couple of kilometres. That is the intended “you can see the curve” scale, not a Earth-sized globe.

## Physics (Chaos)

Unreal Engine 5.8 uses **Chaos** as its physics solver (PhysX is gone). v0.10 turns that on for the things you can feel in the first hour, on a budget the shared 2 vCPU / 3.7 GB Linux server can hold.

What ships:

- **Planet-center gravity.** Characters, Rattlers and loose bodies are pulled toward the centre of the 16 km home sphere (`SetGravityDirection` on character movement; a Chaos force on simulated bodies). On the landing patch this is almost straight down (the tilt is a fraction of a degree); on the curved cap it follows the slope. World default gravity stays Z-down for anything we have not switched over yet.
- **Ocean buoyancy and drag.** Loose bodies in the water float and slow down (buoyancy opposite gravity, plus linear and angular drag). The player still uses Character Movement for a predictable swim, with extra water drag while wading or swimming, and an upright capsule.
- **Dug chunks.** When a voxel cell breaks, a small Chaos rigid body spawns, falls and rolls, simulated on the server, with movement replicated to everyone. Budget: 24 live pieces, 6 new ones per second, 10 second lifetime, then they sleep and despawn. They do not shove the player around.

### Deferred physics (not in v0.10)

- **Collapsing base pieces** during raids — walls and turrets stay scripted / hitscan for now. Chaos destruction of a claimed plot needs a careful budget and a save plan so a raid cannot wreck the shared host or the owner's base in a way we cannot restore.
- **Vehicle physics** (boat, rover, and any later craft) — that is the vehicles release after this one.
- Full ragdoll, fracturing the landscape, and cloth or fluid simulation.

## What else is deferred

- Vehicles (boat or rover) — the release after this, unless one is already in the project and trivial to enable (it is not). Vehicle *physics* is called out above.
- Epic Water plugin, river simulation, and any paid water or planet plugin.
- Walking all the way around the globe, other planets, and orbit.
- Replacing the voxel dig site with Voxel Plugin across the whole globe (still queued after this playable slice; see `docs/voxels.md`).


## Real materials for loose objects (v0.10)

Loose chunks use real numbers, not tuned "game" damping, so they don't feel like jelly:

| Material | Density (g/cm³) | Friction (dyn / static) | Restitution | Used for |
|---|---|---|---|---|
| Dirt | 1.5 | 0.80 / 0.90 | 0.05 | dug dirt |
| Stone | 2.6 | 0.70 / 0.80 | 0.20 | dug stone |
| Ore | 5.0 | 0.65 / 0.75 | 0.15 | Ferrite, Emberite |
| Metal | 7.85 | 0.45 / 0.60 | 0.30 | Cobaltine |
| Wood | 0.55 | 0.50 / 0.60 | 0.35 | ready for wooden props (floats) |
| Glass | 2.5 | 0.40 / 0.60 | 0.45 | ready for glass props |
| Crystal | 2.65 | 0.45 / 0.55 | 0.40 | Voidstone |

Each kind is one shared Chaos `UPhysicalMaterial`. Mass is density x volume (a 55 cm stone block is about 430 kg, so a gun-butt shove barely moves it). Air damping is near zero. In the ocean, buoyancy follows Archimedes (water density / body density), so stone and ore sink and wood floats. Water drag scales with the body. The `debris_real_mass` V10 test checks mass and material.

## Where the coast really is (v0.10)

The landing site sits in the original 300 m baked terrain slab, which lies on top of the planet. A survey in the V10 test (traces down onto the real floor) showed the slab's southern bowl sits right at sea level, ringed by 25-40 m hills, and that it covered the planet basin. So in v0.10:

- The water starts 40 m south of the landing site, where the bowl dips below sea level: a shallow lagoon with low islands, knee to waist deep at the edge.
- The sunken ruin moved to the deepest real water in that lagoon (about 3.6 m, at -80 m / -60 m). Its pillars and lintel stand on the real floor.
- Placement and tests use `AXeniaPlanet::FloorZ` (what you actually stand on) instead of the planet basin under the slab.
- The open sea (the planet basin) starts past the southern hills, beyond the slab edge 150 m out.
