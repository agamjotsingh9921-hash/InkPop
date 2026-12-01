#pragma once
// A small QR code encoder (byte mode, error correction level L, versions 1-5,
// up to 106 bytes): enough for a Wi-Fi join code or a short web address.

#include <cstdint>

namespace inkpop {

class QrCode {
 public:
  static constexpr int kMaxSize = 37;  // version 5
  // Returns false if the text is too long.
  bool encode(const char* text);
  int size() const { return size_; }
  bool dark(int x, int y) const { return modules_[y][x]; }

 private:
  void setFunction(int x, int y, bool dark);
  void drawFinder(int cx, int cy);
  void drawAlignment(int cx, int cy);
  void drawFormat();
  int size_ = 0;
  bool modules_[kMaxSize][kMaxSize] = {};
  bool function_[kMaxSize][kMaxSize] = {};
};

}  // namespace inkpop
