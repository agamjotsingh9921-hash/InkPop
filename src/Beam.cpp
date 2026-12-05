#include "Beam.h"

#include <Arduino.h>
#include <SDCardManager.h>
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_random.h>

#include "BeamPage.h"
#include "Clock.h"

namespace inkpop {
namespace beam {
namespace {

WebServer* server = nullptr;
std::vector<String> folders;
Status st;
char ssid[20] = "";
char pinCode[5] = "";
bool up = false;
FsFile upload;
String uploadPath;  // final path of the file being received
String partPath;    // where it is written until complete
size_t uploadSize = 0;
bool uploadOk = false;

bool pinOk() { return server->arg("pin") == pinCode; }

// This reader's model, as it appears in update file names (inkpop-1.2-x4pro.bin).
#if FREEINK_DEVICE_X3
constexpr const char* kModel = "x3";
constexpr const char* kModelName = "X3";
#elif FREEINK_DEVICE_X4CLASSIC
constexpr const char* kModel = "x4classic";
constexpr const char* kModelName = "X4 Classic";
#else
constexpr const char* kModel = "x4pro";
constexpr const char* kModelName = "X4 Pro";
#endif
#ifndef INKPOP_VERSION
#define INKPOP_VERSION "?"
#endif
size_t updateSize = 0;

void (*onChange)() = nullptr;
void changed() {
  ++st.version;
  if (onChange != nullptr) onChange();
}

// Only plain file names, no folders or "..".
bool safeName(const String& name) {
  if (name.length() == 0 || name.length() > 120 || name[0] == '.') return false;
  for (size_t i = 0; i < name.length(); ++i) {
    const char c = name[i];
    if (c == '/' || c == '\\' || c == ':' || c < 32) return false;
  }
  return true;
}

String lower(String s) {
  s.toLowerCase();
  return s;
}

// A folder the page may use: "" (top level) or one of `folders`.
bool knownFolder(const String& dir) {
  for (const String& f : folders) {
    if (f == dir) return true;
  }
  return false;
}

String folderPath(const String& dir) { return dir.length() == 0 ? String("/") : "/" + dir + "/"; }

String jsonString(const String& s) {
  String out = "\"";
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<uint8_t>(c) < 32) continue;
    out += c;
  }
  return out + "\"";
}

void handlePage() { server->send(200, "text/html", kPage); }

void handleHello() {
  if (!pinOk()) {
    server->send(403, "text/plain", "wrong pin");
    return;
  }
  st.phoneConnected = true;
  // The phone's clock: seconds since 1970 (UTC) and its offset in minutes (UTC - local).
  if (server->hasArg("t") && server->hasArg("tz")) {
    const int64_t utc = atoll(server->arg("t").c_str());
    const int64_t tz = atoll(server->arg("tz").c_str());
    if (clock::setFromUnix(utc - tz * 60)) st.clockSet = true;
  }
  changed();
  String preferred = "";
  for (const String& f : folders) {
    if (lower(f) == "pushed books") preferred = f;
  }
  if (preferred.length() == 0 && folders.size() > 1) preferred = folders[1];
  String json = "{\"folders\":[";
  for (size_t i = 0; i < folders.size(); ++i) {
    if (i > 0) json += ",";
    json += jsonString(folders[i]);
  }
  json += "],\"preferred\":" + jsonString(preferred) + ",\"clock\":" + (st.clockSet ? "true" : "false") +
          ",\"model\":" + jsonString(kModel) + ",\"modelName\":" + jsonString(kModelName) +
          ",\"version\":" + jsonString(INKPOP_VERSION) + "}";
  server->send(200, "application/json", json);
}

void handleList() {
  if (!pinOk() || !knownFolder(server->arg("dir"))) {
    server->send(403, "text/plain", "no");
    return;
  }
  String json = "{\"files\":[";
  FsFile dir = SdMan.open(folderPath(server->arg("dir")).c_str(), O_RDONLY);
  bool first = true;
  if (dir) {
    char name[128];
    FsFile f;
    while ((f = dir.openNextFile())) {
      f.getName(name, sizeof(name));
      const bool isDir = f.isDirectory();
      f.close();
      const String n = lower(String(name));
      if (isDir || name[0] == '.' || !(n.endsWith(".epub") || n.endsWith(".txt"))) continue;
      if (!first) json += ",";
      json += jsonString(String(name));
      first = false;
    }
    dir.close();
  }
  server->send(200, "application/json", json + "]}");
}

void handleDelete() {
  const String dir = server->arg("dir"), name = server->arg("name");
  const String n = lower(name);
  if (!pinOk() || !knownFolder(dir) || !safeName(name) || !(n.endsWith(".epub") || n.endsWith(".txt"))) {
    server->send(403, "text/plain", "no");
    return;
  }
  const bool ok = SdMan.remove((folderPath(dir) + name).c_str());
  server->send(ok ? 200 : 500, "text/plain", ok ? "ok" : "failed");
}

void handleUploadBody() {
  HTTPUpload& up = server->upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadOk = false;
    const String dir = server->arg("dir");
    const String name = up.filename;
    const String n = lower(name);
    if (!pinOk() || !safeName(name)) return;
    if (dir == "@dict") {
      // The dictionary file goes to /dictionary.
      if (!n.endsWith(".dict")) return;
      if (!SdMan.exists("/dictionary")) SdMan.mkdir("/dictionary", true);
      uploadPath = "/dictionary/" + name;
    } else if (dir == "@sleep") {
      // Pictures become sleep screen wallpapers.
      if (!(n.endsWith(".bmp") || n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png"))) return;
      if (!SdMan.exists("/wallpapers")) SdMan.mkdir("/wallpapers", true);
      uploadPath = "/wallpapers/" + name;
    } else {
      if (!knownFolder(dir) || !(n.endsWith(".epub") || n.endsWith(".txt"))) return;
      if (dir.length() > 0 && !SdMan.exists(("/" + dir).c_str())) SdMan.mkdir(("/" + dir).c_str(), true);
      uploadPath = folderPath(dir) + name;
    }
    partPath = "/.inkpop/beam.part";
    if (!SdMan.exists("/.inkpop")) SdMan.mkdir("/.inkpop", true);
    SdMan.remove(partPath.c_str());
    upload = SdMan.open(partPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
    uploadOk = static_cast<bool>(upload);
    uploadSize = static_cast<size_t>(atol(server->arg("size").c_str()));
    st.current = name;
    st.currentPercent = 0;
    changed();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!uploadOk) return;
    if (upload.write(up.buf, up.currentSize) != up.currentSize) {
      uploadOk = false;
      upload.close();
      SdMan.remove(partPath.c_str());
      return;
    }
    const int pct = uploadSize > 0 ? static_cast<int>(static_cast<uint64_t>(up.totalSize) * 100 / uploadSize) : 0;
    if (pct / 10 != st.currentPercent / 10) {
      st.currentPercent = pct;
      changed();
    } else {
      st.currentPercent = pct;
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (!uploadOk) return;
    upload.close();
    SdMan.remove(uploadPath.c_str());  // replace a file with the same name
    uploadOk = SdMan.rename(partPath.c_str(), uploadPath.c_str());
    if (uploadOk) {
      ++st.received;
      st.last = up.filename;
    }
    st.current = "";
    changed();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (upload) upload.close();
    SdMan.remove(partPath.c_str());
    uploadOk = false;
    st.current = "";
    changed();
  }
}

// A new InkPop sent from the phone: written to the spare app slot, checked,
// and only then made the one to start. Anything wrong keeps the current one.
void handleUpdateBody() {
  HTTPUpload& up = server->upload();
  if (up.status == UPLOAD_FILE_START) {
    st.update = 1;
    st.updateError = "";
    const String n = lower(up.filename);
    if (!pinOk()) {
      st.update = 3;
      st.updateError = "wrong PIN";
    } else if (!n.endsWith(".bin")) {
      st.update = 3;
      st.updateError = "that isn't an InkPop update file (.bin)";
    } else if (n.indexOf(kModel) < 0 || (strcmp(kModel, "x3") != 0 && n.indexOf("x4") < 0)) {
      st.update = 3;
      st.updateError = String("this file isn't for the ") + kModelName + " (its name must include \"" + kModel + "\")";
    } else if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      st.update = 3;
      st.updateError = Update.errorString();
    }
    updateSize = static_cast<size_t>(atol(server->arg("size").c_str()));
    st.current = up.filename;
    st.currentPercent = 0;
    changed();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (st.update != 1) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      st.update = 3;
      st.updateError = Update.errorString();
      Update.abort();
      changed();
      return;
    }
    const int pct = updateSize > 0 ? static_cast<int>(static_cast<uint64_t>(up.totalSize) * 100 / updateSize) : 0;
    if (pct / 10 != st.currentPercent / 10) {
      st.currentPercent = pct;
      changed();
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (st.update != 1) return;
    // end(true) checks the whole image (and that it's for this chip) before
    // marking it to start next time.
    if (Update.end(true)) {
      st.update = 2;
    } else {
      st.update = 3;
      st.updateError = Update.errorString();
    }
    st.current = "";
    changed();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (st.update == 1) Update.abort();
    st.update = 3;
    st.updateError = "the transfer stopped";
    st.current = "";
    changed();
  }
}

void handleUpdateDone() {
  if (st.update == 2) {
    server->send(200, "text/plain", "ok");
  } else {
    server->send(400, "text/plain", st.updateError.length() > 0 ? st.updateError : String("failed"));
  }
}

void handleUploadDone() { server->send(uploadOk ? 200 : 400, "text/plain", uploadOk ? "ok" : "failed"); }

}  // namespace

bool start(const std::vector<String>& f) {
  if (up) return true;
  folders = f;
  st = Status{};
  const uint32_t r = esp_random();
  snprintf(ssid, sizeof(ssid), "InkPop-%04X", static_cast<unsigned>(r & 0xFFFF));
  snprintf(pinCode, sizeof(pinCode), "%04u", static_cast<unsigned>((r >> 16) % 10000));
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid)) {
    WiFi.mode(WIFI_OFF);
    return false;
  }
  server = new WebServer(80);
  server->on("/", HTTP_GET, handlePage);
  server->on("/hello", HTTP_POST, handleHello);
  server->on("/list", HTTP_GET, handleList);
  server->on("/delete", HTTP_POST, handleDelete);
  server->on("/upload", HTTP_POST, handleUploadDone, handleUploadBody);
  server->on("/update", HTTP_POST, handleUpdateDone, handleUpdateBody);
  server->onNotFound([]() {  // phones checking for a captive portal get the page too
    server->sendHeader("Location", "http://192.168.4.1/", true);
    server->send(302, "text/plain", "");
  });
  server->begin();
  up = true;
  Serial.printf("[inkpop] beam: %s pin %s\n", ssid, pinCode);
  return true;
}

void stop() {
  if (!up) return;
  if (upload) upload.close();
  server->stop();
  delete server;
  server = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  up = false;
}

void loop() {
  if (up) server->handleClient();
}

bool running() { return up; }
const char* networkName() { return ssid; }
const char* pin() { return pinCode; }
const char* address() { return "http://192.168.4.1"; }
const Status& status() { return st; }
void setOnChange(void (*fn)()) { onChange = fn; }

}  // namespace beam
}  // namespace inkpop
