# Xenia plan (`gemini-work`)

`DESIGN.md` is Brock's approved design and the source of truth. This plan only turns it into build steps. If the two
ever disagree, DESIGN.md wins and this file gets fixed. Nothing goes in here that DESIGN.md does not ask for.

## Rules that never bend

- Keep player accounts, tickets, bans, save seals, RPC limits, the admin console, server health and idle loops, the
  auto-updater, settings and the menu shell working.
- Never change the player character's look (`ApplyLook`, character meshes, animation, suit materials, weapon
  silhouettes) without Brock's okay.
- No picks or axes. One Plasma Tool, Mk I to Mk IV, exactly two arcs (cutting mines, fusing builds, G switches). It lives
  in the inventory and drops on death like everything else.
- No safe zone. Death drops everything you carry; only the stash is safe.
- A real physical world: nothing is a painted backdrop. Materials behave by their real properties.
- Hand-designed places stay (Gilder's Rest, Echo Spire, the Marigold, the Ashfall Vault, the real-city-inspired places),
  but the world chooses where they spawn.
- No secrets, keys, passwords, server IPs or personal info in code or commits. Never push, release or touch the live
  server. Keep it compiling and commit in small working steps on `gemini-work`.
- The filter for every feature: does it make the world more real, add tension, or make it feel lived in? If not, it
  waits or gets cut.

## v0.27 (packaged December 5, 2026, waiting for Xenia to ship)

Rough epic biomes (item 1 below) and the rough distance rule for loot and danger (item 2). READY-TO-SHIP.md has the
files and numbers.

## Done (v0.26, live December 4, 2026)

Procedural curved planet (64 km radius) with no safe zone; world-placed towns, places, vehicles and creatures; bare-hands
start and the Plasma Tool Mk I to Mk IV; respawn bag and Vault portal; creature needs and sleep; the mining-fling fix;
the lean dedicated server (collision-only ground near players) and its memory test.

## Next release: build in this order, one item at a time, rough playable version first

Each finished item ships as its own release (workflow, December 5, 2026): bump, package, memory test, READY-TO-SHIP.md;
Xenia does the security scan, release and deploy.

### 1. Epic biomes (top priority since December 5, 2026)
- The world must stop feeling like an endless bare desert. A planet of dramatic biomes that each feel like a different
  world, Avatar/Pandora-epic. You know where you are at a glance.
- DESIGN.md's examples: a glowing jungle with giant trees that lights up at night, floating mountains with waterfalls,
  frozen cliffs and ice caves, a volcanic ash land with lava rivers (Emberite), a mushroom or crystal forest, swamps, an
  ocean coast, and the desert as one biome among many.
- Each biome has its own look (ground, rock, sky and fog tint), plants, creatures, weather, materials and danger level.
  The wildest are farther from town (uses item 2's distance rule).
- All of it real and physical: terrain shape from the same density field, plants and rocks gatherable matter, no painted
  backdrops.
- Rough first: several clearly different biomes in the world with their own ground, terrain shape, plants and colors.
  Then creatures, weather, materials and danger per biome, then polish.
- Done when: a test finds each biome in the world and checks its ground and plants differ; screenshots of each biome
  and of walking between them.
- Rough version done (December 5, 2026):
  - Eleven land biomes from climate rules plus "wildness" (distance from the middle): Cinder Wastes (lava rivers of
    Emberite that burn), Gloom Mire, Crystal Forest, Teal Coast, Amber Plains, Glowwood Jungle (glow bulbs at night),
    Frostspire Peaks (snow and ice), Sporecap Grove, Rust Canyons, Ash Dunes, Salt Flats. The wild ones sit farther out.
  - Dense plants streamed in 128 m tiles (`AXeniaFlora`); every plant is a gatherable world object.
  - Each biome has its own fog colour and thickness, air (snow, ash and embers, spores), and danger level (feeds
    the roamer cap and spawn toughness).
  - Fixed an old bug: the colour materials were not flagged for instanced meshes, so every instanced plant and rock
    drew as the engine's grey default (`Tools/generators/fix_ism_usage.py`).
  - Screenshot tour: `XeniaPlanetTest -XeniaShots` writes `Saved/Screenshots/.../biome_*.png`.
  - World save version 2: old voxel edits, world objects, bedrolls and bases reset (accounts and items stay).
  - Lava rivers glow (terrain material emissive keyed on a pure-red vertex colour; `patch_lava_terrain.py`).
- Still to do on biomes (next, before item 3): floating mountains with waterfalls (needs rock above the column top in
  the voxel field: the mesher, digging and the lean server all assume a heightfield with caves), ice caves, a stronger
  jungle night glow, ore spots reading as patchwork on banks, and walking between biomes in a playtest (the play-test
  session never got 3 idle minutes on December 5).

### 2. Rarer loot and higher danger the farther you go from town
- Rough version done (December 5, 2026): `AXeniaSite::FarOut`, `AXeniaLootDrop::FarRoll`, per-player roamer caps,
  extra guards far out, and three Places test checks.
- One rule for "how far out am I": distance from the nearest town the world placed.
- Loot rolled in the world (places, crates, creature drops) gets rarer the farther out it is: higher minimum rarity and
  more luck, never better next to a town.
- Danger rises with the same distance: more and tougher creatures and raider guards farther out.
- Done when: a test samples spots at increasing distances and sees rarity and danger climb, and a near-town spot stays
  easy.

### 3. Night and storms make going out more dangerous
- Uses the existing day clock and weather. Night and storms raise danger on top of the distance rule and each biome's own danger (more and bolder
  creatures, worse visibility). Nights and caves stay truly dark.
- Done when: a test shows the same spot is more dangerous at night and in a storm than on a clear day.

### 4. Second and third uses for every existing material
- Wood, stone, Ferrite, Cobaltine, Emberite and Voidstone each get a second and third use among: building pieces,
  light, traps, storage and fuel. No new materials yet.
- Each use is a real physical thing that behaves by its material (wood burns, metal fuses, rock cracks).
- Done when: every material has at least three uses (its Plasma Tool or existing use counts as one) and a test crafts
  and places each new thing.

### 5. Globe map with fog of war
- A planet you can spin and zoom. Fog clears where you have explored, saved per account.
- Confirm the world is a real planet you can walk all the way around, and fix it if not.
- Done when: a test checks the projection, the spin and zoom limits, that fog clears and is saved, and that walking
  around the planet comes back to the start.

Before shipping: play it and confirm it is fun on its own; automated tests and screenshots; the server memory test.

## After this release: Living world

The world runs on its own whether you are there or not.
- Many kinds of life per area, from small prey to dangerous predators; they migrate, hunt each other and react to you.
- Traders, raider gangs and settlers, including town people with jobs and quests. Groups move around, fight each other
  and sometimes attack the town.
- Mega bosses in the spirit of Arc Raiders: huge roaming creatures or machines you can see from far away, mostly far out
  in the dangerous zones, on changing routes. They take a group or a plan and drop the rarest loot.
- Storms and night shift all of it, so the same place plays differently each time.

Then: a couple of rare materials found only far out, once every existing material has real second and third uses.

## Tech to-dos (fixes and checks, not features)

- [ ] Server memory is about 110 MB per spread-out player (about 5 or 6 players on the current box). Keep watching it.
- [ ] Shooting through hills when players are about 200 m or more apart.
- [ ] Fix the three long-failing tests (Gun `ads_sensitivity`, Items `shield_absorbs_first` and `item_gun_keeps_its_mag`).
- [ ] Add `Tools/tests/server-memory.ps1` to the release check.
- [ ] Confirm you can walk all the way around the planet (also part of item 5).
- [ ] Skiff shore test: on the steeper new coasts the hull can end about 2 m up the bank (the check still passes, barely).

## Later, not now

Base raids and a rocket to other planets come after the next release. Everything else parked in DESIGN.md ("Later, not
now") stays parked.

## Cut

See DESIGN.md's cut list. Picks, axes and the tool tiers; the starting safe zone; the fixed Plasma Tool slot; the starting
rifle and locked landing spawn; painted planes and backdrops; box-built towns as the only layout; safer starting regions.
