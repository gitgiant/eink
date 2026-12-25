#include "files.h"
#include <SD.h>
#include <SPI.h>
#include "../board/pins.h"

namespace eink {

static SPIClass sdSpi(HSPI);
static const uint32_t SD_HZ = 20000000;
static const uint32_t CLOSE_AFTER_MS = 1000;

namespace {

// Reads a request's fields; ok turns false if one runs past the end.
struct In {
  const uint8_t* p;
  int n;
  bool ok = true;
  bool need(int k) { if (n < k) ok = false; return ok; }
  uint8_t u8() { if (!need(1)) return 0; n--; return *p++; }
  uint16_t u16() { uint16_t v = u8(); return v | u8() << 8; }
  uint32_t u32() { uint32_t v = u16(); return v | (uint32_t)u16() << 16; }
  String path() {
    int len = u8();
    if (!need(len) || len == 0 || p[0] != '/') { ok = false; return ""; }
    String s;
    s.concat((const char*)p, len);
    p += len; n -= len;
    return s;
  }
};

struct Out {
  uint8_t b[FRAME_MAX];
  int n = 0;
  void u8(uint8_t v) { b[n++] = v; }
  void u16(uint16_t v) { u8(v); u8(v >> 8); }
  void u32(uint32_t v) { u16(v); u16(v >> 16); }
};

}  // namespace

void Files::begin() {
  pinMode(PIN_SD_POWER, OUTPUT);
  digitalWrite(PIN_SD_POWER, HIGH);
  begunAt_ = millis();
  begun_ = true;
}

bool Files::mount() {
  if (mounted_) return true;
  SD.end();
  sdSpi.end();
  sdSpi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  mounted_ = SD.begin(PIN_SD_CS, sdSpi, SD_HZ);
  return mounted_;
}

void Files::close() {
  if (open_) open_.close();
  openPath_ = "";
  openMode_ = 0;
}

// The file at path, opened for reading ('r') or writing ('w', from the start; 'u', as it is),
// kept open for the next part.
File& Files::keep(const String& path, char mode) {
  const bool writing = mode != 'r';
  if (open_ && openPath_ == path && (openMode_ != 'r') == writing && mode != 'w') return open_;
  close();
  open_ = SD.open(path, mode == 'r' ? "r" : mode == 'w' ? "w" : "r+");
  if (open_) { openPath_ = path; openMode_ = writing ? 'u' : 'r'; }
  return open_;
}

void Files::closeDir() {
  held_ = "";
  if (dir_) dir_.close();
  dirPath_ = "";
  dirAt_ = 0;
}

void Files::tick() {
  std::lock_guard<std::mutex> lock(busy_);
  if (millis() - lastUse_ > CLOSE_AFTER_MS) { if (open_) close(); if (dir_) closeDir(); }
}

void Files::onMessage(Link& link, const uint8_t* data, int len) {
  std::lock_guard<std::mutex> lock(busy_);
  static Out& out = *new Out;   // big enough that malloc takes it from PSRAM
  In in{data, len};
  const uint8_t op = in.u8(), tag = in.u8();
  out.n = 0;
  out.u8(op | 0x80);
  out.u8(tag);
  out.u8(FS_OK);
  uint8_t status = FS_OK;
  lastUse_ = millis();
  if (!in.ok) status = FS_BAD;
  else if (!mount()) status = FS_NO_CARD;
  else switch (op) {
    case 'I':
      out.u32(SD.totalBytes() >> 10);
      out.u32(SD.usedBytes() >> 10);
      break;
    case 'L': {
      const uint16_t from = in.u16();
      const String path = in.path();
      if (!in.ok) { status = FS_BAD; break; }
      close();
      // Going on from the last part: the folder is still open where it stopped. Otherwise from
      // its start, skipping `from` entries.
      if (!dir_ || dirPath_ != path || dirAt_ != from) {
        closeDir();
        dir_ = SD.open(path);
        if (!dir_ || !dir_.isDirectory()) { closeDir(); status = FS_NOT_FOUND; break; }
        dirPath_ = path;
        bool isDir;
        while (dirAt_ < from && dir_.getNextFileName(&isDir).length()) dirAt_++;
      }
      out.u16(from);
      const int moreAt = out.n;
      out.u8(0);
      for (;;) {
        // Names only: opening each entry (openNextFile) searches the folder for it again.
        bool isDir = heldDir_;
        String full = held_.length() ? held_ : dir_.getNextFileName(&isDir);
        held_ = "";
        if (!full.length()) break;
        const char* name = full.c_str() + full.lastIndexOf('/') + 1;
        const int nameLen = min((int)strlen(name), 255);
        if (out.n + 6 + nameLen > FRAME_MAX) { out.b[moreAt] = 1; held_ = full; heldDir_ = isDir; break; }
        out.u8(isDir ? 1 : 0);
        out.u32(0);
        out.u8(nameLen);
        memcpy(out.b + out.n, name, nameLen);
        out.n += nameLen;
        dirAt_++;
      }
      if (!out.b[moreAt]) closeDir();
      break;
    }
    case 'R': {
      const uint32_t offset = in.u32();
      const int count = min((int)in.u16(), READ_MAX);
      const String path = in.path();
      if (!in.ok) { status = FS_BAD; break; }
      File& f = keep(path, 'r');
      if (!f || f.isDirectory()) { status = SD.exists(path) ? FS_IO : FS_NOT_FOUND; break; }
      const uint32_t size = f.size();
      if (f.position() != offset && !f.seek(offset)) { status = FS_IO; break; }
      out.u32(size);
      out.u32(offset);
      const int want = offset >= size ? 0 : (int)min((uint32_t)count, size - offset);
      const int got = want ? f.read(out.b + out.n, want) : 0;
      if (got != want) { status = FS_IO; break; }
      out.n += got;
      break;
    }
    case 'W': {
      const uint32_t offset = in.u32();
      const uint8_t mode = in.u8();
      const String path = in.path();
      if (!in.ok || mode > 2 || (mode && offset)) { status = FS_BAD; break; }
      if (mode == 2 && SD.exists(path)) { status = FS_EXISTS; break; }
      File& f = keep(path, mode ? 'w' : 'u');
      if (!f) { status = mode ? FS_IO : FS_NOT_FOUND; break; }
      if (f.position() != offset && !f.seek(offset)) { status = FS_IO; break; }
      if (in.n && (int)f.write(in.p, in.n) != in.n) { status = FS_IO; break; }
      f.flush();   // each part on the card as it comes: a reset or power cut loses no more
      out.u32(offset + in.n);
      break;
    }
    case 'M': {
      const String path = in.path();
      if (!in.ok) { status = FS_BAD; break; }
      for (int at = path.indexOf('/', 1); ; at = path.indexOf('/', at + 1)) {
        const String part = at < 0 ? path : path.substring(0, at);
        if (!SD.exists(part) && !SD.mkdir(part)) { status = FS_IO; break; }
        if (at < 0) break;
      }
      break;
    }
    case 'D': {
      const String path = in.path();
      if (!in.ok) { status = FS_BAD; break; }
      close();
      closeDir();
      File f = SD.open(path);
      if (!f) { status = FS_NOT_FOUND; break; }
      const bool dir = f.isDirectory();
      f.close();
      if (!(dir ? SD.rmdir(path) : SD.remove(path))) status = FS_IO;
      break;
    }
    case 'N': {
      const String from = in.path(), to = in.path();
      if (!in.ok) { status = FS_BAD; break; }
      close();
      closeDir();
      if (!SD.exists(from)) status = FS_NOT_FOUND;
      else if (SD.exists(to)) status = FS_EXISTS;
      else if (!SD.rename(from, to)) status = FS_IO;
      break;
    }
    default:
      status = FS_BAD;
  }
  if (status != FS_OK) {
    out.n = 3;
    out.b[2] = status;
    // A card taken out or changed shows up as a failed read or write, or a missing file: mount
    // again next time.
    if (status == FS_IO || status == FS_NOT_FOUND) { close(); closeDir(); mounted_ = false; }
  }
  link.send(CH_FILES, out.b, out.n);
}

}
