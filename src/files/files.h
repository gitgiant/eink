// The microSD card as a file service for the host, on link channel 1 (CH_FILES). The terminal
// does only what it is asked and knows nothing about what the files are for.
//
// Binary messages, numbers little-endian. A request is an op byte, a tag byte (any value: the
// reply repeats it), then the op's fields. A path is a length byte and that many bytes, absolute
// ("/samples/kick.wav"). The reply is op | 0x80, the tag, a status byte, then its fields; a reply
// with a status other than OK has no fields.
//
//   'I' info                                  -> u32 card size in KB, u32 used KB
//   'L' list: u16 from, path                  -> u16 from, u8 more, then entries: u8 flags (1: a
//                                                folder), u32 size (always 0: finding a file's size
//                                                costs a search of its folder, and a folder of 500
//                                                took 100 s that way; read gives it), u8 name
//                                                length, the name. As many
//                                                as fit in a frame, from the `from`th on; `more` 1:
//                                                ask again from where this one stopped (the folder
//                                                is kept open, so that goes on where it was).
//   'R' read: u32 offset, u16 count, path     -> u32 file size, u32 offset, the data (up to count,
//                                                at most READ_MAX; none at the end of the file)
//   'W' write: u32 offset, u8 mode, path, data -> u32 the offset after it. Mode 0: into the file at
//                                                offset; 1: a new file (replacing one there), offset 0;
//                                                2: a new file, EXISTS if there is one already.
//   'M' make a folder, and those above it: path
//   'D' delete: path (a file, or an empty folder)
//   'N' rename: path, new path                -> EXISTS if the new path is taken
//
// The card is mounted at the first request, and again after it went away, so a card can be
// changed while the terminal runs. A file being read or written in parts is kept open between
// requests, and closed a second after the last one; each written part is on the card before the
// reply goes.
#pragma once
#include <Arduino.h>
#include <FS.h>
#include <functional>
#include <mutex>
#include <vector>
#include "../link/link.h"

namespace eink {

const uint8_t CH_FILES = 1;
const int READ_MAX = FRAME_MAX - 16;

enum FileStatus : uint8_t { FS_OK = 0, FS_NO_CARD = 1, FS_NOT_FOUND = 2, FS_EXISTS = 3, FS_IO = 4, FS_BAD = 5 };

class Files {
 public:
  void begin();
  void onMessage(Link& link, const uint8_t* data, int len);   // answers on the same link
  void tick();

  // For a host on this same chip: whole files, from its own task (direct.cpp). They wait for a message being answered.
  bool ready();             // there is a card. Without one it is looked for again at most every 10 s
  bool has(const String& path);
  bool read(const String& path, std::vector<uint8_t>& data, size_t max);
  // A big file in parts, without room for all of it: part(data, length, the file's size), false: enough.
  bool read(const String& path, const std::function<bool(const uint8_t*, size_t, size_t)>& part);
  bool write(const String& path, const uint8_t* data, size_t len);   // its folder too; to a second file first
  bool remove(const String& path);
  bool list(const String& dir, const char* ext, std::vector<String>& names);   // without ext; false: the card failed

 private:
  std::mutex busy_;
  bool begun_ = false;
  uint32_t begunAt_ = 0, missedAt_ = 0;   // the card has power; when it was last looked for in vain
  bool there(), answers();
  bool mounted_ = false;
  File open_;
  String openPath_;
  File dir_;                // a folder being listed in parts, and the entry it is at
  String dirPath_;
  int dirAt_ = 0;
  String held_;             // an entry read but not yet sent (it did not fit)
  bool heldDir_ = false;
  char openMode_ = 0;
  uint32_t lastUse_ = 0;

  bool mount();
  void close();
  void closeDir();
  File& keep(const String& path, char mode);
};

}
