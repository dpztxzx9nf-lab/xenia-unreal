# Xenia arsenal (v0.10)

Every gun has one job, its own ammo, its own reload and its own sound. If two guns felt the same, one of them had to go.

## The audit

| Before v0.10 | Problem | v0.10 |
|---|---|---|
| Rifle, Scattergun, DMR | One shared reserve of "rounds" for every gun; every reload was the same 2-second mag swap | Each gun takes one of five physical ammo types and reloads in its own way |
| DMR | Sat between the rifle and a sniper and did neither job well | Merged into the **Longshot Bolt Rifle**: a real long-range pick with a bolt to work after every shot |
| No close-range sprayer | The rifle had to do everything in caves | **Wasp SMG** added |
| No energy weapon | Nothing for a player who hates recoil | **Arc Caster** added: no recoil, builds heat instead of using a magazine |
| No splash | Rattler packs had no answer | **Thumper Launcher** added |
| Text squares in the hotbar | Items were names on grey boxes | Real silhouette icons with rarity frames (hotbar, inventory, crafting, drag preview) |
| Workbench could "craft" ore for free | Bug | Fixed: ore is mined, never crafted |

## The six guns

| Gun | Role | Ammo | Rate | Damage | Mag | Reload | Feel |
|---|---|---|---|---|---|---|---|
| VX-9 Rifle | Mid-range all-rounder | Light | 9/s | 22 | 30 | Mag swap 1.9 s, tactical (round still chambered) 1.4 s | Cyan tracer, mid pitch, steady climb |
| Breaker Scattergun | Close-range burst | Shells | 1.6/s | 11 x 8 pellets | 6 | Shell by shell, 0.5 s each; **fire to stop loading** | Orange tracer, deep boom, big kick |
| Longshot Bolt Rifle | Long-range pick | Heavy | 0.9/s | 92 (weak spot x2.5) | 5 | Works the bolt after each shot; full reload 2.8 s | White tracer, low crack, 3x scope |
| Wasp SMG | Close-range sprayer | Light | 14/s | 12 | 40 | Mag swap 1.6 s, tactical 1.15 s | Lime tracer, high snappy pitch, light kick |
| Arc Caster | Steady laser, overheats | Energy cells | 6/s | 21 | Heat 24 bolts | Vents heat: forced 2.2 s at full heat, early vent 1.2 s; cools by itself after 0.6 s idle; one cell per 24 bolts | Violet bolt, bright hum, no recoil |
| Thumper Launcher | Splash damage, slow | Rockets | 0.8/s | 110, 380 cm splash | 1 | Hand-loads one rocket, 2.4 s | Red tracer, low thump, blast burst |

Each reload style has its own sound cue and pitch (mag swap, one clack per shell, a bolt rack after every Longshot shot, a vent hiss, a heavy rocket load) and its own reload pose. The HUD says what is happening ("LOADING SHELLS - fire to stop", "VENTING", "LOADING ROCKET", "NO SHELLS").

## Ammo

Ammo is physical. It lives in an **ammo pouch** (it never takes hotbar or backpack slots), shows up as real items in crates, loot boxes and capsules, and drops in your loot capsule if you go down.

| Ammo | Used by | Pouch holds | Workbench makes | You start with |
|---|---|---|---|---|
| Light rounds | VX-9 Rifle, Wasp SMG | 360 | 40 | 120 |
| Heavy rounds | Longshot | 60 | 10 | 15 |
| Shells | Breaker | 64 | 8 | 16 |
| Energy cells | Arc Caster | 24 | 3 | 4 |
| Rockets | Thumper | 8 | 1 | 2 |

Ammo boxes in the world fill the pouch for the gun in your hand. Old saves from before v0.10 get the starter ammo plus their old reserve as light rounds.

## Melee

The gun butt is on **V** (and **LB** on a controller): a short swing, 16 damage, a shove, and it knocks loose debris around. It works with every gun.

## Icons

Icons are flat silhouettes drawn by `Tools/generators/gen_icons.py` (free, Python + Pillow) into `Content/Xenia/UI/Icons`. They ship as plain PNG files and the game draws the rarity frame around them. Re-run the script to change one.

## Left for later

- Dedicated melee weapons (knife, shock baton) on their own slot.
- Per-gun animations made in an animation tool; v0.10 uses code-driven reload poses and sounds.
- Thumper damage to base pieces (raids) waits for the raid rules.
- Ammo variants (armor-piercing, incendiary).
