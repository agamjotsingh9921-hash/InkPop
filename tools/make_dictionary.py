#!/usr/bin/env python3
"""Builds InkPop's English dictionary file from WordNet 3.0.

Usage: make_dictionary.py <wordnet folder> <output file>

The folder is WordNet's database (data.noun, index.noun, noun.exc, ...).
The output (english.dict) goes in a "dictionary" folder on the SD card.

File layout (all numbers little-endian):
  "INKDICT1"  u32 word count  u32 offset of the text block
  index: one 32-byte record per word, sorted by word:
         word (lowercase UTF-8, up to 25 bytes, zero padded to 26)
         u32 text offset (from the text block)  u16 text length
  text block: each entry's text. A line "#noun" (verb, adjective, adverb)
  starts a part of speech; "1. ..." lines are meanings, lines starting with
  a quote are examples. An entry "=word" means "see word" (irregular forms
  such as "went" -> "go").

WordNet 3.0 Copyright 2006 by Princeton University. All rights reserved.
(See the WordNet license; it travels with the dictionary file.)
"""
import os
import struct
import sys

POS = [("noun", "noun"), ("verb", "verb"), ("adj", "adjective"), ("adv", "adverb")]
MAX_SENSES = 4    # meanings per part of speech
MAX_TOTAL = 6     # meanings per word
WORD_BYTES = 25


def read_data(folder, pos):
    """offset -> (gloss definition, [examples])"""
    out = {}
    with open(os.path.join(folder, "data." + pos), encoding="latin-1") as f:
        for line in f:
            if line.startswith("  "):
                continue  # license header
            head, _, gloss = line.partition(" | ")
            offset = head.split(" ", 1)[0]
            gloss = gloss.strip()
            parts = [p.strip() for p in gloss.split(";")]
            definition = []
            examples = []
            for p in parts:
                if p.startswith('"'):
                    examples.append(p.strip('"').strip())
                elif not examples:
                    definition.append(p)
            out[offset] = ("; ".join(d for d in definition if d), examples)
    return out


def read_index(folder, pos):
    """word -> [synset offsets], most common meaning first"""
    out = {}
    with open(os.path.join(folder, "index." + pos), encoding="latin-1") as f:
        for line in f:
            if line.startswith("  "):
                continue
            fields = line.split()
            word = fields[0]
            p_cnt = int(fields[3])
            synset_cnt = int(fields[2])
            offsets = fields[4 + p_cnt + 2:]
            out[word] = offsets[:synset_cnt]
    return out


def read_exceptions(folder, pos):
    out = {}
    path = os.path.join(folder, pos + ".exc")
    if os.path.exists(path):
        with open(path, encoding="latin-1") as f:
            for line in f:
                fields = line.split()
                if len(fields) >= 2:
                    out.setdefault(fields[0], fields[1])
    return out


def main():
    folder, target = sys.argv[1], sys.argv[2]
    entries = {}  # word -> text
    for pos, label in POS:
        data = read_data(folder, pos)
        index = read_index(folder, pos)
        for word, offsets in index.items():
            key = word.replace("_", " ").lower()
            lines = entries.setdefault(key, [])
            if sum(1 for l in lines if l[:1].isdigit()) >= MAX_TOTAL:
                continue
            lines.append("#" + label)
            for n, off in enumerate(offsets[:MAX_SENSES], 1):
                definition, examples = data[off]
                lines.append(f"{n}. {definition}")
                if examples:
                    lines.append('"' + examples[0] + '"')
    texts = {w: "\n".join(lines) for w, lines in entries.items()}
    # Irregular forms point to their base word.
    for pos, _ in POS:
        for form, base in read_exceptions(folder, pos).items():
            form = form.replace("_", " ").lower()
            base = base.replace("_", " ").lower()
            if form not in texts and base in texts:
                texts[form] = "=" + base

    words = sorted(w for w in texts if len(w.encode()) <= WORD_BYTES)
    blob = bytearray()
    index = bytearray()
    for w in words:
        t = texts[w].encode("utf-8")
        index += w.encode().ljust(26, b"\0") + struct.pack("<IH", len(blob), len(t))
        blob += t
    header = b"INKDICT1" + struct.pack("<II", len(words), 16 + len(index))
    with open(target, "wb") as f:
        f.write(header + index + blob)
    print(f"{len(words)} words, {(16 + len(index) + len(blob)) / 1e6:.1f} MB -> {target}")


if __name__ == "__main__":
    main()
