# Xenia v0.9 digging

The mining beam carves a starter dig site (a mesa just east of the landing site). Edits are decided on the server, saved with the world, and shown to every player. Mined Ferrite, Cobaltine, Emberite and Voidstone become real inventory items and bank when you walk onto your plot. Digging makes noise (`XeniaDigNoise` in the log, and `AXeniaGameMode::ReportNoise`) so later creatures can wake up.

## Why not Voxel Plugin Free Legacy in this release

[Voxel Plugin Free Legacy](https://github.com/VoxelPlugin/VoxelPluginFreeLegacy) is the planned full-world path. Its master branch (June 2026) states it compiles on Unreal 5.8 and offers 5.8 binaries, so it is still the plugin we want for a larger, diggable planet.

It is not in this release because:

- Shipping it now means compiling the whole plugin for Windows players and the Linux dedicated server, on a 16 GB laptop, in the same step as the first playable digging.
- A full voxel world is too heavy for the current shared host (2 vCPU, 3.7 GB, shared with another service) unless we add a tight budget first.
- Server-authoritative saves, a dig-rate limit and a view-distance cap would still be our code on top of the plugin.

v0.9 therefore ships a small, saved, server-authoritative voxel volume using Unreal’s built-in ProceduralMeshComponent, with a performance budget (8 digs per second per player, 2 chunk remeshes per tick, 80 m update range). Wiring the same gameplay to Voxel Plugin for the whole globe is queued as polish after this playable version.
