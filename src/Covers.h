#pragma once
// Book covers that don't come from the book file itself:
//  - InkPop's own designs for the 30 classics that ship on the X4 Pro,
//    matched by file name (tools/make_covers.py draws them);
//  - a plain title-and-author cover for any other book without a cover.
// Also: small cover thumbnails saved per book for the home screen.

#include <WString.h>

#include <cstdint>

#include "Ui.h"

namespace inkpop {

struct BuiltinCover;

// The built-in cover for a book file, or nullptr.
const BuiltinCover* builtinCoverFor(const char* bookPath);
const char* builtinCoverAuthor(const BuiltinCover* cover);

// Draws a built-in cover, scaled to fit `area` (logical coordinates).
bool drawBuiltinCover(Ui& ui, const BuiltinCover* cover, Rect area);

// Draws a simple cover with the title and author inside `area`.
void drawPlainCover(Ui& ui, Rect area, const char* title, const char* author);

// Thumbnails: a half-size copy (240x400) of the whole cover screen.
constexpr int16_t kThumbW = 240;
constexpr int16_t kThumbH = 400;
// Books shown with a built-in cover keep no thumbnail file: drawThumb() and
// drawThumbFullScreen() draw the built-in picture instead.
// Deletes a book's thumbnail (it is made again when the book next opens).
void forgetThumb(const char* bookPath);
// Records that a book has no cover picture (an empty thumbnail file), so it
// isn't looked for again; covers are then drawn from the title.
void markNoCover(const char* bookPath);
// Saves the cover currently on screen as the thumbnail for `bookPath`.
void saveThumbFromScreen(Ui& ui, const char* bookPath);
// Saves the kThumbW x kThumbH pixels at (x0, y0) on screen as the thumbnail.
void saveThumbRegion(Ui& ui, const char* bookPath, int16_t x0, int16_t y0);
bool hasThumb(const char* bookPath);
// Draws the saved thumbnail at (x, y); false if there is none.
bool drawThumb(Ui& ui, const char* bookPath, int16_t x, int16_t y);

// Draws a book's cover shrunk into `area` (bookshelves): its saved thumbnail,
// else its built-in cover, else a plain title cover. Shades of gray in the
// shrunk picture are kept with a fine dot pattern.
void drawCoverSmall(Ui& ui, const char* bookPath, const char* title, const char* author, Rect area);

// Draws the saved thumbnail at double size, filling the screen (sleep screen).
bool drawThumbFullScreen(Ui& ui, const char* bookPath);

// Draws a BMP file from the SD card fitted to the screen (same formats as below).
bool drawBmpFile(Ui& ui, const char* path);
// Draws /sleep.bmp from the SD card, fitted to the screen. Supports
// uncompressed BMP images with 8, 24 or 32 bits per pixel.
bool drawSleepPicture(Ui& ui);

// Title, author and progress, saved per book for the home screen.
struct BookCard {
  String title;
  String author;
  int percent = 0;
  bool finished = false;  // marked as finished (or reached the end)
};
void saveBookCard(const char* bookPath, const BookCard& card);
bool loadBookCard(const char* bookPath, BookCard* card);

}  // namespace inkpop
