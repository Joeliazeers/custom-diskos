#!/usr/bin/env python3
"""Draws the README mockups of the Stock theme (round 360 x 360 Disc screen).

Everything here is drawn from scratch with Pillow: generic tiles, glyphs and a
generated cover. No FiiO artwork or screenshots are used, so the output is safe
to publish. Run:  python3 tools/mockups/stock_mockups.py  (writes docs/assets/stock-theme/)
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "docs", "assets", "stock-theme")
S = 3            # supersampling factor
W = 360          # logical screen size
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONTB = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

WHITE, DIM, BLACK = (255, 255, 255), (160, 160, 170), (0, 0, 0)
PURPLE, TEAL, PINK, GREY = (176, 96, 232), (40, 200, 170), (255, 70, 110), (120, 128, 140)


def font(size, bold=False):
    return ImageFont.truetype(FONTB if bold else FONT, int(size * S))


def canvas():
    return Image.new("RGB", (W * S, W * S), BLACK)


def text(d, xy, s, size, fill=WHITE, bold=False, anchor="mm"):
    d.text((xy[0] * S, xy[1] * S), s, font=font(size, bold), fill=fill, anchor=anchor)


def circle_mask(size, inset=0):
    m = Image.new("L", (size, size), 0)
    ImageDraw.Draw(m).ellipse([inset, inset, size - inset - 1, size - inset - 1], fill=255)
    return m


def finish(img, bezel=True):
    """Downsample, crop to the round panel, optionally add a thin bezel ring."""
    img = img.resize((W * 2, W * 2), Image.LANCZOS)
    out = Image.new("RGBA", img.size, (0, 0, 0, 0))
    out.paste(img, (0, 0), circle_mask(img.size[0]))
    if bezel:
        ring = Image.new("RGBA", img.size, (0, 0, 0, 0))
        r = ImageDraw.Draw(ring)
        r.ellipse([0, 0, img.size[0] - 1, img.size[0] - 1], outline=(70, 74, 84, 255), width=4)
        out = Image.alpha_composite(out, ring)
    return out


def gradient(size, c1, c2, angle=135):
    base = Image.new("RGB", (size, size))
    px = base.load()
    a = math.radians(angle)
    dx, dy = math.cos(a), math.sin(a)
    for y in range(size):
        for x in range(size):
            t = ((x - size / 2) * dx + (y - size / 2) * dy) / size + 0.5
            t = min(1, max(0, t))
            px[x, y] = tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))
    return base


# ---------------------------------------------------------------- cover art
def make_cover(size=W * S):
    """A generated, asymmetric abstract cover (so rotation is visible)."""
    img = gradient(size, (24, 30, 96), (210, 52, 140), 120)
    d = ImageDraw.Draw(img, "RGBA")
    c = size / 2
    for i, r in enumerate((0.9, 0.7, 0.5, 0.3)):
        rr = r * size / 2
        d.ellipse([c - rr, c - rr, c + rr, c + rr], outline=(255, 255, 255, 40 + i * 12), width=int(size * 0.008))
    d.ellipse([c * 1.30, c * 0.52, c * 1.66, c * 0.88], fill=(255, 190, 90, 235))      # sun
    d.polygon([(c * 0.2, c * 1.75), (c * 0.75, c * 1.05), (c * 1.2, c * 1.75)], fill=(16, 20, 60, 230))
    d.polygon([(c * 0.8, c * 1.75), (c * 1.35, c * 1.2), (c * 1.8, c * 1.75)], fill=(30, 20, 80, 230))
    return img


COVER = make_cover()


def cover_screen(angle=0.0, dim=0.0):
    sq = COVER.rotate(-angle, resample=Image.BICUBIC)
    if dim:
        sq = Image.blend(sq, Image.new("RGB", sq.size, BLACK), dim)
    return sq


# ---------------------------------------------------------------- glyphs
def glyph(d, kind, cx, cy, s, fill=WHITE):
    cx, cy, s = cx * S, cy * S, s * S
    if kind == "play":
        d.polygon([(cx - s * .32, cy - s * .42), (cx - s * .32, cy + s * .42), (cx + s * .45, cy)], fill=fill)
    elif kind == "pause":
        for k in (-1, 1):
            d.rounded_rectangle([cx + k * s * .24 - s * .1, cy - s * .38, cx + k * s * .24 + s * .1, cy + s * .38], s * .04, fill=fill)
    elif kind in ("next", "prev"):
        k = 1 if kind == "next" else -1
        for off in (-.28, .12):
            d.polygon([(cx + k * (off) * s - k * s * .2, cy - s * .32), (cx + k * (off) * s - k * s * .2, cy + s * .32),
                       (cx + k * (off) * s + k * s * .3, cy)], fill=fill)
    elif kind == "note":
        d.ellipse([cx - s * .42, cy + s * .12, cx - s * .1, cy + s * .42], fill=fill)
        d.rectangle([cx - s * .14, cy - s * .42, cx - s * .06, cy + s * .28], fill=fill)
        d.polygon([(cx - s * .06, cy - s * .42), (cx + s * .38, cy - s * .22), (cx + s * .38, cy - s * .06), (cx - s * .06, cy - s * .2)], fill=fill)
    elif kind == "list":
        for i in (-1, 0, 1):
            d.ellipse([cx - s * .42, cy + i * s * .26 - s * .05, cx - s * .32, cy + i * s * .26 + s * .05], fill=fill)
            d.rounded_rectangle([cx - s * .2, cy + i * s * .26 - s * .04, cx + s * .36, cy + i * s * .26 + s * .04], s * .04, fill=fill)
    elif kind == "folder":
        d.rounded_rectangle([cx - s * .42, cy - s * .22, cx + s * .42, cy + s * .34], s * .07, fill=fill)
        d.rounded_rectangle([cx - s * .42, cy - s * .34, cx - s * .04, cy - s * .12], s * .06, fill=fill)
    elif kind == "gear":
        d.ellipse([cx - s * .3, cy - s * .3, cx + s * .3, cy + s * .3], outline=fill, width=int(s * .14))
        for k in range(8):
            a = k * math.pi / 4
            d.line([(cx + math.cos(a) * s * .3, cy + math.sin(a) * s * .3), (cx + math.cos(a) * s * .46, cy + math.sin(a) * s * .46)],
                   fill=fill, width=int(s * .14))
    elif kind == "grid":
        for gx in (-1, 1):
            for gy in (-1, 1):
                d.rounded_rectangle([cx + gx * s * .24 - s * .17, cy + gy * s * .24 - s * .17,
                                     cx + gx * s * .24 + s * .17, cy + gy * s * .24 + s * .17], s * .05, fill=fill)
    elif kind == "plus":
        d.rounded_rectangle([cx - s * .4, cy - s * .05, cx + s * .4, cy + s * .05], s * .03, fill=fill)
        d.rounded_rectangle([cx - s * .05, cy - s * .4, cx + s * .05, cy + s * .4], s * .03, fill=fill)


def tile(img, cx, cy, size, color, kind, alpha=255):
    """A generic glossy rounded-square tile with a glyph (drawn here, not FiiO's)."""
    t = size * S
    lo = tuple(int(c * .55) for c in color)
    g = gradient(int(t), color, lo, 100).convert("RGBA")
    m = Image.new("L", g.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, g.size[0] - 1, g.size[1] - 1], int(t * .26), fill=alpha)
    gloss = Image.new("RGBA", g.size, (0, 0, 0, 0))
    ImageDraw.Draw(gloss).ellipse([-t * .1, -t * .55, t * 1.1, t * .42], fill=(255, 255, 255, 38))
    g = Image.alpha_composite(g, gloss)
    gd = ImageDraw.Draw(g, "RGBA")
    glyph(gd, kind, g.size[0] / S / 2, g.size[1] / S / 2, size * .55, WHITE + (255,))
    img.paste(g.convert("RGB"), (int(cx * S - t / 2), int(cy * S - t / 2)), m)


def round_key(d, cx, cy, r, fill=(52, 54, 62), kind=None, gs=None):
    d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=fill)
    if kind:
        glyph(d, kind, cx, cy, gs or r * 1.1)


def pill(d, cx, cy, w, h, label, size=12, fill=(40, 42, 50), color=WHITE):
    d.rounded_rectangle([(cx - w / 2) * S, (cy - h / 2) * S, (cx + w / 2) * S, (cy + h / 2) * S], h / 2 * S, fill=fill)
    text(d, (cx, cy), label, size, color)


def dots(d, n, active, cy=330):
    gap = 12
    x0 = 180 - gap * (n - 1) / 2
    for i in range(n):
        r = 3
        d.ellipse([(x0 + i * gap - r) * S, (cy - r) * S, (x0 + i * gap + r) * S, (cy + r) * S],
                  fill=WHITE if i == active else (80, 82, 92))


# ---------------------------------------------------------------- screens
TILES = [("Now playing", PINK, "play"), ("Category", PURPLE, "folder"),
         ("Playlists", TEAL, "list"), ("Settings", GREY, "gear")]


def home(offset=0.0, idle=True, active=0):
    """Carousel; offset in tile widths (0 = first tile centred)."""
    im = canvas()
    d = ImageDraw.Draw(im)
    spacing = 150
    for i, (name, col, kind) in enumerate(TILES):
        x = 180 + (i - offset) * spacing
        dist = abs(i - offset)
        size = 150 - 62 * min(dist, 1)
        if -90 < x < 450:
            tile(im, x, 138 + 8 * min(dist, 1), size, col, kind, alpha=255 if dist < 1.2 else 200)
    d = ImageDraw.Draw(im)
    near = min(range(len(TILES)), key=lambda i: abs(i - offset))
    text(d, (180, 236), TILES[near][0], 17, WHITE, bold=True)
    if idle:
        pill(d, 180, 282, 236, 38, "Not playing  ·  Tap to play all songs", 11, (36, 38, 46), DIM)
    dots(d, len(TILES), near)
    return im


def now_playing(angle=0.0, controls=True, seek=None, title="Golden Hour", artist="Sample Artist"):
    im = cover_screen(angle, 0.0 if not controls else 0.28).copy()
    d = ImageDraw.Draw(im, "RGBA")
    if controls:
        text(d, (180, 78), title, 20, WHITE, bold=True)
        text(d, (180, 104), artist, 13, (225, 225, 235))
        round_key(d, 100, 288, 26, (20, 20, 28, 170), "prev", 26)
        round_key(d, 180, 288, 34, PINK, "pause", 34)
        round_key(d, 260, 288, 26, (20, 20, 28, 170), "next", 26)
        round_key(d, 180, 222, 0)
    if seek is not None:
        cur, tot, direction = seek
        pill(d, 180, 180, 150, 40, f"{cur // 60}:{cur % 60:02d} / {tot // 60}:{tot % 60:02d}  {direction}", 14, (14, 14, 20, 215))
    return im


def lyrics(active=2):
    im = cover_screen(0, 0.72).copy()
    d = ImageDraw.Draw(im, "RGBA")
    lines = ["Walking through the quiet town", "Lights are low and the sky is gold", "Hold on to this golden hour",
             "Before the evening takes it", "Whatever the night will bring"]
    for i, ln in enumerate(lines):
        y = 180 + (i - active) * 38
        on = i == active
        text(d, (180, y), ln, 16 if on else 13, WHITE if on else (150, 150, 165), bold=on)
    return im


def eq_editor(selected=3):
    im = canvas()
    d = ImageDraw.Draw(im, "RGBA")
    text(d, (180, 52), "Bright", 16, WHITE, bold=True)
    text(d, (180, 74), "Master  -2.0 dB", 11, DIM)
    freqs = ["31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"]
    gains = [2, 3, 1, -1, -2, 0, 2, 4, 5, 3]
    x0, gap, top, bot = 58, 27.5, 112, 268
    mid = (top + bot) / 2
    d.line([(40 * S, mid * S), (320 * S, mid * S)], fill=(70, 72, 82, 255), width=S)
    pts = []
    for i, (f, g) in enumerate(zip(freqs, gains)):
        x = x0 + i * gap
        y = mid - g * 11
        pts.append((x * S, y * S))
        d.rounded_rectangle([(x - 2) * S, top * S, (x + 2) * S, bot * S], 2 * S, fill=(44, 46, 56, 255))
        sel = i == selected
        col = PINK if sel else TEAL
        d.rounded_rectangle([(x - 2) * S, min(y, mid) * S, (x + 2) * S, max(y, mid) * S], 2 * S, fill=col)
        d.ellipse([(x - 7) * S, (y - 7) * S, (x + 7) * S, (y + 7) * S], fill=WHITE if sel else (225, 230, 235), outline=col, width=2 * S)
        text(d, (x, 288), f, 8, WHITE if sel else DIM)
    d.line(pts, fill=(255, 255, 255, 90), width=S)
    pill(d, 180, 314, 150, 24, "250 Hz   Q 1.0   Peak", 9, (36, 38, 46), WHITE)
    return im


def playlists():
    im = canvas()
    d = ImageDraw.Draw(im, "RGBA")
    text(d, (180, 48), "Playlists", 17, WHITE, bold=True)
    palette = [((24, 30, 96), (210, 52, 140)), ((20, 90, 110), (60, 210, 170)), ((90, 40, 120), (240, 120, 80))]
    pos = [(126, 118), (234, 118), (126, 232), (234, 232)]
    names = ["Morning", "Focus", "Drive"]
    for k, (cx, cy) in enumerate(pos):
        r = 44 * S
        box = [cx * S - r, cy * S - r, cx * S + r, cy * S + r]
        if k < 3:
            g = gradient(int(2 * r), *palette[k], 120)
            m = Image.new("L", g.size, 0)
            ImageDraw.Draw(m).rounded_rectangle([0, 0, g.size[0] - 1, g.size[1] - 1], int(r * .3), fill=255)
            im.paste(g, (int(box[0]), int(box[1])), m)
            text(d, (cx, cy + 56), names[k], 11, WHITE)
        else:
            d.rounded_rectangle(box, int(r * .3), outline=TEAL, width=2 * S)
            glyph(d, "plus", cx, cy, 36, TEAL)
            text(d, (cx, cy + 56), "New", 11, TEAL)
    return im


# ---------------------------------------------------------------- outputs
def sheet(frames, labels, path, cols=3):
    cell, pad, lab = 360, 28, 34
    rows = math.ceil(len(frames) / cols)
    W2 = cols * cell + (cols + 1) * pad
    H2 = rows * (cell + lab) + (rows + 1) * pad
    bg = Image.new("RGBA", (W2, H2), (18, 20, 26, 255))
    d = ImageDraw.Draw(bg)
    f = ImageFont.truetype(FONT, 17)
    for i, (fr, lb) in enumerate(zip(frames, labels)):
        c, r = i % cols, i // cols
        x = pad + c * (cell + pad)
        y = pad + r * (cell + lab + pad)
        fr = fr.resize((cell, cell), Image.LANCZOS)
        bg.alpha_composite(fr, (x, y))
        d.text((x + cell / 2, y + cell + 18), lb, font=f, fill=(190, 194, 205), anchor="mm")
    bg.convert("RGB").save(path, optimize=True)


def gif(frames, path, ms, size=240):
    seq = [fr.resize((size, size), Image.LANCZOS) for fr in frames]
    flat = []
    for fr in seq:
        b = Image.new("RGB", fr.size, (18, 20, 26))
        b.paste(fr, (0, 0), fr)
        flat.append(b.quantize(colors=128, method=Image.MEDIANCUT, dither=Image.NONE))
    flat[0].save(path, save_all=True, append_images=flat[1:], duration=ms, loop=0, optimize=True, disposal=1)


def main():
    out = os.path.abspath(OUT)
    os.makedirs(out, exist_ok=True)
    frames = [finish(home()), finish(now_playing(0, controls=True)), finish(now_playing(35, controls=False, seek=(84, 225, "»"))),
              finish(lyrics()), finish(eq_editor()), finish(playlists())]
    labels = ["Home carousel", "Now Playing (tap for controls)", "Turn the cover to seek",
              "Synced lyrics", "Parametric EQ editor", "Playlists grid"]
    sheet(frames, labels, os.path.join(out, "stock-theme-mockups.png"))

    # Animation 1: Now Playing — bare cover spins (24 s per turn, sped up), tap shows the controls, hold + turn seeks.
    seq = []
    for i in range(72):                      # bare spinning cover
        seq.append(finish(now_playing(i * 5, controls=False)))
    for i in range(14):                      # tap: controls fade in (shown at fixed dim)
        seq.append(finish(now_playing(360 + i * 5, controls=True)))
    t = 84
    for i in range(22):                      # hold + turn: seek pill, cover follows the finger
        seq.append(finish(now_playing(i * 9, controls=False, seek=(t + i * 3, 225, "»"))))
    gif(seq, os.path.join(out, "stock-now-playing.gif"), 60)

    # Animation 2: Home carousel swipe through the tiles and back.
    seq = []
    stops = [0, 1, 2, 3, 2, 1, 0]
    for a, b in zip(stops, stops[1:]):
        for k in range(8):
            u = k / 8
            u = u * u * (3 - 2 * u)
            seq.append(finish(home(a + (b - a) * u, idle=(a + (b - a) * u) < .5)))
        for _ in range(6):
            seq.append(seq[-1])
    gif(seq, os.path.join(out, "stock-home-carousel.gif"), 70)
    print("wrote", out)


if __name__ == "__main__":
    sys.exit(main())
