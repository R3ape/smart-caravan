#include "BootSplash.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <lvgl.h>

#include "BoardDisplay.h"
#include "Config.h"
#include "Drehung.h"

// Die Anzeige selbst liegt in main.cpp.
extern BoardDisplay board;

namespace {

constexpr const char* kPfadQuer = "/bootlogo.rgb565";      // 1024 x 600
constexpr const char* kPfadHoch = "/bootlogo_h.rgb565";    // 600 x 1024, Zeichnung oben
constexpr uint32_t kMindestMs = 5000;   // auf Wunsch: mindestens 5 s sichtbar
constexpr uint32_t kHoechstMs = 10000;  // Zusage: spaetestens nach 10 s weiter

// Grundton des Logos. Wird auch benutzt, wenn die Bilddatei fehlt, damit der
// Startbildschirm dann wenigstens einfarbig statt zufaellig aussieht.
constexpr uint32_t kGrundfarbe = 0xFFF9EE;
constexpr uint32_t kSchriftfarbe = 0x1F4A54;

lv_obj_t* g_flaeche = nullptr;
lv_obj_t* g_status = nullptr;
uint16_t* g_pixel = nullptr;
lv_image_dsc_t g_bild{};
uint32_t g_startMs = 0;
// Logische Groesse der Anzeige: im Hochkantformat 600 x 1024. Das Bild muss
// dazu passen, sonst waere es verschoben und fuellte den Schirm nicht aus.
int g_breite = config::LCD_WIDTH;
int g_hoehe = config::LCD_HEIGHT;
const char* g_pfad = kPfadQuer;

// LVGL bedienen, damit das Bild waehrend des Hochlaufs tatsaechlich erscheint.
// In setup() laeuft loop() noch nicht; ohne das hier bliebe der Schirm leer,
// bis der ganze Hochlauf durch ist - also genau so lange, wie das Bild zu
// sehen sein soll.
void zeichnen() {
  board.service();
  delay(5);
}

// Bild aus LittleFS in den PSRAM holen. Rueckgabe false, wenn irgendetwas
// nicht stimmt - der Start darf daran nicht scheitern.
bool bildLaden() {
  const size_t erwartet = (size_t)g_breite * g_hoehe * sizeof(uint16_t);
  // Die Partition heisst in partitions16.csv "littlefs"; LittleFS.begin() sucht
  // ohne Angabe aber nach der Bezeichnung "spiffs" und findet sie dann nicht
  // ("partition \"spiffs\" could not be found"). Der Subtyp spiffs allein
  // genuegt nicht - gesucht wird nach dem NAMEN. Also ausdruecklich benennen.
  // Nicht formatieren (erstes Argument false): das Bild soll gefunden, nicht
  // ueberschrieben werden.
  if (!LittleFS.begin(false, "/littlefs", 10, "littlefs")) {
    Serial.println("Startbild: LittleFS-Partition nicht einbindbar");
    return false;
  }
  File f = LittleFS.open(g_pfad, FILE_READ);
  if (!f) {
    Serial.printf("Startbild: %s nicht gefunden - 'pio run -t uploadfs' vergessen?\n", g_pfad);
    return false;
  }
  if ((size_t)f.size() != erwartet) {
    Serial.printf("Startbild: %s hat %u Byte statt %u - uebersprungen\n",
                  g_pfad, (unsigned)f.size(), (unsigned)erwartet);
    f.close();
    return false;
  }
  g_pixel = (uint16_t*)ps_malloc(erwartet);
  if (!g_pixel) {
    Serial.println("Startbild: kein PSRAM frei - uebersprungen");
    f.close();
    return false;
  }
  const size_t gelesen = f.read((uint8_t*)g_pixel, erwartet);
  f.close();
  if (gelesen != erwartet) {
    Serial.printf("Startbild: nur %u von %u Byte gelesen - uebersprungen\n",
                  (unsigned)gelesen, (unsigned)erwartet);
    free(g_pixel);
    g_pixel = nullptr;
    return false;
  }
  g_bild.header.magic = LV_IMAGE_HEADER_MAGIC;
  g_bild.header.cf = LV_COLOR_FORMAT_RGB565;
  g_bild.header.w = g_breite;
  g_bild.header.h = g_hoehe;
  g_bild.header.stride = g_breite * sizeof(uint16_t);
  g_bild.data_size = erwartet;
  g_bild.data = (const uint8_t*)g_pixel;
  return true;
}

}  // namespace

void bootSplashShow() {
  if (g_flaeche) return;
  g_startMs = millis();

  const int ausrichtung = boardDisplayAusrichtung();
  g_breite = drehung::logischB(ausrichtung);
  g_hoehe = drehung::logischH(ausrichtung);
  g_pfad = drehung::hochkant(ausrichtung) ? kPfadHoch : kPfadQuer;

  // Auf die oberste Ebene legen: die Bedienoberflaeche ist darunter schon
  // fertig aufgebaut und kommt zum Vorschein, sobald wir die Flaeche loeschen.
  g_flaeche = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_flaeche);
  lv_obj_set_size(g_flaeche, g_breite, g_hoehe);
  lv_obj_set_style_bg_color(g_flaeche, lv_color_hex(kGrundfarbe), 0);
  lv_obj_set_style_bg_opa(g_flaeche, LV_OPA_COVER, 0);
  lv_obj_remove_flag(g_flaeche, LV_OBJ_FLAG_SCROLLABLE);   // LVGL 9: nicht mehr _clear_

  if (bildLaden()) {
    lv_obj_t* bild = lv_image_create(g_flaeche);
    lv_image_set_src(bild, &g_bild);
    lv_obj_center(bild);
  } else {
    lv_obj_t* ersatz = lv_label_create(g_flaeche);
    lv_label_set_text(ersatz, "SMART CARAVAN");
    lv_obj_set_style_text_font(ersatz, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(ersatz, lv_color_hex(kSchriftfarbe), 0);
    lv_obj_center(ersatz);
  }

  g_status = lv_label_create(g_flaeche);
  lv_label_set_text(g_status, "Anzeige bereit");
  lv_obj_set_style_text_font(g_status, &lv_font_montserrat_18, 0);
  lv_obj_set_style_text_color(g_status, lv_color_hex(kSchriftfarbe), 0);
  lv_obj_align(g_status, LV_ALIGN_BOTTOM_MID, 0, -28);

  zeichnen();
  zeichnen();   // zweimal: beide Framebuffer bekommen den Inhalt
}

void bootSplashStatus(const char* text) {
  if (!g_flaeche || !g_status) return;
  lv_label_set_text(g_status, text);
  zeichnen();
}

void bootSplashFinish() {
  if (!g_flaeche) return;
  // Mindestens kMindestMs stehen lassen, damit der Start nicht nur zuckt -
  // aber nie laenger als kHoechstMs seit dem Aufbau.
  const uint32_t bisher = millis() - g_startMs;
  if (bisher < kMindestMs) {
    const uint32_t rest = kMindestMs - bisher;
    const uint32_t bis = millis() + (rest > kHoechstMs ? kHoechstMs : rest);
    while ((int32_t)(millis() - bis) < 0) zeichnen();
  }
  lv_obj_delete(g_flaeche);
  g_flaeche = nullptr;
  g_status = nullptr;
  if (g_pixel) {
    free(g_pixel);
    g_pixel = nullptr;
    g_bild.data = nullptr;
  }
  // Nach dem Entfernen alles neu zeichnen, sonst bleiben Reste der
  // Ueberlagerung im zweiten Framebuffer stehen.
  lv_obj_invalidate(lv_screen_active());
  zeichnen();
  zeichnen();
  Serial.printf("Startbildschirm nach %lu ms beendet\n", (unsigned long)(millis() - g_startMs));
}
