#pragma once

#include <stdint.h>

// Leichtgewichtiges, nicht-blockierendes Logging fuer den Display-ESP.
//
// Warum ein Ringpuffer? SD-Schreibzugriffe duerfen weder die LVGL-loop() noch
// den BLE-sensorTask blockieren. sysLog() formatiert die Zeile und legt sie
// unter einem kurzen Spinlock in einen Ringpuffer (aus JEDEM Task sicher). Die
// eigentliche Ausgabe nach Serial + SD passiert gebuendelt in sysLogDrain(),
// das ausschliesslich aus loop() aufgerufen wird (dort liegt der SD-Zugriff).
// Laeuft der Puffer voll, wird der aelteste Eintrag verworfen (kein Blockieren).
//
// SD-Rotation: eine Datei pro Tag unter /logs/system/YYYY-MM-DD.log; Dateien
// aelter als kSysLogKeepDays werden automatisch entfernt.

enum class LogLevel : uint8_t { Debug = 0, Info, Warn, Error };

constexpr int kSysLogKeepDays = 14;

void sysLogSetMinLevel(LogLevel level);  // DEBUG im Produktivbetrieb abschaltbar
LogLevel sysLogMinLevel();
void sysLog(LogLevel level, const char* module, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));
void sysLogDrain(bool sdReady);          // aus loop() aufrufen
