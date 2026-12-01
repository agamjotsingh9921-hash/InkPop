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
  return true;
}

void SdBookSource::close() {
  if (file_) file_.close();
  size_ = 0;
}

int32_t SdBookSource::readAt(uint64_t offset, void* dst, uint32_t len) {
  if (!file_ || !file_.seekSet(offset)) return -1;
  return static_cast<int32_t>(file_.read(dst, len));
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
  return static_cast<bool>(writeFile_);
}

bool SdCacheStorage::write(const void* data, uint32_t len) {
  return writeFile_ && writeFile_.write(static_cast<const uint8_t*>(data), len) == len;
}

bool SdCacheStorage::endWrite() {
  if (!writeFile_) return false;
  const bool ok = writeFile_.sync();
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

// ------------------------------------------------------------------ memory

void* allocLarge(size_t bytes) {
#if defined(ESP_PLATFORM)
  void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p == nullptr) Serial.printf("[inkpop] PSRAM allocation of %u bytes failed\n", static_cast<unsigned>(bytes));
  return p;
#else
  return malloc(bytes);
#endif
}

void freeLarge(void* p) { free(p); }

// ------------------------------------------------------------------- fonts

#if defined(ESP_PLATFORM)
// Embedded by PlatformIO (board_build.embed_files in platformio.ini).
extern const uint8_t regular_start[] asm("_binary_assets_fonts_LiberationSerif_Regular_ttf_start");
extern const uint8_t regular_end[] asm("_binary_assets_fonts_LiberationSerif_Regular_ttf_end");
extern const uint8_t bold_start[] asm("_binary_assets_fonts_LiberationSerif_Bold_ttf_start");
extern const uint8_t bold_end[] asm("_binary_assets_fonts_LiberationSerif_Bold_ttf_end");
extern const uint8_t italic_start[] asm("_binary_assets_fonts_LiberationSerif_Italic_ttf_start");
extern const uint8_t italic_end[] asm("_binary_assets_fonts_LiberationSerif_Italic_ttf_end");
extern const uint8_t bolditalic_start[] asm("_binary_assets_fonts_LiberationSerif_BoldItalic_ttf_start");
extern const uint8_t bolditalic_end[] asm("_binary_assets_fonts_LiberationSerif_BoldItalic_ttf_end");

bool bookFace(FaceStyle style, const uint8_t** data, uint32_t* len) {
  const uint8_t* s = regular_start;
  const uint8_t* e = regular_end;
  switch (style) {
    case FaceStyle::Regular: break;
    case FaceStyle::Bold: s = bold_start; e = bold_end; break;
    case FaceStyle::Italic: s = italic_start; e = italic_end; break;
    case FaceStyle::BoldItalic: s = bolditalic_start; e = bolditalic_end; break;
  }
  *data = s;
  *len = static_cast<uint32_t>(e - s);
  return *len > 0;
}
#endif

}  // namespace inkpop
