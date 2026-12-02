#!/usr/bin/env python3
"""Make InkPop's covers for the 30 classics that come on the Xteink X4 Pro.

Each cover uses an illustration from an early edition of the book (public
domain, from Wikimedia Commons; the list with sources is in
tools/cover_art.json) set in one shared "InkPop Classics" design: title and
author in a framed panel, the illustration below.

Covers are full-screen (480x800) plus a half-size copy (240x400) made from
the original artwork for the home screen, 1 bit per pixel, zlib-compressed
into src/generated/BuiltinCovers.h. Line engravings are converted with a
sharp threshold; tonal pictures with Atkinson dithering, which keeps light
areas clean on e-ink.

Usage: python3 tools/make_covers.py [--preview DIR]
Downloads go to tools/.cover_art_cache/ (not committed). Needs Pillow.
"""
import hashlib
import json
import os
import sys
import time
import urllib.parse
import urllib.error
import urllib.request
import zlib

from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "generated")
CACHE = os.path.join(ROOT, "tools", ".cover_art_cache")
MANIFEST = os.path.join(ROOT, "tools", "cover_art.json")
W, H = 480, 800
UA = {"User-Agent": "inkpop-cover-tool/0.2 (public-domain illustration download)"}

TITLE_FONT = "/usr/share/fonts/truetype/crosextra/Caladea-Bold.ttf"
AUTHOR_FONT = "/usr/share/fonts/truetype/crosextra/Caladea-Italic.ttf"
LABEL_FONT = "/usr/share/fonts/opentype/inter/Inter-Medium.otf"


def fetch(file_title):
    """Downloads a Commons file (cached). Returns the local path."""
    os.makedirs(CACHE, exist_ok=True)
    safe = "".join(c if c.isalnum() or c in "._-" else "_" for c in file_title)
    path = os.path.join(CACHE, safe)
    if os.path.exists(path):
        return path
    # Commons files live at a path made from the MD5 of their name. Wikimedia
    # asks tools to fetch its standard thumbnail sizes rather than originals.
    name = file_title.replace(" ", "_")
    digest = hashlib.md5(name.encode("utf-8")).hexdigest()
    base = f"https://upload.wikimedia.org/wikipedia/commons"
    quoted = urllib.parse.quote(name)
    urls = [f"{base}/thumb/{digest[0]}/{digest[:2]}/{quoted}/{w}px-{quoted}" for w in (1280, 960, 500)]
    urls.append(f"{base}/{digest[0]}/{digest[:2]}/{quoted}")
    for url in urls:
        for attempt in range(6):
            try:
                data = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120).read()
                open(path, "wb").write(data)
                time.sleep(1)
                return path
            except urllib.error.HTTPError as e:
                if e.code == 429:
                    time.sleep(int(e.headers.get("retry-after", "15")) + 3)
                    continue
                break  # this size doesn't exist (picture smaller than it): try the next
    raise SystemExit("Wikimedia keeps rate-limiting; try again later")


def prepare_art(path, crop, box_w, box_h, mode, gamma=1.0, denoise=0):
    """Loads, crops, cleans and fits the illustration inside box_w x box_h (grayscale)."""
    img = Image.open(path)
    img = ImageOps.exif_transpose(img).convert("L")
    if crop:  # fractions: left, top, right, bottom
        w, h = img.size
        img = img.crop((int(crop[0] * w), int(crop[1] * h), int(crop[2] * w), int(crop[3] * h)))
    # Trim the scanned page margin around the picture.
    inv = ImageOps.invert(img).point(lambda v: 255 if v > 40 else 0)
    bbox = inv.getbbox()
    if bbox:
        pad = 6
        img = img.crop((max(0, bbox[0] - pad), max(0, bbox[1] - pad),
                        min(img.width, bbox[2] + pad), min(img.height, bbox[3] + pad)))
    img = ImageOps.autocontrast(img, cutoff=(1, 1))
    # Old paper is yellow-gray: push the paper to white.
    if mode == "line":
        img = img.point(lambda v: min(255, int(v * 1.12)))
    if denoise:  # smooths cloth texture or paper grain before converting
        img = img.filter(ImageFilter.MedianFilter(denoise))
    if gamma != 1.0:  # > 1 darkens the middle tones (pale pictures)
        img = img.point(lambda v: int(255 * (v / 255) ** gamma))
    scale = min(box_w / img.width, box_h / img.height)
    size = (max(1, round(img.width * scale)), max(1, round(img.height * scale)))
    img = img.resize(size, Image.LANCZOS)
    img = img.filter(ImageFilter.UnsharpMask(radius=1.2, percent=80 if mode == "line" else 60, threshold=2))
    return img


def atkinson(img):
    """Atkinson dithering (keeps highlights clean, less grain than Floyd-Steinberg)."""
    w, h = img.size
    px = [list(img.crop((0, y, w, y + 1)).getdata()) for y in range(h)]
    px = [[float(v) for v in row] for row in px]
    out = Image.new("1", (w, h), 1)
    o = out.load()
    for y in range(h):
        row = px[y]
        for x in range(w):
            old = row[x]
            new = 255.0 if old >= 128 else 0.0
            if new == 0.0:
                o[x, y] = 0
            err = (old - new) / 8.0
            if x + 1 < w: row[x + 1] += err
            if x + 2 < w: row[x + 2] += err
            if y + 1 < h:
                nxt = px[y + 1]
                if x > 0: nxt[x - 1] += err
                nxt[x] += err
                if x + 1 < w: nxt[x + 1] += err
            if y + 2 < h:
                px[y + 2][x] += err
    return out


def to_one_bit(img, mode, threshold, despeckle=False):
    if mode == "line":
        bw = img.point(lambda v: 255 if v >= threshold else 0)
        if despeckle:  # drop single stray dots left by paper or cloth texture
            bw = bw.filter(ImageFilter.MedianFilter(3))
        return bw.convert("1", dither=Image.NONE)
    return atkinson(img)


def fit_text(draw, text, font_path, max_size, min_size, width, max_lines):
    for size in range(max_size, min_size - 1, -2):
        f = ImageFont.truetype(font_path, size)
        words, lines, line = text.split(), [], ""
        for word in words:
            t = (line + " " + word).strip()
            if draw.textlength(t, font=f) <= width:
                line = t
            else:
                lines.append(line)
                line = word
        lines.append(line)
        if len(lines) <= max_lines and all(draw.textlength(l, font=f) <= width for l in lines):
            return f, lines, size
    return f, lines, min_size


def cover(book, scale):
    """Draws one cover at `scale` (1 = 480x800, 0.5 = 240x400); returns a 1-bit image."""
    w, h = int(W * scale), int(H * scale)
    s = lambda v: max(1, int(round(v * scale)))
    img = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(img)

    # Frame: a heavy outer rule and a thin inner one.
    d.rectangle([s(12), s(12), w - 1 - s(12), h - 1 - s(12)], outline=0, width=s(3))
    d.rectangle([s(20), s(20), w - 1 - s(20), h - 1 - s(20)], outline=0, width=1)

    # Title panel.
    inner_w = w - 2 * s(44)
    f, lines, size = fit_text(d, book["title"], TITLE_FONT, s(54), s(28), inner_w, 3)
    line_h = int(size * 1.08)
    y = s(46)
    for line in lines:
        d.text((w // 2, y), line, font=f, fill=0, anchor="mt")
        y += line_h
    y += s(10)
    # Ornament: rule, diamond, rule.
    cx = w // 2
    d.line([(cx - s(70), y + s(6)), (cx - s(10), y + s(6))], fill=0, width=max(1, s(2)))
    d.line([(cx + s(10), y + s(6)), (cx + s(70), y + s(6))], fill=0, width=max(1, s(2)))
    d.polygon([(cx, y), (cx + s(6), y + s(6)), (cx, y + s(12)), (cx - s(6), y + s(6))], fill=0)
    y += s(22)
    af = ImageFont.truetype(AUTHOR_FONT, s(24))
    d.text((w // 2, y), book["author"], font=af, fill=0, anchor="mt")
    y += s(40)

    # Illustration box; the illustrator's credit and the series label below it.
    label_y = h - s(42)
    credit_y = h - s(66)
    box = (s(36), y, w - s(36), credit_y - s(12))
    box_w, box_h = box[2] - box[0], box[3] - box[1]
    mode = book.get("mode", "line")
    art = prepare_art(book["local"], book.get("crop"), box_w, box_h, mode, book.get("gamma", 1.0), book.get("denoise", 0))
    # At half size fine hatching merges into blobs, so it is dithered instead.
    bits = to_one_bit(art, mode if scale >= 1 else "tone", book.get("threshold", 150), book.get("despeckle", False))
    ax = box[0] + (box_w - bits.width) // 2
    ay = box[1] + (box_h - bits.height) // 2
    img = img.convert("1", dither=Image.NONE)
    img.paste(bits, (ax, ay))
    d = ImageDraw.Draw(img)
    d.rectangle([ax - s(4), ay - s(4), ax + bits.width - 1 + s(4), ay + bits.height - 1 + s(4)], outline=0, width=1)

    cf = ImageFont.truetype(AUTHOR_FONT, s(15))
    credit = book.get("short_credit", "")
    if credit and scale >= 1:
        d.text((w // 2, credit_y), credit, font=cf, fill=0, anchor="mt")
    lf = ImageFont.truetype(LABEL_FONT, s(13))
    label = "I N K P O P   C L A S S I C S"
    d.text((w // 2, label_y), label, font=lf, fill=0, anchor="mt")
    return img


def pack(img):
    w, h = img.size
    px = img.load()
    out = bytearray()
    for y in range(h):
        for x0 in range(0, w, 8):
            b = 0
            for bit in range(8):
                if px[x0 + bit, y]:
                    b |= 1 << (7 - bit)  # 1 = white
            out.append(b)
    return bytes(out)


def main():
    preview = None
    if "--preview" in sys.argv:
        preview = sys.argv[sys.argv.index("--preview") + 1]
        os.makedirs(preview, exist_ok=True)
    only = None
    if "--only" in sys.argv:
        only = sys.argv[sys.argv.index("--only") + 1].split(",")
    books = json.load(open(MANIFEST))
    entries, blobs = [], bytearray()
    for book in books:
        if only and book["stem"] not in only:
            continue
        book["local"] = fetch(book["file"])
        full = cover(book, 1.0)
        small = cover(book, 0.5)
        if preview:
            full.save(os.path.join(preview, book["stem"] + ".png"))
            small.save(os.path.join(preview, book["stem"] + "_small.png"))
        a = zlib.compress(pack(full), 9)
        b = zlib.compress(pack(small), 9)
        entries.append((book, len(blobs), len(a), len(blobs) + len(a), len(b)))
        blobs += a + b
        print(f"{book['stem']}: {len(a) // 1024} KB + {len(b) // 1024} KB", flush=True)
    if only:
        return
    with open(os.path.join(OUT, "BuiltinCovers.h"), "w") as f:
        f.write("// Generated by tools/make_covers.py. Do not edit.\n")
        f.write("// Covers for the 30 classics that ship on the X4 Pro, using public-domain\n")
        f.write("// illustrations from early editions (sources: tools/cover_art.json).\n")
        f.write("#pragma once\n#include <cstdint>\n\nnamespace inkpop {\n\n")
        f.write(f"constexpr int kBuiltinCoverW = {W};\nconstexpr int kBuiltinCoverH = {H};\n")
        f.write(f"constexpr int kBuiltinSmallW = {W // 2};\nconstexpr int kBuiltinSmallH = {H // 2};\n\n")
        f.write("struct BuiltinCover {\n  const char* stem;    // file name without extension\n"
                "  const char* title;\n  const char* author;\n"
                "  uint32_t offset;       // full-size picture in kBuiltinCoverData (zlib)\n"
                "  uint32_t size;\n"
                "  uint32_t smallOffset;  // half-size picture (zlib)\n"
                "  uint32_t smallSize;\n};\n\n")
        f.write(f"static const BuiltinCover kBuiltinCovers[{len(entries)}] = {{\n")
        for book, off, size, soff, ssize in entries:
            t = book["title"].replace('"', '\\"')
            f.write(f'    {{"{book["stem"]}", "{t}", "{book["author"]}", {off}u, {size}u, {soff}u, {ssize}u}},\n')
        f.write("};\n\n")
        f.write(f"static const uint8_t kBuiltinCoverData[{len(blobs)}] = {{\n")
        for i in range(0, len(blobs), 24):
            f.write("    " + ", ".join(f"0x{v:02X}" for v in blobs[i:i + 24]) + ",\n")
        f.write("};\n\n}  // namespace inkpop\n")
    print(f"{len(entries)} covers, {len(blobs) // 1024} KB compressed")


if __name__ == "__main__":
    main()
