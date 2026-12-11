#!/usr/bin/env python3
"""build_skins.py - AKIBA (MPC) touch UI -> ../skins/   (neon Tokyo night)

  F1 PLAY     8 slot tiles (FX, ON, activity), XY pad, MACRO, ANIMATE / RANDOMIZE / NEW RACK / DICE SEQ / CLEAR MOD,
              master MIX / GLUE / TONE / OUT, live source meters
  F2 RACK 1-4 / RACK 5-8   each slot: FX (knob), ON, A-D knobs with live labels, TARGET A-D, MIX, GAIN
  F3 SEQ      the 8 x 16 FX sequencer grid (tap to gate each slot per step), playhead, ON, LENGTH, RATE, SWING, DICE
  F4 MATRIX   8 sources x 8 slots depth grid, per-slot TARGET, source meters, ANIMATE / CLEAR
  F5 LFO 1 / LFO 2 / GEN / RANDOM / ENV / MASTER     F6 SLOT 1-8

All artwork is original and drawn here from code.
Usage (after a native build so build/params.json exists):
    python3 skin/build_skins.py --sdk /path/to/mpc-plugin-builder-sdk [--preview play.png]
"""
import argparse
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import neonkit as nk  # noqa: E402

W, H = nk.W, nk.H
FONTS = "/usr/share/fonts/truetype/google-fonts/ofl"
CJK = "/usr/share/fonts/opentype/noto/NotoSansCJK-Black.ttc"
NIGHT = (8, 5, 22)
PINK = (255, 46, 151)
CYAN = (0, 234, 255)
VIOLET = (157, 78, 255)
YELLOW = (255, 230, 0)
LIME = (120, 255, 120)
ORANGE = (255, 120, 40)
WHITE = (245, 240, 255)
DIM = (150, 130, 190)
SLOT_COL = [PINK, CYAN, YELLOW, VIOLET, LIME, ORANGE, (255, 110, 200), (90, 160, 255)]
SRC = ["LFO 1", "LFO 2", "GEN", "RANDOM", "ENV", "PAD X", "PAD Y", "MACRO"]
SRC_COL = [CYAN, (0, 180, 255), PINK, VIOLET, LIME, YELLOW, ORANGE, (255, 110, 200)]

PAGES = [
    ("LFO 1", ["LFO 1 Shape", "LFO 1 Sync", "LFO 1 Rate"]),
    ("LFO 2", ["LFO 2 Shape", "LFO 2 Sync", "LFO 2 Rate"]),
    ("GEN", ["GEN Rate", "GEN Length", "GEN Fill", "GEN Smooth", "GEN Seed"]),
    ("RANDOM", ["RANDOM Rate", "RANDOM Smooth"]),
    ("ENV", ["ENV Gain", "ENV Attack", "ENV Release"]),
    ("MASTER", ["Preset", "Routing", "Master Mix", "Glue", "Tone", "Limiter", "Output", "Pad X", "Pad Y", "Macro",
                "Seq On", "Seq Length", "Seq Rate", "Swing"]),
] + [("SLOT %d" % n, ["S%d %s" % (n, f) for f in ("FX", "On", "A", "B", "C", "D", "Mix", "Gain", "Target")]) for n in range(1, 9)]
FN = {"LFO 1": (4, 0), "LFO 2": (4, 1), "GEN": (4, 2), "RANDOM": (4, 3), "ENV": (4, 4), "MASTER": (4, 5)}
FN.update({"SLOT %d" % n: (5, n - 1) for n in range(1, 9)})
DYNAMIC = {"LFO 1 Rate", "LFO 2 Rate"} | {"S%d %s" % (n, c) for n in range(1, 9) for c in "ABCD"}
BIPOLAR = tuple(["Tone"] + ["%s>S%d" % (s, n) for s in SRC for n in range(1, 9)])
THEME = {"kit": "mpc-red", "accent": "ffff2e97", "background": "ff080516", "text": "fff5f0ff", "muted": "ff9682be"}


def font(kind, size):
    from PIL import ImageFont
    if kind == "cjk":
        return ImageFont.truetype(CJK, size, index=0)   # index 0 = JP in the Noto CJK collection
    files = {"anton": "anton/Anton-Regular.ttf", "black": "archivoblack/ArchivoBlack-Regular.ttf", "mono": "anonymouspro/AnonymousPro-Bold.ttf"}
    p = os.path.join(FONTS, files[kind])
    return ImageFont.truetype(p, size) if os.path.exists(p) else nk.font(size, "display")


def cjk_index():
    """Find the Japanese face in the Noto CJK collection."""
    from PIL import ImageFont
    for i in range(10):
        try:
            f = ImageFont.truetype(CJK, 20, index=i)
            if "JP" in " ".join(f.getname()):
                return i
        except Exception:
            break
    return 0


JP = None


def jfont(size):
    from PIL import ImageFont
    global JP
    if JP is None:
        JP = cjk_index()
    return ImageFont.truetype(CJK, size, index=JP)


# ---------------------------------------------------------------- the city
def neon_text(im, xy, s, f, col, anchor="la", glow_r=8, strength=1.6, vertical=False):
    from PIL import Image, ImageDraw
    lay = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    if vertical:
        x, y = xy
        for ch in s:
            d.text((x, y), ch, font=f, fill=col + (255,), anchor="mt")
            y += f.size * 1.05
    else:
        d.text(xy, s, font=f, fill=col + (255,), anchor=anchor)
    im.alpha_composite(nk.glow(lay, glow_r, strength))
    core = Image.new("RGBA", im.size, (0, 0, 0, 0))
    dc = ImageDraw.Draw(core)
    if vertical:
        x, y = xy
        for ch in s:
            dc.text((x, y), ch, font=f, fill=(255, 255, 255, 150), anchor="mt")
            y += f.size * 1.05
    else:
        dc.text(xy, s, font=f, fill=(255, 255, 255, 120), anchor=anchor)
    im.alpha_composite(core)


def city(seed=11, horizon=0.62):
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter
    rnd = random.Random(seed)
    hy = int(H * horizon)
    # sky
    yy = np.linspace(0, 1, H)[:, None]
    top, mid, low = np.array((10, 4, 30)), np.array((46, 10, 72)), np.array((150, 20, 110))
    t1 = np.clip(yy / horizon, 0, 1)
    sky = top * (1 - t1) + mid * t1
    near = np.clip((yy - horizon * 0.75) / (horizon * 0.25), 0, 1) * (yy < horizon)
    sky = sky * (1 - near * 0.6) + low * near * 0.6
    arr = np.repeat(sky[:, None, :], W, axis=1)
    im = Image.fromarray(np.dstack([arr, np.full((H, W, 1), 255)]).astype(np.uint8), "RGBA")
    # haze glow over the horizon
    hz = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(hz).ellipse((-200, hy - 140, W + 200, hy + 90), fill=PINK + (70,))
    im.alpha_composite(hz.filter(ImageFilter.GaussianBlur(60)))
    # stars
    d = ImageDraw.Draw(im)
    for _ in range(140):
        x, y = rnd.random() * W, rnd.random() * hy * 0.7
        a = rnd.randint(40, 160)
        d.point((x, y), fill=(255, 255, 255, a))
    # lattice tower (generic) on the far skyline
    tw = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    td = ImageDraw.Draw(tw)
    tx, tb, th = 905, hy, 300
    for k in range(18):
        y0 = tb - k * th / 18
        w0 = 40 * (1 - k / 18) ** 1.4 + 2
        y1 = tb - (k + 1) * th / 18
        w1 = 40 * (1 - (k + 1) / 18) ** 1.4 + 2
        td.line((tx - w0, y0, tx - w1, y1), fill=ORANGE + (220,), width=2)
        td.line((tx + w0, y0, tx + w1, y1), fill=ORANGE + (220,), width=2)
        td.line((tx - w0, y0, tx + w1, y1), fill=ORANGE + (120,), width=1)
        td.line((tx + w0, y0, tx - w1, y1), fill=ORANGE + (120,), width=1)
    td.line((tx, tb - th, tx, tb - th - 40), fill=(255, 60, 60, 255), width=2)
    im.alpha_composite(nk.glow(tw, 5, 1.0))
    # three layers of buildings with lit windows
    for layer, (shade, hmin, hmax, wmin, wmax, lit) in enumerate([((28, 14, 52), 80, 200, 40, 90, 0.10), ((18, 9, 36), 120, 280, 50, 120, 0.16),
                                                                    ((9, 5, 20), 60, 230, 70, 160, 0.22)]):
        x = -20
        lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ld = ImageDraw.Draw(lay)
        while x < W + 20:
            bw = rnd.randint(wmin, wmax)
            bh = rnd.randint(hmin, hmax) + layer * 10
            top_y = hy + layer * 14 - bh
            ld.rectangle((x, top_y, x + bw, hy + 80), fill=shade + (255,))
            if rnd.random() < 0.3:
                ld.rectangle((x + bw * 0.3, top_y - 18, x + bw * 0.4, top_y), fill=shade + (255,))
                ld.line((x + bw * 0.35, top_y - 18, x + bw * 0.35, top_y - 38), fill=(255, 40, 60, 255), width=1)
            for wy in range(int(top_y) + 8, hy + layer * 14 - 6, 9):
                for wx in range(int(x) + 5, int(x + bw) - 5, 8):
                    if rnd.random() < lit:
                        c = rnd.choice([(255, 220, 140), CYAN, (255, 180, 220), (200, 210, 255)])
                        ld.rectangle((wx, wy, wx + 3, wy + 4), fill=c + (rnd.randint(110, 230),))
            x += bw + rnd.randint(-6, 10)
        im.alpha_composite(lay)
    # neon signage (original words): sound, night, electric, AKIBA, neon, Tokyo
    signs = [(70, hy - 210, "音楽", PINK, 40, True), (190, hy - 170, "夜", CYAN, 54, True), (1090, hy - 230, "電気街", YELLOW, 34, True),
             (1210, hy - 200, "ネオン", PINK, 30, True), (430, hy - 120, "アキバ", CYAN, 34, False), (650, hy - 100, "東京", VIOLET, 36, False)]
    for x, y, s, col, size, vert in signs:
        f = jfont(size)
        board = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        bd = ImageDraw.Draw(board)
        if vert:
            bd.rounded_rectangle((x - size * 0.7, y - 10, x + size * 0.7, y + len(s) * size * 1.05 + 10), 6, fill=(12, 6, 26, 230), outline=col + (200,), width=2)
        else:
            tw2 = f.getlength(s)
            bd.rounded_rectangle((x - 14, y - 8, x + tw2 + 14, y + size + 12), 6, fill=(12, 6, 26, 230), outline=col + (200,), width=2)
        im.alpha_composite(board)
        neon_text(im, (x, y) if vert else (x, y), s, f, col, vertical=vert, glow_r=10, strength=1.8)
    # wet street: mirrored, blurred reflection + rain
    refl = im.crop((0, hy - (H - hy), W, hy)).transpose(Image.FLIP_TOP_BOTTOM).filter(ImageFilter.GaussianBlur(5))
    street = Image.new("RGBA", (W, H - hy), (6, 3, 14, 255))
    refl.putalpha(110)
    street.alpha_composite(refl.resize((W, H - hy)))
    sd = ImageDraw.Draw(street)
    for k in range(0, W, 2):          # ripples
        if rnd.random() < 0.08:
            y = rnd.randint(4, H - hy - 4)
            sd.line((k, y, k + rnd.randint(10, 40), y), fill=(255, 255, 255, 25))
    for i in range(10):               # perspective lane lines
        x0 = W / 2 + (i - 4.5) * 160
        sd.line((W / 2 + (i - 4.5) * 12, 0, x0 * 1.6 - W * 0.3, H - hy), fill=PINK + (40,), width=1)
    im.paste(street, (0, hy))
    rain = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rain)
    for _ in range(420):
        x, y, l = rnd.random() * W, rnd.random() * H, rnd.uniform(10, 26)
        rd.line((x, y, x - l * 0.25, y + l), fill=(200, 220, 255, rnd.randint(20, 55)), width=1)
    im.alpha_composite(rain)
    nk.vignette(im, 160)
    return im


def glass(im, box, edge, fill=(10, 6, 24, 205), r=14, w=2):
    from PIL import Image, ImageDraw
    lay = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(lay).rounded_rectangle(box, r, fill=fill, outline=edge + (230,), width=w)
    edge_l = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(edge_l).rounded_rectangle(box, r, outline=edge + (255,), width=w)
    im.alpha_composite(lay)
    im.alpha_composite(nk.glow(edge_l, 6, 0.9))


def cap(im, xy, s, size=12, col=DIM, anchor="la", kind="black"):
    from PIL import ImageDraw
    ImageDraw.Draw(im).text(xy, s, font=font(kind, size), fill=col + (255,), anchor=anchor)


def pill(out, name, w, h, col, text, on, size=14, solid=True):
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle((3, 3, w - 4, h - 4), 10, fill=col + (255,))
        d.text((w / 2, h / 2), text, font=font("black", size), fill=NIGHT + (255,), anchor="mm")
        im = nk.glow(im, 6, 1.1)
    else:
        d.rounded_rectangle((3, 3, w - 4, h - 4), 10, fill=(12, 7, 28, 225) if solid else (0, 0, 0, 0), outline=col + (200,), width=2)
        d.text((w / 2, h / 2), text, font=font("black", size), fill=col + (230,), anchor="mm")
    nk.save(im, out, name)


def header(bg, title_sub):
    from PIL import Image
    strip = Image.new("RGBA", (W, 58), NIGHT + (170,))
    bg.alpha_composite(strip, (0, 0))
    neon_text(bg, (18, 2), "AKIBA", font("anton", 44), PINK, glow_r=10, strength=2.0)
    neon_text(bg, (158, 8), "アキバ", jfont(20), CYAN, glow_r=6, strength=1.4)
    cap(bg, (160, 34), "BY ECHOSCAPE", 10, DIM)
    cap(bg, (W - 18, 22), title_sub, 14, YELLOW, anchor="ra")


def darker(seed, alpha=150):
    from PIL import Image
    im = city(seed)
    im.alpha_composite(Image.new("RGBA", (W, H), NIGHT + (alpha,)))
    return im


# ---------------------------------------------------------------- layout constants
TILE_X, TILE_Y, TILE_W, TILE_H = 16, 72, 250, 116
PAD_X, PAD_Y, PAD_S = 548, 70, 400
BTN_X = 968
COL_W = 312                      # rack columns
SEQ_X, SEQ_Y, CELL_W, CELL_H = 210, 92, 66, 56
MX_X, MX_Y, MCW, MCH = 214, 104, 130, 54


def tile(s):
    r, c = divmod(s, 2)
    return TILE_X + c * (TILE_W + 10), TILE_Y + r * (TILE_H + 8)


def make_images(out):
    from PIL import Image, ImageDraw
    widgets(out)

    def put(im, name, x, y):
        im.alpha_composite(Image.open(os.path.join(out, name)).convert("RGBA"), (int(x), int(y)))
    # PLAY
    bg = city(11)
    header(bg, "PLAY")
    for s in range(8):
        x, y = tile(s)
        glass(bg, (x, y, x + TILE_W, y + TILE_H), SLOT_COL[s])
        cap(bg, (x + 12, y + 8), "SLOT %d" % (s + 1), 11, SLOT_COL[s])
    glass(bg, (PAD_X - 8, PAD_Y - 8, PAD_X + PAD_S + 8, PAD_Y + PAD_S + 8), CYAN, (6, 4, 20, 150))
    pad = Image.new("RGBA", (PAD_S, PAD_S), (0, 0, 0, 0))
    pd = ImageDraw.Draw(pad)
    for k in range(1, 8):
        pd.line((k * PAD_S / 8, 0, k * PAD_S / 8, PAD_S), fill=CYAN + (40 if k != 4 else 90,), width=1)
        pd.line((0, k * PAD_S / 8, PAD_S, k * PAD_S / 8), fill=PINK + (40 if k != 4 else 90,), width=1)
    bg.alpha_composite(nk.glow(pad, 3, 0.8), (PAD_X, PAD_Y))
    cap(bg, (PAD_X + PAD_S - 8, PAD_Y + PAD_S - 20), "PAD X  >", 12, CYAN, anchor="ra")
    cap(bg, (PAD_X + 10, PAD_Y + 8), "^  PAD Y", 12, PINK)
    glass(bg, (BTN_X - 8, 70, W - 12, 478), PINK)
    cap(bg, (BTN_X + 150, 78), "MACRO", 11, DIM, anchor="ma")
    glass(bg, (PAD_X - 8, 486, W - 12, 618), VIOLET)
    for k, t in enumerate(["MIX", "GLUE", "TONE", "OUT"]):
        cap(bg, (PAD_X + 40 + k * 92, 494), t, 10, DIM, anchor="ma")
    for q, n in enumerate(SRC):
        cap(bg, (PAD_X + 420 + q * 37, 600), n.replace("RANDOM", "RND").replace("MACRO", "MAC").replace("LFO ", "L"), 9, SRC_COL[q], anchor="ma")
    nk.save(bg, out, "bg_play.png")
    # RACK pages
    for half in range(2):
        bg = darker(12 + half, 160)
        header(bg, "RACK %d-%d" % (half * 4 + 1, half * 4 + 4))
        for c in range(4):
            s = half * 4 + c
            x = 12 + c * (COL_W + 4)
            glass(bg, (x, 66, x + COL_W - 4, 618), SLOT_COL[s])
            neon_text(bg, (x + 14, 72), "%d" % (s + 1), font("anton", 30), SLOT_COL[s], glow_r=6, strength=1.4)
            cap(bg, (x + 196, 520), "MIX", 10, DIM, anchor="ma")
            cap(bg, (x + 266, 520), "GAIN", 10, DIM, anchor="ma")
            cap(bg, (x + 14, 524), "MOD TARGET", 10, DIM)
            for k in range(4):
                put (bg, "tg%d_%d_off.png" % (s, k), x + 12 + k * 36, 540)
        nk.save(bg, out, "bg_rack_%d.png" % (half + 1))
    # SEQ
    bg = darker(14, 150)
    header(bg, "FX SEQUENCER")
    glass(bg, (12, 66, W - 12, SEQ_Y + 8 * CELL_H + 12), CYAN, (6, 4, 20, 190))
    for k in range(16):
        cap(bg, (SEQ_X + k * CELL_W + CELL_W / 2, 72), str(k + 1), 11, YELLOW if k % 4 == 0 else DIM, anchor="ma")
    for s in range(8):
        y = SEQ_Y + s * CELL_H
        cap(bg, (22, y + 8), "SLOT %d" % (s + 1), 10, SLOT_COL[s])
    glass(bg, (12, 560, W - 12, 620), PINK)
    for x, t in [(300, "LENGTH"), (500, "RATE"), (700, "SWING")]:
        cap(bg, (x, 566), t, 10, DIM)
    nk.save(bg, out, "bg_seq.png")
    # MATRIX
    bg = darker(15, 150)
    header(bg, "MOD MATRIX")
    glass(bg, (12, 66, W - 12, 618), VIOLET, (6, 4, 20, 190))
    for s in range(8):
        cap(bg, (MX_X + s * MCW + MCW / 2, 70), "SLOT %d" % (s + 1), 10, SLOT_COL[s], anchor="ma")
    for q, n in enumerate(SRC):
        cap(bg, (52, MX_Y + q * MCH + 18), n, 13, SRC_COL[q])
    cap(bg, (52, MX_Y + 8 * MCH + 14), "TARGET", 13, YELLOW)
    for s in range(8):
        for k in range(4):
            put (bg, "tgm%d_%d_off.png" % (s, k), MX_X + s * MCW + 4 + k * 30, MX_Y + 8 * MCH + 6)
    nk.save(bg, out, "bg_matrix.png")
    pg = darker(16, 175)
    neon_text(pg, (1090, 2), "AKIBA", font("anton", 34), PINK, glow_r=8, strength=1.6)
    nk.save(pg, out, "bg_pages.png")

def widgets(out):
    from PIL import Image, ImageDraw
    for s in range(8):
        pill(out, "on%d_on.png" % s, 64, 36, SLOT_COL[s], "ON", True, 13)
        pill(out, "on%d_off.png" % s, 64, 36, SLOT_COL[s], "OFF", False, 12)
        for f in range(1, 12):
            im = Image.new("RGBA", (TILE_W - 24, 10), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            w = int((TILE_W - 26) * f / 11)
            d.rounded_rectangle((1, 1, w, 8), 4, fill=SLOT_COL[s] + (255,))
            nk.save(nk.glow(im, 3, 1.0), out, "act%d_%02d.png" % (s, f))
        # sequencer cells
        on = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
        ImageDraw.Draw(on).rounded_rectangle((5, 6, CELL_W - 6, CELL_H - 7), 8, fill=SLOT_COL[s] + (255,))
        nk.save(nk.glow(on, 5, 1.0), out, "cell%d_on.png" % s)
        off = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
        ImageDraw.Draw(off).rounded_rectangle((5, 6, CELL_W - 6, CELL_H - 7), 8, fill=(14, 8, 30, 160), outline=SLOT_COL[s] + (110,), width=2)
        nk.save(off, out, "cell%d_off.png" % s)
        for k, t in enumerate("ABCD"):
            pill(out, "tg%d_%d_on.png" % (s, k), 34, 34, SLOT_COL[s], t, True, 14)
            pill(out, "tg%d_%d_off.png" % (s, k), 34, 34, SLOT_COL[s], t, False, 14)
            pill(out, "tgm%d_%d_on.png" % (s, k), 30, 30, SLOT_COL[s], t, True, 12)
            pill(out, "tgm%d_%d_off.png" % (s, k), 30, 30, SLOT_COL[s], t, False, 12)
    head = Image.new("RGBA", (CELL_W, CELL_H * 8 + 8), (0, 0, 0, 0))
    ImageDraw.Draw(head).rounded_rectangle((2, 0, CELL_W - 3, CELL_H * 8 + 7), 10, fill=WHITE + (40,), outline=YELLOW + (255,), width=2)
    nk.save(nk.glow(head, 6, 1.0), out, "seqhead.png")
    for name, col, text in [("animate", PINK, "ANIMATE"), ("random", CYAN, "RANDOMIZE"), ("newrack", YELLOW, "NEW RACK"),
                            ("diceseq", LIME, "DICE SEQ"), ("clearmod", VIOLET, "CLEAR MOD"), ("seqon", CYAN, "SEQ ON"), ("parallel", YELLOW, "PARALLEL")]:
        pill(out, name + "_on.png", 140, 52, col, text, True, 15)
        pill(out, name + "_off.png", 140, 52, col, text if name != "seqon" else "SEQ OFF", False, 15)
        pill(out, name + "_s_on.png", 120, 44, col, text, True, 13)
        pill(out, name + "_s_off.png", 120, 44, col, text if name not in ("seqon", "parallel") else ("SEQ OFF" if name == "seqon" else "SERIAL"), False, 13)
    nk.knob_strip(out, "knob_pink.png", 64, 80, [PINK, YELLOW])
    nk.knob_strip(out, "knob_cyan.png", 64, 80, [CYAN, VIOLET])
    nk.knob_strip(out, "knob_big.png", 64, 150, [PINK, CYAN])
    nk.knob_strip(out, "knob_small.png", 64, 64, [CYAN, PINK])
    nk.knob_strip(out, "knob_bi.png", 64, 52, [VIOLET, PINK], bipolar=True)
    nk.knob_strip(out, "knob_tone.png", 64, 64, [CYAN, ORANGE], bipolar=True)
    for s in range(8):
        nk.knob_strip(out, "knob_s%d.png" % s, 64, 74, [SLOT_COL[s], WHITE])
    for q in range(8):
        for f in range(1, 11):
            im = Image.new("RGBA", (24, 90), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            h = int(88 * f / 10)
            d.rounded_rectangle((3, 89 - h, 20, 89), 5, fill=SRC_COL[q] + (255,))
            nk.save(nk.glow(im, 3, 0.9), out, "src%d_%02d.png" % (q, f))
        for f in range(1, 11):
            im = Image.new("RGBA", (60, 12), (0, 0, 0, 0))
            ImageDraw.Draw(im).rounded_rectangle((1, 2, int(58 * f / 10), 10), 4, fill=SRC_COL[q] + (255,))
            nk.save(nk.glow(im, 2, 0.8), out, "hsrc%d_%02d.png" % (q, f))
    nk.xy_dot(out, "xydot.png", PINK, 64)
    for f in range(1, 16):
        im = Image.new("RGBA", (16, 100), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        h = int(100 * f / 15)
        for s in range(0, h, 6):
            c = CYAN if s < 65 else YELLOW if s < 85 else PINK
            d.rectangle((2, 100 - s - 4, 13, 100 - s), fill=c + (255,))
        nk.save(im, out, "meter%02d.png" % f)



# ---------------------------------------------------------------- tabs
def play(P):
    c = []
    c.append(nk.value("preset", P("Preset"), 420, 8, 520, 42, 22, WHITE))
    for s in range(8):
        x, y = tile(s)
        c.append(nk.value("fx %d" % s, P("S%d FX" % (s + 1)), x + 12, y + 30, TILE_W - 90, 40, 22, SLOT_COL[s], "left verticallyCentred"))
        c.append(nk.toggle("on %d" % s, P("S%d On" % (s + 1)), "on%d_on.png" % s, "on%d_off.png" % s, x + TILE_W - 74, y + 8, 64, 36))
        c += nk.film_strip("act %d" % s, "act%d_" % s, P("Vis Slot %d" % (s + 1)), 12, x + 12, y + 82, TILE_W - 24, 10, first=1)
    c.append(nk.xypad("pad", P("Pad X"), P("Pad Y"), "xydot.png", PAD_X, PAD_Y, PAD_S, PAD_S))
    c.append(nk.knob("macro", P("Macro"), "knob_big.png", 64, BTN_X + 75, 96, 150, 150))
    c.append(nk.value("macrov", P("Macro"), BTN_X + 75, 246, 150, 22, 14, WHITE))
    btns = [("animate", "Animate"), ("random", "Randomize"), ("newrack", "New Rack"), ("diceseq", "Dice Seq"), ("clearmod", "Clear Mod")]
    for k, (img, name) in enumerate(btns):
        x, y = BTN_X + (k % 2) * 148, 278 + (k // 2) * 62
        c.append(nk.toggle("b " + name, P(name), img + "_on.png", img + "_off.png", x, y, 140, 52))
    c.append(nk.toggle("routing", P("Routing"), "parallel_on.png", "parallel_off.png", BTN_X + 148, 402, 140, 52))
    for k, (name, img) in enumerate([("Master Mix", "knob_small.png"), ("Glue", "knob_small.png"), ("Tone", "knob_tone.png"), ("Output", "knob_small.png")]):
        x = PAD_X + 8 + k * 92
        c.append(nk.knob("m " + name, P(name), img, 64, x, 510, 64, 64))
        c.append(nk.value("mv " + name, P(name), x - 14, 578, 92, 20, 12, WHITE))
    for q in range(8):
        c += nk.film_strip("src %d" % q, "src%d_" % q, P("Vis Src %d" % (q + 1)), 11, PAD_X + 408 + q * 37, 504, 24, 90, first=1)
    c.append(nk.text("hint", "ANIMATE = COORDINATED MOTION   RANDOMIZE = NEW SETTINGS   NEW RACK = NEW EFFECTS", TILE_X, 594, 520, 22, 11, DIM))
    return c


def rack(half):
    def build(P):
        c = []
        for col in range(4):
            s = half * 4 + col
            x = 12 + col * (COL_W + 4)
            S = "S%d " % (s + 1)
            c.append(nk.value("fx %d" % s, P(S + "FX"), x + 54, 72, 170, 40, 20, SLOT_COL[s], "left verticallyCentred"))
            c.append(nk.toggle("on %d" % s, P(S + "On"), "on%d_on.png" % s, "on%d_off.png" % s, x + COL_W - 82, 74, 64, 36))
            c.append(nk.knob("fxk %d" % s, P(S + "FX"), "knob_s%d.png" % s, 64, x + 14, 120, 56, 56))
            c.append(nk.text("fxh %d" % s, "< TURN TO CHANGE FX", x + 78, 134, 210, 26, 11, DIM))
            for j, letter in enumerate("ABCD"):
                kx, ky = x + 14 + (j % 2) * 148, 190 + (j // 2) * 160
                c.append(nk.knob("k %d %d" % (s, j), P(S + letter), "knob_s%d.png" % s, 64, kx + 34, ky, 74, 74))
                c.append(nk.value("v %d %d" % (s, j), P(S + letter), kx - 4, ky + 80, 150, 40, 13, WHITE))
            for k in range(4):
                c.append(nk.button("tg %d %d" % (s, k), "tg%d_%d_on.png" % (s, k), "tg%d_%d_off.png" % (s, k), P(S + "Target"), k, 4,
                                   x + 12 + k * 36, 540, 34, 34))
            c.append(nk.knob("mix %d" % s, P(S + "Mix"), "knob_small.png", 64, x + 170, 536, 52, 52))
            c.append(nk.knob("gain %d" % s, P(S + "Gain"), "knob_small.png", 64, x + 240, 536, 52, 52))
            c.append(nk.value("mixv %d" % s, P(S + "Mix"), x + 156, 590, 80, 18, 11, WHITE))
            c.append(nk.value("gainv %d" % s, P(S + "Gain"), x + 226, 590, 80, 18, 11, WHITE))
        return c
    return build


def seq(P):
    c = []
    for s in range(8):
        c.append(nk.value("name %d" % s, P("S%d FX" % (s + 1)), 22, SEQ_Y + s * CELL_H + 22, 180, 28, 15, SLOT_COL[s], "left verticallyCentred"))
    c += nk.marker_strip("head", "seqhead.png", P("Vis Step"), 17, [(SEQ_X + k * CELL_W, SEQ_Y - 4, CELL_W, CELL_H * 8 + 8) for k in range(16)])
    for s in range(8):
        for k in range(16):
            c.append(nk.toggle("st %d %d" % (s, k), P("S%d Step %d" % (s + 1, k + 1)), "cell%d_on.png" % s, "cell%d_off.png" % s,
                               SEQ_X + k * CELL_W, SEQ_Y + s * CELL_H, CELL_W, CELL_H))
    c.append(nk.toggle("seqon", P("Seq On"), "seqon_s_on.png", "seqon_s_off.png", 24, 568, 120, 44))
    c.append(nk.value("len", P("Seq Length"), 360, 566, 110, 46, 20, WHITE, "left verticallyCentred"))
    c.append(nk.knob("lenk", P("Seq Length"), "knob_small.png", 64, 300, 576, 40, 40))
    c.append(nk.knob("ratek", P("Seq Rate"), "knob_small.png", 64, 500, 576, 40, 40))
    c.append(nk.value("rate", P("Seq Rate"), 550, 566, 110, 46, 20, WHITE, "left verticallyCentred"))
    c.append(nk.knob("swk", P("Swing"), "knob_small.png", 64, 700, 576, 40, 40))
    c.append(nk.value("sw", P("Swing"), 750, 566, 110, 46, 20, WHITE, "left verticallyCentred"))
    c.append(nk.toggle("dice", P("Dice Seq"), "diceseq_s_on.png", "diceseq_s_off.png", 1000, 568, 120, 44))
    c.append(nk.text("hint", "TAP = GATE", 1130, 576, 130, 28, 12, DIM))
    return c


def matrix(P):
    c = []
    for q in range(8):
        c += nk.film_strip("hs %d" % q, "hsrc%d_" % q, P("Vis Src %d" % (q + 1)), 11, 52, MX_Y + q * MCH + 38, 60, 12, first=1)
        for s in range(8):
            x = MX_X + s * MCW
            c.append(nk.knob("d %d %d" % (q, s), P("%s>S%d" % (SRC[q], s + 1)), "knob_bi.png", 64, x + 10, MX_Y + q * MCH + 1, 52, 52))
            c.append(nk.value("dv %d %d" % (q, s), P("%s>S%d" % (SRC[q], s + 1)), x + 62, MX_Y + q * MCH + 14, 64, 24, 12, WHITE, "left verticallyCentred"))
    for s in range(8):
        x = MX_X + s * MCW
        c.append(nk.value("hdr %d" % s, P("S%d FX" % (s + 1)), x, 84, MCW - 6, 20, 12, SLOT_COL[s]))
        for k in range(4):
            c.append(nk.button("tg %d %d" % (s, k), "tgm%d_%d_on.png" % (s, k), "tgm%d_%d_off.png" % (s, k), P("S%d Target" % (s + 1)), k, 4,
                               x + 4 + k * 30, MX_Y + 8 * MCH + 6, 30, 30))
    c.append(nk.toggle("anim", P("Animate"), "animate_s_on.png", "animate_s_off.png", 760, 7, 120, 44))
    c.append(nk.toggle("clr", P("Clear Mod"), "clearmod_s_on.png", "clearmod_s_off.png", 890, 7, 120, 44))
    return c


PLAYQ = ["Macro", "Pad X", "Pad Y", "Preset", "S1 A", "S2 A", "S3 A", "S4 A", "S5 A", "S6 A", "S7 A", "S8 A", "Master Mix", "Glue", "Tone", "Output"]


def rackq(half):
    return ["S%d %s" % (half * 4 + c + 1, k) for c in range(4) for k in "ABCD"]


SEQQ = ["Seq Length", "Seq Rate", "Swing", "Seq On"] + ["S%d Mix" % n for n in range(1, 9)] + ["Macro", "Pad X", "Pad Y", "Output"]
MATQ = ["LFO 1>S%d" % n for n in range(1, 9)] + ["LFO 2>S%d" % n for n in range(1, 9)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk", required=True)
    ap.add_argument("--basic", action="store_true")
    ap.add_argument("--out", default=None)
    ap.add_argument("--preview", default=None)
    ap.add_argument("--tab", default="PLAY")
    a = ap.parse_args()
    custom = [dict(name="PLAY", key=0, sub=0, build=play, qlinks=PLAYQ, bg="bg_play.png"),
              dict(name="RACK 1-4", key=1, sub=0, build=rack(0), qlinks=rackq(0), bg="bg_rack_1.png"),
              dict(name="RACK 5-8", key=1, sub=1, build=rack(1), qlinks=rackq(1), bg="bg_rack_2.png"),
              dict(name="SEQ", key=2, sub=0, build=seq, qlinks=SEQQ, bg="bg_seq.png"),
              dict(name="MATRIX", key=3, sub=0, build=matrix, qlinks=MATQ, bg="bg_matrix.png")]
    dest = nk.build(PROJECT, a.sdk, PAGES, FN, custom, THEME, make_images, DYNAMIC, BIPOLAR, out=a.out, basic=a.basic)
    if a.preview and not a.basic:
        for t in a.tab.split(","):
            nk.preview(dest, t, a.preview.replace(".png", "_%s.png" % t.replace(" ", "").replace("-", "")))


if __name__ == "__main__":
    main()
