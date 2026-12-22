#include "SysLog.h"

#include <Arduino.h>
#include <SD.h>
#include <time.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

struct Entry {
  time_t ts;       // Epoche bei NTP-Zeit, sonst 0
  uint32_t ms;     // Fallback-Zeitstempel (Uptime) ohne NTP
  LogLevel lvl;
  char mod[8];
  char msg[80];
};

constexpr int CAP = 32;               // Ringpuffer-Groesse (Eintraege)
Entry g_buf[CAP];
volatile int g_head = 0;              // naechste Schreibposition
volatile int g_tail = 0;             // naechste Leseposition
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
LogLevel g_min = LogLevel::Info;
int g_lastPruneYday = -1;

const char* lvlName(LogLevel l) {
  switch (l) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info:  return "INFO";
    case LogLevel::Warn:  return "WARN";
    default:              return "ERROR";
  }
}

// Loescht Tagesdateien aelter als kSysLogKeepDays. Laeuft hoechstens einmal pro
// Tag (aus sysLogDrain), damit das Verzeichnis-Listing nicht ins Gewicht faellt.
void pruneOld(const struct tm& today) {
  File dir = SD.open("/logs/system");
  if (!dir) return;
  struct tm t = today;
  const time_t nowSec = mktime(&t);
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    const char* nm = f.name();
    const char* base = strrchr(nm, '/');
    base = base ? base + 1 : nm;      // nur Dateiname ohne Pfad
    int y, mo, da;
    if (sscanf(base, "%4d-%2d-%2d", &y, &mo, &da) == 3) {
      struct tm ft = {};
      ft.tm_year = y - 1900; ft.tm_mon = mo - 1; ft.tm_mday = da; ft.tm_hour = 12;
      const time_t fs = mktime(&ft);
      if (nowSec - fs > (time_t)kSysLogKeepDays * 86400) {
        char path[48];
        snprintf(path, sizeof(path), "/logs/system/%s", base);
        f.close();
        SD.remove(path);
        continue;
      }
    }
    f.close();
  }
  dir.close();
}

}  // namespace

void sysLogSetMinLevel(LogLevel level) { g_min = level; }
LogLevel sysLogMinLevel() { return g_min; }

void sysLog(LogLevel level, const char* module, const char* fmt, ...) {
  if (static_cast<uint8_t>(level) < static_cast<uint8_t>(g_min)) return;
  Entry e;
  e.ts = time(nullptr);
  e.ms = millis();
  e.lvl = level;
  strncpy(e.mod, module ? module : "", sizeof(e.mod) - 1);
  e.mod[sizeof(e.mod) - 1] = '\0';
  va_list ap; va_start(ap, fmt);
  vsnprintf(e.msg, sizeof(e.msg), fmt, ap);   // Formatierung ausserhalb des Locks
  va_end(ap);
  portENTER_CRITICAL(&g_mux);
  const int next = (g_head + 1) % CAP;
  if (next == g_tail) g_tail = (g_tail + 1) % CAP;  // voll -> aeltesten verwerfen
  g_buf[g_head] = e;
  g_head = next;
  portEXIT_CRITICAL(&g_mux);
}

void sysLogDrain(bool sdReady) {
  for (;;) {
    Entry e;
    bool have = false;
    portENTER_CRITICAL(&g_mux);
    if (g_tail != g_head) { e = g_buf[g_tail]; g_tail = (g_tail + 1) % CAP; have = true; }
    portEXIT_CRITICAL(&g_mux);
    if (!have) break;

    const bool haveTime = e.ts > 1700000000;
    struct tm tmv;
    char stamp[16], date[12];
    if (haveTime) {
      localtime_r(&e.ts, &tmv);
      snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
      snprintf(date, sizeof(date), "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    } else {
      snprintf(stamp, sizeof(stamp), "+%lus", (unsigned long)(e.ms / 1000));
      date[0] = '\0';
    }
    char line[132];
    snprintf(line, sizeof(line), "[%s][%s][%s] %s", stamp, e.mod, lvlName(e.lvl), e.msg);
    Serial.println(line);

    if (sdReady && haveTime) {
      if (!SD.exists("/logs")) SD.mkdir("/logs");
      if (!SD.exists("/logs/system")) SD.mkdir("/logs/system");
      char path[40];
      snprintf(path, sizeof(path), "/logs/system/%s.log", date);
      File f = SD.open(path, FILE_APPEND);
      if (f) { f.println(line); f.close(); }
      if (g_lastPruneYday != tmv.tm_yday) { g_lastPruneYday = tmv.tm_yday; pruneOld(tmv); }
    }
  }
}
