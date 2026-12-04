#include "Covers.h"

#include <Arduino.h>
#include <SDCardManager.h>
#include <epub/MinizConfig.h>

#include <cstring>

#include "BookIo.h"
#include "generated/BuiltinCovers.h"

namespace inkpop {
namespace {

constexpr size_t kCoverBytes = kBuiltinCoverW / 8 * kBuiltinCoverH;  // 1 bit per pixel
constexpr size_t kSmallCoverBytes = kBuiltinSmallW / 8 * kBuiltinSmallH;
constexpr size_t kThumbBytes = kThumbW / 8 * kThumbH;

// Logical portrait (lx, ly) -> panel framebuffer bit (panel is landscape).
inline void setPixel(Ui& ui, int16_t lx, int16_t ly, bool black) {
  if (lx < 0 || ly < 0 || lx >= ui.width() || ly >= ui.height()) return;
  const int16_t px = ly;
  const int16_t py = static_cast<int16_t>(ui.panelHeight() - 1 - lx);
  uint8_t& byte = ui.framebuffer()[py * ui.panelWidthBytes() + px / 8];
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (px % 8));
  byte = black ? static_cast<uint8_t>(byte & ~mask) : static_cast<uint8_t>(byte | mask);
}

inline bool getPixel(Ui& ui, int16_t lx, int16_t ly) {  // true = black
  const int16_t px = ly;
  const int16_t py = static_cast<int16_t>(ui.panelHeight() - 1 - lx);
  return (ui.framebuffer()[py * ui.panelWidthBytes() + px / 8] & (0x80 >> (px % 8))) == 0;
}

// Stem of a path: "/Books/003_frankenstein.epub" -> "003_frankenstein".
void stemOf(const char* path, char* out, size_t cap) {
  const char* slash = strrchr(path, '/');
  const char* name = slash != nullptr ? slash + 1 : path;
  const char* dot = strrchr(name, '.');
  size_t n = dot != nullptr ? static_cast<size_t>(dot - name) : strlen(name);
  if (n >= cap) n = cap - 1;
  memcpy(out, name, n);
  out[n] = '\0';
}

void cardPath(const char* bookPath, const char* ext, char* out, size_t cap) {
  snprintf(out, cap, "/.inkpop/pos/%08lx.%s", static_cast<unsigned long>(pathId(bookPath)), ext);
}

}  // namespace

const BuiltinCover* builtinCoverFor(const char* bookPath) {
  char stem[96];
  stemOf(bookPath, stem, sizeof(stem));
  for (const BuiltinCover& c : kBuiltinCovers) {
    if (strcasecmp(c.stem, stem) == 0) return &c;
  }
  return nullptr;
}

const char* builtinCoverAuthor(const BuiltinCover* cover) { return cover != nullptr ? cover->author : ""; }

// Unpacks the full-size (or the half-size) picture of a built-in cover.
uint8_t* unpackBuiltin(const BuiltinCover* cover, bool small) {
  const size_t bytes = small ? kSmallCoverBytes : kCoverBytes;
  uint8_t* bits = static_cast<uint8_t*>(allocLarge(bytes));
  if (bits == nullptr) return nullptr;
  const size_t n = tinfl_decompress_mem_to_mem(bits, bytes, kBuiltinCoverData + (small ? cover->smallOffset : cover->offset),
                                               small ? cover->smallSize : cover->size, TINFL_FLAG_PARSE_ZLIB_HEADER);
  if (n != bytes) {
    Serial.printf("[inkpop] built-in cover %s unpacked %u bytes\n", cover->stem, static_cast<unsigned>(n));
    freeLarge(bits);
    return nullptr;
  }
  return bits;
}

// Shrinks a 1-bit picture into `dst`: each destination pixel takes the share
// of black in its source box, turned back into black/white with a 4x4
// ordered pattern so grays stay gray instead of breaking up.
void blitShrunk(Ui& ui, const uint8_t* bits, int32_t srcW, int32_t srcH, Rect dst) {
  static constexpr uint8_t kBayer4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const int32_t rowBytes = srcW / 8;
  for (int32_t y = 0; y < dst.height; ++y) {
    const int32_t sy0 = y * srcH / dst.height;
    int32_t sy1 = (y + 1) * srcH / dst.height;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    for (int32_t x = 0; x < dst.width; ++x) {
      const int32_t sx0 = x * srcW / dst.width;
      int32_t sx1 = (x + 1) * srcW / dst.width;
      if (sx1 <= sx0) sx1 = sx0 + 1;
      int32_t black = 0, total = 0;
      for (int32_t sy = sy0; sy < sy1; ++sy) {
        const uint8_t* row = bits + sy * rowBytes;
        for (int32_t sx = sx0; sx < sx1; ++sx) {
          black += (row[sx / 8] & (0x80 >> (sx % 8))) ? 0 : 1;
          ++total;
        }
      }
      const bool ink = black * 16 > kBayer4[y % 4][x % 4] * total + total / 2;
      setPixel(ui, static_cast<int16_t>(dst.x + x), static_cast<int16_t>(dst.y + y), ink);
    }
  }
}

bool drawBuiltinCover(Ui& ui, const BuiltinCover* cover, Rect area) {
  if (cover == nullptr) return false;
  // The half-size picture was made from the original artwork, so it is much
  // sharper than shrinking the full one here.
#if INKPOP_LITE
  const bool small = true;  // X3: the full picture needs 48 KB, too much while a book is open
#else
  const bool small = area.width <= kBuiltinSmallW && area.height <= kBuiltinSmallH;
#endif
  const int32_t srcW = small ? kBuiltinSmallW : kBuiltinCoverW;
  const int32_t srcH = small ? kBuiltinSmallH : kBuiltinCoverH;
  uint8_t* bits = unpackBuiltin(cover, small);
  if (bits == nullptr) return false;
  // Fit, keeping the cover's shape, and center in `area`.
  int32_t w = area.width, h = srcH * area.width / srcW;
  if (h > area.height) {
    h = area.height;
    w = srcW * area.height / srcH;
  }
  const int16_t x0 = static_cast<int16_t>(area.x + (area.width - w) / 2);
  const int16_t y0 = static_cast<int16_t>(area.y + (area.height - h) / 2);
  if (w < srcW * 3 / 4) {  // much smaller: average instead of skipping pixels
    blitShrunk(ui, bits, srcW, srcH, Rect{x0, y0, static_cast<int16_t>(w), static_cast<int16_t>(h)});
    freeLarge(bits);
    return true;
  }
  const int32_t rowBytes = srcW / 8;
  for (int32_t y = 0; y < h; ++y) {
    const int32_t sy = y * srcH / h;
    const uint8_t* row = bits + sy * rowBytes;
    for (int32_t x = 0; x < w; ++x) {
      const int32_t sx = x * srcW / w;
      const bool white = row[sx / 8] & (0x80 >> (sx % 8));
      setPixel(ui, static_cast<int16_t>(x0 + x), static_cast<int16_t>(y0 + y), !white);
    }
  }
  freeLarge(bits);
  return true;
}

void drawPlainCover(Ui& ui, Rect area, const char* title, const char* author) {
  ui.fill(area, Color::White);
  if (area.width < 160) {
    // Shelf size: a thin double frame, a dark band and the title in small type.
    ui.canvas().stroke(area, Paint::solid(Color::Black), 2);
    ui.canvas().stroke(Rect{static_cast<int16_t>(area.x + 4), static_cast<int16_t>(area.y + 4),
                            static_cast<int16_t>(area.width - 8), static_cast<int16_t>(area.height - 8)},
                       Paint::solid(Color::Black), 1);
    ui.fill(Rect{static_cast<int16_t>(area.x + 4), static_cast<int16_t>(area.y + area.height - 26),
                 static_cast<int16_t>(area.width - 8), 18},
            Color::Black);
    TextStyle style;
    style.font = FontSmall;
    style.align = TextAlign::Center;
    style.maxLines = 5;
    ui.canvas().text(Rect{static_cast<int16_t>(area.x + 8), static_cast<int16_t>(area.y + 14),
                          static_cast<int16_t>(area.width - 16), static_cast<int16_t>(area.height - 48)},
                     title, style);
    return;
  }
  const int16_t inset = static_cast<int16_t>(area.width / 16);
  const Rect frame{static_cast<int16_t>(area.x + inset), static_cast<int16_t>(area.y + inset),
                   static_cast<int16_t>(area.width - 2 * inset), static_cast<int16_t>(area.height - 2 * inset)};
  ui.canvas().stroke(frame, Paint::solid(Color::Black), 3);
  ui.canvas().stroke(Rect{static_cast<int16_t>(frame.x + 8), static_cast<int16_t>(frame.y + 8),
                          static_cast<int16_t>(frame.width - 16), static_cast<int16_t>(frame.height - 16)},
                     Paint::solid(Color::Black), 1);

  // Title: big, wrapped, centered in the upper half; author below a rule.
  const bool small = area.width < 300;
  const Font titleFont = small ? FontUi : FontTitle;
  TextStyle style;
  style.font = titleFont;
  style.align = TextAlign::Center;
  style.maxLines = 4;
  const int16_t textW = static_cast<int16_t>(frame.width - 40);
  const int16_t titleH = static_cast<int16_t>(ui.lineHeight(titleFont) * 4);
  const Rect titleRect{static_cast<int16_t>(frame.x + 20), static_cast<int16_t>(frame.y + frame.height / 4), textW,
                       titleH};
  ui.canvas().text(titleRect, title, style);
  const int16_t ruleY = static_cast<int16_t>(titleRect.y + titleH + 10);
  ui.hline(static_cast<int16_t>(area.x + area.width / 2 - 30), ruleY, 60, 2);
  if (author != nullptr && author[0] != '\0') {
    ui.text(Rect{static_cast<int16_t>(frame.x + 20), static_cast<int16_t>(ruleY + 14), textW, ui.lineHeight(FontSmall)},
            author, FontSmall, TextAlign::Center);
  }
}

namespace {
void writeThumb(const char* bookPath, const uint8_t* bits) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (f) {
    f.write(bits, kThumbBytes);
    f.close();
  } else {
    Serial.printf("[inkpop] cannot write thumbnail %s\n", path);
  }
}
}  // namespace

void saveThumbFromScreen(Ui& ui, const char* bookPath) {
  uint8_t* bits = static_cast<uint8_t*>(allocLarge(kThumbBytes));
  if (bits == nullptr) return;
  memset(bits, 0xFF, kThumbBytes);
  // Find the picture on screen (skip the white border around a cover that
  // doesn't fill the screen), then cut it to the thumbnail's shape around
  // its middle, so the cover fills its spot on the shelf.
  const int16_t w = ui.width(), h = ui.height();
  int16_t x0 = 0, y0 = 0, x1 = static_cast<int16_t>(w - 1), y1 = static_cast<int16_t>(h - 1);
  auto rowBlank = [&](int16_t y) {
    for (int16_t x = 0; x < w; x += 2) {
      if (getPixel(ui, x, y)) return false;
    }
    return true;
  };
  auto colBlank = [&](int16_t x) {
    for (int16_t y = y0; y <= y1; y += 2) {
      if (getPixel(ui, x, y)) return false;
    }
    return true;
  };
  while (y0 < y1 && rowBlank(y0)) ++y0;
  while (y1 > y0 && rowBlank(y1)) --y1;
  while (x0 < x1 && colBlank(x0)) ++x0;
  while (x1 > x0 && colBlank(x1)) --x1;
  int32_t bw = x1 - x0 + 1, bh = y1 - y0 + 1;
  if (bw < w / 4 || bh < h / 4) {  // hardly anything drawn: use the whole screen
    x0 = 0;
    y0 = 0;
    bw = w;
    bh = h;
  }
  // Crop to the thumbnail's shape (kThumbW:kThumbH), keeping the middle.
  if (bw * kThumbH > bh * kThumbW) {
    const int32_t cw = bh * kThumbW / kThumbH;
    x0 = static_cast<int16_t>(x0 + (bw - cw) / 2);
    bw = cw;
  } else {
    const int32_t ch = bw * kThumbH / kThumbW;
    y0 = static_cast<int16_t>(y0 + (bh - ch) / 2);
    bh = ch;
  }
  // Each thumbnail pixel averages its patch of screen pixels; the share of
  // black is turned back into dots with a 4x4 pattern so grays stay gray.
  static constexpr uint8_t kBayer4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int16_t y = 0; y < kThumbH; ++y) {
    const int32_t sy0 = y0 + y * bh / kThumbH;
    int32_t sy1 = y0 + (y + 1) * bh / kThumbH;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    for (int16_t x = 0; x < kThumbW; ++x) {
      const int32_t sx0 = x0 + x * bw / kThumbW;
      int32_t sx1 = x0 + (x + 1) * bw / kThumbW;
      if (sx1 <= sx0) sx1 = sx0 + 1;
      int32_t black = 0, total = 0;
      for (int32_t sy = sy0; sy < sy1; ++sy) {
        for (int32_t sx = sx0; sx < sx1; ++sx) {
          black += getPixel(ui, static_cast<int16_t>(sx), static_cast<int16_t>(sy)) ? 1 : 0;
          ++total;
        }
      }
      if (black * 16 > kBayer4[y % 4][x % 4] * total + total / 2) {
        bits[y * (kThumbW / 8) + x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
      }
    }
  }
  writeThumb(bookPath, bits);
  freeLarge(bits);
}

void saveThumbRegion(Ui& ui, const char* bookPath, int16_t x0, int16_t y0) {
  uint8_t* bits = static_cast<uint8_t*>(allocLarge(kThumbBytes));
  if (bits == nullptr) return;
  memset(bits, 0xFF, kThumbBytes);
  for (int16_t y = 0; y < kThumbH; ++y) {
    for (int16_t x = 0; x < kThumbW; ++x) {
      if (getPixel(ui, static_cast<int16_t>(x0 + x), static_cast<int16_t>(y0 + y))) {
        bits[y * (kThumbW / 8) + x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
      }
    }
  }
  writeThumb(bookPath, bits);
  freeLarge(bits);
}

bool hasThumb(const char* bookPath) {
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  return SdMan.exists(path);
}

void markNoCover(const char* bookPath) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (f) f.close();
}

void forgetThumb(const char* bookPath) {
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  SdMan.remove(path);
}

bool drawThumb(Ui& ui, const char* bookPath, int16_t x, int16_t y) {
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) {
    // Not opened yet: a built-in cover can still be shown.
    const BuiltinCover* builtin = builtinCoverFor(bookPath);
    return builtin != nullptr && drawBuiltinCover(ui, builtin, Rect{x, y, kThumbW, kThumbH});
  }
  uint8_t* bits = static_cast<uint8_t*>(allocLarge(kThumbBytes));
  if (bits == nullptr) {
    f.close();
    return false;
  }
  const int n = f.read(bits, kThumbBytes);
  f.close();
  if (n != static_cast<int>(kThumbBytes)) {
    freeLarge(bits);
    return false;
  }
  for (int16_t ty = 0; ty < kThumbH; ++ty) {
    for (int16_t tx = 0; tx < kThumbW; ++tx) {
      const bool white = bits[ty * (kThumbW / 8) + tx / 8] & (0x80 >> (tx % 8));
      setPixel(ui, static_cast<int16_t>(x + tx), static_cast<int16_t>(y + ty), !white);
    }
  }
  freeLarge(bits);
  return true;
}

void drawCoverSmall(Ui& ui, const char* bookPath, const char* title, const char* author, Rect area) {
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (f) {
    uint8_t* bits = static_cast<uint8_t*>(allocLarge(kThumbBytes));
    if (bits != nullptr) {
      const int n = f.read(bits, kThumbBytes);
      f.close();
      if (n == static_cast<int>(kThumbBytes)) {
        blitShrunk(ui, bits, kThumbW, kThumbH, area);
        freeLarge(bits);
        return;
      }
      freeLarge(bits);
    } else {
      f.close();
    }
  }
  const BuiltinCover* builtin = builtinCoverFor(bookPath);
  if (builtin != nullptr && drawBuiltinCover(ui, builtin, area)) return;
  drawPlainCover(ui, area, title, author);
}

bool drawThumbFullScreen(Ui& ui, const char* bookPath) {
  char path[48];
  cardPath(bookPath, "thm", path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) {
    const BuiltinCover* builtin = builtinCoverFor(bookPath);
    return builtin != nullptr && drawBuiltinCover(ui, builtin, Rect{0, 0, ui.width(), ui.height()});
  }
  uint8_t* bits = static_cast<uint8_t*>(allocLarge(kThumbBytes));
  if (bits == nullptr) {
    f.close();
    return false;
  }
  const int n = f.read(bits, kThumbBytes);
  f.close();
  if (n != static_cast<int>(kThumbBytes)) {
    freeLarge(bits);
    return false;
  }
  for (int16_t y = 0; y < ui.height(); ++y) {
    for (int16_t x = 0; x < ui.width(); ++x) {
      const int16_t tx = static_cast<int16_t>(x * kThumbW / ui.width()), ty = static_cast<int16_t>(y * kThumbH / ui.height());
      const bool white = bits[ty * (kThumbW / 8) + tx / 8] & (0x80 >> (tx % 8));
      setPixel(ui, x, y, !white);
    }
  }
  freeLarge(bits);
  return true;
}

bool drawSleepPicture(Ui& ui) { return drawBmpFile(ui, "/sleep.bmp"); }

bool drawBmpFile(Ui& ui, const char* path) {
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  uint8_t h[54];
  if (f.read(h, sizeof(h)) != static_cast<int>(sizeof(h)) || h[0] != 'B' || h[1] != 'M') {
    f.close();
    return false;
  }
  auto u32 = [&](int o) { return static_cast<uint32_t>(h[o] | (h[o + 1] << 8) | (h[o + 2] << 16) | (h[o + 3] << 24)); };
  const uint32_t dataOffset = u32(10);
  const int32_t bw = static_cast<int32_t>(u32(18));
  int32_t bh = static_cast<int32_t>(u32(22));
  const uint16_t bpp = static_cast<uint16_t>(h[28] | (h[29] << 8));
  const uint32_t compression = u32(30);
  const bool bottomUp = bh > 0;
  if (bh < 0) bh = -bh;
  if (bw <= 0 || bh <= 0 || bw > 4000 || bh > 4000 || compression != 0 || (bpp != 8 && bpp != 24 && bpp != 32)) {
    Serial.println("[inkpop] sleep.bmp: unsupported format (use an uncompressed 8/24/32-bit BMP)");
    f.close();
    return false;
  }
  // 8-bit images carry a gray/colour palette right after the header.
  uint8_t palette[256];
  if (bpp == 8) {
    const uint32_t headerSize = u32(14);
    if (!f.seekSet(14 + headerSize)) {
      f.close();
      return false;
    }
    uint8_t entry[4];
    for (int i = 0; i < 256; ++i) {
      if (f.read(entry, 4) != 4) break;
      palette[i] = static_cast<uint8_t>((entry[0] * 29 + entry[1] * 150 + entry[2] * 77) >> 8);
    }
  }
  const uint32_t rowBytes = ((static_cast<uint32_t>(bw) * bpp / 8) + 3) & ~3u;
  uint8_t* row = static_cast<uint8_t*>(allocLarge(rowBytes));
  if (row == nullptr) {
    f.close();
    return false;
  }
  // Fit to the screen, keeping the shape; ordered dither to black and white.
  const int32_t sw = ui.width(), sh = ui.height();
  int32_t w = sw, hgt = bh * sw / bw;
  if (hgt > sh) {
    hgt = sh;
    w = bw * sh / bh;
  }
  const int16_t x0 = static_cast<int16_t>((sw - w) / 2), y0 = static_cast<int16_t>((sh - hgt) / 2);
  static constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  int32_t loadedRow = -1;
  for (int32_t y = 0; y < hgt; ++y) {
    const int32_t sy = y * bh / hgt;
    if (sy != loadedRow) {
      const int32_t fileRow = bottomUp ? bh - 1 - sy : sy;
      if (!f.seekSet(dataOffset + static_cast<uint32_t>(fileRow) * rowBytes) || f.read(row, rowBytes) != static_cast<int>(rowBytes)) {
        break;
      }
      loadedRow = sy;
    }
    for (int32_t x = 0; x < w; ++x) {
      const int32_t sx = x * bw / w;
      uint8_t gray;
      if (bpp == 8) {
        gray = palette[row[sx]];
      } else {
        const uint8_t* p = row + sx * (bpp / 8);
        gray = static_cast<uint8_t>((p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8);  // BGR
      }
      const int16_t px = static_cast<int16_t>(x0 + x), py = static_cast<int16_t>(y0 + y);
      setPixel(ui, px, py, gray < kBayer[py % 4][px % 4] * 16 + 8);
    }
  }
  freeLarge(row);
  f.close();
  return true;
}

void saveBookCard(const char* bookPath, const BookCard& card) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  char path[48];
  cardPath(bookPath, "inf", path, sizeof(path));
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return;
  char text[400];
  const int n = snprintf(text, sizeof(text), "%s\n%s\n%d\n%d\n", card.title.c_str(), card.author.c_str(), card.percent,
                         card.finished ? 1 : 0);
  f.write(reinterpret_cast<const uint8_t*>(text), static_cast<size_t>(n > 0 ? n : 0));
  f.close();
}

bool loadBookCard(const char* bookPath, BookCard* card) {
  char path[48];
  cardPath(bookPath, "inf", path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  char text[400];
  const int n = f.read(text, sizeof(text) - 1);
  f.close();
  if (n <= 0) return false;
  text[n] = '\0';
  char* line2 = strchr(text, '\n');
  if (line2 == nullptr) return false;
  *line2++ = '\0';
  char* line3 = strchr(line2, '\n');
  if (line3 != nullptr) *line3++ = '\0';
  card->title = text;
  card->author = line2;
  card->percent = line3 != nullptr ? atoi(line3) : 0;
  char* line4 = line3 != nullptr ? strchr(line3, '\n') : nullptr;
  card->finished = line4 != nullptr && atoi(line4 + 1) == 1;
  return true;
}

}  // namespace inkpop
