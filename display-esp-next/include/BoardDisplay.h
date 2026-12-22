#pragma once

#include <cstdint>
#include <lvgl.h>
#include <esp_lcd_panel_ops.h>

// Laufende Kennzahlen der RGB-Ausgabe, sichtbar unter /api/system -> "fb".
// late_writes > 0 hiesse: LVGL schreibt in einen Puffer, dessen Wechsel noch
// aussteht. Ueber 900.000 Bilder gemessen 0; der Wert ist der Waechter dafuer.
void boardDisplayFbDiag(uint32_t& frames, uint32_t& flushes, uint32_t& maxUs,
                        uint32_t& avgUs, uint32_t& spaeteSchreibzugriffe);

// Aktive Ausrichtung: 0 quer, 1 und 3 hochkant, 2 quer gedreht (siehe Drehung.h).
int boardDisplayAusrichtung();

class BoardDisplay {
 public:
  bool begin();
  void service();
  void setBacklight(bool on);
  void setBacklightPct(uint8_t pct);   // echtes PWM-Dimmen (io_extension Reg 0x05)
  void setSdSelected(bool selected);

 private:
  esp_lcd_panel_handle_t panel_ = nullptr;
  lv_display_t* display_ = nullptr;
  lv_indev_t* input_ = nullptr;
  uint32_t lastTickMs_ = 0;
  int orient_ = 0;                // Ausrichtung dieses Starts
  uint16_t* renderBuf_ = nullptr; // logischer Zeichenpuffer bei Drehung
  void* shown_ = nullptr;         // aktuell gezeigter Panel-Puffer (nur bei Drehung)
  uint8_t expanderValue_ = 0xFF;
  // Direct-Mode mit zwei zero-copy-Framebuffern: flush() spiegelt die gezeichneten
  // Bereiche in den jeweils anderen Puffer, damit beide stets identisch sind (sonst
  // bleiben nie neu gezeichnete Flaechen im anderen Puffer als Muell stehen).
  void* fb0_ = nullptr;
  void* fb1_ = nullptr;
  lv_area_t dirty_[24] = {};   // gezeichnete Bereiche des laufenden Refreshs
  int dirtyN_ = 0;             // Anzahl; -1 = Ueberlauf -> Vollkopie
  bool initExpander();
  void expanderPin(uint8_t pin, bool high);
  bool initPanel();
  bool initTouch();
  bool readTouch(uint16_t& x, uint16_t& y);
  bool readGt911(uint16_t reg, uint8_t* data, size_t length);
  bool writeGt911(uint16_t reg, uint8_t value);
  static void flush(lv_display_t* display, const lv_area_t* area, uint8_t* pxMap);
  static void flushGedreht(BoardDisplay* self, lv_display_t* display);
  static void touch(lv_indev_t* input, lv_indev_data_t* data);
};
