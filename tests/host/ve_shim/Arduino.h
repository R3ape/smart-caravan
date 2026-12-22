#pragma once
#include <string>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <cstring>
// Minimaler Arduino-String-Shim, exakt die von VeDirect.cpp benutzten Methoden.
class String : public std::string {
 public:
  String() {}
  String(const char* s) : std::string(s) {}
  String(const std::string& s) : std::string(s) {}
  bool isEmpty() const { return empty(); }
  void reserve(size_t n) { std::string::reserve(n); }
  unsigned length() const { return (unsigned)size(); }
  bool startsWith(const char* p) const { return rfind(p, 0) == 0; }
  bool endsWith(const char* p) const {
    const size_t n = strlen(p); return size() >= n && compare(size()-n, n, p) == 0; }
  void remove(unsigned idx) { if (idx < size()) erase(idx); }
  int indexOf(char c) const { const size_t p = find(c); return p == npos ? -1 : (int)p; }
  String substring(unsigned a, unsigned b) const { return String(substr(a, b-a)); }
  String substring(unsigned a) const { return String(substr(a)); }
  float toFloat() const { return strtof(c_str(), nullptr); }
  long toInt() const { return strtol(c_str(), nullptr, 10); }
  String& operator+=(char c) { std::string::operator+=(c); return *this; }
  String& operator=(const char* s) { std::string::operator=(s); return *this; }
};
inline bool operator==(const String& a, const char* b) { return a.compare(b) == 0; }
static uint32_t g_millis = 0;
inline uint32_t millis() { return g_millis; }
#define SERIAL_8N1 0x800001c
// HardwareSerial-Shim: liefert einen vorgegebenen Bytestrom.
class HardwareSerial {
 public:
  explicit HardwareSerial(int) {}
  void begin(unsigned long, uint32_t=0, int=-1, int=-1) {}
  std::vector<uint8_t> feed; size_t pos = 0;
  int available() { return (int)(feed.size() - pos); }
  int read() { return pos < feed.size() ? feed[pos++] : -1; }
};
