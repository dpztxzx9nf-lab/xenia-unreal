"""Xenia item icons (v0.10). Flat silhouettes drawn with Pillow, CC0, no external art.

Writes 256x256 RGBA PNGs to Content/Xenia/UI/Icons. The game loads them at runtime and draws the
rarity-coloured frame around them, so the icons themselves stay neutral.
Run:  python Tools/generators/gen_icons.py
"""
import math
import os
from PIL import Image, ImageDraw, ImageFilter

SS = 4                     # supersampling
N = 256 * SS
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Content", "Xenia", "UI", "Icons")
BODY = (226, 232, 240, 255)
DARK = (70, 78, 92, 255)
MID = (150, 160, 175, 255)


def S(v):
    return int(v * SS)


def canvas():
    return Image.new("RGBA", (N, N), (0, 0, 0, 0))


def finish(img, name):
    # soft drop shadow, then downsample
    alpha = img.split()[3]
    shadow = Image.new("RGBA", img.size, (0, 0, 0, 0))
    shadow.putalpha(alpha.point(lambda a: int(a * 0.55)))
    shadow = shadow.filter(ImageFilter.GaussianBlur(S(4)))
    base = Image.new("RGBA", img.size, (0, 0, 0, 0))
    base.alpha_composite(shadow, (S(4), S(6)))
    base.alpha_composite(img)
    out = base.resize((256, 256), Image.LANCZOS)
    os.makedirs(OUT, exist_ok=True)
    out.save(os.path.join(OUT, name + ".png"))


def poly(d, pts, fill=BODY, outline=DARK, w=3):
    d.polygon([(S(x), S(y)) for x, y in pts], fill=fill, outline=outline, width=S(w))


def rect(d, x0, y0, x1, y1, fill=BODY, outline=DARK, w=3, r=0):
    if r:
        d.rounded_rectangle([S(x0), S(y0), S(x1), S(y1)], radius=S(r), fill=fill, outline=outline, width=S(w))
    else:
        d.rectangle([S(x0), S(y0), S(x1), S(y1)], fill=fill, outline=outline, width=S(w))


def ell(d, x0, y0, x1, y1, fill=BODY, outline=DARK, w=3):
    d.ellipse([S(x0), S(y0), S(x1), S(y1)], fill=fill, outline=outline, width=S(w))


def gun_rifle():
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(18, 118), (70, 110), (78, 130), (60, 150), (22, 150)])            # stock
    rect(d, 70, 104, 168, 134, r=4)                                             # receiver
    rect(d, 168, 112, 236, 122)                                                 # barrel
    rect(d, 150, 106, 178, 128, fill=MID)                                       # handguard
    poly(d, [(112, 134), (130, 134), (138, 178), (120, 182)])                   # curved mag
    poly(d, [(88, 134), (102, 134), (98, 164), (84, 164)])                      # grip
    rect(d, 96, 92, 140, 104, fill=MID, r=3)                                    # optic
    finish(img, "gun_rifle")


def gun_scatter():
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(14, 112), (78, 104), (84, 132), (60, 160), (16, 156)])
    rect(d, 76, 100, 150, 134, r=5)
    rect(d, 150, 104, 228, 122)
    rect(d, 150, 124, 212, 138, fill=MID, r=4)                                  # pump
    poly(d, [(92, 134), (108, 134), (104, 166), (88, 166)])
    for x in (160, 176, 192):
        d.line([S(x), S(126), S(x), S(136)], fill=DARK, width=S(2))
    finish(img, "gun_scatter")


def gun_longshot():
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(8, 122), (58, 114), (64, 134), (48, 150), (10, 148)])
    rect(d, 58, 112, 128, 134, r=4)
    rect(d, 128, 117, 246, 125)                                                 # long barrel
    rect(d, 72, 90, 132, 106, fill=MID, r=6)                                    # big scope
    ell(d, 66, 90, 80, 106, fill=MID); ell(d, 124, 88, 140, 108, fill=MID)
    rect(d, 94, 106, 102, 112, fill=MID, w=2)
    ell(d, 108, 130, 122, 144, fill=MID)                                        # bolt knob
    poly(d, [(80, 134), (94, 134), (90, 162), (76, 162)])
    rect(d, 100, 134, 118, 150, fill=MID, w=2)                                  # small mag
    finish(img, "gun_longshot")


def gun_wasp():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 34, 116, 70, 124, fill=MID, w=2)                                    # folded stock bar
    rect(d, 62, 104, 158, 132, r=6)
    rect(d, 158, 110, 204, 122)
    rect(d, 196, 108, 214, 124, fill=MID, r=2)                                  # muzzle
    rect(d, 112, 132, 130, 196, r=2)                                            # long straight mag
    poly(d, [(78, 132), (94, 132), (90, 166), (74, 166)])
    rect(d, 140, 132, 152, 156, fill=MID, w=2, r=3)                             # foregrip
    finish(img, "gun_wasp")


def gun_arc():
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(18, 118), (64, 108), (70, 138), (24, 152)])
    rect(d, 62, 96, 152, 142, r=18)                                             # rounded body
    ell(d, 92, 106, 124, 132, fill=(190, 120, 255, 255), outline=DARK)          # glowing core
    rect(d, 150, 110, 222, 126)
    for x in (162, 182, 202):
        ell(d, x, 100, x + 12, 136, fill=MID)                                   # coils
    poly(d, [(80, 142), (96, 142), (92, 172), (76, 172)])
    finish(img, "gun_arc")


def gun_thumper():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 40, 100, 200, 140, r=10)                                            # tube
    rect(d, 196, 92, 232, 148, fill=MID, r=8)                                   # fat muzzle
    rect(d, 20, 108, 44, 132, fill=MID, r=4)
    poly(d, [(84, 140), (102, 140), (98, 176), (80, 176)])
    rect(d, 126, 140, 146, 166, fill=MID, w=2, r=4)
    rect(d, 90, 86, 130, 100, fill=MID, r=3)                                    # sight
    finish(img, "gun_thumper")


def bullet(d, x, y, w, h, tip=(214, 168, 72, 255), case=(196, 150, 60, 255)):
    rect(d, x, y + h * 0.35, x + w, y + h, fill=case, r=2)
    poly(d, [(x, y + h * 0.36), (x + w * 0.5, y), (x + w, y + h * 0.36)], fill=tip)


def ammo_light():
    img = canvas(); d = ImageDraw.Draw(img)
    for i, x in enumerate((80, 112, 144)):
        bullet(d, x, 64 + (i % 2) * 10, 30, 120)
    finish(img, "ammo_light")


def ammo_heavy():
    img = canvas(); d = ImageDraw.Draw(img)
    for x in (92, 134):
        bullet(d, x, 40, 34, 176, tip=(170, 220, 200, 255), case=(120, 170, 150, 255))
    finish(img, "ammo_heavy")


def ammo_shells():
    img = canvas(); d = ImageDraw.Draw(img)
    for x in (82, 132):
        rect(d, x, 60, x + 44, 160, fill=(220, 80, 70, 255), r=6)
        rect(d, x - 2, 160, x + 46, 196, fill=(214, 168, 72, 255), r=3)
    finish(img, "ammo_shells")


def ammo_cells():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 76, 64, 180, 204, fill=(200, 150, 255, 255), r=12)
    rect(d, 108, 48, 148, 64, fill=MID, r=3)
    poly(d, [(134, 84), (102, 140), (126, 140), (114, 188), (154, 124), (130, 124), (146, 84)], fill=(255, 255, 255, 255))
    finish(img, "ammo_cells")


def ammo_rockets():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 104, 70, 152, 200, fill=(230, 120, 60, 255), r=6)
    poly(d, [(104, 72), (128, 26), (152, 72)], fill=(240, 240, 240, 255))
    poly(d, [(104, 170), (80, 214), (104, 204)], fill=MID)
    poly(d, [(152, 170), (176, 214), (152, 204)], fill=MID)
    finish(img, "ammo_rockets")


def item_medkit():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 52, 70, 204, 196, r=16)
    rect(d, 104, 50, 152, 70, fill=MID, r=4)
    rect(d, 114, 96, 142, 172, fill=(225, 60, 60, 255), outline=(225, 60, 60, 255))
    rect(d, 90, 120, 166, 148, fill=(225, 60, 60, 255), outline=(225, 60, 60, 255))
    finish(img, "item_medkit")


def item_stim():
    img = canvas(); d = ImageDraw.Draw(img)
    img2 = canvas(); d2 = ImageDraw.Draw(img2)
    rect(d2, 96, 70, 160, 170, fill=(255, 215, 80, 255), r=8)
    rect(d2, 88, 58, 168, 72, fill=MID)
    rect(d2, 120, 30, 136, 58, fill=MID)
    rect(d2, 124, 170, 132, 226, fill=(200, 205, 215, 255), w=2)
    img2 = img2.rotate(-35, resample=Image.BICUBIC, center=(N / 2, N / 2))
    img.alpha_composite(img2)
    finish(img, "item_stim")


def item_shield():
    img = canvas(); d = ImageDraw.Draw(img)
    pts = [(128 + 88 * math.cos(math.radians(a)), 128 + 88 * math.sin(math.radians(a))) for a in range(30, 390, 60)]
    poly(d, pts, fill=(90, 160, 255, 255))
    pts2 = [(128 + 52 * math.cos(math.radians(a)), 128 + 52 * math.sin(math.radians(a))) for a in range(30, 390, 60)]
    poly(d, pts2, fill=(190, 220, 255, 255), w=2)
    finish(img, "item_shield")


def item_grenade():
    img = canvas(); d = ImageDraw.Draw(img)
    ell(d, 66, 82, 190, 212, fill=(110, 140, 90, 255))
    rect(d, 106, 56, 150, 88, fill=MID, r=4)
    poly(d, [(146, 60), (196, 76), (188, 92), (146, 80)], fill=MID)
    ell(d, 92, 44, 116, 68, fill=(0, 0, 0, 0))
    for y in (120, 150, 180):
        d.line([S(76), S(y), S(180), S(y)], fill=DARK, width=S(3))
    finish(img, "item_grenade")


def item_cover():
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 40, 70, 216, 176, r=6)
    for x in (84, 128, 172):
        d.line([S(x), S(72), S(x), S(174)], fill=DARK, width=S(3))
    rect(d, 60, 176, 80, 206, fill=MID); rect(d, 176, 176, 196, 206, fill=MID)
    finish(img, "item_cover")


def item_smoke():
    # v0.11 smoke grenade: a canister with a cloud
    img = canvas(); d = ImageDraw.Draw(img)
    for (x, y, r) in ((150, 84, 40), (186, 108, 32), (120, 66, 28), (172, 60, 26)):
        ell(d, x - r, y - r, x + r, y + r, fill=(150, 156, 166, 220), outline=(150, 156, 166, 0), w=1)
    rect(d, 78, 108, 138, 214, fill=(96, 104, 116, 255), r=8)
    rect(d, 88, 92, 128, 112, fill=MID, r=3)
    d.line([S(80), S(150), S(136), S(150)], fill=DARK, width=S(3))
    finish(img, "item_smoke")


def item_mine():
    # v0.11 tripwire mine: a low disc with a red eye and the wire
    img = canvas(); d = ImageDraw.Draw(img)
    d.line([S(20), S(170), S(236), S(150)], fill=(200, 60, 50, 255), width=S(3))
    ell(d, 56, 120, 200, 196, fill=(84, 92, 80, 255))
    ell(d, 76, 112, 180, 172, fill=MID)
    ell(d, 116, 128, 140, 150, fill=(240, 60, 40, 255), outline=(240, 60, 40, 255))
    finish(img, "item_mine")


def item_turret():
    # v0.11 sentry turret: tripod, head and barrel
    img = canvas(); d = ImageDraw.Draw(img)
    for x in (70, 128, 186):
        d.line([S(128), S(150), S(x), S(222)], fill=DARK, width=S(9))
    rect(d, 84, 96, 172, 156, r=10)
    rect(d, 168, 114, 232, 132, fill=MID)
    ell(d, 100, 112, 124, 136, fill=(255, 150, 60, 255), outline=DARK)
    finish(img, "item_turret")


def item_part():
    # v0.11 weapon part: a machined gear with a barrel stub
    img = canvas(); d = ImageDraw.Draw(img)
    cx, cy = 128, 132
    pts = []
    for k in range(16):
        r = 86 if k % 2 == 0 else 66
        a = k * math.pi / 8
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    poly(d, pts, fill=MID)
    ell(d, cx - 34, cy - 34, cx + 34, cy + 34, fill=BODY)
    ell(d, cx - 12, cy - 12, cx + 12, cy + 12, fill=DARK)
    finish(img, "item_part")


def item_bedroll():
    # v0.12 sleeping bag: a rolled olive bag with a pillow and straps
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 36, 96, 220, 176, fill=(120, 140, 84, 255), r=34)
    rect(d, 40, 104, 92, 168, fill=(196, 190, 160, 255), r=20)
    for x in (128, 178):
        d.line([S(x), S(92), S(x), S(180)], fill=DARK, width=S(6))
    finish(img, "item_bedroll")


def item_meat():
    # v0.15 raw meat: a drumstick-like cut with a bone end
    img = canvas(); d = ImageDraw.Draw(img)
    ell(d, 40, 60, 176, 190, fill=(214, 82, 74, 255))
    ell(d, 70, 88, 140, 150, fill=(240, 150, 140, 255), w=0)
    poly(d, [(150, 150), (200, 196), (188, 208), (140, 164)], fill=(236, 228, 208, 255))
    ell(d, 184, 188, 214, 218, fill=(236, 228, 208, 255))
    finish(img, "item_meat")


def item_hide():
    # v0.15 hide: a stretched, ragged pelt
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(60, 44), (128, 64), (196, 44), (214, 110), (200, 200), (128, 222), (56, 200), (42, 110)], fill=(196, 140, 86, 255))
    poly(d, [(92, 96), (128, 104), (164, 96), (170, 160), (128, 182), (86, 160)], fill=(160, 104, 60, 255), w=0)
    finish(img, "item_hide")


def item_shard():
    # v0.15 glass shard: a cyan crystal cluster
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(84, 210), (96, 96), (122, 40), (138, 210)], fill=(80, 220, 240, 255))
    poly(d, [(130, 210), (150, 110), (184, 74), (190, 210)], fill=(150, 240, 255, 255))
    poly(d, [(60, 210), (66, 150), (88, 130), (96, 210)], fill=(40, 170, 210, 255))
    rect(d, 48, 204, 208, 216, fill=MID, r=4)
    finish(img, "item_shard")


def item_horn():
    # v0.15 stalkhorn horn: a long curved ivory horn
    img = canvas(); d = ImageDraw.Draw(img)
    pts = []
    for k in range(13):
        t = k / 12.0
        a = math.pi * (1.05 - 0.75 * t)
        r = 90
        pts.append((140 + r * math.cos(a), 170 - r * math.sin(a) * 0.9))
    outer = pts
    inner = [(140 + (90 - 26 * (1 - k / 12.0)) * math.cos(math.pi * (1.05 - 0.75 * k / 12.0)) * 0.78 + 20,
              170 - (90 - 26 * (1 - k / 12.0)) * math.sin(math.pi * (1.05 - 0.75 * k / 12.0)) * 0.7) for k in range(13)]
    poly(d, outer + list(reversed(inner)), fill=(240, 228, 196, 255))
    for k in range(3, 11, 2):
        x, y = outer[k]; xi, yi = inner[k]
        d.line([S(x), S(y), S(xi), S(yi)], fill=DARK, width=S(3))
    finish(img, "item_horn")


def item_wood():
    # v0.22 wood: two cut logs with rings
    img = canvas(); d = ImageDraw.Draw(img)
    for (y, x0, x1) in ((150, 40, 200), (96, 66, 214)):
        rect(d, x0, y - 30, x1, y + 30, fill=(150, 92, 48, 255), r=8)
        d.line([S(x0 + 20), S(y - 12), S(x1 - 30), S(y - 12)], fill=(110, 64, 30, 255), width=S(3))
        d.line([S(x0 + 34), S(y + 10), S(x1 - 20), S(y + 10)], fill=(110, 64, 30, 255), width=S(3))
        ell(d, x1 - 30, y - 30, x1 + 30, y + 30, fill=(222, 176, 120, 255))
        ell(d, x1 - 16, y - 16, x1 + 16, y + 16, fill=(196, 146, 90, 255), w=2)
    finish(img, "item_wood")


def item_stone():
    # v0.22 stone: a few rough grey blocks
    img = canvas(); d = ImageDraw.Draw(img)
    poly(d, [(46, 200), (60, 128), (118, 110), (134, 200)], fill=(128, 124, 132, 255))
    poly(d, [(112, 204), (124, 92), (184, 80), (212, 204)], fill=(168, 164, 172, 255))
    poly(d, [(84, 136), (100, 66), (152, 56), (160, 120), (118, 134)], fill=(146, 142, 150, 255))
    rect(d, 40, 200, 220, 214, fill=MID, r=4)
    finish(img, "item_stone")


def item_water():
    # v0.22 water flask: a round bottle of water, thrown to put fires out
    img = canvas(); d = ImageDraw.Draw(img)
    rect(d, 108, 30, 148, 70, fill=MID, r=6)
    ell(d, 52, 62, 204, 222, fill=(206, 226, 240, 255))
    d.chord([S(58), S(68), S(198), S(216)], 12, 168, fill=(60, 150, 230, 255))
    ell(d, 84, 92, 116, 124, fill=(255, 255, 255, 255), w=0)
    finish(img, "item_water")


def ore(name, col):
    img = canvas(); d = ImageDraw.Draw(img)
    c = tuple(col) + (255,)
    lite = tuple(min(255, int(v * 1.35 + 40)) for v in col) + (255,)
    poly(d, [(70, 200), (88, 96), (112, 70), (124, 200)], fill=c)
    poly(d, [(112, 206), (126, 52), (148, 30), (170, 206)], fill=lite)
    poly(d, [(156, 204), (172, 118), (196, 104), (204, 204)], fill=c)
    rect(d, 52, 200, 214, 214, fill=MID, r=4)
    finish(img, name)


def main():
    for f in (gun_rifle, gun_scatter, gun_longshot, gun_wasp, gun_arc, gun_thumper,
              ammo_light, ammo_heavy, ammo_shells, ammo_cells, ammo_rockets,
              item_medkit, item_stim, item_shield, item_grenade, item_cover,
              item_smoke, item_mine, item_turret, item_part, item_bedroll,
              item_meat, item_hide, item_shard, item_horn, item_wood, item_stone, item_water):
        f()
    ore("ore_ferrite", (150, 150, 160))
    ore("ore_cobaltine", (60, 120, 230))
    ore("ore_emberite", (235, 110, 40))
    ore("ore_voidstone", (130, 60, 200))
    print("icons ->", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
