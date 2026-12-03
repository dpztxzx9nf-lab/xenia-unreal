# World objects (v0.21)

Every rock, bluff, plant, tree, glass reed, ruin or site wall, tin sheet and crystal trim in the world is a **world object**.
They all use one type with the same rules: health, a material, what it yields, how it breaks, and how long it takes to come back.

## Rules

- **The server decides.** Only the server changes an object's health, gives out what it yields, or breaks it. Clients send
  "I hit this" and the server checks the reach and the tool, the same way it checks shots and pickups.
- **Health.** Health scales with the object's size (hp per cubic metre, with a minimum and a maximum per kind).
- **Yields.** The mining beam is the tool. Every `YieldEvery` points of beam damage gives one unit of the kind's ore. Guns and
  grenades break things faster for some kinds but are not tools (`GunMul`). Overkill damage gives nothing extra.
- **Breaking.** When health reaches zero the object is gone. Hard kinds break into real Chaos chunks that tumble, settle and
  float, and each chunk is a pickup. Soft kinds (plants and trees) shred.
- **Regrowth.** A broken or damaged object comes back after `RegrowSec`, but never while a player is standing near it.
- **Saving.** Only changes are saved (a delta list in the world save, `UXeniaSave::WorldObjects`). An untouched object costs
  nothing. Changes that have already grown back are dropped when the server loads the save.
- **Replication.** Changed objects replicate as a fast array (health % and gone), so a client that joins late sees the
  same broken world.
- **Cheap when idle.** Objects are instances in (H)ISM components and do not tick. Only Chaos chunks are simulated, and they
  sleep once they settle.

| Kind | hp/m3 | min-max hp | yields | beam dmg per unit | gun x | regrows | chunks |
|---|---|---|---|---|---|---|---|
| Rock | 40 | 150-6000 | Ferrite | 50 | 0.5 | 45 min | 4 stone |
| Bluff | 25 | 8000-250000 | Ferrite | 60 | 0.3 | 2 h | 4 stone |
| Emberbrush | 90 | 40-260 | Emberite | 35 | 1.0 | 10 min | shreds |
| Spindle tree | 70 | 120-900 | Emberite | 45 | 0.6 | 15 min | shreds |
| Glass reed | 140 | 60-420 | Voidstone | 60 | 0.8 | 15 min | 2 voidstone |
| Stone wall | 110 | 120-5000 | Ferrite | 60 | 0.5 | 30 min | 3 stone |
| Tin | 260 | 80-2500 | Cobaltine | 60 | 0.6 | 30 min | 2 cobaltine |
| Crystal trim | 300 | 40-800 | Voidstone | 80 | 0.8 | 30 min | 1 voidstone |

The table lives in `Source/Xenia/XeniaObjects.cpp` (`GKinds`).

## Not yet

- The save is one delta list, not split by world chunk.
- Building pieces (`AXeniaPiece`) are still their own actors, not world objects.
- The ground itself can only be dug at the starter mesa and the ore nodes.
- Structural support (things falling when what holds them breaks) and per-material behaviour (wood burns, metal bends) come later.
