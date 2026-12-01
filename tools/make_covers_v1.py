#!/usr/bin/env python3
"""Draw InkPop's own covers for the 30 classics that come on the Xteink X4 Pro.

Each cover is an original design (not a copy of any published edition): a
background mood, a simple picture that fits the story, the title and the
author. Covers are 480x720, 1 bit per pixel (dithered), zlib-compressed into
src/generated/BuiltinCovers.h. Previews are written next to it as PNGs.

Usage: python3 tools/make_covers.py   (run from the repository root; needs Pillow)
Fonts: DejaVu Serif and Inter (both free licenses), used only to draw the
title text into the images.
"""
import math
import os
import random
import zlib

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "generated")
PREVIEW = os.path.join(ROOT, "src", "generated", "covers_preview")
W, H = 480, 720

SERIF_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"
SERIF = "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"
SANS = "/usr/share/fonts/opentype/inter/Inter-Medium.otf"

# file stem -> (title, author, motif, style)
BOOKS = [
    ("001_alices_adventures_in_wonderland", "Alice's Adventures in Wonderland", "Lewis Carroll", "alice", "light"),
    ("002_pride_and_prejudice", "Pride and Prejudice", "Jane Austen", "pride", "light"),
    ("003_frankenstein", "Frankenstein", "Mary Shelley", "frankenstein", "dark"),
    ("004_moby_dick", "Moby-Dick", "Herman Melville", "moby", "mid"),
    ("005_great_expectations", "Great Expectations", "Charles Dickens", "expectations", "dark"),
    ("006_jane_eyre", "Jane Eyre", "Charlotte Bronte", "janeeyre", "dark"),
    ("007_wuthering_heights", "Wuthering Heights", "Emily Bronte", "wuthering", "mid"),
    ("008_a_tale_of_two_cities", "A Tale of Two Cities", "Charles Dickens", "twocities", "light"),
    ("009_dracula", "Dracula", "Bram Stoker", "dracula", "dark"),
    ("010_the_picture_of_dorian_gray", "The Picture of Dorian Gray", "Oscar Wilde", "dorian", "dark"),
    ("011_treasure_island", "Treasure Island", "Robert Louis Stevenson", "treasure", "light"),
    ("012_the_adventures_of_tom_sawyer", "The Adventures of Tom Sawyer", "Mark Twain", "tomsawyer", "light"),
    ("013_adventures_of_huckleberry_finn", "Adventures of Huckleberry Finn", "Mark Twain", "huck", "mid"),
    ("014_little_women", "Little Women", "Louisa May Alcott", "littlewomen", "light"),
    ("015_anne_of_green_gables", "Anne of Green Gables", "L. M. Montgomery", "anne", "light"),
    ("016_the_secret_garden", "The Secret Garden", "Frances Hodgson Burnett", "garden", "mid"),
    ("017_the_wonderful_wizard_of_oz", "The Wonderful Wizard of Oz", "L. Frank Baum", "oz", "light"),
    ("018_the_jungle_book", "The Jungle Book", "Rudyard Kipling", "jungle", "mid"),
    ("019_the_adventures_of_sherlock_holmes", "The Adventures of Sherlock Holmes", "Arthur Conan Doyle", "sherlock", "dark"),
    ("020_the_time_machine", "The Time Machine", "H. G. Wells", "time", "dark"),
    ("021_the_war_of_the_worlds", "The War of the Worlds", "H. G. Wells", "war", "dark"),
    ("022_the_invisible_man", "The Invisible Man", "H. G. Wells", "invisible", "light"),
    ("023_flatland", "Flatland", "Edwin A. Abbott", "flatland", "light"),
    ("024_gullivers_travels", "Gulliver's Travels", "Jonathan Swift", "gulliver", "light"),
    ("025_robinson_crusoe", "Robinson Crusoe", "Daniel Defoe", "crusoe", "mid"),
    ("026_the_importance_of_being_earnest", "The Importance of Being Earnest", "Oscar Wilde", "earnest", "light"),
    ("027_walden", "Walden", "Henry David Thoreau", "walden", "light"),
    ("028_the_scarlet_letter", "The Scarlet Letter", "Nathaniel Hawthorne", "scarlet", "dark"),
    ("029_the_call_of_the_wild", "The Call of the Wild", "Jack London", "wild", "dark"),
    ("030_heart_of_darkness", "Heart of Darkness", "Joseph Conrad", "darkness", "dark"),
]

INK = 0
PAPER = 255


def font(path, size):
    return ImageFont.truetype(path, size)


def wrap(d, text, f, width):
    words, lines, line = text.split(), [], ""
    for w in words:
        t = (line + " " + w).strip()
        if d.textlength(t, font=f) <= width:
            line = t
        else:
            lines.append(line)
            line = w
    if line:
        lines.append(line)
    return lines


# ---------------------------------------------------------------- shapes

def star(d, cx, cy, r, fill, points=5):
    pts = []
    for i in range(points * 2):
        a = math.pi / points * i - math.pi / 2
        rr = r if i % 2 == 0 else r * 0.45
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=fill)


def waves(d, y0, rows, fill, amp=10, step=26, width=6):
    for r in range(rows):
        y = y0 + r * step
        pts = [(x, y + amp * math.sin(x / 28 + r)) for x in range(0, W + 8, 8)]
        d.line(pts, fill=fill, width=width)


def tree(d, x, base, h, fill):
    d.rectangle([x - 6, base - h * 0.35, x + 6, base], fill=fill)
    d.ellipse([x - h * 0.35, base - h, x + h * 0.35, base - h * 0.3], fill=fill)


def pine(d, x, base, h, fill):
    for i in range(3):
        top = base - h + i * h * 0.22
        d.polygon([(x, top), (x - h * 0.22 - i * 8, top + h * 0.38), (x + h * 0.22 + i * 8, top + h * 0.38)], fill=fill)
    d.rectangle([x - 5, base - h * 0.2, x + 5, base], fill=fill)


def palm(d, x, base, h, fill):
    d.line([(x, base), (x + 20, base - h)], fill=fill, width=10)
    tx, ty = x + 20, base - h
    for a in (-160, -120, -60, -20, 200):
        r = math.radians(a)
        d.line([(tx, ty), (tx + 70 * math.cos(r), ty + 40 * math.sin(r) + 25)], fill=fill, width=9)


# ---------------------------------------------------------------- motifs
# Each draws into the art area (W x ~470, starting at y=0) on a gray canvas.

def m_alice(d):
    # a falling pocket watch, playing cards and a teacup
    d.ellipse([150, 90, 330, 270], outline=INK, width=8)
    d.ellipse([162, 102, 318, 258], fill=235)
    for i in range(12):
        a = math.radians(i * 30)
        d.line([(240 + 64 * math.cos(a), 180 + 64 * math.sin(a)), (240 + 76 * math.cos(a), 180 + 76 * math.sin(a))], fill=INK, width=4)
    d.line([(240, 180), (240, 128)], fill=INK, width=6)
    d.line([(240, 180), (282, 196)], fill=INK, width=5)
    d.rectangle([228, 62, 252, 92], fill=INK)
    for i, (x, y, rot) in enumerate([(70, 300, -20), (330, 280, 15), (200, 360, 5)]):
        card = Image.new("L", (90, 126), 255)
        cd = ImageDraw.Draw(card)
        cd.rectangle([0, 0, 89, 125], outline=0, width=4)
        star(cd, 45, 63, 26, 0, 4) if i != 1 else cd.ellipse([22, 40, 68, 86], fill=0)
        card = card.rotate(rot, expand=True, fillcolor=255)
        d._image.paste(card, (x, y), card.point(lambda v: 255 if v < 250 else 0))
    d.pieslice([360, 400, 440, 460], 0, 180, fill=INK)
    d.arc([428, 408, 456, 440], 270, 90, fill=INK, width=6)


def m_pride(d):
    # an ornate oval frame with two silhouettes facing each other
    d.ellipse([90, 60, 390, 420], outline=INK, width=10)
    d.ellipse([108, 78, 372, 402], outline=INK, width=3)
    for i in range(24):
        a = math.radians(i * 15)
        d.ellipse([240 + 162 * math.cos(a) - 6, 240 + 192 * math.sin(a) - 6, 240 + 162 * math.cos(a) + 6, 240 + 192 * math.sin(a) + 6], fill=INK)
    # lady (left) and gentleman (right) profiles
    d.ellipse([150, 160, 220, 240], fill=INK)
    d.ellipse([170, 130, 214, 172], fill=INK)
    d.polygon([(140, 380), (230, 380), (205, 240), (165, 240)], fill=INK)
    d.ellipse([260, 160, 330, 240], fill=INK)
    d.rectangle([262, 132, 326, 150], fill=INK)
    d.rectangle([274, 100, 314, 140], fill=INK)
    d.polygon([(250, 380), (340, 380), (322, 240), (268, 240)], fill=INK)


def m_frankenstein(d):
    # castle on a crag in a storm, lightning bolt
    d.polygon([(40, 470), (160, 300), (260, 330), (360, 260), (460, 470)], fill=INK)
    d.rectangle([250, 170, 330, 300], fill=INK)
    d.rectangle([320, 120, 370, 300], fill=INK)
    for x in range(250, 330, 20):
        d.rectangle([x, 155, x + 10, 170], fill=INK)
    d.rectangle([336, 160, 352, 182], fill=230)
    d.polygon([(150, 30), (200, 30), (170, 120), (215, 120), (120, 270), (150, 150), (110, 150)], fill=PAPER)
    for i in range(40):
        x = random.randint(0, W)
        d.line([(x, random.randint(0, 200)), (x - 12, random.randint(210, 300))], fill=200, width=2)


def m_moby(d):
    waves(d, 330, 5, PAPER, amp=12, step=30, width=7)
    # white whale breaching
    d.chord([60, 120, 420, 420], 190, 350, fill=PAPER)
    d.polygon([(380, 200), (450, 120), (440, 210), (470, 240)], fill=PAPER)
    d.ellipse([140, 230, 156, 246], fill=INK)
    # small whaling boat
    d.polygon([(60, 330), (170, 330), (150, 352), (80, 352)], fill=INK)
    for x in (90, 115, 140):
        d.line([(x, 330), (x - 25, 300)], fill=INK, width=4)


def m_expectations(d):
    # a stopped clock and a candle-lit wedding cake under cobwebs
    d.ellipse([140, 60, 340, 260], fill=235, outline=PAPER, width=8)
    for i in range(12):
        a = math.radians(i * 30)
        d.line([(240 + 80 * math.cos(a), 160 + 80 * math.sin(a)), (240 + 92 * math.cos(a), 160 + 92 * math.sin(a))], fill=INK, width=5)
    d.line([(240, 160), (240, 90)], fill=INK, width=7)  # stopped at twenty to nine
    d.line([(240, 160), (180, 130)], fill=INK, width=6)
    d.rectangle([130, 350, 350, 440], fill=PAPER)
    d.rectangle([170, 300, 310, 350], fill=PAPER)
    d.rectangle([205, 270, 275, 300], fill=PAPER)
    for x in (195, 240, 285):
        d.line([(x, 300), (x, 268)], fill=PAPER, width=5)
    for a in range(0, 360, 40):
        r = math.radians(a)
        d.line([(0, 0), (160 * math.cos(r) + 0, 160 * math.sin(r))], fill=180, width=2)
    for rr in (40, 80, 120):
        d.arc([-rr, -rr, rr, rr], 0, 90, fill=180, width=2)


def m_janeeyre(d):
    # a lone candle and a window in a dark room
    d.rectangle([90, 50, 230, 250], outline=PAPER, width=8)
    d.line([(160, 50), (160, 250)], fill=PAPER, width=6)
    d.line([(90, 150), (230, 150)], fill=PAPER, width=6)
    d.ellipse([170, 70, 200, 100], fill=PAPER)
    d.rectangle([300, 260, 340, 430], fill=PAPER)
    d.ellipse([306, 200, 334, 256], fill=PAPER)
    d.ellipse([313, 218, 327, 248], fill=INK)
    for r in (90, 120, 150):
        d.ellipse([320 - r, 228 - r, 320 + r, 228 + r], outline=170, width=2)
    d.rectangle([260, 430, 380, 448], fill=PAPER)


def m_wuthering(d):
    # wind-bent tree on the moors under a stormy sky
    d.polygon([(0, 360), (140, 320), (300, 345), (480, 300), (480, 470), (0, 470)], fill=INK)
    d.line([(330, 340), (310, 240), (270, 170)], fill=INK, width=18)
    for (x1, y1, x2, y2) in [(305, 230, 200, 200), (285, 190, 190, 140), (275, 175, 220, 110), (300, 250, 210, 255)]:
        d.line([(x1, y1), (x2, y2)], fill=INK, width=8)
    for i in range(7):
        y = 60 + i * 30
        d.arc([20 + i * 10, y, 300 + i * 20, y + 60], 200, 340, fill=PAPER, width=4)


def m_twocities(d):
    # two skylines, mirrored: London above, Paris below
    def skyline(base, up, fill):
        xs = 0
        random.seed(base)
        while xs < W:
            w = random.randint(30, 60)
            h = random.randint(40, 120)
            if up:
                d.rectangle([xs, base - h, xs + w - 4, base], fill=fill)
            else:
                d.rectangle([xs, base, xs + w - 4, base + h], fill=fill)
            xs += w
    skyline(230, True, INK)
    d.rectangle([215, 90, 265, 230], fill=INK)  # clock tower
    d.polygon([(210, 90), (240, 40), (270, 90)], fill=INK)
    d.line([(0, 235), (W, 235)], fill=INK, width=4)
    skyline(240, False, 120)
    d.polygon([(200, 240), (240, 440), (280, 240)], fill=120)  # tower reflected


def m_dracula(d):
    d.ellipse([280, 40, 420, 180], fill=PAPER)
    d.polygon([(40, 470), (60, 260), (110, 260), (110, 200), (150, 160), (190, 200), (190, 300), (260, 300), (270, 230),
               (300, 210), (330, 230), (340, 470)], fill=INK)
    for x in (120, 160, 300):
        d.rectangle([x, 220 if x != 300 else 250, x + 10, 236 if x != 300 else 266], fill=230)
    for (cx, cy, s) in [(200, 90, 1.0), (250, 140, 0.7), (150, 130, 0.6)]:
        d.polygon([(cx, cy), (cx - 50 * s, cy - 20 * s), (cx - 35 * s, cy + 5 * s), (cx - 60 * s, cy + 10 * s),
                   (cx, cy + 15 * s), (cx + 60 * s, cy + 10 * s), (cx + 35 * s, cy + 5 * s), (cx + 50 * s, cy - 20 * s)], fill=INK)


def m_dorian(d):
    # an empty ornate picture frame, cracked
    d.rectangle([110, 50, 370, 430], fill=PAPER)
    d.rectangle([140, 80, 340, 400], fill=60)
    d.rectangle([125, 65, 355, 415], outline=INK, width=6)
    for (x, y) in [(110, 50), (370, 50), (110, 430), (370, 430)]:
        d.ellipse([x - 22, y - 22, x + 22, y + 22], fill=PAPER, outline=INK, width=5)
    d.ellipse([200, 140, 280, 240], fill=110)
    d.polygon([(180, 400), (300, 400), (280, 260), (200, 260)], fill=110)
    d.line([(150, 90), (215, 190), (190, 250), (260, 330), (330, 395)], fill=230, width=4)


def m_treasure(d):
    # treasure map: island, dotted path, X
    d.rectangle([40, 40, 440, 440], fill=225)
    d.polygon([(110, 140), (220, 90), (360, 130), (400, 260), (330, 380), (180, 390), (90, 280)], fill=PAPER, outline=INK)
    d.line([(110, 140), (220, 90), (360, 130), (400, 260), (330, 380), (180, 390), (90, 280), (110, 140)], fill=INK, width=5)
    path = [(150, 330), (200, 290), (230, 240), (280, 220), (320, 180)]
    for i in range(len(path) - 1):
        (x1, y1), (x2, y2) = path[i], path[i + 1]
        for t in range(0, 10, 2):
            a, b = t / 10, (t + 1) / 10
            d.line([(x1 + (x2 - x1) * a, y1 + (y2 - y1) * a), (x1 + (x2 - x1) * b, y1 + (y2 - y1) * b)], fill=INK, width=4)
    d.line([(305, 165), (335, 195)], fill=INK, width=8)
    d.line([(335, 165), (305, 195)], fill=INK, width=8)
    palm(d, 190, 360, 120, INK)
    star(d, 410, 80, 30, INK, 4)


def m_tomsawyer(d):
    # a picket fence, half whitewashed, and a paint bucket
    d.rectangle([0, 380, W, 470], fill=170)
    for i, x in enumerate(range(20, W, 50)):
        fill = PAPER if i < 5 else 110
        d.polygon([(x, 380), (x, 180), (x + 18, 155), (x + 36, 180), (x + 36, 380)], fill=fill, outline=INK)
    d.rectangle([0, 230, W, 246], fill=INK)
    d.rectangle([0, 330, W, 346], fill=INK)
    d.rectangle([330, 380, 390, 440], fill=INK)
    d.line([(360, 380), (420, 300)], fill=INK, width=8)
    d.ellipse([60, 40, 160, 140], fill=PAPER)


def m_huck(d):
    # a raft on a wide river at sunset
    d.ellipse([170, 70, 310, 210], fill=PAPER)
    waves(d, 230, 8, 210, amp=6, step=28, width=4)
    d.polygon([(130, 330), (360, 330), (340, 370), (150, 370)], fill=INK)
    for x in range(150, 350, 25):
        d.line([(x, 330), (x - 5, 370)], fill=150, width=3)
    d.line([(250, 330), (250, 230)], fill=INK, width=7)
    d.polygon([(254, 240), (320, 280), (254, 300)], fill=PAPER, outline=INK)


def m_littlewomen(d):
    # four candles of different heights, like four sisters
    for i, h in enumerate((260, 220, 190, 150)):
        x = 90 + i * 90
        d.rectangle([x, 430 - h, x + 40, 430], fill=INK)
        d.ellipse([x + 10, 430 - h - 50, x + 30, 430 - h - 8], fill=INK)
    d.rectangle([60, 430, 420, 450], fill=INK)
    for x in range(60, 420, 60):
        star(d, x + 20, 60, 10, 140)


def m_anne(d):
    # a farmhouse with green gables, apple blossoms
    d.polygon([(110, 260), (200, 160), (290, 260)], fill=INK)
    d.polygon([(260, 260), (330, 180), (400, 260)], fill=INK)
    d.rectangle([120, 260, 390, 400], fill=PAPER, outline=INK)
    d.rectangle([140, 290, 180, 330], fill=INK)
    d.rectangle([310, 290, 350, 330], fill=INK)
    d.rectangle([235, 320, 275, 400], fill=INK)
    for i in range(30):
        x, y = random.randint(10, 470), random.randint(20, 150)
        d.ellipse([x, y, x + 12, y + 12], fill=120)
    d.line([(0, 400), (W, 400)], fill=INK, width=4)


def m_garden(d):
    # an arched door in an ivy-covered wall, with a key
    d.rectangle([0, 120, W, 450], fill=110)
    for y in range(120, 450, 24):
        off = 0 if (y // 24) % 2 else 30
        for x in range(-30 + off, W, 60):
            d.rectangle([x, y, x + 56, y + 20], outline=80)
    d.rectangle([170, 230, 310, 450], fill=INK)
    d.pieslice([170, 160, 310, 300], 180, 360, fill=INK)
    for i in range(60):
        x, y = random.randint(0, W), random.randint(120, 320)
        d.ellipse([x, y, x + 18, y + 10], fill=PAPER)
    d.ellipse([280, 330, 296, 346], fill=PAPER)


def m_oz(d):
    # yellow brick road winding to an emerald city
    for i in range(10):
        y = 470 - i * 30
        w = 220 - i * 18
        cx = 240 + 60 * math.sin(i / 2)
        d.polygon([(cx - w / 2, y), (cx + w / 2, y), (cx + w / 2 - 9, y - 30), (cx - w / 2 + 9, y - 30)], fill=220, outline=INK)
    for i, (x, h) in enumerate([(170, 130), (200, 190), (240, 230), (280, 180), (310, 140)]):
        d.rectangle([x, 170 - h + 80, x + 30, 170], fill=90)
        d.polygon([(x, 170 - h + 80), (x + 15, 170 - h + 40), (x + 30, 170 - h + 80)], fill=90)
    star(d, 420, 60, 24, INK, 5)
    star(d, 60, 90, 14, INK, 5)


def m_jungle(d):
    # big jungle leaves framing a wolf's eyes in the dark
    d.rectangle([0, 0, W, 470], fill=60)
    for (cx, cy, a) in [(60, 80, 30), (420, 100, 150), (80, 400, -30), (400, 390, 210), (240, 30, 90)]:
        r = math.radians(a)
        pts = []
        for t in range(0, 181, 15):
            tt = math.radians(t)
            pts.append((cx + 150 * math.cos(r) * t / 180 - 50 * math.sin(tt) * math.sin(r),
                        cy + 150 * math.sin(r) * t / 180 + 50 * math.sin(tt) * math.cos(r)))
        d.polygon(pts, fill=PAPER)
    d.ellipse([180, 220, 220, 250], fill=PAPER)
    d.ellipse([260, 220, 300, 250], fill=PAPER)
    d.ellipse([195, 226, 207, 244], fill=INK)
    d.ellipse([275, 226, 287, 244], fill=INK)


def m_sherlock(d):
    # deerstalker silhouette with pipe and magnifying glass
    d.ellipse([170, 150, 310, 300], fill=PAPER)
    d.chord([150, 110, 330, 260], 180, 360, fill=PAPER)
    d.polygon([(150, 185), (110, 215), (160, 205)], fill=PAPER)
    d.polygon([(330, 185), (370, 215), (320, 205)], fill=PAPER)
    d.line([(280, 270), (340, 300), (350, 280)], fill=PAPER, width=10)
    d.rectangle([340, 260, 366, 290], fill=PAPER)
    d.ellipse([60, 300, 170, 410], outline=PAPER, width=10)
    d.line([(155, 395), (210, 450)], fill=PAPER, width=14)
    for i in range(6):
        d.ellipse([350 + i * 18, 400, 362 + i * 18, 416], fill=170)


def m_time(d):
    # gears and a spiral of clock faces
    def gear(cx, cy, r, teeth, fill):
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fill)
        for i in range(teeth):
            a = 2 * math.pi * i / teeth
            d.polygon([(cx + (r - 2) * math.cos(a - 0.12), cy + (r - 2) * math.sin(a - 0.12)),
                       (cx + (r + 16) * math.cos(a - 0.07), cy + (r + 16) * math.sin(a - 0.07)),
                       (cx + (r + 16) * math.cos(a + 0.07), cy + (r + 16) * math.sin(a + 0.07)),
                       (cx + (r - 2) * math.cos(a + 0.12), cy + (r - 2) * math.sin(a + 0.12))], fill=fill)
        d.ellipse([cx - r * 0.4, cy - r * 0.4, cx + r * 0.4, cy + r * 0.4], fill=INK)
    gear(160, 180, 90, 14, PAPER)
    gear(320, 300, 70, 11, 200)
    gear(330, 110, 45, 8, 150)
    for i in range(12):
        a = 2 * math.pi * i / 12
        d.line([(160, 180), (160 + 70 * math.cos(a), 180 + 70 * math.sin(a))], fill=INK, width=3)


def m_war(d):
    # a Martian tripod over a burning skyline
    d.ellipse([80, 40, 400, 360], fill=90)
    d.ellipse([170, 90, 310, 170], fill=PAPER)
    d.ellipse([205, 110, 275, 150], fill=INK)
    for (x2, y2) in [(130, 460), (240, 470), (360, 460)]:
        d.line([(240, 160), (x2, y2)], fill=PAPER, width=10)
    d.line([(270, 140), (420, 260)], fill=230, width=6)
    random.seed(21)
    x = 0
    while x < W:
        w, h = random.randint(30, 60), random.randint(30, 90)
        d.rectangle([x, 470 - h, x + w - 6, 470], fill=INK)
        x += w


def m_invisible(d):
    # a hat, dark glasses and bandages around an empty face
    d.ellipse([170, 130, 310, 310], outline=INK, width=6)
    for y in range(160, 300, 22):
        d.arc([170, y - 40, 310, y + 40], 20, 160, fill=INK, width=5)
    d.ellipse([185, 190, 235, 225], fill=INK)
    d.ellipse([245, 190, 295, 225], fill=INK)
    d.line([(235, 207), (245, 207)], fill=INK, width=4)
    d.rectangle([150, 112, 330, 132], fill=INK)
    d.rectangle([185, 40, 295, 118], fill=INK)
    d.polygon([(150, 470), (330, 470), (300, 330), (180, 330)], fill=INK)


def m_flatland(d):
    # geometric shapes on a single plane
    d.line([(0, 330), (W, 330)], fill=INK, width=4)
    d.polygon([(70, 330), (120, 240), (170, 330)], fill=INK)
    d.rectangle([200, 250, 280, 330], fill=INK)
    pts = [(360 + 50 * math.cos(math.radians(a)), 280 + 50 * math.sin(math.radians(a))) for a in range(-90, 270, 72)]
    d.polygon(pts, fill=INK)
    d.ellipse([190, 60, 290, 160], outline=INK, width=6)
    d.ellipse([200, 70, 280, 150], fill=170)
    for x in range(20, W, 40):
        d.line([(x, 360), (x + 20, 360)], fill=140, width=3)


def m_gulliver(d):
    # a giant boot surrounded by tiny people and ropes
    d.polygon([(150, 120), (260, 120), (260, 340), (380, 360), (390, 420), (130, 420), (130, 340)], fill=INK)
    random.seed(24)
    for i in range(26):
        x, y = random.choice([(random.randint(20, 120), random.randint(200, 450)), (random.randint(390, 460), random.randint(150, 450))])
        d.ellipse([x, y, x + 8, y + 8], fill=INK)
        d.line([(x + 4, y + 8), (x + 4, y + 22)], fill=INK, width=3)
    for (a, b) in [((40, 200), (150, 250)), ((440, 220), (260, 260)), ((60, 420), (140, 380)), ((430, 440), (380, 400))]:
        d.line([a, b], fill=140, width=3)


def m_crusoe(d):
    # lone island, palm and footprints in the sand
    d.ellipse([300, 50, 400, 150], fill=PAPER)
    waves(d, 300, 6, 200, amp=6, step=28, width=4)
    d.chord([60, 230, 420, 420], 180, 360, fill=PAPER)
    palm(d, 220, 330, 170, INK)
    for i in range(5):
        x, y = 110 + i * 40, 320 - (i % 2) * 12
        d.ellipse([x, y, x + 14, y + 24], fill=INK)


def m_earnest(d):
    # a handbag, a teacup and a cucumber sandwich
    d.rectangle([110, 220, 300, 360], fill=INK)
    d.arc([150, 160, 260, 280], 180, 360, fill=INK, width=10)
    d.rectangle([195, 230, 215, 250], fill=PAPER)
    d.pieslice([300, 300, 400, 380], 0, 180, fill=INK)
    d.arc([388, 310, 420, 350], 270, 90, fill=INK, width=7)
    d.ellipse([280, 370, 420, 392], outline=INK, width=4)
    d.polygon([(60, 420), (170, 420), (115, 380)], fill=140)
    for x in (150, 200, 250):
        d.arc([x, 120, x + 30, 160], 200, 340, fill=150, width=3)


def m_walden(d):
    # a small cabin by a still pond in the woods
    for x in range(10, W, 55):
        pine(d, x, 260, random.randint(120, 200), 90)
    d.rectangle([180, 190, 300, 270], fill=INK)
    d.polygon([(165, 195), (240, 140), (315, 195)], fill=INK)
    d.rectangle([228, 225, 252, 270], fill=PAPER)
    d.ellipse([20, 290, 460, 450], fill=PAPER, outline=INK, width=4)
    for i in range(4):
        d.line([(120 + i * 30, 330 + i * 25), (360 - i * 30, 330 + i * 25)], fill=180, width=3)


def m_scarlet(d):
    # a large ornate letter A
    d.ellipse([90, 60, 390, 400], outline=PAPER, width=4)
    f = font(SERIF_BOLD, 300)
    d.text((240, 230), "A", font=f, fill=PAPER, anchor="mm")
    for i in range(16):
        a = math.radians(i * 22.5)
        d.ellipse([240 + 170 * math.cos(a) - 5, 230 + 190 * math.sin(a) - 5, 240 + 170 * math.cos(a) + 5, 230 + 190 * math.sin(a) + 5], fill=PAPER)


def m_wild(d):
    # a howling wolf on a snowy ridge under the moon
    d.ellipse([290, 40, 420, 170], fill=PAPER)
    random.seed(29)
    for i in range(80):
        x, y = random.randint(0, W), random.randint(0, 470)
        d.ellipse([x, y, x + 4, y + 4], fill=230)
    d.polygon([(0, 470), (0, 380), (160, 330), (300, 360), (480, 320), (480, 470)], fill=PAPER)
    # wolf: body, head raised
    d.polygon([(150, 345), (175, 290), (190, 230), (205, 195), (220, 200), (215, 235), (240, 270), (300, 280), (330, 300),
               (330, 345), (310, 345), (305, 315), (220, 320), (210, 345)], fill=INK)
    d.polygon([(200, 200), (205, 170), (215, 196)], fill=INK)


def m_darkness(d):
    # a river steamer heading into a wall of jungle
    for x in range(-20, W, 40):
        h = random.randint(180, 300)
        d.ellipse([x, 300 - h, x + 90, 300 - h + 160], fill=INK)
    d.rectangle([0, 220, W, 300], fill=INK)
    waves(d, 320, 5, 120, amp=5, step=30, width=3)
    d.polygon([(160, 330), (330, 330), (310, 360), (175, 360)], fill=PAPER)
    d.rectangle([190, 300, 290, 330], fill=PAPER)
    d.rectangle([270, 260, 284, 300], fill=PAPER)


MOTIFS = {name[2:]: fn for name, fn in globals().items() if name.startswith("m_")}

BG = {"light": 238, "mid": 150, "dark": 40}


def cover(title, author, motif, style):
    bg = BG[style]
    img = Image.new("L", (W, H), bg)
    art = Image.new("L", (W, 470), bg)
    d = ImageDraw.Draw(art)
    random.seed(title)
    MOTIFS[motif](d)
    img.paste(art, (0, 30))

    d = ImageDraw.Draw(img)
    # Title band at the bottom: paper on dark covers, ink on light ones.
    band_fill = PAPER if style == "dark" else INK
    text_fill = INK if style == "dark" else PAPER
    d.rectangle([0, 500, W, H], fill=band_fill)
    # Shrink the title until it and the author fit inside the band.
    size = 44
    while True:
        f = font(SERIF_BOLD, size)
        lines = wrap(d, title, f, W - 60)
        needed = 30 + len(lines) * int(size * 1.18) + 22 + 30 + 20
        if needed <= H - 500 or size <= 26:
            break
        size -= 2
    y = 500 + max(20, (H - 500 - needed) // 2 + 20)
    for line in lines:
        d.text((W // 2, y), line, font=f, fill=text_fill, anchor="mt")
        y += int(size * 1.18)
    d.line([(W // 2 - 40, y + 8), (W // 2 + 40, y + 8)], fill=text_fill, width=2)
    d.text((W // 2, y + 22), author.upper(), font=font(SANS, 18), fill=text_fill, anchor="mt")
    # Thin frame
    d.rectangle([10, 10, W - 11, H - 11], outline=text_fill if style == "dark" else INK, width=2)
    return img


def to_bits(img):
    bw = img.convert("1")  # Floyd-Steinberg dithering
    px = bw.load()
    out = bytearray()
    for y in range(H):
        for x0 in range(0, W, 8):
            b = 0
            for bit in range(8):
                if px[x0 + bit, y]:
                    b |= 1 << (7 - bit)  # 1 = white
            out.append(b)
    return bw, bytes(out)


def main():
    os.makedirs(PREVIEW, exist_ok=True)
    entries = []
    blobs = bytearray()
    for stem, title, author, motif, style in BOOKS:
        img = cover(title, author, motif, style)
        bw, bits = to_bits(img)
        bw.save(os.path.join(PREVIEW, stem + ".png"))
        data = zlib.compress(bits, 9)
        entries.append((stem, title, author, len(blobs), len(data)))
        blobs += data
    with open(os.path.join(OUT, "BuiltinCovers.h"), "w") as f:
        f.write("// Generated by tools/make_covers.py. Do not edit.\n")
        f.write("// InkPop's own cover designs for the 30 classics that ship on the X4 Pro.\n")
        f.write("#pragma once\n#include <cstdint>\n\nnamespace inkpop {\n\n")
        f.write(f"constexpr int kBuiltinCoverW = {W};\nconstexpr int kBuiltinCoverH = {H};\n\n")
        f.write("struct BuiltinCover {\n  const char* stem;    // file name without extension\n"
                "  const char* title;\n  const char* author;\n  uint32_t offset;     // into kBuiltinCoverData\n"
                "  uint32_t size;       // zlib-compressed bytes\n};\n\n")
        f.write(f"static const BuiltinCover kBuiltinCovers[{len(entries)}] = {{\n")
        for stem, title, author, off, size in entries:
            t = title.replace('"', '\\"')
            f.write(f'    {{"{stem}", "{t}", "{author}", {off}u, {size}u}},\n')
        f.write("};\n\n")
        f.write(f"static const uint8_t kBuiltinCoverData[{len(blobs)}] = {{\n")
        for i in range(0, len(blobs), 24):
            f.write("    " + ", ".join(f"0x{b:02X}" for b in blobs[i:i + 24]) + ",\n")
        f.write("};\n\n}  // namespace inkpop\n")
    print(f"{len(entries)} covers, {len(blobs)} bytes compressed")


if __name__ == "__main__":
    main()
