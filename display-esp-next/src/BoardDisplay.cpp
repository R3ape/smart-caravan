#include "BoardDisplay.h"

#include <Wire.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_timer.h>
#include <string.h>
#include "Config.h"
#include "Drehung.h"

namespace {
BoardDisplay* activeDisplay = nullptr;
int g_ausrichtung = 0;   // 0 quer, 1/3 hochkant, 2 quer gedreht
}

int boardDisplayAusrichtung() { return g_ausrichtung; }

// --- Messung zu Befund A09 (Phase 11), veraendert das Verhalten NICHT --------
// Mit Bounce-Buffer schaltet esp_lcd_panel_draw_bitmap() den Scanout nicht um;
// es setzt nur cur_fb_index. Umgeschaltet wird erst in der Bounce-Fill-ISR am
// Ende eines vollen Frames - genau dann ruft IDF on_frame_buf_complete.
// Wir registrieren diesen Rueckmeldepunkt hier ausschliesslich, um zu messen,
// wie lange nach flush() der Puffer tatsaechlich frei wird.
namespace fbdiag {
volatile uint32_t frames = 0;          // gemeldete Framewechsel
volatile uint32_t flushes = 0;         // abgeschlossene LVGL-Refreshes
volatile uint32_t lastFlushUs = 0;     // Zeitpunkt des letzten draw_bitmap
volatile uint32_t maxLatencyUs = 0;    // groesster Abstand draw_bitmap -> Wechsel
volatile uint32_t sumLatencyUs = 0;
volatile uint32_t latencyCount = 0;
volatile uint32_t spaeteSchreibzugriffe = 0;   // flush(), waehrend der Wechsel noch aussteht
volatile bool wechselAusstehend = false;

bool IRAM_ATTR onFrameDone(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void*) {
  frames = frames + 1;
  if (wechselAusstehend) {
    const uint32_t dt = (uint32_t)esp_timer_get_time() - lastFlushUs;
    if (dt < 1000000u) {                       // Ausreisser beim Start ignorieren
      if (dt > maxLatencyUs) maxLatencyUs = dt;
      sumLatencyUs = sumLatencyUs + dt; latencyCount = latencyCount + 1;
    }
    wechselAusstehend = false;
  }
  return false;
}
}  // namespace fbdiag

void boardDisplayFbDiag(uint32_t& frames, uint32_t& flushes, uint32_t& maxUs,
                        uint32_t& avgUs, uint32_t& spaet) {
  frames = fbdiag::frames; flushes = fbdiag::flushes; maxUs = fbdiag::maxLatencyUs;
  avgUs = fbdiag::latencyCount ? fbdiag::sumLatencyUs / fbdiag::latencyCount : 0;
  spaet = fbdiag::spaeteSchreibzugriffe;
}

bool BoardDisplay::begin() {
  activeDisplay = this;
  Wire.begin(config::I2C_SDA, config::I2C_SCL, 400000);
  if (!initExpander()) return false;
  expanderPin(config::EXIO_LCD_RESET, false); delay(20);
  expanderPin(config::EXIO_LCD_RESET, true); delay(80);
  if (!initPanel()) return false;
  if (!initTouch()) Serial.println("GT911 touch not detected; display remains usable over web UI");
  lv_init();
  // Kanonische LVGL-auf-RGB-Architektur: die ZWEI Voll-Framebuffer, die der RGB-
  // Treiber im PSRAM haelt (num_fbs=2), werden DIREKT als LVGL-Zeichenpuffer
  // genutzt. flush() schaltet den aktiven Framebuffer per esp_lcd_panel_draw_bitmap
  // um (kein Kopieren) -> tearing-/ruckelfrei. Der Bounce-Buffer (initPanel)
  // entkoppelt den Scanout vom PSRAM.
  if (esp_lcd_rgb_panel_get_frame_buffer(panel_, 2, &fb0_, &fb1_) != ESP_OK) return false;
  {
    // Beide Framebuffer einmal loeschen, BEVOR LVGL sie bekommt.
    // Sie liegen im PSRAM und werden von niemandem initialisiert: nach einem
    // Kaltstart steht dort Zufall, nach einem Warmstart das vorherige Bild.
    // LVGL zeichnet im DIRECT-Modus nur geaenderte Bereiche - was beim ersten
    // Bild nicht ueberschrieben oder nicht vollstaendig in den zweiten Puffer
    // gespiegelt wird, bleibt als Rest des alten Inhalts stehen. Genau das
    // passt zum beobachteten Bild: blasse, versetzte Reste frueherer
    // Textzeilen, und zwar nur nach einer Aus-Phase bzw. beim zweiten
    // Neustart, nicht bei jedem Bild.
    // Kosten: zweimal 1,2 MB memset, einmalig beim Start.
    const size_t fbBytes = (size_t)config::LCD_WIDTH * config::LCD_HEIGHT * sizeof(uint16_t);
    if (fb0_) memset(fb0_, 0, fbBytes);
    if (fb1_) memset(fb1_, 0, fbBytes);
  }
  {
    // Nur Messung (Phase 11): meldet, wann der Scanout tatsaechlich auf den
    // neuen Puffer umgeschaltet hat.
    esp_lcd_rgb_panel_event_callbacks_t cbs = {};
    cbs.on_frame_buf_complete = fbdiag::onFrameDone;
    esp_lcd_rgb_panel_register_event_callbacks(panel_, &cbs, nullptr);
  }
  // Ausrichtung aus dem Speicher (Schluessel "orient" im Namensraum "display").
  // Gelesen wird hier direkt, weil die Anzeige vor allen anderen Einstellungen startet.
  {
    Preferences pr;
    if (pr.begin("display", true)) {
      if (pr.isKey("orient")) g_ausrichtung = drehung::normal(pr.getInt("orient", 0));
      pr.end();
    }
  }
  orient_ = g_ausrichtung;
  if (orient_ != 0) {
    // Gedrehte Ausgabe: LVGL rendert in einen eigenen logischen Puffer (gleich gross
    // wie ein Panel-Puffer), flush() dreht die geaenderten Bereiche in die beiden
    // Panel-Puffer. Schlaegt die Reservierung fehl, bleibt es bei Quer.
    renderBuf_ = static_cast<uint16_t*>(heap_caps_calloc(
        (size_t)config::LCD_WIDTH * config::LCD_HEIGHT, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!renderBuf_) { Serial.println("Drehpuffer nicht verfuegbar -> Quer"); orient_ = 0; g_ausrichtung = 0; }
    else Serial.printf("Ausrichtung %d (%dx%d)\n", orient_, drehung::logischB(orient_), drehung::logischH(orient_));
  }
  shown_ = fb0_;
  display_ = lv_display_create(drehung::logischB(orient_), drehung::logischH(orient_));
  if (!display_) return false;
  lv_display_set_color_format(display_, LV_COLOR_FORMAT_RGB565);
  // DIRECT-Mode: LVGL zeichnet nur die geaenderten Bereiche (geringe PSRAM-Last,
  // schont die RGB-DMA -> keine Bandbreiten-Streifen). Damit beide zero-copy-
  // Framebuffer konsistent bleiben, spiegelt flush() die gezeichneten Bereiche
  // nach dem Umschalten in den jeweils anderen Puffer. (FULL-Refresh wurde
  // verworfen: das Vollbild-Rendern ueberlastete die PSRAM-Bandbreite und liess
  // die DMA verhungern -> blitzende Vollbild-Streifen.)
  if (orient_ != 0)
    lv_display_set_buffers(display_, renderBuf_, nullptr,
                           config::LCD_WIDTH * config::LCD_HEIGHT * sizeof(uint16_t),
                           LV_DISPLAY_RENDER_MODE_DIRECT);
  else
    lv_display_set_buffers(display_, fb0_, fb1_,
                           config::LCD_WIDTH * config::LCD_HEIGHT * sizeof(uint16_t),
                           LV_DISPLAY_RENDER_MODE_DIRECT);
  lv_display_set_flush_cb(display_, flush);
  lv_display_set_user_data(display_, this);
  input_ = lv_indev_create();
  if (!input_) return false;
  lv_indev_set_type(input_, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(input_, touch);
  lv_indev_set_user_data(input_, this);
  lv_indev_set_display(input_, display_);
  lastTickMs_ = millis();
  setBacklight(true);
  return true;
}

bool BoardDisplay::initExpander() {
  // 7B-IO-Erweiterung: Modus-Register (0x02) auf "alle Pins Ausgang" (0xFF).
  Wire.beginTransmission(config::IO_EXT_ADDRESS);
  Wire.write(config::IO_EXT_REG_MODE);
  Wire.write(0xFF);
  if (Wire.endTransmission() != 0) return false;
  expanderValue_ = 0xFF;
  expanderPin(config::EXIO_BACKLIGHT, false);
  expanderPin(config::EXIO_SD_CS, true);
  expanderPin(config::EXIO_USB_SELECT, false);
  return true;
}

void BoardDisplay::expanderPin(uint8_t pin, bool high) {
  if (high) expanderValue_ |= 1U << pin; else expanderValue_ &= ~(1U << pin);
  // 7B: Ausgangs-Register (0x03) + komplette Pegel-Bitmaske schreiben.
  Wire.beginTransmission(config::IO_EXT_ADDRESS);
  Wire.write(config::IO_EXT_REG_OUTPUT);
  Wire.write(expanderValue_);
  Wire.endTransmission();
}

void BoardDisplay::setBacklight(bool on) { expanderPin(config::EXIO_BACKLIGHT, on); }

// Echtes Backlight-Dimmen ueber das PWM-Register (0x05) der io_extension. pct 0..100
// (100 = hellste). Die PWM ist am Gerät INVERTIERT: hoher Duty = dunkler. Daher wird
// die Helligkeit in einen invertierten Duty umgesetzt und bei 247 gedeckelt, damit es
// nie ganz aus geht (das erklaert auch Waveshares 97%-Grenze in IO_EXTENSION_Pwm_Output).
void BoardDisplay::setBacklightPct(uint8_t pct) {
  if (pct > 100) pct = 100;
  uint16_t duty = static_cast<uint16_t>((100 - pct) * 2.55f);  // invertiert: 100%->0, 0%->255
  if (duty > 247) duty = 247;                                   // nie ganz aus
  Wire.beginTransmission(config::IO_EXT_ADDRESS);
  Wire.write(config::IO_EXT_REG_PWM);
  Wire.write(static_cast<uint8_t>(duty));
  Wire.endTransmission();
}
void BoardDisplay::setSdSelected(bool selected) { expanderPin(config::EXIO_SD_CS, !selected); }

bool BoardDisplay::initPanel() {
  esp_lcd_rgb_panel_config_t panel{};
  panel.clk_src = LCD_CLK_SRC_PLL160M;
  // Waveshare-Referenz-Timings fuer das 7B-Panel (1024x600), aus dem offiziellen
  // Beispiel 06_LCD/rgb_lcd_port.cpp uebernommen. RGB-Timings NUR mit Sicht aufs
  // Display aendern (siehe PCLK-Regression am alten 7").
  panel.timings.pclk_hz = 30 * 1000 * 1000;
  panel.timings.h_res = config::LCD_WIDTH;
  panel.timings.v_res = config::LCD_HEIGHT;
  panel.timings.hsync_pulse_width = 162;
  panel.timings.hsync_back_porch = 152;
  panel.timings.hsync_front_porch = 48;
  panel.timings.vsync_pulse_width = 45;
  panel.timings.vsync_back_porch = 13;
  panel.timings.vsync_front_porch = 3;
  panel.timings.flags.pclk_active_neg = 1;
  panel.data_width = 16;
  // IDF 5.x: sram_trans_align/psram_trans_align entfallen -> dma_burst_size.
  panel.dma_burst_size = 64;
  // Zwei Voll-Framebuffer (Doppelpufferung, wie Waveshares flüssige Referenz) -> LVGL
  // nutzt sie direkt (siehe begin()); verhindert das per-Frame-Springen von num_fbs=1.
  panel.num_fbs = 2;
  // Bounce-Buffer: 5 Zeilen (2x 10 KB internes RAM). Waveshares Referenz sind 10
  // Zeilen; halbiert, weil die Groesse dieses Puffers direkt die Hoehe des
  // Startfehlers aus Phase 11 bestimmt (siehe unten). Gemessen ueber je 6 bzw. 10
  // Neustarts: 10 Zeilen -> 16 Kamerapixel Versatz, 5 Zeilen -> 8. Kein Tearing,
  // die Bandbreite reicht; nebenbei ~23 KB mehr freier Heap.
  //
  // URSACHE des Versatzes (Treiber, nicht dieses Projekt), esp_lcd_panel_rgb.c:
  //   lcd_rgb_panel_eof_handler():   bb = bb_eof_count % 2; bb_eof_count++;
  //   try_restart_transmission():    bb_eof_count = 0  -- NUR im #else-Zweig von
  //                                  CONFIG_LCD_RGB_RESTART_IN_VSYNC
  // Die vorkompilierte Arduino-IDF setzt CONFIG_LCD_RGB_RESTART_IN_VSYNC=y
  // (upstream ist die Vorgabe n). Damit wird bb_eof_count nie zurueckgesetzt. Der
  // VSYNC-Neustart startet die DMA zwar immer bei Puffer 0, aber welchen Puffer die
  // EOF-ISR nachfuellt, haengt an der Paritaet von bb_eof_count. Wie viele EOFs
  // zwischen DMA-Start und dem ersten VSYNC liegen, ist beim Hochlauf zufaellig; da
  // 600/5 = 120 Chunks je Bild gerade ist, bleibt die Paritaet danach eingefroren.
  // Bei falscher Paritaet ueberschreibt die ISR den gerade gesendeten Puffer: ein
  // Chunk Inhalt entfaellt, alles darunter rutscht um eine Pufferhoehe hoch, und am
  // Bildende bleibt ein Rest stehen -- die blassen, versetzten Textreste.
  // Vollstaendig behoben waere es mit CONFIG_LCD_RGB_RESTART_IN_VSYNC=n; das
  // erfordert einen IDF-Neubau (custom_sdkconfig) und ist noch nicht freigegeben.
  panel.bounce_buffer_size_px = config::LCD_WIDTH * 5;
  panel.hsync_gpio_num = 46;
  panel.vsync_gpio_num = 3;
  panel.de_gpio_num = 5;
  panel.pclk_gpio_num = 7;
  panel.disp_gpio_num = -1;
  const int pins[16] = {14,38,18,17,10,39,0,45,48,47,21,1,2,42,41,40};
  for (size_t index = 0; index < 16; ++index) panel.data_gpio_nums[index] = pins[index];
  panel.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&panel, &panel_) != ESP_OK) return false;
  return esp_lcd_panel_reset(panel_) == ESP_OK && esp_lcd_panel_init(panel_) == ESP_OK;
}

bool BoardDisplay::initTouch() {
  pinMode(config::TOUCH_INT, OUTPUT);
  digitalWrite(config::TOUCH_INT, LOW);
  expanderPin(config::EXIO_TOUCH_RESET, false); delay(10);
  expanderPin(config::EXIO_TOUCH_RESET, true); delay(120);
  pinMode(config::TOUCH_INT, INPUT_PULLUP);
  uint8_t id[4]{};
  return readGt911(0x8140, id, sizeof(id));
}

bool BoardDisplay::readGt911(uint16_t reg, uint8_t* data, size_t length) {
  Wire.beginTransmission(config::GT911_ADDRESS);
  Wire.write(reg >> 8); Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(config::GT911_ADDRESS, static_cast<uint8_t>(length)) != length) return false;
  for (size_t index = 0; index < length; ++index) data[index] = Wire.read();
  return true;
}

bool BoardDisplay::writeGt911(uint16_t reg, uint8_t value) {
  Wire.beginTransmission(config::GT911_ADDRESS);
  Wire.write(reg >> 8); Wire.write(reg & 0xFF); Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool BoardDisplay::readTouch(uint16_t& x, uint16_t& y) {
  uint8_t status = 0;
  if (!readGt911(0x814E, &status, 1) || !(status & 0x80)) return false;
  const uint8_t points = status & 0x0F;
  if (!points) { writeGt911(0x814E, 0); return false; }
  uint8_t point[8]{};
  const bool ok = readGt911(0x8150, point, sizeof(point));
  writeGt911(0x814E, 0);
  if (!ok) return false;
  x = point[0] | (point[1] << 8);
  y = point[2] | (point[3] << 8);
  return x < config::LCD_WIDTH && y < config::LCD_HEIGHT;
}

void BoardDisplay::flush(lv_display_t* display, const lv_area_t* area, uint8_t* pxMap) {
  auto* self = static_cast<BoardDisplay*>(lv_display_get_user_data(display));
  // Gezeichnete Teilbereiche des laufenden Refreshs sammeln (LVGL ruft flush je
  // Bereich auf, is_last markiert den letzten). Ueberlauf -> spaeter Vollkopie.
  if (self->dirtyN_ >= 0) {
    if (self->dirtyN_ < (int)(sizeof(self->dirty_) / sizeof(self->dirty_[0])))
      self->dirty_[self->dirtyN_++] = *area;
    else
      self->dirtyN_ = -1;
  }
  if (self->orient_ != 0) { flushGedreht(self, display); return; }
  if (lv_display_flush_is_last(display)) {
    // Kompletten (gerade bezeichneten) Puffer aktiv schalten. esp_lcd erkennt den
    // eigenen FB-Zeiger und schaltet um, statt zu kopieren -> tearing-freier Wechsel.
    // Messpunkt: steht der vorige Wechsel noch aus, schreiben wir gleich in
    // einen Puffer, der moeglicherweise noch ausgegeben wird.
    if (fbdiag::wechselAusstehend)
      fbdiag::spaeteSchreibzugriffe = fbdiag::spaeteSchreibzugriffe + 1;
    esp_lcd_panel_draw_bitmap(self->panel_, 0, 0, config::LCD_WIDTH, config::LCD_HEIGHT, pxMap);
    fbdiag::lastFlushUs = (uint32_t)esp_timer_get_time();
    fbdiag::wechselAusstehend = true;
    fbdiag::flushes = fbdiag::flushes + 1;
    // Nach dem Umschalten ist der vorher gezeigte Puffer frei: die soeben
    // gezeichneten Bereiche dorthin spiegeln, damit beide Puffer identisch sind.
    const uint16_t* cur = reinterpret_cast<const uint16_t*>(pxMap);
    uint16_t* other = reinterpret_cast<uint16_t*>(pxMap == self->fb0_ ? self->fb1_ : self->fb0_);
    const int W = config::LCD_WIDTH;
    if (self->dirtyN_ < 0) {
      memcpy(other, cur, (size_t)W * config::LCD_HEIGHT * sizeof(uint16_t));
    } else {
      for (int i = 0; i < self->dirtyN_; ++i) {
        const lv_area_t& a = self->dirty_[i];
        const int rowPx = a.x2 - a.x1 + 1;
        for (int y = a.y1; y <= a.y2; ++y) {
          const size_t off = (size_t)y * W + a.x1;
          memcpy(other + off, cur + off, (size_t)rowPx * sizeof(uint16_t));
        }
      }
    }
    self->dirtyN_ = 0;
  }
  lv_display_flush_ready(display);
}

// Gedrehter Pfad (Hochkant / 180 Grad): LVGL hat in renderBuf_ gezeichnet. Die
// geaenderten Bereiche werden gedreht in den gerade NICHT gezeigten Panel-Puffer
// kopiert, der dann aktiv geschaltet wird; danach wird der vorher gezeigte Puffer
// nachgezogen, damit beide stets gleich sind (wie im Querformat).
void BoardDisplay::flushGedreht(BoardDisplay* self, lv_display_t* display) {
  if (lv_display_flush_is_last(display)) {
    const int o = self->orient_;
    uint16_t* hinten = reinterpret_cast<uint16_t*>(self->shown_ == self->fb0_ ? self->fb1_ : self->fb0_);
    uint16_t* vorn = reinterpret_cast<uint16_t*>(self->shown_);
    const size_t panelPx = (size_t)config::LCD_WIDTH * config::LCD_HEIGHT;
    if (self->dirtyN_ < 0) {
      drehung::drehe(o, self->renderBuf_, hinten, drehung::Bereich{0, 0, drehung::logischB(o) - 1, drehung::logischH(o) - 1});
    } else {
      for (int i = 0; i < self->dirtyN_; ++i) {
        const lv_area_t& a = self->dirty_[i];
        drehung::drehe(o, self->renderBuf_, hinten, drehung::Bereich{a.x1, a.y1, a.x2, a.y2});
      }
    }
    if (fbdiag::wechselAusstehend) fbdiag::spaeteSchreibzugriffe = fbdiag::spaeteSchreibzugriffe + 1;
    esp_lcd_panel_draw_bitmap(self->panel_, 0, 0, config::LCD_WIDTH, config::LCD_HEIGHT, hinten);
    fbdiag::lastFlushUs = (uint32_t)esp_timer_get_time();
    fbdiag::wechselAusstehend = true;
    fbdiag::flushes = fbdiag::flushes + 1;
    self->shown_ = hinten;
    if (self->dirtyN_ < 0) {
      memcpy(vorn, hinten, panelPx * sizeof(uint16_t));
    } else {
      for (int i = 0; i < self->dirtyN_; ++i) {
        const lv_area_t& a = self->dirty_[i];
        const drehung::Bereich r = drehung::zuPanel(o, drehung::Bereich{a.x1, a.y1, a.x2, a.y2});
        const int rowPx = r.x2 - r.x1 + 1;
        for (int y = r.y1; y <= r.y2; ++y) {
          const size_t off = (size_t)y * config::LCD_WIDTH + r.x1;
          memcpy(vorn + off, hinten + off, (size_t)rowPx * sizeof(uint16_t));
        }
      }
    }
    self->dirtyN_ = 0;
  }
  lv_display_flush_ready(display);
}

void BoardDisplay::touch(lv_indev_t* input, lv_indev_data_t* data) {
  auto* self = static_cast<BoardDisplay*>(lv_indev_get_user_data(input));
  uint16_t x = 0, y = 0;
  if (self->readTouch(x, y)) {
    data->state = LV_INDEV_STATE_PRESSED;
    int lx = x, ly = y;
    if (self->orient_ != 0) drehung::zuLogisch(self->orient_, x, y, lx, ly);
    data->point.x = lx;
    data->point.y = ly;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

void BoardDisplay::service() {
  const uint32_t now = millis();
  const uint32_t elapsed = now - lastTickMs_;
  if (elapsed) {
    lv_tick_inc(elapsed);
    lastTickMs_ = now;
  }
  lv_timer_handler();
}
