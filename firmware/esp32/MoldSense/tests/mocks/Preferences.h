#pragma once
#include <map>
#include <string>
#include <vector>
#include <cstring>
struct Preferences {
  inline static std::map<std::string, std::map<std::string, std::vector<uint8_t>>> db;
  inline static bool failWrite = false, tearWrite = false, failBegin = false;
  bool readOnly = false;
  std::string name;
  // Like the real one: a read-only open fails if the namespace was never created.
  bool begin(const char *n, bool readOnly) {
    if (failBegin || (readOnly && !db.count(n)))
      return false;
    name = n;
    this->readOnly = readOnly;
    if (!readOnly)
      db[name];
    return true;
  }
  void end() {}
  bool isKey(const char *key) {
    return db[name].count(key) && !db[name][key].empty();
  }
  uint32_t getUInt(const char *key, uint32_t fallback) {
    if (!db[name].count(key) || db[name][key].size() != 4)
      return fallback;
    uint32_t v;
    memcpy(&v, db[name][key].data(), 4);
    return v;
  }
  size_t putUInt(const char *key, uint32_t v) {
    return putBytes(key, &v, 4);
  }
  size_t getBytesLength(const char *key) {
    return db[name][key].size();
  }
  size_t getBytes(const char *key, void *out, size_t n) {
    auto &v = db[name][key];
    if (v.size() > n)
      return 0;
    memcpy(out, v.data(), v.size());
    return v.size();
  }
  size_t putBytes(const char *key, const void *ptr, size_t n) {
    if (failWrite || readOnly)
      return 0;
    const uint8_t *p = (const uint8_t *)ptr;
    size_t written = tearWrite ? n / 2 : n;
    db[name][key] = std::vector<uint8_t>(p, p + written);
    return written;
  }
};
