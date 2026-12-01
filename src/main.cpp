// InkPop 0.1: first boot.
//
// Shows the InkPop splash screen, proves buttons and touch work by switching to
// a "It works!" screen, and goes to deep sleep when Power is held.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <XteinkDetect.h>

#include "generated/kHelloScreen.h"
#include "generated/kSleepScreen.h"
#include "generated/kSplashScreen.h"

namespace {

constexpr unsigned long kSleepHoldMs = 1000;  // hold Power this long to sleep

const auto& kPins = BoardConfig::ACTIVE.display;
EInkDisplay display(kPins.sclk, kPins.mosi, kPins.cs, kPins.dc, kPins.rst, kPins.busy);
InputManager input;

enum class Screen : uint8_t { Splash, Hello };
Screen current = Screen::Splash;

// Copy a pre-rendered full-screen image into the framebuffer and refresh.
void show(const uint8_t* image, EInkDisplay::RefreshMode mode) {
  uint8_t* fb = display.getFrameBuffer();
  if (fb == nullptr) {
    Serial.println("[inkpop] no framebuffer");
    return;
  }
  const size_t n = display.getBufferSize() < sizeof(kSplashScreen) ? display.getBufferSize() : sizeof(kSplashScreen);
  memcpy(fb, image, n);
  display.displayBuffer(mode);
}

[[noreturn]] void goToSleep() {
  Serial.println("[inkpop] going to sleep");
  show(kSleepScreen, EInkDisplay::FULL_REFRESH);
  display.deepSleep();
  input.prepareForDeepSleep();
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

}  // namespace

void setup() {
  // Must come first: the X4 Pro's power latch (GPIO1) keeps the board on and
  // powers the touch controller. Without it the reader switches itself off
  // right after boot, while the e-ink screen keeps showing the last image.
  BoardConfig::holdPowerRails();

  Serial.begin(115200);
  Serial.printf("[inkpop] InkPop %s starting\n", INKPOP_VERSION);

  // Several X4 Pro production runs use different screen controllers; probe the
  // panel so the matching driver is chosen before the display starts.
  bool promoted = freeink::applyXteinkDisplayController();
  display.begin();
  Serial.printf("[inkpop] display controller: %s%s\n",
                display.getControllerName() ? display.getControllerName() : "unknown",
                promoted ? " (detected)" : "");

  input.begin();
  show(kSplashScreen, EInkDisplay::FULL_REFRESH);
}

void loop() {
  input.update();

  if (input.isPressed(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() >= kSleepHoldMs) {
    goToSleep();
  }

  // Any button (Left, Right, or a touch tap / Home key, which the SDK reports
  // as buttons) switches between the two screens. Power is handled above.
  bool pressed = false;
  for (uint8_t b = InputManager::BTN_BACK; b <= InputManager::BTN_DOWN; ++b) {
    if (input.wasPressed(b)) {
      Serial.printf("[inkpop] button: %s\n", InputManager::getButtonName(b));
      pressed = true;
    }
  }
  if (pressed) {
    current = current == Screen::Splash ? Screen::Hello : Screen::Splash;
    show(current == Screen::Hello ? kHelloScreen : kSplashScreen, EInkDisplay::FAST_REFRESH);
  }

  delay(10);
}
