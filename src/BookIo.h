#pragma once
// Connects the FreeInkBook engine to the SD card: the .epub file it reads, and
// a per-book cache folder where laid-out pages are stored.

#include <BookStorage.h>
#include <SdFat.h>

#include <cstddef>
#include <cstdint>

namespace inkpop {

// Reads the book file at arbitrary offsets.
class SdBookSource : public freeink::book::BookSource {
 public:
  bool open(const char* path);
  void close();
  int32_t readAt(uint64_t offset, void* dst, uint32_t len) override;
  uint64_t size() const override { return size_; }

 private:
  // Book data is read through a 32 KB window: the engine asks for many small
  // pieces in a row, and one large SD read is much faster than many tiny ones.
#if INKPOP_LITE
  static constexpr uint32_t kWindow = 4 * 1024;  // X3: little RAM
#else
  static constexpr uint32_t kWindow = 32 * 1024;
#endif
  FsFile file_;
  uint64_t size_ = 0;
  uint8_t* window_ = nullptr;  // PSRAM, allocated once
  uint64_t windowStart_ = 0;
  uint32_t windowLen_ = 0;
};

// Cache files live in one folder per book, e.g. /.inkpop/1a2b3c4d/.
class SdCacheStorage : public freeink::book::CacheStorage {
 public:
  bool openFolder(const char* folder);
  void close();

  bool exists(const char* name) override;
  bool remove(const char* name) override;
  int64_t fileSize(const char* name) override;
  int32_t readAt(const char* name, uint32_t offset, void* dst, uint32_t len) override;
  bool beginWrite(const char* name) override;
  bool write(const void* data, uint32_t len) override;
  bool endWrite() override;

 private:
  const char* path(const char* name);
  bool openForRead(const char* name);

  bool flushWrite();

  // Page caches are written through a 32 KB buffer for the same reason.
#if INKPOP_LITE
  static constexpr uint32_t kWriteBuffer = 4 * 1024;
#else
  static constexpr uint32_t kWriteBuffer = 32 * 1024;
#endif
  uint8_t* writeBuf_ = nullptr;  // PSRAM, allocated once
  uint32_t writeLen_ = 0;
  char folder_[64] = {0};
  char path_[160] = {0};
  char readName_[96] = {0};  // name of the file held open in readFile_
  FsFile readFile_;
  FsFile writeFile_;
};

// Reading positions, one small file per book in /.inkpop/pos/, plus the path
// of the last book read in /.inkpop/last.txt. A position is two numbers whose
// meaning depends on the format (EPUB: chapter and character; TXT: byte offset).
struct ReadingPosition {
  uint32_t a = 0;
  uint32_t b = 0;
};
uint32_t pathId(const char* path);  // short stable id for a book path
// Name of a book's page-cache folder: FNV-1a of its path and file size.
uint32_t bookCacheId(const char* path, uint64_t size);
bool loadPosition(const char* bookPath, ReadingPosition* out);
void savePosition(const char* bookPath, const ReadingPosition& pos);
// `wasOpen`: the book was still open when the reader went to sleep, so it
// should open again on wake.
bool loadLastBook(char* pathOut, size_t cap, bool* wasOpen);
void saveLastBook(const char* bookPath, bool open);

// Reading position saved by the CrossInk / CrossPoint firmware for this book,
// so switching to InkPop doesn't lose your place. Found by matching the book's
// path in /.crosspoint/epub_*/progress-path.bin, then reading progress.bin.
struct CrossInkPosition {
  uint32_t spine = 0;
  uint32_t page = 0;
  uint32_t pageCount = 0;  // 0 when the old file didn't record it
};
bool importCrossInkPosition(const char* bookPath, CrossInkPosition* out);

// Large working buffers: PSRAM on the device, normal memory elsewhere.
void* allocLarge(size_t bytes);
void freeLarge(void* p);

// The embedded book typefaces (Liberation Serif and Liberation Sans), one face
// per style.
enum class FaceStyle : uint8_t { Regular, Bold, Italic, BoldItalic };
bool bookFace(FaceStyle style, bool sans, const uint8_t** data, uint32_t* len);

}  // namespace inkpop
