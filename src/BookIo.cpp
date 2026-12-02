#include "BookIo.h"

#include <Arduino.h>
#include <SDCardManager.h>

#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

namespace inkpop {

// ------------------------------------------------------------- book source

bool SdBookSource::open(const char* path) {
  close();
  if (!SdMan.openFileForRead("EPUB", path, file_)) return false;
  size_ = file_.fileSize();
  if (window_ == nullptr) window_ = static_cast<uint8_t*>(allocLarge(kWindow));
  windowLen_ = 0;
  return true;
}

void SdBookSource::close() {
  if (file_) file_.close();
  size_ = 0;
  windowLen_ = 0;
}

int32_t SdBookSource::readAt(uint64_t offset, void* dst, uint32_t len) {
  if (!file_) return -1;
  // Big reads, or no window memory: read straight from the card.
  if (window_ == nullptr || len >= kWindow / 2) {
    if (!file_.seekSet(offset)) return -1;
    return static_cast<int32_t>(file_.read(dst, len));
  }
  if (offset >= size_) return 0;
  // Refill the window when the request isn't fully inside it.
  if (offset < windowStart_ || offset + len > windowStart_ + windowLen_) {
    const uint64_t start = offset & ~static_cast<uint64_t>(511);  // whole SD sectors
    if (!file_.seekSet(start)) return -1;
    const int n = file_.read(window_, kWindow);
    if (n <= 0) return -1;
    windowStart_ = start;
    windowLen_ = static_cast<uint32_t>(n);
  }
  const uint64_t avail = windowStart_ + windowLen_ - offset;
  const uint32_t n = static_cast<uint32_t>(len < avail ? len : avail);
  memcpy(dst, window_ + (offset - windowStart_), n);
  return static_cast<int32_t>(n);
}

// ----------------------------------------------------------- cache storage

bool SdCacheStorage::openFolder(const char* folder) {
  close();
  snprintf(folder_, sizeof(folder_), "%s", folder);
  if (!SdMan.exists(folder_) && !SdMan.mkdir(folder_, true)) {
    Serial.printf("[inkpop] cannot create cache folder %s\n", folder_);
    return false;
  }
  return true;
}

void SdCacheStorage::close() {
  if (readFile_) readFile_.close();
  if (writeFile_) writeFile_.close();
  readName_[0] = '\0';
}

const char* SdCacheStorage::path(const char* name) {
  snprintf(path_, sizeof(path_), "%s/%s", folder_, name);
  return path_;
}

bool SdCacheStorage::openForRead(const char* name) {
  // Page turns read the same chapter file repeatedly; keep it open.
  if (readFile_ && strcmp(readName_, name) == 0) return true;
  if (readFile_) readFile_.close();
  readName_[0] = '\0';
  readFile_ = SdMan.open(path(name), O_RDONLY);
  if (!readFile_) return false;
  snprintf(readName_, sizeof(readName_), "%s", name);
  return true;
}

bool SdCacheStorage::exists(const char* name) { return SdMan.exists(path(name)); }

bool SdCacheStorage::remove(const char* name) {
  if (strcmp(readName_, name) == 0 && readFile_) {
    readFile_.close();
    readName_[0] = '\0';
  }
  return SdMan.remove(path(name));
}

int64_t SdCacheStorage::fileSize(const char* name) {
  if (!openForRead(name)) return -1;
  return static_cast<int64_t>(readFile_.fileSize());
}

int32_t SdCacheStorage::readAt(const char* name, uint32_t offset, void* dst, uint32_t len) {
  if (!openForRead(name) || !readFile_.seekSet(offset)) return -1;
  return static_cast<int32_t>(readFile_.read(dst, len));
}

bool SdCacheStorage::beginWrite(const char* name) {
  if (strcmp(readName_, name) == 0 && readFile_) {
    readFile_.close();  // about to replace the file we were reading
    readName_[0] = '\0';
  }
  writeFile_ = SdMan.open(path(name), O_WRONLY | O_CREAT | O_TRUNC);
  if (!writeFile_) Serial.printf("[inkpop] cannot write %s\n", path_);
  if (writeBuf_ == nullptr) writeBuf_ = static_cast<uint8_t*>(allocLarge(kWriteBuffer));
  writeLen_ = 0;
  return static_cast<bool>(writeFile_);
}

bool SdCacheStorage::flushWrite() {
  if (writeLen_ == 0) return true;
  const bool ok = writeFile_.write(writeBuf_, writeLen_) == writeLen_;
  writeLen_ = 0;
  return ok;
}

bool SdCacheStorage::write(const void* data, uint32_t len) {
  if (!writeFile_) return false;
  if (writeBuf_ == nullptr) return writeFile_.write(static_cast<const uint8_t*>(data), len) == len;
  const uint8_t* p = static_cast<const uint8_t*>(data);
  while (len > 0) {
    const uint32_t room = kWriteBuffer - writeLen_;
    const uint32_t n = len < room ? len : room;
    memcpy(writeBuf_ + writeLen_, p, n);
    writeLen_ += n;
    p += n;
    len -= n;
    if (writeLen_ == kWriteBuffer && !flushWrite()) return false;
  }
  return true;
}

bool SdCacheStorage::endWrite() {
  if (!writeFile_) return false;
  bool ok = flushWrite();
  ok = writeFile_.sync() && ok;
  writeFile_.close();
  return ok;
}

// --------------------------------------------------------------- positions

namespace {
constexpr const char* kPosFolder = "/.inkpop/pos";
constexpr const char* kLastBookFile = "/.inkpop/last.txt";

void posPath(const char* bookPath, char* out, size_t cap) {
  snprintf(out, cap, "%s/%08lx.txt", kPosFolder, static_cast<unsigned long>(pathId(bookPath)));
}

// Writes `text` to `path`, replacing the file.
bool writeSmallFile(const char* path, const char* text) {
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) {
    Serial.printf("[inkpop] cannot write %s\n", path);
    return false;
  }
  const size_t n = strlen(text);
  const bool ok = f.write(reinterpret_cast<const uint8_t*>(text), n) == n;
  f.close();
  return ok;
}

// Reads up to cap-1 bytes of `path` into `out` (NUL-terminated).
bool readSmallFile(const char* path, char* out, size_t cap) {
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  const int n = f.read(out, cap - 1);
  f.close();
  if (n <= 0) return false;
  out[n] = '\0';
  return true;
}
}  // namespace

uint32_t pathId(const char* path) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (const char* p = path; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
  return h;
}

bool loadPosition(const char* bookPath, ReadingPosition* out) {
  char path[48];
  char text[48];
  posPath(bookPath, path, sizeof(path));
  unsigned long a = 0, b = 0;
  if (!readSmallFile(path, text, sizeof(text)) || sscanf(text, "%lu %lu", &a, &b) != 2) return false;
  out->a = static_cast<uint32_t>(a);
  out->b = static_cast<uint32_t>(b);
  return true;
}

void savePosition(const char* bookPath, const ReadingPosition& pos) {
  if (!SdMan.exists(kPosFolder)) SdMan.mkdir(kPosFolder, true);
  char path[48];
  char text[48];
  posPath(bookPath, path, sizeof(path));
  snprintf(text, sizeof(text), "%lu %lu\n", static_cast<unsigned long>(pos.a), static_cast<unsigned long>(pos.b));
  writeSmallFile(path, text);
}

uint32_t bookCacheId(const char* path, uint64_t size) {
  uint32_t h = 2166136261u;
  for (const char* p = path; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
  for (int i = 0; i < 8; ++i) h = (h ^ static_cast<uint8_t>(size >> (8 * i))) * 16777619u;
  return h;
}

bool loadLastBook(char* pathOut, size_t cap, bool* wasOpen) {
  *wasOpen = false;
  if (!readSmallFile(kLastBookFile, pathOut, cap)) return false;
  char* nl = strchr(pathOut, '\n');  // file: "<path>\n<open|closed>\n"
  if (nl != nullptr) {
    *nl = '\0';
    *wasOpen = strncmp(nl + 1, "open", 4) == 0;
  }
  return pathOut[0] == '/';
}

void saveLastBook(const char* bookPath, bool open) {
  if (!SdMan.exists("/.inkpop")) SdMan.mkdir("/.inkpop", true);
  char text[320];
  snprintf(text, sizeof(text), "%s\n%s\n", bookPath, open ? "open" : "closed");
  writeSmallFile(kLastBookFile, text);
}

// ----------------------------------------------------- CrossInk positions

namespace {

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// IEEE CRC-32, used by CrossInk's progress records.
uint32_t crc32(const uint8_t* data, size_t len) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    c ^= data[i];
    for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

// Reads one progress slot. Versioned records (20 bytes) carry a sequence
// number; legacy 4/6/10-byte records count as sequence 0.
bool readProgressSlot(const char* path, CrossInkPosition* out, uint32_t* seq, bool* versioned) {
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  uint8_t b[20];
  const int n = f.read(b, sizeof(b));
  f.close();
  if (n >= 20 && b[10] == 0xC5) {
    if (crc32(b, 16) != le32(b + 16)) return false;
    out->spine = le16(b);
    out->page = le16(b + 2);
    out->pageCount = le16(b + 4);
    *seq = le32(b + 12);
    *versioned = true;
    return true;
  }
  if (n == 4 || n == 6 || n == 10) {
    out->spine = le16(b);
    out->page = le16(b + 2);
    out->pageCount = n >= 6 ? le16(b + 4) : 0;
    *seq = 0;
    *versioned = false;
    return true;
  }
  return false;
}

// True when the file at `path` mentions `bookPath` (the stored book path).
bool fileMentions(const char* path, const char* bookPath) {
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  char buf[1100];
  const int n = f.read(buf, sizeof(buf));
  f.close();
  const size_t len = strlen(bookPath);
  if (n <= 0 || len == 0) return false;
  for (int i = 0; i + static_cast<int>(len) <= n; ++i) {
    if (memcmp(buf + i, bookPath, len) == 0) return true;
  }
  return false;
}

}  // namespace

bool importCrossInkPosition(const char* bookPath, CrossInkPosition* out) {
  FsFile dir = SdMan.open("/.crosspoint", O_RDONLY);
  if (!dir || !dir.isDir()) return false;
  char name[64];
  char path[160];
  bool found = false;
  FsFile entry;
  while (!found && entry.openNext(&dir, O_RDONLY)) {
    entry.getName(name, sizeof(name));
    const bool isDir = entry.isDir();
    entry.close();
    if (!isDir || strncmp(name, "epub_", 5) != 0) continue;
    snprintf(path, sizeof(path), "/.crosspoint/%s/progress-path.bin", name);
    if (!fileMentions(path, bookPath)) continue;

    // Newest valid slot wins: progress.bin or progress.bin.bak.
    CrossInkPosition a, b;
    uint32_t seqA = 0, seqB = 0;
    bool verA = false, verB = false;
    snprintf(path, sizeof(path), "/.crosspoint/%s/progress.bin", name);
    const bool okA = readProgressSlot(path, &a, &seqA, &verA);
    snprintf(path, sizeof(path), "/.crosspoint/%s/progress.bin.bak", name);
    const bool okB = readProgressSlot(path, &b, &seqB, &verB);
    if (okA && okB) {
      const bool bNewer = (verB && !verA) || (verA == verB && static_cast<int32_t>(seqB - seqA) > 0);
      *out = bNewer ? b : a;
    } else if (okA || okB) {
      *out = okA ? a : b;
    } else {
      continue;
    }
    found = true;
  }
  dir.close();
  if (found) {
    Serial.printf("[inkpop] CrossInk position for %s: chapter %u page %u/%u\n", bookPath,
                  static_cast<unsigned>(out->spine), static_cast<unsigned>(out->page),
                  static_cast<unsigned>(out->pageCount));
  }
  return found;
}

// ------------------------------------------------------------------ memory

void* allocLarge(size_t bytes) {
#if defined(ESP_PLATFORM)
  // PSRAM when the reader has it (X4 Pro, X4 Classic), else ordinary RAM (X3).
  void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p == nullptr) p = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
  if (p == nullptr) {
    Serial.printf("[inkpop] allocation of %u bytes failed (largest free block %u)\n", static_cast<unsigned>(bytes),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  }
  return p;
#else
  return malloc(bytes);
#endif
}

void freeLarge(void* p) { free(p); }

// ------------------------------------------------------------------- fonts

#if defined(ESP_PLATFORM)
// Embedded by PlatformIO (board_build.embed_files in platformio.ini).
#define INKPOP_FONT(var, file)                                             \
  extern const uint8_t var##_start[] asm("_binary_assets_fonts_" file "_ttf_start"); \
  extern const uint8_t var##_end[] asm("_binary_assets_fonts_" file "_ttf_end");
INKPOP_FONT(serif_r, "LiberationSerif_Regular")
INKPOP_FONT(serif_b, "LiberationSerif_Bold")
INKPOP_FONT(serif_i, "LiberationSerif_Italic")
INKPOP_FONT(serif_bi, "LiberationSerif_BoldItalic")
INKPOP_FONT(sans_r, "LiberationSans_Regular")
INKPOP_FONT(sans_b, "LiberationSans_Bold")
INKPOP_FONT(sans_i, "LiberationSans_Italic")
INKPOP_FONT(sans_bi, "LiberationSans_BoldItalic")
#undef INKPOP_FONT

bool bookFace(FaceStyle style, bool sans, const uint8_t** data, uint32_t* len) {
  const uint8_t* const starts[2][4] = {{serif_r_start, serif_b_start, serif_i_start, serif_bi_start},
                                       {sans_r_start, sans_b_start, sans_i_start, sans_bi_start}};
  const uint8_t* const ends[2][4] = {{serif_r_end, serif_b_end, serif_i_end, serif_bi_end},
                                     {sans_r_end, sans_b_end, sans_i_end, sans_bi_end}};
  const int f = sans ? 1 : 0;
  const int i = static_cast<int>(style);
  *data = starts[f][i];
  *len = static_cast<uint32_t>(ends[f][i] - starts[f][i]);
  return *len > 0;
}
#endif

}  // namespace inkpop
