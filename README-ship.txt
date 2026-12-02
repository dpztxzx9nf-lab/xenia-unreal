XENIA - Unreal Engine 5.8 build (Rattler camps + loot release)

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

RATTLER CAMPS AND LOOT (new)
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
  Left click  shoot (also mines ore)
  Right click or E   mining beam (mines ore much faster, weak vs Rattlers)
  M           live map
  Esc         menu (resume, main menu, quit)

Hit markers: white = hit, gold = weak-spot (head) crit, red X = kill.
The top-right corner shows fps and frame time; the kill feed sits under it.
