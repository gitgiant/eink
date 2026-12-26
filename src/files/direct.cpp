// The card for a host on the same chip (files.h): whole files, without the link.
#include "files.h"
#include <SD.h>

namespace eink {

static const uint32_t POWER_UP_MS = 250, LOOK_AGAIN_MS = 10000;
typedef std::lock_guard<std::mutex> Lock;

bool Files::there() {
  if (mounted_) return true;
  if (!begun_ || (missedAt_ && millis() - missedAt_ < LOOK_AGAIN_MS)) return false;
  const uint32_t on = millis() - begunAt_;
  if (on < POWER_UP_MS) delay(POWER_UP_MS - on);
  if (mount()) { missedAt_ = 0; return true; }
  missedAt_ = millis() | 1;
  return false;
}

// Asks the card itself: a card that was pulled out looks like an empty folder, and a file's close() reports nothing.
bool Files::answers() {
  static uint8_t sector[512];   // under the lock
  if (!SD.readRAW(sector, 0)) mounted_ = false;
  return mounted_;
}

static bool holds(const String& path, const uint8_t* data, size_t len) {
  File f = SD.open(path, "r");
  if (!f || f.size() != len) return false;
  uint8_t part[256];
  for (size_t at = 0; at < len;) {
    const size_t n = f.read(part, min(sizeof part, len - at));
    if (!n || n > len - at || memcmp(part, data + at, n)) return false;
    at += n;
  }
  return true;
}

bool Files::ready() { Lock lock(busy_); return there(); }
bool Files::has(const String& path) { Lock lock(busy_); return there() && SD.exists(path); }

bool Files::read(const String& path, std::vector<uint8_t>& data, size_t max) {
  Lock lock(busy_);
  if (!there() || !SD.exists(path)) return false;
  File f = SD.open(path, "r");
  if (!f || f.isDirectory() || f.size() > max) return false;
  data.resize(f.size());
  const bool ok = f.read(data.data(), data.size()) == data.size();
  f.close();
  if (!ok) mounted_ = false;   // taken out, or changed: mounted again the next time
  return ok;
}

bool Files::read(const String& path, const std::function<bool(const uint8_t*, size_t, size_t)>& part) {
  Lock lock(busy_);
  if (!there() || !SD.exists(path)) return false;
  File f = SD.open(path, "r");
  if (!f || f.isDirectory()) return false;
  std::vector<uint8_t> buffer(4096);
  const size_t size = f.size();
  for (size_t at = 0; at < size;) {
    const size_t n = f.read(buffer.data(), min(buffer.size(), size - at));
    if (!n || n > size - at) { mounted_ = false; return false; }
    if (!part(buffer.data(), n, size)) return false;
    at += n;
  }
  return true;
}

bool Files::write(const String& path, const uint8_t* data, size_t len) {
  Lock lock(busy_);
  if (!there()) return false;
  close();
  closeDir();
  const String dir = path.substring(0, path.lastIndexOf('/')), part = path + ".new";
  if (!SD.exists(dir) && !SD.mkdir(dir)) { mounted_ = false; return false; }
  File f = SD.open(part, "w");
  bool ok = f && f.write(data, len) == len;
  if (f) f.close();
  ok = ok && holds(part, data, len);
  if (ok) {   // FAT does not rename over a file
    const String old = path + ".old";
    const bool was = SD.exists(path);
    if (was) { SD.remove(old); ok = SD.rename(path, old); }
    if (ok && !(ok = SD.rename(part, path)) && was) SD.rename(old, path);
    if (ok && was) SD.remove(old);
  }
  if (!ok) { SD.remove(part); mounted_ = false; }
  return ok;
}

bool Files::remove(const String& path) {
  Lock lock(busy_);
  if (!there()) return false;
  close();
  return SD.remove(path);
}

bool Files::list(const String& dir, const char* ext, std::vector<String>& names) {
  Lock lock(busy_);
  if (!there()) return false;
  if (!SD.exists(dir)) return answers();
  File d = SD.open(dir);
  if (!d || !d.isDirectory()) { mounted_ = false; return false; }
  std::vector<String> old;   // left by a power cut in write()
  const String oldExt = String(ext) + ".old";
  bool folder;
  for (String n = d.getNextFileName(&folder); n.length(); n = d.getNextFileName(&folder)) {   // names only: opening each would search the folder again
    n = n.substring(n.lastIndexOf('/') + 1);
    if (!folder && n[0] != '.' && n.endsWith(ext)) names.push_back(n.substring(0, n.length() - strlen(ext)));
    else if (!folder && n[0] != '.' && n.endsWith(oldExt.c_str())) old.push_back(n.substring(0, n.length() - oldExt.length()));
  }
  d.close();
  if (!answers()) return false;
  for (auto& n : old) {
    const String path = dir + "/" + n + ext;
    if (!SD.exists(path) && SD.rename(path + ".old", path)) names.push_back(n);
  }
  return true;
}

}
