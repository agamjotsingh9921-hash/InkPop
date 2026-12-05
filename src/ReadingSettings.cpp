#include "ReadingSettings.h"

#include <Arduino.h>
#include <Preferences.h>

namespace inkpop {
namespace {

constexpr const char* kPrefsNamespace = "inkpop";

uint8_t clamp100(int v) { return static_cast<uint8_t>(v < 1 ? 1 : (v > 100 ? 100 : v)); }

}  // namespace

void ReadingSettings::load() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, true)) return;
  textSize = clamp100(prefs.getUChar("rdSize", textSize));
  margins = clamp100(prefs.getUChar("rdMargin", margins));
  lineSpacing = clamp100(prefs.getUChar("rdSpacing", lineSpacing));
  paragraphSpacing = clamp100(prefs.getUChar("rdParagraph", paragraphSpacing));
  sans = prefs.getBool("rdSans", sans);
  justify = prefs.getBool("rdJustify", justify);
  landscape = prefs.getBool("rdLandscape", landscape);
  prefs.end();
}

void ReadingSettings::save() const {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    Serial.println("[inkpop] cannot save reading settings");
    return;
  }
  prefs.putUChar("rdSize", textSize);
  prefs.putUChar("rdMargin", margins);
  prefs.putUChar("rdSpacing", lineSpacing);
  prefs.putUChar("rdParagraph", paragraphSpacing);
  prefs.putBool("rdSans", sans);
  prefs.putBool("rdJustify", justify);
  prefs.putBool("rdLandscape", landscape);
  prefs.end();
}

}  // namespace inkpop
