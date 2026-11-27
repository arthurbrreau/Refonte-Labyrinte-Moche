#!/usr/bin/env python3
# =============================================================================
#  tools/make_gfx.py : génère les textures pixel art du jeu dans assets/gfx/.
#  Style : art 16x16 agrandi x2 (32x32) avec contour sombre, comme les assets
#  d'origine (coeur, bottes, trophée). Les sprites flous d'origine (chevalier,
#  squelette) sont redessinés avec la même silhouette.
#  Usage : python3 tools/make_gfx.py   (nécessite Pillow)
# =============================================================================
import os
import random
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "gfx")
OUTLINE = (24, 20, 34, 255)
CLEAR = (0, 0, 0, 0)


def new(w=16, h=16):
    return Image.new("RGBA", (w, h), CLEAR)


def from_ascii(rows, pal):
    h, w = len(rows), max(len(r) for r in rows)
    img = new(w, h)
    px = img.load()
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch != "." and ch in pal:
                c = pal[ch]
                px[x, y] = c if len(c) == 4 else c + (255,)
    return img


def outline(img, color=OUTLINE):
    w, h = img.size
    src = img.copy().load()
    px = img.load()
    for y in range(h):
        for x in range(w):
            if src[x, y][3] != 0:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and src[nx, ny][3] != 0 and src[nx, ny] != color:
                    px[x, y] = color
                    break
    return img


def put(img, x, y, c):
    if 0 <= x < img.width and 0 <= y < img.height:
        img.load()[x, y] = c if len(c) == 4 else c + (255,)


def rect(img, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            put(img, x, y, c)


def line(img, x0, y0, x1, y1, c):
    dx, sx = abs(x1 - x0), 1 if x0 < x1 else -1
    dy, sy = -abs(y1 - y0), 1 if y0 < y1 else -1
    err = dx + dy
    while True:
        put(img, x0, y0, c)
        if x0 == x1 and y0 == y1:
            break
        e2 = 2 * err
        if e2 >= dy:
            err += dy
            x0 += sx
        if e2 <= dx:
            err += dx
            y0 += sy


def up2(img):
    return img.resize((img.width * 2, img.height * 2), Image.NEAREST)


def strip(frames):
    w, h = frames[0].size
    out = Image.new("RGBA", (w * len(frames), h), CLEAR)
    for i, f in enumerate(frames):
        out.paste(f, (i * w, 0))
    return out


def mirror(img):
    return img.transpose(Image.FLIP_LEFT_RIGHT)


def recolor(img, mapping):
    out = img.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            c = px[x, y]
            if c[:3] in mapping:
                px[x, y] = mapping[c[:3]] + (c[3],)
    return out


def save(img, name):
    img.save(os.path.join(OUT, name + ".png"))


# -----------------------------------------------------------------------------
# Chevalier (même silhouette que l'original : heaume carré, visière, 2 jambes)
# -----------------------------------------------------------------------------
KNIGHT_PAL = {
    "H": (214, 214, 226), "h": (160, 160, 176), "s": (108, 108, 128), "S": (84, 84, 102),
    "v": (38, 38, 54), "E": (130, 210, 255), "m": (138, 138, 156), "b": (120, 74, 40),
    "B": (232, 190, 70), "d": (70, 60, 74), "p": (200, 40, 52), "P": (250, 110, 110),
}
KNIGHT_BASE = [
    "................",
    ".........pp.....",
    "........pPp.....",
    ".....HHHHHHS....",
    "....HHhhhhhhS...",
    "....Hhhhhhhhs...",
    "....vvvvvvvvs...",
    "....vvvvEvvEs...",
    "....hhhhhhhhs...",
    "....mmmmmmmms...",
    "....bbbbBbbbs...",
]
KNIGHT_LEGS = {
    "A": ["....mmmmmmmms...", "....mmms.mmms...", "....mmms.mmms...", "....ddd..ddd....", "................"],
    "B": ["....mmmmmmmms...", "....mmms.mmms...", "....ddd..mmms...", ".........ddd....", "................"],
    "C": ["....mmmmmmmms...", "....mmms.mmms...", "....mmms.ddd....", "....ddd.........", "................"],
}


def knight_frames(pal):
    frames = []
    for k in ("A", "B", "A", "C"):
        frames.append(up2(outline(from_ascii(KNIGHT_BASE + KNIGHT_LEGS[k], pal))))
    return frames


# -----------------------------------------------------------------------------
# Squelette
# -----------------------------------------------------------------------------
SKEL_PAL = {"W": (236, 230, 210), "g": (172, 166, 150), "e": (34, 22, 34), "R": (230, 50, 50),
            "n": (64, 52, 64), "t": (96, 84, 84), "r": (184, 178, 160)}
SKEL_TOP = [
    "................",
    "................",
    ".....WWWWWW.....",
    "....WWWWWWWWg...",
    "....WWWWWWWWg...",
    "....WeeWWeeWg...",
    "....WeRWWeRWg...",
    "....WWWWnWWWg...",
    ".....WtWtWtg....",
    "......WWWW......",
    ".....rWWWWr.....",
    "......rWWr......",
    ".....WrWWrW.....",
]
SKEL_LEGS = {
    "A": ["......W..W......", ".....WW..WW.....", "................"],
    "B": [".....W....W.....", ".....W....W.....", "................"],
}

# -----------------------------------------------------------------------------
# Slime, chauve-souris
# -----------------------------------------------------------------------------
SLIME_A = ["................"] * 6 + [
    "......GGGG......",
    "....GGggggGG....",
    "...GgHHgggggs...",
    "..GgHggggggggs..",
    "..ggggegggegggs.",
    "..ggggggggggggs.",
    "..sggggggggggss.",
    "...ssssssssss...",
    "................",
    "................",
]
SLIME_B = ["................"] * 7 + [
    ".....GGGGGG.....",
    "...GGgHHggggG...",
    "..GgHgggggggggs.",
    ".ggggegggeggggs.",
    ".gggggggggggggs.",
    ".sgggggggggggss.",
    "..sssssssssssss.",
    "................",
    "................",
]
SLIME_PAL = {"g": (92, 204, 104), "G": (152, 236, 142), "H": (232, 255, 232), "s": (48, 128, 70), "e": (20, 40, 26)}
SLIME_GOLD = {"g": (236, 196, 70), "G": (255, 232, 140), "H": (255, 255, 230), "s": (170, 120, 30), "e": (60, 30, 10)}

BAT_A = [
    "................",
    "................",
    "................",
    ".w............w.",
    ".ww...b..b...ww.",
    ".www..bbbb..www.",
    "..wwwbbbbbbwww..",
    "...wwbRbbRbww...",
    "....wbbbbbbw....",
    "......bffb......",
    ".......bb.......",
    "................",
    "................",
    "................",
    "................",
    "................",
]
BAT_B = [
    "................",
    "................",
    "................",
    "................",
    "......b..b......",
    "......bbbb......",
    "....wbbbbbbw....",
    "..wwwbRbbRbwww..",
    ".wwwwbbbbbbwwww.",
    ".www..bffb..www.",
    ".ww....bb....ww.",
    ".w............w.",
    "................",
    "................",
    "................",
    "................",
]
BAT_PAL = {"b": (84, 48, 104), "w": (128, 74, 158), "R": (255, 70, 70), "f": (240, 240, 240)}

# -----------------------------------------------------------------------------
# Objets
# -----------------------------------------------------------------------------
POT = ["................"] * 3 + [
    "......rrrr......",
    ".......mm.......",
    "......mmmm......",
    ".....mmmmhm.....",
    "....mmmmmhhm....",
    "....mmmmmmhm....",
    "....dddddddd....",
    "....mmmmmmmm....",
    "....smmmmmmm....",
    ".....smmmmm.....",
    "......ssss......",
    "................",
    "................",
]
POT_CLAY = {"r": (150, 80, 46), "m": (184, 104, 62), "h": (230, 160, 110), "d": (120, 60, 34), "s": (136, 72, 40)}
POT_BLUE = {"r": (80, 76, 120), "m": (116, 110, 160), "h": (176, 172, 220), "d": (220, 190, 90), "s": (84, 80, 124)}

KEY = ["................"] * 4 + [
    "..yyy...........",
    ".yYYYy..........",
    ".yY.YyyyyyyyyY..",
    ".yYYYyYYYYYyYy..",
    "..yyy......y.y..",
    "................",
] + ["................"] * 6
KEY_PAL = {"y": (214, 160, 40), "Y": (255, 222, 100)}

POTION = [
    "................",
    "................",
    ".......cc.......",
    ".......gg.......",
    ".......gg.......",
    "......gRRg......",
    ".....gRRRRg.....",
    "....gRRWRRRg....",
    "....gRWRRRRg....",
    "....gRRRRRRg....",
    "....gRRRRRDg....",
    ".....gRRRDg.....",
    "......gggg......",
    "................",
    "................",
    "................",
]
POTION_PAL = {"c": (150, 96, 52), "g": (206, 214, 236), "R": (232, 44, 76), "W": (255, 210, 220), "D": (160, 20, 50)}

BOMB = [
    "................",
    "................",
    "..........ss....",
    ".........sYs....",
    "........ff......",
    ".......ff.......",
    ".....BBBB.......",
    "....BBBBBB......",
    "...BBhBBBBB.....",
    "...BhBBBBBB.....",
    "...BBBBBBBB.....",
    "...BBBBBBDB.....",
    "....BBBBDB......",
    ".....BBBB.......",
    "................",
    "................",
]
BOMB_PAL = {"s": (255, 150, 40), "Y": (255, 240, 140), "f": (176, 136, 84), "B": (52, 52, 70), "h": (150, 150, 176), "D": (32, 32, 44)}


def crate():
    img = new()
    dark, wood, light, nail = (92, 58, 32), (152, 100, 54), (194, 134, 76), (206, 196, 176)
    rect(img, 2, 3, 13, 14, dark)
    rect(img, 3, 4, 12, 13, wood)
    rect(img, 3, 4, 12, 4, light)
    rect(img, 3, 8, 12, 8, dark)
    rect(img, 3, 9, 12, 9, light)
    line(img, 3, 13, 12, 4, dark)
    line(img, 4, 13, 12, 5, (172, 116, 64))
    for x, y in ((3, 5), (12, 5), (3, 12), (12, 12)):
        put(img, x, y, nail)
    return up2(outline(img))


def chest(opened, gold):
    img = new()
    wood = (204, 160, 44) if gold else (134, 82, 42)
    woodL = (246, 206, 92) if gold else (170, 108, 58)
    woodD = (150, 112, 26) if gold else (94, 56, 28)
    trim = (255, 246, 190) if gold else (214, 172, 64)
    inner = (30, 18, 12)
    if not opened:
        rect(img, 2, 5, 13, 13, wood)
        rect(img, 2, 5, 13, 7, woodL)
        rect(img, 2, 5, 13, 5, trim)
        rect(img, 2, 8, 13, 8, woodD)
        rect(img, 2, 13, 13, 13, woodD)
        rect(img, 2, 5, 2, 13, trim)
        rect(img, 13, 5, 13, 13, trim)
        rect(img, 7, 7, 8, 10, trim)
        put(img, 7, 9, inner)
        put(img, 8, 9, inner)
    else:
        rect(img, 2, 2, 13, 6, woodD)
        rect(img, 3, 3, 12, 5, wood)
        rect(img, 2, 2, 13, 2, trim)
        rect(img, 2, 8, 13, 13, wood)
        rect(img, 3, 7, 12, 8, inner)
        put(img, 5, 8, (255, 220, 90))
        put(img, 9, 8, (255, 220, 90))
        put(img, 7, 7, (255, 250, 200))
        rect(img, 2, 13, 13, 13, woodD)
        rect(img, 2, 7, 2, 13, trim)
        rect(img, 13, 7, 13, 13, trim)
    return up2(outline(img))


def door():
    img = Image.new("RGBA", (16, 16), (10, 8, 14, 190))
    iron, hi, dark = (86, 86, 100), (156, 156, 172), (48, 48, 58)
    for bx in (1, 4, 7, 10, 13):
        rect(img, bx, 0, bx + 1, 13, iron)
        rect(img, bx, 0, bx, 13, hi)
        put(img, bx, 14, iron)
        put(img, bx + 1, 14, dark)
        put(img, bx, 15, hi)
    for by in (3, 9):
        rect(img, 0, by, 15, by + 1, iron)
        rect(img, 0, by, 15, by, hi)
        for bx in (1, 4, 7, 10, 13):
            put(img, bx + 1, by + 1, dark)
    return up2(img)


def stairs():
    img = Image.new("RGBA", (16, 16), (8, 6, 12, 255))
    for i in range(5):
        c = 120 - i * 22
        y = 1 + i * 3
        rect(img, 1 + i, y, 14 - i, y + 1, (c, c - 4, c + 10))
        rect(img, 1 + i, y, 14 - i, y, (c + 30, c + 26, c + 40))
    rect(img, 0, 0, 0, 15, (40, 36, 50))
    rect(img, 15, 0, 15, 15, (40, 36, 50))
    return up2(img)


def wall_tops():
    random.seed(7)
    frames = []
    for v in range(4):
        img = Image.new("RGBA", (16, 16), (150, 150, 150, 255))
        rows = [(0, 5), (6, 10), (11, 15)]
        for ri, (y0, y1) in enumerate(rows):
            off = (ri * 5 + v * 3) % 8
            x = -off
            while x < 16:
                w = random.choice((5, 6, 7, 8))
                shade = random.randint(175, 235)
                rect(img, max(0, x), y0, min(15, x + w - 2), y1 - 1, (shade, shade, shade))
                rect(img, max(0, x), y0, min(15, x + w - 2), y0, (min(255, shade + 20),) * 3)
                x += w
        for _ in range(3):
            put(img, random.randint(0, 15), random.randint(0, 15), (130, 130, 130))
        frames.append(up2(img))
    return strip(frames)


def wall_decor():
    # 0 mousse, 1 fissure, 2 bannière (grise, teintée par biome), 3 chaînes
    random.seed(11)
    moss = new()
    for x in range(16):
        if random.random() < 0.8:
            h = random.choice((1, 1, 2, 3, 4, 6))
            for y in range(h):
                put(moss, x, y, (70 + random.randint(0, 40), 130 + random.randint(0, 40), 60, 255))
    crack = new()
    pts = [(8, 1), (7, 4), (9, 7), (8, 10), (6, 13)]
    for a, b in zip(pts, pts[1:]):
        line(crack, a[0], a[1], b[0], b[1], (26, 20, 30))
    line(crack, 9, 7, 12, 9, (26, 20, 30))
    banner = new()
    rect(banner, 4, 1, 11, 1, (120, 120, 120))
    rect(banner, 5, 2, 10, 11, (210, 210, 210))
    rect(banner, 5, 2, 5, 11, (170, 170, 170))
    rect(banner, 10, 2, 10, 11, (160, 160, 160))
    for x in range(5, 11):
        put(banner, x, 12 if x not in (7, 8) else 13, (190, 190, 190))
    rect(banner, 7, 5, 8, 8, (255, 255, 255))
    put(banner, 6, 6, (255, 255, 255))
    put(banner, 9, 6, (255, 255, 255))
    outline(banner)
    chains = new()
    for cx in (4, 11):
        for y in range(0, 12, 2):
            put(chains, cx, y, (120, 120, 132))
            put(chains, cx, y + 1, (80, 80, 92))
        rect(chains, cx - 1, 12, cx + 1, 13, (110, 110, 124))
    return strip([up2(moss), up2(crack), up2(banner), up2(outline(chains))])


def coin_frames():
    frames = []
    for w in (4, 3, 1, 3):
        img = new()
        cx = 8
        for y in range(4, 12):
            dy = abs(y - 7.5) / 4.0
            half = max(0.5, w * (1 - dy * dy) ** 0.5)
            for x in range(16):
                if abs(x + 0.5 - cx) <= half:
                    put(img, x, y, (246, 200, 60))
        if w >= 3:
            for y in range(5, 11):
                put(img, cx - 1, y, (255, 246, 180))
            for y in range(6, 10):
                put(img, cx + 1, y, (200, 146, 30))
        frames.append(up2(outline(img, (120, 76, 10, 255))))
    return strip(frames)


def weapon_icons(hammer_src):
    blade, bladeD, gold, wood = (226, 230, 240), (150, 156, 176), (232, 186, 60), (130, 84, 46)
    # épée
    sword = new()
    line(sword, 5, 10, 14, 1, blade)
    line(sword, 6, 10, 14, 2, bladeD)
    line(sword, 3, 8, 7, 12, gold)
    line(sword, 2, 13, 4, 11, wood)
    put(sword, 1, 14, gold)
    # dagues croisées
    dag = new()
    line(dag, 4, 11, 10, 5, blade)
    line(dag, 5, 11, 10, 6, bladeD)
    line(dag, 3, 9, 6, 12, gold)
    line(dag, 1, 14, 3, 12, wood)
    line(dag, 11, 11, 5, 5, blade)
    line(dag, 10, 11, 5, 6, bladeD)
    line(dag, 12, 9, 9, 12, gold)
    line(dag, 14, 14, 12, 12, wood)
    # lance
    spear = new()
    line(spear, 1, 14, 10, 5, wood)
    line(spear, 2, 14, 10, 6, (100, 62, 32))
    for (x0, y0, x1, y1) in ((10, 4, 14, 0), (11, 5, 15, 1), (9, 4, 13, 1), (11, 6, 14, 3)):
        line(spear, x0, y0, x1, y1, blade)
    line(spear, 10, 5, 14, 1, bladeD)
    put(spear, 9, 7, (200, 40, 50))
    put(spear, 8, 7, (200, 40, 50))
    # hache
    axe = new()
    line(axe, 2, 14, 11, 5, wood)
    line(axe, 3, 14, 11, 6, (100, 62, 32))
    for y in range(0, 9):
        for x in range(8, 16):
            dx, dy = x - 12, y - 4
            if dx * dx + dy * dy <= 14 and (x + y) >= 13:
                put(axe, x, y, blade if (x + y) > 15 else bladeD)
    line(axe, 13, 1, 15, 5, (255, 255, 255))
    # arc
    bow = new()
    import math
    pts = []
    for i in range(0, 21):
        a = math.radians(-85 + i * 4)
        pts.append((round(2 + 11.5 * math.cos(a)), round(13 + 11.5 * math.sin(a))))
    for a, b in zip(pts, pts[1:]):
        line(bow, a[0], a[1], b[0], b[1], wood)
    line(bow, pts[0][0], pts[0][1], pts[-1][0], pts[-1][1], (230, 230, 220))
    line(bow, 4, 11, 12, 3, (200, 200, 200))
    put(bow, 13, 2, blade)
    put(bow, 12, 2, blade)
    put(bow, 13, 3, blade)
    # marteau : asset d'origine nettoyé
    hammer = hammer_src.resize((16, 16), Image.NEAREST)
    hpx = hammer.load()
    for y in range(16):
        for x in range(16):
            c = hpx[x, y]
            hpx[x, y] = (c[0], c[1], c[2], 255) if c[3] >= 100 else CLEAR
    icons = [sword, dag, spear, axe, hammer, bow]
    return strip([up2(outline(i)) for i in icons])


def pedestal():
    img = new()
    rect(img, 3, 10, 12, 14, (96, 88, 110))
    rect(img, 2, 9, 13, 10, (140, 132, 156))
    rect(img, 4, 15, 11, 15, (70, 64, 82))
    rect(img, 3, 12, 12, 12, (80, 74, 94))
    return up2(outline(img))


def main():
    os.makedirs(OUT, exist_ok=True)
    save(strip(knight_frames(KNIGHT_PAL)), "knight")
    hurt = {k: v for k, v in KNIGHT_PAL.items()}
    hurt.update({"H": (255, 200, 200), "h": (236, 130, 130), "m": (220, 110, 110), "s": (170, 70, 80), "S": (140, 50, 60)})
    save(strip(knight_frames(hurt)), "knight_hurt")
    save(strip([up2(outline(from_ascii(SKEL_TOP + SKEL_LEGS[k], SKEL_PAL))) for k in ("A", "B")]), "skeleton")
    save(strip([up2(outline(from_ascii(SLIME_A, SLIME_PAL))), up2(outline(from_ascii(SLIME_B, SLIME_PAL)))]), "slime")
    save(strip([up2(outline(from_ascii(SLIME_A, SLIME_GOLD))), up2(outline(from_ascii(SLIME_B, SLIME_GOLD)))]), "slime_gold")
    save(strip([up2(outline(from_ascii(BAT_A, BAT_PAL))), up2(outline(from_ascii(BAT_B, BAT_PAL)))]), "bat")
    save(strip([up2(outline(from_ascii(POT, POT_CLAY))), up2(outline(from_ascii(POT, POT_BLUE)))]), "pot")
    save(crate(), "crate")
    save(strip([chest(False, False), chest(True, False), chest(False, True), chest(True, True)]), "chest")
    save(door(), "door")
    save(stairs(), "stairs")
    save(wall_tops(), "wall_top")
    save(wall_decor(), "wall_decor")
    save(coin_frames(), "coin")
    save(up2(outline(from_ascii(KEY, KEY_PAL))), "key")
    save(up2(outline(from_ascii(POTION, POTION_PAL))), "potion")
    save(up2(outline(from_ascii(BOMB, BOMB_PAL))), "bomb")
    save(pedestal(), "pedestal")
    save(weapon_icons(Image.open(os.path.join(ROOT, "assets", "tool.png")).convert("RGBA")), "weapons")
    print("textures generees dans", OUT)


if __name__ == "__main__":
    main()
