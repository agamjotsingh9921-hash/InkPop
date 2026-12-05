#pragma once
// Beam: send books from a phone or computer over Wi-Fi. InkPop opens its own
// Wi-Fi network ("InkPop-XXXX"); the phone joins it (QR code), opens the page
// (second QR code), types the 4-digit PIN shown on the screen and picks files.
// The page also sends the phone's clock, which sets InkPop's clock.

#include <WString.h>

#include <cstdint>
#include <vector>

namespace inkpop {
namespace beam {

struct Status {
  int received = 0;          // files saved this session
  String current;            // file being received ("" when idle)
  int currentPercent = 0;
  String last;               // last file saved
  bool clockSet = false;     // the phone's time was applied
  bool phoneConnected = false;  // someone entered the right PIN
  // Firmware update from the phone: 0 none, 1 receiving, 2 installed (restart
  // now), 3 failed (the current version stays).
  int update = 0;
  String updateError;
  uint32_t version = 0;      // bumps whenever something above changes
};

// Starts the network and the web page. `folders` are the folders books can
// go to ("" = the card's top level). Returns false if Wi-Fi couldn't start.
bool start(const std::vector<String>& folders);
void stop();
void loop();  // call often while Beam is open
bool running();

const char* networkName();
const char* pin();
const char* address();  // "http://192.168.4.1"
const Status& status();
// Called whenever the status changes (also while a file is arriving).
void setOnChange(void (*fn)());

}  // namespace beam
}  // namespace inkpop
