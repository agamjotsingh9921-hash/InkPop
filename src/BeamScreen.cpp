#include "BeamScreen.h"

#include <Arduino.h>

#include "Beam.h"
#include "Qr.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kQrY = 150;
constexpr int16_t kQrBox = 200;

Rect doneRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(ui.height() - 74), static_cast<int16_t>(ui.width() - 2 * kPad), 56};
}

void drawQr(Ui& ui, const char* text, int16_t x, int16_t y, int16_t box) {
  QrCode qr;
  if (!qr.encode(text)) return;
  const int n = qr.size();
  const int16_t scale = static_cast<int16_t>(box / (n + 2));  // keep a quiet zone of one module each side
  const int16_t ox = static_cast<int16_t>(x + (box - n * scale) / 2);
  const int16_t oy = static_cast<int16_t>(y + (box - n * scale) / 2);
  for (int my = 0; my < n; ++my) {
    for (int mx = 0; mx < n; ++mx) {
      if (qr.dark(mx, my)) {
        ui.fill(Rect{static_cast<int16_t>(ox + mx * scale), static_cast<int16_t>(oy + my * scale), scale, scale},
                Color::Black);
      }
    }
  }
}

void step(Ui& ui, int16_t x, int16_t w, const char* number, const char* title) {
  const int16_t y = static_cast<int16_t>(kQrY - 40);
  const Rect dot{x, y, 30, 30};
  ui.canvas().fill(dot, Paint::solid(Color::Black), 15);
  ui.text(Rect{dot.x, static_cast<int16_t>(y + (30 - ui.lineHeight(FontSmall)) / 2), 30, ui.lineHeight(FontSmall)},
          number, FontSmall, TextAlign::Center, true);
  ui.text(Rect{static_cast<int16_t>(x + 38), static_cast<int16_t>(y + 2), static_cast<int16_t>(w - 38),
               ui.lineHeight(FontUi)},
          title, FontUi);
}
}  // namespace

Rect beamStatusRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(doneRect(ui).y - 110), static_cast<int16_t>(ui.width() - 2 * kPad), 96};
}

bool beamDoneHit(const Ui& ui, int16_t x, int16_t y) {
  const Rect r = doneRect(ui);
  return x >= r.x && x < r.x + r.width && y >= r.y - 8 && y < r.y + r.height + 8;
}

void drawBeamStatus(Ui& ui) {
  const Rect r = beamStatusRect(ui);
  ui.fill(r, Color::White);
  ui.canvas().stroke(r, Paint::solid(Color::Black), 2, 12);
  const beam::Status& s = beam::status();
  char line1[96], line2[96];
  if (s.update == 1) {
    snprintf(line1, sizeof(line1), "Installing update...");
    snprintf(line2, sizeof(line2), "%d%%  Keep the phone near", s.currentPercent);
  } else if (s.update == 2) {
    snprintf(line1, sizeof(line1), "Update installed!");
    snprintf(line2, sizeof(line2), "Restarting with the new version...");
  } else if (s.update == 3) {
    snprintf(line1, sizeof(line1), "Update not installed");
    snprintf(line2, sizeof(line2), "%s", s.updateError.c_str());
  } else if (s.current.length() > 0) {
    snprintf(line1, sizeof(line1), "Receiving %s", s.current.c_str());
    snprintf(line2, sizeof(line2), "%d%%", s.currentPercent);
  } else if (s.received > 0) {
    snprintf(line1, sizeof(line1), s.received == 1 ? "1 file received" : "%d files received", s.received);
    snprintf(line2, sizeof(line2), "Last: %s", s.last.c_str());
  } else if (s.phoneConnected) {
    snprintf(line1, sizeof(line1), "Phone connected - pick your books");
    snprintf(line2, sizeof(line2), "%s", s.clockSet ? "Clock set from your phone" : "");
  } else {
    snprintf(line1, sizeof(line1), "Waiting for your phone...");
    snprintf(line2, sizeof(line2), "Books go to the folder you choose");
  }
  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{static_cast<int16_t>(r.x + 14), static_cast<int16_t>(r.y + 16), static_cast<int16_t>(r.width - 28), lh},
          line1, FontUi);
  ui.text(Rect{static_cast<int16_t>(r.x + 14), static_cast<int16_t>(r.y + 22 + lh), static_cast<int16_t>(r.width - 28),
               ui.lineHeight(FontSmall)},
          line2, FontSmall);
  if (s.current.length() > 0) {
    const Rect bar{static_cast<int16_t>(r.x + 80), static_cast<int16_t>(r.y + 26 + lh), static_cast<int16_t>(r.width - 100),
                   12};
    ui.canvas().stroke(bar, Paint::solid(Color::Black), 1, 6);
    const int16_t f = static_cast<int16_t>(bar.width * s.currentPercent / 100);
    if (f > 0) ui.canvas().fill(Rect{bar.x, bar.y, f, bar.height}, Paint::solid(Color::Black), 6);
  }
}

void drawBeamScreen(Ui& ui, bool started) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  const int16_t titleY = static_cast<int16_t>(kStatusBarH + 14);
  ui.text(Rect{kPad, titleY, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)}, "Beam books", FontTitle);
  ui.text(Rect{kPad, static_cast<int16_t>(titleY + 12), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)},
          "from your phone", FontSmall, TextAlign::Right);
  if (!started) {
    ui.text(Rect{kPad, 300, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, "Couldn't start Wi-Fi", FontUi,
            TextAlign::Center);
    // The free memory helps tell why (Wi-Fi needs a large share of it).
    char line[48];
    snprintf(line, sizeof(line), "Free memory: %u KB", static_cast<unsigned>(ESP.getFreeHeap() / 1024));
    ui.text(Rect{kPad, static_cast<int16_t>(300 + ui.lineHeight(FontUi) + 8), static_cast<int16_t>(w - 2 * kPad),
                 ui.lineHeight(FontSmall)},
            line, FontSmall, TextAlign::Center);
    return;
  }
  const int16_t half = static_cast<int16_t>((w - 2 * kPad - 16) / 2);
  const int16_t x2 = static_cast<int16_t>(kPad + half + 16);
  step(ui, kPad, half, "1", "Join Wi-Fi");
  step(ui, x2, half, "2", "Open page");
  char wifi[64];
  snprintf(wifi, sizeof(wifi), "WIFI:T:nopass;S:%s;;", beam::networkName());
  drawQr(ui, wifi, static_cast<int16_t>(kPad + (half - kQrBox) / 2), kQrY, kQrBox);
  drawQr(ui, beam::address(), static_cast<int16_t>(x2 + (half - kQrBox) / 2), kQrY, kQrBox);
  const int16_t capY = static_cast<int16_t>(kQrY + kQrBox + 4);
  ui.text(Rect{kPad, capY, half, ui.lineHeight(FontSmall)}, beam::networkName(), FontSmall, TextAlign::Center);
  ui.text(Rect{x2, capY, half, ui.lineHeight(FontSmall)}, "192.168.4.1", FontSmall, TextAlign::Center);

  // The PIN, big.
  const int16_t pinY = static_cast<int16_t>(capY + 46);
  ui.text(Rect{kPad, pinY, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, "3  Type this PIN on the page",
          FontUi, TextAlign::Center);
  char spaced[16];
  const char* p = beam::pin();
  snprintf(spaced, sizeof(spaced), "%c  %c  %c  %c", p[0], p[1], p[2], p[3]);
  const Rect pinBox{static_cast<int16_t>(w / 2 - 120), static_cast<int16_t>(pinY + 36), 240, 64};
  ui.canvas().stroke(pinBox, Paint::solid(Color::Black), 3, 14);
  ui.text(Rect{pinBox.x, static_cast<int16_t>(pinBox.y + (pinBox.height - ui.lineHeight(FontTitle)) / 2), pinBox.width,
               ui.lineHeight(FontTitle)},
          spaced, FontTitle, TextAlign::Center);

  drawBeamStatus(ui);
  const Rect d = doneRect(ui);
  ui.canvas().fill(d, Paint::solid(Color::Black), static_cast<uint8_t>(d.height / 2));
  ui.text(Rect{d.x, static_cast<int16_t>(d.y + (d.height - ui.lineHeight(FontUi)) / 2), d.width, ui.lineHeight(FontUi)},
          "Done", FontUi, TextAlign::Center, true);
}

}  // namespace inkpop
