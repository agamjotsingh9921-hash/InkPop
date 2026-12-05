#pragma once
// InkPop drawing helpers: one portrait canvas over the panel framebuffer, with
// InkPop's font slots. Everything is drawn in logical portrait coordinates.

#include <EInkDisplay.h>
#include <FreeInkUIDisplayTarget.h>

namespace inkpop {

using freeink::ui::Color;
using freeink::ui::Paint;
using freeink::ui::Rect;
using freeink::ui::TextAlign;
using freeink::ui::TextStyle;

// Font slots on the canvas.
enum Font : freeink::ui::FontId {
  FontSmall = 0,  // Inter 16: status lines, hints
  FontUi = 1,     // Inter 20: list rows, buttons
  FontTitle = 2,  // Inter Bold 30: screen titles
  FontBook = 3,   // DejaVu Serif 22: book text
};

class Ui {
 public:
  explicit Ui(EInkDisplay& display) : display_(display) {}

  // Call once after display.begin(), when the framebuffer exists.
  bool begin();

  freeink::ui::DisplayTarget& canvas() { return *canvas_; }
  int16_t width() const { return canvas_->logicalWidth(); }
  int16_t height() const { return canvas_->logicalHeight(); }
  int16_t lineHeight(Font f) const { return canvas_->lineHeight(f); }
  int16_t textWidth(Font f, const char* s) const { return canvas_->measureText(f, s, TextStyle{}).width; }

  void clear() { canvas_->fill(Rect{0, 0, width(), height()}, Paint::solid(Color::White)); }
  void text(Rect r, const char* s, Font f, TextAlign align = TextAlign::Left, bool inverted = false);
  // Faux bold: drawn twice, one pixel apart.
  void boldText(Rect r, const char* s, Font f, TextAlign align = TextAlign::Left, bool inverted = false);
  void fill(Rect r, Color c) { canvas_->fill(r, Paint::solid(c)); }
  void hline(int16_t x, int16_t y, int16_t w, uint8_t thickness = 1);

  // The raw panel framebuffer, for renderers that draw into it directly.
  uint8_t* framebuffer() { return display_.getFrameBuffer(); }
  int16_t panelWidth() const { return static_cast<int16_t>(display_.getDisplayWidth()); }
  int16_t panelHeight() const { return static_cast<int16_t>(display_.getDisplayHeight()); }
  int16_t panelWidthBytes() const { return static_cast<int16_t>(display_.getDisplayWidthBytes()); }

  // Push the framebuffer to the panel. Every Nth fast refresh is promoted to a
  // full refresh to clear e-ink ghosting.
  void present(bool forceFull = false);
  // Starts a quick refresh and returns right away (the panel finishes on its
  // own); for things that follow a finger. busy() is true until it's done.
  void presentAsync() {
    display_.displayBufferAsync(EInkDisplay::FAST_REFRESH);
    ++fastRefreshes_;
  }
  bool busy() { return display_.refreshBusy(); }

  // The status bar across the top: date, time and battery. The battery text
  // comes from a function the app provides (nullptr = hide it).
  using BatteryTextFn = const char* (*)();
  static void setBatteryText(BatteryTextFn fn) { batteryText_ = fn; }
  void drawStatusBar(bool inverted = false);
  // The status bar on book pages (can be hidden in Settings).
  void drawReaderStatusBar() {
    if (readerStatusBar_) drawStatusBar();
  }
  static void setReaderStatusBar(bool on) { readerStatusBar_ = on; }
  // A full (flashing) refresh every `n` screen updates.
  void setFullRefreshEvery(uint8_t n) { fullRefreshEvery_ = n < 1 ? 1 : n; }
  // Readers with no touchscreen: hints talk about buttons instead of taps.
  void setButtonsOnly(bool on) { buttonsOnly_ = on; }
  // Landscape reading: the screen turned sideways (the panel's own way round).
  // Everything drawn through the canvas follows; code that writes pixels
  // itself maps them with toPanel().
  void setLandscape(bool on) {
    landscape_ = on;
    canvas_->setOrientation(on ? freeink::ui::Orientation::LandscapeCounterClockwise : freeink::ui::Orientation::Portrait);
  }
  bool landscape() const { return landscape_; }
  void toPanel(int16_t lx, int16_t ly, int16_t* px, int16_t* py) const {
    if (landscape_) {
      *px = lx;
      *py = ly;
    } else {
      *px = ly;
      *py = static_cast<int16_t>(panelHeight() - 1 - lx);
    }
  }
  bool buttonsOnly() const { return buttonsOnly_; }
  const char* hint(const char* touch, const char* buttons) const { return buttonsOnly_ ? buttons : touch; }

  // A ring that fills clockwise from the top as `percent` goes 0..100.
  void progressRing(int16_t cx, int16_t cy, int16_t radius, int16_t thickness, int percent);

  // Touch arrives in panel coordinates; convert to portrait canvas coordinates.
  freeink::ui::Point touchToCanvas(float nx, float ny) const;

 private:
  uint8_t fullRefreshEvery_ = 10;
  bool buttonsOnly_ = false;
  bool landscape_ = false;
  static inline bool readerStatusBar_ = true;
  static inline BatteryTextFn batteryText_ = nullptr;
  EInkDisplay& display_;
  freeink::ui::DisplayTarget* canvas_ = nullptr;
  uint8_t fastRefreshes_ = 0;
};

// Height of the status bar at the top of every screen.
constexpr int16_t kStatusBarH = 30;

// The footer under a book page: title on the left; page info, percent and a
// progress ring on the right.
constexpr int16_t kBookFooterH = 40;
void drawBookFooter(Ui& ui, int16_t marginX, const char* title, const char* pageInfo, int percent);

}  // namespace inkpop
