XENIA - Unreal Engine 5.8 build (claims, bases + crafting release)

Launch: double-click "Play Xenia" on the Desktop (or Xenia.exe in this folder).
You land on the main menu. Everything is mouse-driven; Esc goes back.

MAIN MENU
  PLAY SOLO       one player. Rattler packs are tuned for one.
  INVITE COUSIN   two players. Host a co-op game (or a 1v1) or join one.
                  Co-op adds more and tougher Rattlers.
  1v1 DUEL        first to 5. Duel KESTREL (a bot) on your own, or host a duel
                  for your cousin (KESTREL fills in until your cousin joins).
  LOADOUT         VX-9 Rifle / Breaker Scattergun / Longshot DMR, plus a perk:
                  Tough, Runner, Prospector, Medic. Saved automatically.
  CHARACTER       name, body (Quinn/Manny), suit and accent colours.
  MAP             the map of Xenia, built from the real terrain.

RATTLER CAMPS AND LOOT
  Three camps: Burrow, Shelf and Dune. They are the red diamonds on the MAP
  screen and on the M map in a match (grey once cleared, with how many are left).
  Each camp has a pack and an ALPHA (big, black and red, with a boss bar):
    - Biters rush you; some circle round to flank you.
    - Spitters (violet) hide behind rocks, peek out and lob acid.
    - The Alpha slams the ground (watch the glowing red ring and back off)
      and spits acid volleys. Its weak spot is its raised head.
  Kill the Alpha and the pack panics and runs for a few seconds; runners
  take extra damage. Gunfire nearby wakes a camp up.
  Loot: guns drop under a light pillar coloured by rarity -
    Common (white), Uncommon (green), Rare (blue), Epic (purple), Legendary (orange).
    Three makers: Halvorsen (hard-hitting, slower), Scrapwright (fast, messy),
    Choirworks (precise, big crits). Each gun has one perk: Leech (heals),
    Overcharge (every 5th shot hits harder), Steady (less kick), Swift (faster
    while you carry it), Hunter (extra damage to Alphas).
    Alphas always drop Rare or better; a cleared camp leaves a cache. Walk over
    a gun to take it. Anything better than what you carry is equipped at once;
    the rest goes into your Armory (LOADOUT > ARMORY, or Esc > LOADOUT & ARMORY
    mid-match). Click a stock weapon to go back to it.
  Co-op: each of you gets your own drop with its own roll (and better odds),
  so there is never a fight over loot. Packs get bigger and tougher with two.
  A cleared camp fills up again after a few minutes.

CAVES AND ORE BY DEPTH (new)
  Three caves you can walk into. Their entrances are the arch markers on the
  MAP screen and on the M map in a match:
    - Glimmer Hollow  the closest cave, about 14 m down, one chamber.
    - Ember Warren    a chamber 17 m down with a CRACKED FLOOR. Mine
                      through it with the beam to drop into a deeper pocket
                      (30 m). To get back up, jump into the hot updraft vent.
    - The Throat      the longest tunnel, 27 m down, with a big
                      chamber and the toughest nest (it has an Alpha).
  Each cave has a Rattler nest in its chamber. Underground the sky fades, your
  helmet lamp switches on, and crystals light the walls. The banner at the top
  shows the cave name, how deep you are and which ore grows there.
  The deeper you go, the rarer the ore:
    Ferrite    (surface)   worth 1      Cobaltine (4-13 m)  worth 3
    Emberite   (13-23 m)   worth 8      Voidstone (23 m+)   worth 20
  Everything you mine is banked to your stockpile straight away (nothing is
  lost if you go down). MAP shows your stockpile per ore and its total value;
  the stockpile is what your base and the forge spend (see below).
  Cave nests only wake up if they can see or hear you underground; surface
  camps don't hunt you in the caves.

CLAIMS, BASES AND CRAFTING (new)
  Claim a plot: in Solo or Co-op, the green crosses on the M map are good
  flat spots (away from camps and caves). Walk to one, press B and click.
  That places your BASE CORE (20 Ferrite) and claims a 9 x 9 grid around it.
  The base is saved; it is still there next time (it lives in the host's save).
  Build: B toggles build mode. Mouse wheel (or Q) picks a
  piece, R rotates, left click places, X removes the piece you look at (half
  the ore back, plus anything it had stored). Green outline = OK, red = the
  reason is shown on screen. Pieces snap to the grid:
    Floor 4 Fe     Wall 6 Fe     Door 12 Fe (opens when anyone walks up)
    Turret 30 Fe + 6 Co   shoots Rattlers that come near the base
    Workbench 25 Fe      the forge: craft guns, rounds and gear
    Drill 30 Fe          digs Ferrite (Cobaltine too from level 4)
    Refinery 60 Fe + 20 Co (core tier 2)   makes Cobaltine, then Emberite
    Tandem Rig (core tier 3, PAIR BUILD)   makes Emberite and Voidstone
  Producers keep working while you are away: walk past one to collect what it
  stored (it flies into your stockpile). Each one fills up after about an
  hour, so check in. While nobody is playing they still work at half speed
  for up to 4 hours; you get a "WHILE YOU WERE AWAY" banner when you come back.
  F (at the base) opens the BASE menu:
    BASE   raise the core tier (bigger plot, more pieces, new buildings) and
           upgrade producers. Every upgrade costs a few minutes of that
           building's own output, so the next one is never far off; the
           "NEXT:" line on screen always says what to do next.
    FORGE  (stand near a Workbench) forge a gun: Uncommon, Rare or Epic
           (Relic needs core tier 4), any of the three types.
    ROUNDS & GEAR   Charged Rounds: craft packs, LOAD one for +20% damage
           for 4 minutes.
           Suit Plating (+HP), Beam Focus (faster mining beam), Gun Tuning
           (+damage). Gear levels are kept; switched off in 1v1 duels.
  Co-op: the base is shared - both of you can build, upgrade and collect.
  Some things are PAIR ONLY and need both of you on the plot: the Tandem Rig
  and core tiers 4 and 5 (which also unlock Relic guns). Solo tops out at tier 3.

1v1 DUELS
  Duels are always STANDARD WEAPONS ONLY: looted guns are switched off in a
  1v1, so a duel with your cousin is always even. Your loot is untouched and
  comes back in solo and co-op.

PLAYING WITH YOUR COUSIN
  Host: Invite Cousin > HOST CO-OP (or HOST 1v1). Send your cousin your
        address. COPY INVITE puts a ready-to-paste message on the clipboard.
  Join: Invite Cousin > type the address > JOIN GAME.
  Same Wi-Fi/LAN: use the LAN address (like 192.168.1.2) - it just works.
  Over the internet, one of these:
    - forward UDP port 7777 on the host's router to the host PC, or
    - both install a free VPN like Tailscale, ZeroTier or Radmin VPN and use
      the VPN address the app shows.
  When Windows asks, allow Xenia through the firewall (Private networks).
  Your internet address is hidden on screen by default (stream-safe);
  press SHOW / HIDE to reveal it.

Controls
  WASD        move
  Mouse       aim / look
  Space       jump
  Left Shift  sprint
  Left click  shoot (also mines ore; places a piece in build mode)
  Right click or E   mining beam (mines ore much faster, weak vs Rattlers)
  B           build mode (the first click claims your plot)
  Wheel / Q   pick a piece in build mode;  R rotate;  X remove
  F           base menu (on your plot): base, forge, rounds & gear
  M           live map
  Esc         menu (resume, main menu, quit)

Hit markers: white = hit, gold = weak-spot (head) crit, red X = kill.
The top-right corner shows fps and frame time; the kill feed sits under it.
