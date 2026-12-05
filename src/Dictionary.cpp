#include "Dictionary.h"

#include <SDCardManager.h>

#include <cstring>

namespace inkpop {
namespace {

constexpr const char* kDictPath = "/dictionary/english.dict";
constexpr uint32_t kRecord = 32;
constexpr size_t kWordBytes = 26;

// Finds `word` (lowercase) by binary search over the sorted index. Returns
// the entry text, following one "see word" redirect.
bool findWord(FsFile& f, uint32_t count, uint32_t textStart, const char* word, String* out, int depth = 0) {
  uint32_t lo = 0, hi = count;
  uint8_t rec[kRecord];
  while (lo < hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    if (!f.seekSet(16 + mid * kRecord) || f.read(rec, kRecord) != static_cast<int>(kRecord)) return false;
    char key[kWordBytes + 1];
    memcpy(key, rec, kWordBytes);
    key[kWordBytes] = '\0';
    const int c = strcmp(key, word);
    if (c == 0) {
      uint32_t off;
      uint16_t len;
      memcpy(&off, rec + kWordBytes, 4);
      memcpy(&len, rec + kWordBytes + 4, 2);
      String text;
      text.reserve(len + 1);
      char buf[128];
      if (!f.seekSet(textStart + off)) return false;
      uint32_t left = len;
      while (left > 0) {
        const uint32_t n = left < sizeof(buf) ? left : sizeof(buf);
        if (f.read(buf, n) != static_cast<int>(n)) return false;
        text.concat(buf, n);
        left -= n;
      }
      if (text.length() > 1 && text[0] == '=' && depth == 0) {
        *out = text.substring(1);  // the base word; looked up by the caller
        return true;
      }
      *out = text;
      return true;
    }
    if (c < 0) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return false;
}

// The word as a dictionary key: lowercase letters, apostrophes and hyphens;
// punctuation around it dropped, and a trailing "'s" removed.
String cleanWord(const char* raw) {
  String w;
  for (const char* p = raw; *p != '\0'; ++p) {
    const uint8_t c = static_cast<uint8_t>(*p);
    if (c == 0xE2 && p[1] == '\x80' && p[2] != '\0') {
      if (p[2] == '\x99' || p[2] == '\x98') {  // curly apostrophe
        w += '\'';
        p += 2;
        continue;
      }
      // Curly quotes, dashes, ellipsis: punctuation.
      if (w.length() > 0) break;
      p += 2;
      continue;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '\'' || c == '-' || c >= 0x80) {
      w += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    } else if (w.length() > 0) {
      break;  // stop at the first punctuation after the word
    }
  }
  while (w.length() > 0 && (w[w.length() - 1] == '\'' || w[w.length() - 1] == '-')) w.remove(w.length() - 1);
  while (w.length() > 0 && (w[0] == '\'' || w[0] == '-')) w.remove(0, 1);
  if (w.endsWith("'s")) w.remove(w.length() - 2);
  return w;
}

// Base forms to try, in order (WordNet's rules for regular endings).
void candidates(const String& w, String* out, int* n) {
  *n = 0;
  auto add = [&](const String& s) {
    if (s.length() == 0 || *n >= 16) return;
    for (int i = 0; i < *n; ++i) {
      if (out[i] == s) return;
    }
    out[(*n)++] = s;
  };
  add(w);
  struct Rule {
    const char* end;
    const char* with;
  };
  static const Rule kRules[] = {{"ies", "y"}, {"ses", "s"},  {"xes", "x"}, {"zes", "z"}, {"ches", "ch"}, {"shes", "sh"},
                                {"men", "man"}, {"s", ""},   {"es", "e"},  {"es", ""},  {"ed", "e"},    {"ed", ""},
                                {"ing", "e"},   {"ing", ""}, {"er", ""},   {"est", ""}, {"er", "e"},    {"est", "e"}};
  for (const Rule& r : kRules) {
    const size_t len = strlen(r.end);
    if (w.length() > len + 1 && w.endsWith(r.end)) add(w.substring(0, w.length() - len) + r.with);
  }
  // Doubled consonant: "running" -> "run", "stopped" -> "stop".
  for (const char* end : {"ing", "ed", "er", "est"}) {
    const size_t len = strlen(end);
    if (w.length() > len + 2 && w.endsWith(end)) {
      const String stem = w.substring(0, w.length() - len);
      if (stem[stem.length() - 1] == stem[stem.length() - 2]) add(stem.substring(0, stem.length() - 1));
    }
  }
}

constexpr int16_t kPad = 22;
constexpr int16_t kButtonH = 46;

Rect buttonRect(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - 12) / 2);
  return Rect{static_cast<int16_t>(kPad + i * (w + 12)), static_cast<int16_t>(ui.height() - kButtonH - 16), w, kButtonH};
}

}  // namespace

LookupResult lookUp(const char* raw, Definition* out) {
  FsFile f = SdMan.open(kDictPath, O_RDONLY);
  if (!f) return LookupResult::NoDictionary;
  char head[16];
  if (f.read(head, sizeof(head)) != static_cast<int>(sizeof(head)) || memcmp(head, "INKDICT1", 8) != 0) {
    f.close();
    return LookupResult::NoDictionary;
  }
  uint32_t count, textStart;
  memcpy(&count, head + 8, 4);
  memcpy(&textStart, head + 12, 4);
  const String w = cleanWord(raw);
  String tries[16];
  int n = 0;
  candidates(w, tries, &n);
  for (int i = 0; i < n; ++i) {
    if (tries[i].length() > kWordBytes - 1) continue;
    String text;
    if (!findWord(f, count, textStart, tries[i].c_str(), &text)) continue;
    String word = tries[i];
    if (text.length() > 0 && text.indexOf("\n") < 0 && text.indexOf("#") < 0) {
      // A "see word" redirect: look up the base word.
      word = text;
      if (!findWord(f, count, textStart, word.c_str(), &text, 1)) continue;
    }
    out->word = word;
    out->text = text;
    f.close();
    return LookupResult::Found;
  }
  out->word = w;
  out->text = "";
  f.close();
  return LookupResult::NotFound;
}

int16_t definitionTop(const Ui& ui) { return static_cast<int16_t>(ui.height() * 2 / 5); }

void drawDefinition(Ui& ui, const char* shownWord, LookupResult result, const Definition& def, int focus) {
  const int16_t top = definitionTop(ui);
  const int16_t w = ui.width();
  ui.fill(Rect{0, top, w, static_cast<int16_t>(ui.height() - top)}, Color::White);
  ui.fill(Rect{0, top, w, 3}, Color::Black);
  int16_t y = static_cast<int16_t>(top + 14);
  const int16_t cw = static_cast<int16_t>(w - 2 * kPad);
  ui.text(Rect{kPad, y, cw, ui.lineHeight(FontTitle)}, result == LookupResult::Found ? def.word.c_str() : shownWord,
          FontTitle);
  y = static_cast<int16_t>(y + ui.lineHeight(FontTitle) + 6);
  const int16_t bottom = static_cast<int16_t>(buttonRect(ui, 0).y - 10);
  const int16_t sh = ui.lineHeight(FontSmall);
  if (result == LookupResult::NoDictionary) {
    TextStyle s;
    s.font = FontUi;
    s.maxLines = 6;
    ui.canvas().text(Rect{kPad, y, cw, static_cast<int16_t>(bottom - y)},
                     "No dictionary on the SD card yet. Get english.dict from the InkPop website and put it in a "
                     "folder named \"dictionary\" on the card.",
                     s);
  } else if (result == LookupResult::NotFound) {
    ui.text(Rect{kPad, y, cw, ui.lineHeight(FontUi)}, "Not in the dictionary", FontUi);
  } else {
    // Lines: "#noun" headings, numbered meanings, quoted examples.
    int start = 0;
    const String& t = def.text;
    while (start < static_cast<int>(t.length()) && y + sh <= bottom) {
      int end = t.indexOf("\n", start);
      if (end < 0) end = t.length();
      const String line = t.substring(start, end);
      start = end + 1;
      if (line.startsWith("#")) {
        ui.text(Rect{kPad, static_cast<int16_t>(y + 4), cw, ui.lineHeight(FontUi)}, line.c_str() + 1, FontUi);
        y = static_cast<int16_t>(y + ui.lineHeight(FontUi) + 6);
        continue;
      }
      const bool example = line.startsWith("\"");
      const int16_t indent = example ? 24 : 0;
      TextStyle s;
      s.font = FontSmall;
      s.maxLines = example ? 1 : 2;
      const int16_t lines = static_cast<int16_t>(bottom - y >= 2 * sh && !example ? 2 : 1);
      s.maxLines = static_cast<uint8_t>(lines);
      ui.canvas().text(Rect{static_cast<int16_t>(kPad + indent), y, static_cast<int16_t>(cw - indent),
                            static_cast<int16_t>(lines * sh + 2)},
                       line.c_str(), s);
      y = static_cast<int16_t>(y + lines * sh + 6);
    }
  }
  const char* labels[2] = {"Highlight", "Close"};
  for (int i = 0; i < 2; ++i) {
    const Rect r = buttonRect(ui, i);
    const bool dark = i == 1;
    if (dark) {
      ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
    } else {
      ui.canvas().stroke(r, Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2));
    }
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontUi)) / 2), r.width, ui.lineHeight(FontUi)},
            labels[i], FontUi, TextAlign::Center, dark);
    if (i == focus) {
      ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 4), static_cast<int16_t>(r.y - 4), static_cast<int16_t>(r.width + 8),
                              static_cast<int16_t>(r.height + 8)},
                         Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2 + 4));
    }
  }
}

int definitionHit(const Ui& ui, int16_t x, int16_t y) {
  for (int i = 0; i < 2; ++i) {
    const Rect r = buttonRect(ui, i);
    if (x >= r.x && x < r.x + r.width && y >= r.y - 8 && y < r.y + r.height + 8) return i;
  }
  return y < definitionTop(ui) ? 1 : -1;  // tapping the page above closes it
}

}  // namespace inkpop
