#include "LadeSteuerung.h"
#include "KnausUi.h"
#include "GasBatterie.h"
#include "Achse.h"
#include "Warnzentrale.h"
#include "ChecklisteSpeicher.h"
#include "IrSteuerung.h"
#include "KlimaSteuerung.h"
#include "Testmodus.h"
#include "Drehung.h"
#include "GasVerbrauch.h"
#include "Sonnenstand.h"

#include "Feuchte.h"

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>
#include "NativeAssets.h"
#include "NativeIcons.h"
#include "NativeLogo.h"
#include "NativeUmlautFont.h"
#include "DeviceApi.h"
#include "BleLink.h"
#include "PeripheralDiag.h"
#include "PhoneBle.h"
#include "SystemStatus.h"
#include "Version.h"
#include "I18n.h"
#include "SolarPhase.h"

// Alle Beschriftungen laufen ueber tr(): Deutsch ist der Schluessel, andere Sprachen kommen
// aus der Tabelle (tools/make_i18n.py). lv_label_set_text schreibt nur bei Aenderung, weil
// LVGL 9 sonst bei jedem Aufruf neu zeichnet - die vielen "setze jede Sekunde"-Stellen
// bleiben dadurch billig, auch wenn Original und Uebersetzung verschieden sind.
static inline void uiSetText(lv_obj_t* o, const char* text) {
  const char* z = tr(text);
  const char* cur = lv_label_get_text(o);
  if (cur && strcmp(cur, z) == 0) return;
  lv_label_set_text(o, z);
}
#define lv_label_set_text(o, t) uiSetText((o), (t))

// UI-Fonts: Montserrat mit Umlaut-Fallback. In begin() initialisiert.
lv_font_t uiFont14, uiFont16, uiFont18, uiFont20, uiFont24;
static bool g_hochkant = false;   // Hochkant-Oberflaeche aktiv (gesetzt in build())

namespace {
// Cockpit-Palette im neuen Look: neutrale, ruhige Flaechen und klare Akzentfarben.
// Alle Farben der Oberflaeche kommen aus diesem Block, keine Einzelwerte im Code.
uint32_t BG     = 0x0b1424;   // Seitenhintergrund
uint32_t PANEL  = 0x1c2433;   // Karten und Dialoge
uint32_t PANEL2 = 0x2d3543;   // Knoepfe, Schienen, erhabene Flaechen
uint32_t PRESSED = 0x3a4558;  // gedrueckt und ausgeschaltet
uint32_t LINE   = 0x2a3344;   // feiner 1-px-Rahmen und Trennlinien
uint32_t LINE2  = 0x4a566b;   // Umrisse von Zeichnungen
uint32_t WELL   = 0x08101c;   // eingelassene Flaechen (Listen, Diagramm)
uint32_t RAIL   = 0x070d18;   // Navigationsleiste
constexpr uint32_t TXT    = 0xf5f5f7;
uint32_t MUTED  = 0x9fb0c8;
uint32_t DIM    = 0x6b7c94;   // deaktiviert, Zeichnungslinien
constexpr uint32_t CYAN   = 0x64d2ff;   // Cyan
constexpr uint32_t BLUE   = 0x0a84ff;   // Blau
constexpr uint32_t GREEN  = 0x30d158;   // Gruen
constexpr uint32_t SELECTED = 0x16467f; // gewaehlter Knopf (Blau, abgedunkelt)
constexpr uint32_t AMBER  = 0xff9f0a;   // Orange
constexpr uint32_t REDC   = 0xff453a;   // Rot
constexpr uint32_t DANGER  = 0x4a1512;  // Knopf mit Warnwirkung
constexpr uint32_t DANGERP = 0x6b1f1a;  // ... gedrueckt

constexpr bool g_neuerLook = true;   // der Glas-Look ist fest; eine Auswahl gibt es nicht mehr

lv_obj_t* g_toast = nullptr;
lv_timer_t* g_toastTimer = nullptr;

void hideToastCb(lv_timer_t*) { if (g_toast) lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN); }
void showToast(const char* text) {
  if (!g_toast) return;
  lv_label_set_text(g_toast, text);
  lv_obj_remove_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
  if (g_toastTimer) lv_timer_reset(g_toastTimer);
}

// --- kleine Helfer (flach, render-guenstig) ---
lv_obj_t* mkBox(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                uint32_t bg = PANEL, int32_t radius = 20, uint32_t border = LINE) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_radius(o, (g_neuerLook && radius >= 18) ? radius + 6 : radius, 0);   // Karten und Dialoge: grosse Rundungen
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_shadow_width(o, 0, 0);  // keine Theme-Schatten (Strich-/Kantenartefakte)
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t* mkLabel(lv_obj_t* parent, const char* text, int32_t x, int32_t y,
                  uint32_t color = TXT, const lv_font_t* font = &uiFont14) {
  lv_obj_t* o = lv_label_create(parent);
  lv_label_set_text(o, text);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_text_font(o, font, 0);
  return o;
}

lv_obj_t* mkIcon(lv_obj_t* parent, const lv_image_dsc_t* dsc, int32_t x, int32_t y,
                 uint32_t color, uint16_t zoom = 256) {
  lv_obj_t* o = lv_image_create(parent);
  lv_image_set_src(o, dsc);
  lv_obj_set_pos(o, x, y);
  if (zoom != 256) lv_image_set_scale(o, zoom);
  lv_obj_set_style_image_recolor(o, lv_color_hex(color), 0);
  lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
  return o;
}

// gefuellter Fortschrittsbalken (2 Objekte, kein lv_bar-Overhead noetig)
lv_obj_t* mkBar(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  lv_obj_t* track = mkBox(parent, x, y, w, h, PANEL2, h / 2, PANEL2);
  lv_obj_t* fill = lv_obj_create(track);
  lv_obj_set_pos(fill, 0, 0);
  lv_obj_set_size(fill, w / 2, h);
  lv_obj_set_style_bg_color(fill, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(fill, 0, 0);
  lv_obj_set_style_radius(fill, h / 2, 0);
  lv_obj_remove_flag(fill, LV_OBJ_FLAG_SCROLLABLE);
  return fill;  // Breite spaeter via lv_obj_set_width
}

// Formanzeige fuer die Uebersicht: 0 Batterie, 1 Wassertank, 2 Gasflasche. Gibt die
// Fuellflaeche zurueck; setGaugeFill() richtet ihre Hoehe nach dem Pegel aus.
constexpr int32_t kGaugeW = 56, kGaugeH = 124, kGaugeInner = kGaugeH - 4;
lv_obj_t* mkGaugeSized(lv_obj_t* parent, int kind, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  const int32_t inner = h - 4;
  auto sk = [&](int32_t v) { return v * w / kGaugeW < 1 ? 1 : v * w / kGaugeW; };   // Kappen mit der Breite skalieren
  // Alles liegt in einem durchsichtigen Halter, damit Kappen, Ventil und Fuss mitwandern, wenn
  // die Form umgehaengt wird. Der Halter steht bei (x, y - Kappenhoehe); der Koerper bei (x, y).
  const int32_t up = kind == 0 ? sk(12) : kind == 1 ? sk(11) : sk(24);
  const int32_t down = kind == 2 ? sk(4) : 0;
  lv_obj_t* hold = lv_obj_create(parent);
  lv_obj_remove_style_all(hold);
  lv_obj_set_pos(hold, x, y - up); lv_obj_set_size(hold, w, up + h + down);
  lv_obj_remove_flag(hold, LV_OBJ_FLAG_SCROLLABLE); lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE);
  constexpr uint32_t kRand = 0x6b7c94;   // helle Kontur: die Form soll sofort lesbar sein
  if (kind == 0) {                                  // Batteriezelle: Pluspol oben, Kappe rund
    mkBox(hold, (w - w * 36 / 100) / 2, sk(2), w * 36 / 100, sk(10), kRand, 4, kRand);
  } else if (kind == 1) {
    mkBox(hold, (w - sk(26)) / 2, sk(2), sk(26), sk(11), kRand, 4, kRand);
  } else {                                          // Gasflasche: Handrad, Spindel, Schutzkragen, Fussring
    mkBox(hold, (w - w * 52 / 100) / 2, sk(1), w * 52 / 100, sk(5), kRand, 3, kRand);
    mkBox(hold, (w - w * 12 / 100) / 2, sk(5), w * 12 / 100 < 4 ? 4 : w * 12 / 100, sk(10), kRand, 2, kRand);
    mkBox(hold, (w - w * 62 / 100) / 2, sk(13), w * 62 / 100, sk(14), WELL, 6, kRand);
    mkBox(hold, (w - w * 84 / 100) / 2, up + h - sk(1), w * 84 / 100, sk(5), kRand, 3, kRand);
  }
  const int32_t rad = kind == 0 ? (w * 22 / 100 < 8 ? 8 : w * 22 / 100) : kind == 2 ? w * 32 / 100 : 13;
  lv_obj_t* body = mkBox(hold, 0, up, w, h, WELL, rad, kRand);
  lv_obj_set_style_border_width(body, 2, 0);
  lv_obj_set_style_clip_corner(body, true, 0);
  lv_obj_t* fill = lv_obj_create(body);
  lv_obj_set_size(fill, w - 4, 0);
  lv_obj_align(fill, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_bg_color(fill, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(fill, 0, 0);
  lv_obj_set_style_radius(fill, 0, 0);
  lv_obj_set_style_pad_all(fill, 0, 0);
  lv_obj_remove_flag(fill, LV_OBJ_FLAG_SCROLLABLE);
  if (kind == 1)                      // Pegelstriche bei 25, 50 und 75 Prozent
    for (int i = 1; i <= 3; ++i) mkBox(body, w - 4 - sk(16), inner * i / 4 - 1, sk(14), 2, DIM, 0, DIM);
  if (kind == 0)                      // Ladesegmente wie bei einer Batterieanzeige
    for (int i = 1; i <= 3; ++i) mkBox(body, 0, inner * i / 4 - 1, w - 4, 3, WELL, 0, WELL);
  // Kennsymbol mittig, halbdurchsichtig: Blitz = Batterie, Tropfen = Wasser, Flamme = Gas
  const lv_image_dsc_t* sym = kind == 0 ? &icon_bolt : kind == 1 ? &icon_water : &icon_flame;
  lv_obj_t* ic = mkIcon(body, sym, 0, 0, 0xffffff, (uint16_t)(256 * w / 62));
  lv_obj_align(ic, LV_ALIGN_CENTER, 0, kind == 1 ? -inner / 8 : 0);
  lv_obj_set_style_opa(ic, LV_OPA_70, 0);
  lv_obj_remove_flag(ic, LV_OBJ_FLAG_CLICKABLE);
  return fill;
}

lv_obj_t* mkGauge(lv_obj_t* parent, int kind, int32_t x, int32_t y, uint32_t color) {
  return mkGaugeSized(parent, kind, x, y, kGaugeW, kGaugeH, color);
}

void setGaugeFill(lv_obj_t* fill, float pct) {
  if (!fill) return;
  if (isnan(pct) || isinf(pct)) pct = 0;
  const int32_t inner = lv_obj_get_height(lv_obj_get_parent(fill)) - 4;
  const int32_t hh = (int32_t)(inner * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100.0f);
  if (lv_obj_get_height(fill) == hh) return;   // nur bei Aenderung
  lv_obj_set_height(fill, hh);
  lv_obj_align(fill, LV_ALIGN_BOTTOM_MID, 0, 0);
}

// Sofortiges Druckfeedback: beim Beruehren hellt sich die Flaeche in 150 ms auf. Nur die
// Farbe aendert sich (kein Skalieren, kein Blur), das kostet auf dem RGB-Display nichts.
static lv_style_transition_dsc_t g_pressTr;
static const lv_style_prop_t kPressProps[] = {LV_STYLE_BG_COLOR, LV_STYLE_PROP_INV};
static bool g_pressTrInit = false;
static void pressFeedback(lv_obj_t* o, uint32_t pressed = PANEL2) {
  if (!g_pressTrInit) {
    lv_style_transition_dsc_init(&g_pressTr, kPressProps, lv_anim_path_ease_out, 150, 0, nullptr);
    g_pressTrInit = true;
  }
  lv_obj_set_style_bg_color(o, lv_color_hex(pressed), LV_STATE_PRESSED);
  lv_obj_set_style_transition(o, &g_pressTr, 0);
  lv_obj_set_style_transition(o, &g_pressTr, LV_STATE_PRESSED);
}

// Empfangsbalken wie am Handy: vier Balken, je nach RSSI 0 bis 4 gefuellt.
static int rssiBalken(int rssi) { return rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : rssi >= -88 ? 1 : 0; }
// Dasselbe als Wort fuer Zeilen, in denen kein Balkensymbol Platz hat.
static const char* empfangWort(int rssi) {
  switch (rssiBalken(rssi)) {
    case 4: return tr("sehr gut");
    case 3: return tr("gut");
    case 2: return tr("mittel");
    case 1: return tr("schwach");
    default: return tr("kein Empfang");
  }
}
static lv_obj_t* mkSignal(lv_obj_t* parent, int rssi) {
  const int n = rssiBalken(rssi);
  lv_obj_t* c = lv_obj_create(parent);
  lv_obj_set_size(c, 33, 20);
  lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(c, 0, 0);
  lv_obj_set_style_pad_all(c, 0, 0);
  lv_obj_set_style_shadow_width(c, 0, 0);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);   // Tippen geht an die Zeile
  const uint32_t aktiv = n <= 1 ? AMBER : GREEN;
  for (int i = 0; i < 4; ++i) {
    const int h = 6 + 4 * i;
    const uint32_t f = i < n ? aktiv : PRESSED;
    lv_obj_t* b = mkBox(c, i * 9, 20 - h, 6, h, f, 2, f);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
  }
  return c;
}

void setBarPct(lv_obj_t* fill, int32_t trackW, float pct) {
  if (!fill) return;
  if (isnan(pct) || isinf(pct)) pct = 0;
  int32_t w = (int32_t)(trackW * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100.0f);
  if (w < 3) w = 3;
  if (lv_obj_get_width(fill) == w) return;  // nur bei Aenderung -> keine Invalidierung
  lv_obj_set_width(fill, w);
}

void setDot(lv_obj_t* dot, bool on) {
  if (!dot) return;
  lv_color_t c = lv_color_hex(on ? GREEN : PRESSED);
  if (lv_color_eq(lv_obj_get_style_bg_color(dot, LV_PART_MAIN), c)) return;  // nur bei Aenderung
  lv_obj_set_style_bg_color(dot, c, 0);
}

// "12,3" statt "12.3"
void comma(char* s) { for (; *s; ++s) if (*s == '.') *s = ','; }

// Formatiert einen Float ODER zeigt naText bei NaN/Inf (Sensor nicht verbunden).
void setNum(lv_obj_t* lbl, const char* fmt, float v, const char* naText) {
  if (!lbl) return;
  char b[48];
  if (isnan(v) || isinf(v)) { snprintf(b, sizeof(b), "%s", naText); }
  else { snprintf(b, sizeof(b), fmt, (double)v); comma(b); }
  // WICHTIG: lv_label_set_text invalidiert in LVGL 9 AUCH bei gleichem Text
  // -> nur schreiben wenn wirklich geaendert (sonst Dauer-Redraw ganzer Bereiche).
  const char* cur = lv_label_get_text(lbl);
  if (cur && strcmp(cur, b) == 0) return;
  lv_label_set_text(lbl, b);
}
void setNum2(lv_obj_t* a, lv_obj_t* b, const char* fmt, float v, const char* naText) {
  setNum(a, fmt, v, naText); setNum(b, fmt, v, naText);
}
}  // namespace

static lv_obj_t* mkAction(lv_obj_t* parent, const char* text, int32_t x, int32_t y, int32_t w, int32_t h,
                          const char* toastMsg, lv_event_cb_t cb = nullptr, void* ud = nullptr);

// ============================ Aufbau ============================
namespace { void pfeileAnlegen(); }   // Pfeiltasten zum Scrollen, weiter unten

void KnausUi::begin() {
  uiFont14 = lv_font_montserrat_14; uiFont14.fallback = &umlaut_font_14;
  uiFont16 = lv_font_montserrat_16; uiFont16.fallback = &umlaut_font_16;
  uiFont18 = lv_font_montserrat_18; uiFont18.fallback = &umlaut_font_18;
  uiFont20 = lv_font_montserrat_20; uiFont20.fallback = &umlaut_font_20;
  uiFont24 = lv_font_montserrat_24; uiFont24.fallback = &umlaut_font_24;

  lv_obj_t* screen = lv_screen_active();
  lv_obj_set_style_bg_color(screen, lv_color_hex(BG), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(screen, 0, 0);

  // Hochkant: Die vollstaendige Querformat-Oberflaeche wird trotzdem aufgebaut (alle
  // Zeiger bleiben gueltig, update() laeuft unveraendert), aber in einem versteckten
  // Container. Die Hochkant-Oberflaeche liegt danach darueber und uebernimmt die Zeiger
  // der Elemente, die sie neu zeichnet.
  portrait_ = drehung::hochkant(deviceActiveOrientation());
  g_hochkant = portrait_;
  lv_obj_t* root = screen;
  if (portrait_) {
    root = lv_obj_create(screen);
    lv_obj_set_pos(root, 0, 0); lv_obj_set_size(root, 1024, 600);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
  }
  buildTopbar(root);

  static const char* kPageBuilders[PAGE_COUNT] = {"home","level","water","energy","history","settings"};
  (void)kPageBuilders;
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    lv_obj_t* page = lv_obj_create(root);
    if (portrait_) { lv_obj_set_pos(page, 147, 70); lv_obj_set_size(page, 834, 530); }
    else { lv_obj_set_pos(page, 20, 62); lv_obj_set_size(page, 984, 458); }
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(page, 0, 0);
    lv_obj_set_style_pad_all(page, 0, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    pages_[i] = page;
  }
  buildHome(pages_[HOME]);
  // Das Hochformat nimmt die Karten der alten Aufteilung und ordnet sie neu an; im Querformat
  // gibt es eigene Aufbauer fuer die Flaeche 984 x 458.
  // Die breiten Aufbauer liefern in beiden Ausrichtungen die Anzeigen (Datenebene); die neuen
  // Ansichten haengen sie in ihre Karten um. Im Querformat ersetzen die Ansichten die Seiten hier,
  // im Hochformat entstehen sie in buildPortrait().
  buildLevelWide(pages_[LEVEL]); buildWaterWide(pages_[WATER]); buildEnergyWide(pages_[ENERGY]); buildHistoryWide(pages_[HISTORY]);
  if (!portrait_) {
    auto neueSeite = [&](lv_obj_t* alt) {
      lv_obj_t* v = lv_obj_create(root);
      lv_obj_set_pos(v, 20, 62); lv_obj_set_size(v, 984, 458);
      lv_obj_set_style_bg_opa(v, LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(v, 0, 0);
      lv_obj_set_style_pad_all(v, 0, 0);
      lv_obj_remove_flag(v, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_add_flag(v, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(alt, LV_OBJ_FLAG_HIDDEN);   // die alte Seite bleibt unsichtbar bestehen
      return v;
    };
    pages_[HOME] = neueSeite(pages_[HOME]);       buildViewHome(pages_[HOME], false);
    pages_[LEVEL] = neueSeite(pages_[LEVEL]);     buildViewLevel(pages_[LEVEL], false);
    pages_[WATER] = neueSeite(pages_[WATER]);     buildViewWater(pages_[WATER], false);
    pages_[ENERGY] = neueSeite(pages_[ENERGY]);   buildViewEnergy(pages_[ENERGY], false);
    pages_[HISTORY] = neueSeite(pages_[HISTORY]); buildViewHistory(pages_[HISTORY], false);
    // Links neben der Navigationsleiste, auf jeder Seite erreichbar.
    mkAction(root, "Abfahrt", 14, 533, 184, 52, nullptr, onChecklistOpen, this);
  }
  buildSettings(pages_[SETTINGS]);
  if (!portrait_) {   // Einstellungen: niedrigere Seite, senkrecht wischbar
    auto fit = [](lv_obj_t* o) {
      if (!o) return;
      lv_obj_set_pos(o, 0, 0); lv_obj_set_height(o, 458);
      lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_scroll_dir(o, LV_DIR_VER);
      lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    };
    if (!g_neuerLook) fit(setHub_);
    if (setHub_ && !g_neuerLook) {   // acht Zeilen passen in die niedrigere Seite
      const uint32_t nc = lv_obj_get_child_count(setHub_);
      for (uint32_t i = 0; i < nc; ++i) {
        lv_obj_t* z = lv_obj_get_child(setHub_, i);
        lv_obj_set_y(z, 8 + (int32_t)i * 55); lv_obj_set_height(z, 48);
      }
    }
    for (int i = 0; i < kSetCats; ++i) fit(setCat_[i]);
  }
  // Uebersicht-Sichtbarkeit an die persistente Modul-Maske angleichen
  // (buildSettings hat sensorOn_ daraus gesetzt) -> deaktivierte Sensoren bleiben
  // nach einem Neustart ausgeblendet.
  applySensorVisibility();
  if (portrait_) {
    for (uint8_t i = 0; i < PAGE_COUNT; ++i) landPages_[i] = pages_[i];
    buildPortrait(screen);
  }

  // Setup-Wizard-Overlay: nach den Seiten, aber vor dem Toast anlegen, damit es
  // ueber der Navigation liegt und Toasts trotzdem sichtbar bleiben.
  buildWizard(screen);
  pfeileAnlegen();
  buildOtaOverlay(screen);   // ueber Wizard und Navigation, unter dem Toast

  // Toast (unten mittig)
  g_toast = mkLabel(screen, "", 0, 0, TXT, &uiFont16);
  lv_obj_set_style_bg_color(g_toast, lv_color_hex(PANEL), 0);
  lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(g_toast, lv_color_hex(CYAN), 0);
  lv_obj_set_style_border_width(g_toast, 1, 0);
  lv_obj_set_style_radius(g_toast, g_neuerLook ? 22 : 10, 0);
  lv_obj_set_style_pad_all(g_toast, 12, 0);
  lv_obj_align(g_toast, LV_ALIGN_BOTTOM_MID, 0, portrait_ ? -14 : -84);   // im Querformat ueber der Leiste
  lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
  g_toastTimer = lv_timer_create(hideToastCb, 1800, nullptr);
  lv_timer_set_repeat_count(g_toastTimer, -1);

  showPage(HOME);

  // First-Boot-Erkennung: nur beim allerersten Start (oder nach "Assistent
  // erneut starten") den Wizard automatisch einblenden.
  if (!deviceIsSetupComplete()) startWizard();

  // Gespeicherte Helligkeit sofort anwenden (Backlight lief bisher auf 100%).
  // applyAutoDim setzt danach ggf. das Nachtfenster (sobald die Uhr gueltig ist).
  applyDim();
  applyAutoDim();

  // WICHTIG (Direct-Mode, 2 Framebuffer): LVGL malt den ersten Frame komplett in
  // fb0, danach nur noch geaenderte Bereiche. Flaechen, die sich nie aendern
  // (Topbar-Hintergrund, unter Titeln, Button-Innenflaechen), bleiben in fb1
  // uninitialisiert -> beim Puffer-Wechsel blitzt Speichermuell als gepunktete
  // Geisterlinien/Fragmente auf. Zwei volle Refreshes malen BEIDE Puffer einmal
  // komplett -> beide sauber.
  for (int i = 0; i < 2; ++i) { lv_obj_invalidate(lv_screen_active()); lv_refr_now(NULL); }
}

void KnausUi::buildTopbar(lv_obj_t* screen) {
  // Kopfzeile ueber die ganze Breite, darunter die Seite (984 x 458) und unten eine
  // schwebende Leiste mit den sechs Seiten.
  lv_obj_t* bar = mkBox(screen, 0, 0, 1024, 62, BG, 0, BG);
  lv_obj_set_style_border_width(bar, 0, 0);
  pageTitle_ = mkLabel(bar, "Alles im Blick", 24, 12, TXT, &lv_font_montserrat_32);
  pageSubtitle_ = mkLabel(bar, "", 25, 40, MUTED, &uiFont14);
  // Zustandspunkte (Sensor, AP, SD, WLAN) in einer Reihe
  dotBle_ = mkBox(bar, 376, 28, 8, 8, PRESSED, 5, PRESSED);
  mkLabel(bar, "Sensor", 390, 22, MUTED, &uiFont14);
  dotAp_ = mkBox(bar, 456, 28, 8, 8, PRESSED, 5, PRESSED);
  mkLabel(bar, "AP", 470, 22, MUTED, &uiFont14);
  dotSd_ = mkBox(bar, 504, 28, 8, 8, PRESSED, 5, PRESSED);
  mkLabel(bar, "SD", 518, 22, MUTED, &uiFont14);
  dotWlan_ = mkBox(bar, 552, 28, 8, 8, PRESSED, 5, PRESSED);
  mkLabel(bar, "WLAN", 566, 22, MUTED, &uiFont14);
  date_ = mkLabel(bar, "--.--.----", 680, 24, MUTED, &uiFont14);
  mkBox(bar, 818, 16, 1, 30, LINE, 0, LINE);
  clock_ = mkLabel(bar, "--:--", 832, 14, TXT, &uiFont24);
  // Ein Symbol fuer alles: Warnungen und Systemzustand; der Systemstatus liegt im Dialog.
  buildWarnBadge(bar, 912, 7, 100);

  // Leiste unten: eine Pille, die aktive Seite hat eine helle Flaeche.
  lv_obj_t* nav = mkBox(screen, 212, 526, 600, 66, RAIL, 33, LINE);
  static const char* caps[PAGE_COUNT] = {"Start", "Ausrichten", "Wasser/Gas", "Energie", "Verlauf", "Setup"};
  const lv_image_dsc_t* icons[PAGE_COUNT] = {&icon_home, &icon_level, &icon_water, &icon_bolt, &icon_chart, &icon_settings};
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    lv_obj_t* b = lv_button_create(nav);
    lv_obj_set_pos(b, 6 + i * 98, 4);
    lv_obj_set_size(b, 96, 58);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_radius(b, 28, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    pressFeedback(b, PRESSED);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    navMarkers_[i] = mkBox(b, 0, 0, 0, 0, BLUE, 0, BLUE);   // nicht sichtbar: die aktive Taste hat eine Flaeche
    lv_obj_add_flag(navMarkers_[i], LV_OBJ_FLAG_HIDDEN);
    navIcons_[i] = mkIcon(b, icons[i], 34, 15, MUTED, 224);
    navLabels_[i] = mkLabel(b, caps[i], 0, 37, MUTED, &uiFont14);
    lv_obj_set_width(navLabels_[i], 96);
    lv_label_set_long_mode(navLabels_[i], LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(navLabels_[i], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(navLabels_[i], LV_OBJ_FLAG_HIDDEN);   // nur Symbole, wie in der Vorlage
    lv_obj_set_user_data(b, (void*)(intptr_t)i);
    lv_obj_add_event_cb(b, onNav, LV_EVENT_CLICKED, this);
    navBtns_[i] = b;
  }
}

// ---- Hochkant-Hilfen ----

static void setBox(lv_obj_t* o, int32_t x, int32_t y, int32_t w = 0, int32_t h = 0) {
  if (!o) return;
  lv_obj_set_pos(o, x, y);
  if (w > 0) lv_obj_set_width(o, w);
  if (h > 0) lv_obj_set_height(o, h);
}
static lv_obj_t* cellOf(lv_obj_t* wert) { return wert ? lv_obj_get_parent(wert) : nullptr; }

// Staucht x-Positionen und feste Breiten aller Nachkommen um f. Schalter (46x26) bleiben
// unveraendert, weil der Knopf im Schalter feste Positionen hat.
static void squeezeX(lv_obj_t* o, float f) {
  const uint32_t n = lv_obj_get_child_count(o);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* c = lv_obj_get_child(o, i);
    const int32_t w = lv_obj_get_style_width(c, LV_PART_MAIN);
    const int32_t h = lv_obj_get_style_height(c, LV_PART_MAIN);
    const bool schalter = (w == 46 && h == 26);
    if (lv_obj_get_style_align(c, LV_PART_MAIN) == LV_ALIGN_DEFAULT)
      lv_obj_set_x(c, (int32_t)lroundf(lv_obj_get_style_x(c, LV_PART_MAIN) * f));
    if (schalter) continue;
    if (w != LV_SIZE_CONTENT && !LV_COORD_IS_PCT(w) && w > 0) lv_obj_set_width(c, (int32_t)lroundf(w * f));
    squeezeX(c, f);
  }
}

// Bricht die Spalten eines breiten Dialogs (944) auf die schmale Breite um. Elemente, die
// zusammengehoeren (Beschriftung ueber dem Feld, Feld neben seinem Knopf, Knopfreihe),
// bleiben als Gruppe beisammen; die Gruppen fliessen zeilenweise von links nach rechts.
struct FlussEintrag { lv_obj_t* o; int x, y, w, h, g; };
static int flussFinde(int* e, int i) { while (e[i] != i) { e[i] = e[e[i]]; i = e[i]; } return i; }
static void reflowPanel(lv_obj_t* panel, int neueB) {
  constexpr int PAD = 24, GAP = 12, MAXN = 64, SCHMAL = 420;
  const int inhaltB = neueB - 2 * PAD;
  const int pw = lv_obj_get_width(panel);
  static FlussEintrag it[MAXN];
  int n = 0;
  lv_obj_t* titel = nullptr;
  const uint32_t cc = lv_obj_get_child_count(panel);
  for (uint32_t i = 0; i < cc && n < MAXN; ++i) {
    lv_obj_t* c = lv_obj_get_child(panel, i);
    const int x = lv_obj_get_style_x(c, LV_PART_MAIN), y = lv_obj_get_style_y(c, LV_PART_MAIN);
    const int w = lv_obj_get_width(c), h = lv_obj_get_height(c);
    if (x >= pw - 90 && y <= 20) { lv_obj_set_x(c, neueB - w - 12); continue; }   // Schliessen
    if (!titel && y <= 20 && x <= 40) { titel = c; continue; }
    it[n++] = {c, x, y, w, h, 0};
  }
  // Gruppen bilden
  int eltern[MAXN];
  for (int i = 0; i < n; ++i) eltern[i] = i;
  for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) {
    if (it[i].w > SCHMAL || it[j].w > SCHMAL) continue;
    const bool ueberX = it[i].x < it[j].x + it[j].w && it[j].x < it[i].x + it[i].w;
    const int oben = it[i].y > it[j].y ? it[i].y : it[j].y;
    const int unten = (it[i].y + it[i].h) < (it[j].y + it[j].h) ? (it[i].y + it[i].h) : (it[j].y + it[j].h);
    const int lueckeY = oben > unten ? oben - unten : 0;
    const int links = it[i].x > it[j].x ? it[i].x : it[j].x;
    const int rechts = (it[i].x + it[i].w) < (it[j].x + it[j].w) ? (it[i].x + it[i].w) : (it[j].x + it[j].w);
    const int lueckeX = links - rechts;
    const int dy = it[i].y > it[j].y ? it[i].y - it[j].y : it[j].y - it[i].y;
    const bool iObenKlein = it[i].y < it[j].y && it[i].h <= 24;
    const bool jObenKlein = it[j].y < it[i].y && it[j].h <= 24;
    if ((ueberX && lueckeY <= 12 && (iObenKlein || jObenKlein)) || (dy <= 6 && lueckeX >= 0 && lueckeX <= 10))
      eltern[flussFinde(eltern, i)] = flussFinde(eltern, j);
  }
  for (int i = 0; i < n; ++i) it[i].g = flussFinde(eltern, i);
  // Gruppen-Umrisse
  struct Gruppe { int id, x1, y1, x2, y2; };
  static Gruppe gr[MAXN];
  int ng = 0;
  for (int i = 0; i < n; ++i) {
    int k = -1;
    for (int q = 0; q < ng; ++q) if (gr[q].id == it[i].g) { k = q; break; }
    if (k < 0) { k = ng++; gr[k] = {it[i].g, it[i].x, it[i].y, it[i].x + it[i].w, it[i].y + it[i].h}; }
    else {
      if (it[i].x < gr[k].x1) gr[k].x1 = it[i].x;
      if (it[i].y < gr[k].y1) gr[k].y1 = it[i].y;
      if (it[i].x + it[i].w > gr[k].x2) gr[k].x2 = it[i].x + it[i].w;
      if (it[i].y + it[i].h > gr[k].y2) gr[k].y2 = it[i].y + it[i].h;
    }
  }
  // Lesereihenfolge: zeilenweise (Hoehenunterschiede unter 25 gelten als gleiche Zeile)
  for (int i = 1; i < ng; ++i) {
    Gruppe t = gr[i]; int j = i - 1;
    auto davor = [](const Gruppe& a, const Gruppe& b) {
      const int d = a.y1 - b.y1;
      return (d > 25 || d < -25) ? a.y1 < b.y1 : a.x1 < b.x1;
    };
    while (j >= 0 && davor(t, gr[j])) { gr[j + 1] = gr[j]; --j; }
    gr[j + 1] = t;
  }
  // Fliessen
  int cx = PAD, cy = 56, zeile = 0;
  for (int q = 0; q < ng; ++q) {
    int bw = gr[q].x2 - gr[q].x1, bh = gr[q].y2 - gr[q].y1;
    const bool einzeln = (bw > inhaltB);
    if (einzeln) {   // zu breit: Elemente untereinander, Texte umbrechen
      int idx[MAXN], m = 0;
      for (int i = 0; i < n; ++i) if (it[i].g == gr[q].id) idx[m++] = i;
      for (int i = 1; i < m; ++i) {
        int t = idx[i], j = i - 1;
        while (j >= 0 && (it[idx[j]].y > it[t].y || (it[idx[j]].y == it[t].y && it[idx[j]].x > it[t].x))) { idx[j + 1] = idx[j]; --j; }
        idx[j + 1] = t;
      }
      if (cx > PAD) { cx = PAD; cy += zeile + GAP; zeile = 0; }
      for (int k = 0; k < m; ++k) {
        lv_obj_t* o = it[idx[k]].o;
        if (it[idx[k]].w > inhaltB) {
          if (lv_obj_check_type(o, &lv_label_class)) lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_WRAP);
          lv_obj_set_width(o, inhaltB);
        }
        lv_obj_update_layout(panel);
        lv_obj_set_pos(o, PAD, cy);
        cy += lv_obj_get_height(o) + 6;
      }
      cx = PAD; zeile = 0;
      continue;
    }
    if (cx > PAD && cx + bw > PAD + inhaltB) { cx = PAD; cy += zeile + GAP; zeile = 0; }
    for (int i = 0; i < n; ++i) if (it[i].g == gr[q].id)
      lv_obj_set_pos(it[i].o, cx + (einzeln ? 0 : it[i].x - gr[q].x1), cy + (einzeln ? 0 : it[i].y - gr[q].y1));
    cx += bw + GAP;
    if (bh > zeile) zeile = bh;
  }
  lv_obj_set_height(panel, cy + zeile + 24);
}

// Dialog-Huelle: bei Hochkant 600x1024. Das Panel darin wird nach dem Aufbau einmal an
// die schmale Breite angepasst (siehe modalFitCb).
static void modalFitCb(void* arg) {
  lv_obj_t* m = static_cast<lv_obj_t*>(arg);
  if (!g_hochkant || !m || !lv_obj_is_valid(m)) return;
  lv_obj_update_layout(m);
  lv_obj_t* panel = nullptr; int32_t best = 0;
  const uint32_t n = lv_obj_get_child_count(m);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* c = lv_obj_get_child(m, i);
    if (lv_obj_get_class(c) == &lv_keyboard_class) continue;
    const int32_t a = lv_obj_get_width(c) * lv_obj_get_height(c);
    if (a > best) { best = a; panel = c; }
  }
  if (!panel) return;
  const int32_t pw = lv_obj_get_width(panel);
  const bool breit = pw > 900;
  const float f = (!breit && pw > 568) ? 568.0F / (float)pw : 1.0F;
  if (breit) reflowPanel(panel, 568);
  else if (f < 1.0F) squeezeX(panel, f);
  const int32_t nw = breit ? 568 : (int32_t)lroundf(pw * f);
  for (uint32_t i = 0; i < n; ++i) {   // Tastatur auf die schmale Breite
    lv_obj_t* c = lv_obj_get_child(m, i);
    if (lv_obj_get_class(c) == &lv_keyboard_class) { lv_obj_set_width(c, 584); lv_obj_align(c, LV_ALIGN_BOTTOM_MID, 0, -8); }
  }
  lv_obj_set_width(panel, nw);
  lv_obj_set_x(panel, (600 - nw) / 2);
  lv_obj_invalidate(m);
}
static lv_obj_t* mkModal(lv_obj_t* screen) {
  lv_obj_t* m = mkBox(screen, 0, 0, g_hochkant ? 600 : 1024, g_hochkant ? 1024 : 600, 0x000000, 0, 0x000000);
  if (g_hochkant) lv_async_call(modalFitCb, m);
  return m;
}

// ------------------------- Pfeiltasten zum Scrollen -------------------------
// Ein Paar fuer die ganze Oberflaeche, auf der obersten Ebene: Es gehoert immer zu dem gerade
// sichtbaren Bereich, dessen Inhalt nicht auf den Bildschirm passt (Seite, Dialog, Assistent).
// Damit braucht kein Bereich eigene Knoepfe, und lv_obj_clean() laesst keine Zeiger zurueck.
namespace {
lv_obj_t* g_pfeil[2] = {nullptr, nullptr};   // 0 = hoch, 1 = runter

void sucheScroller(lv_obj_t* o, lv_obj_t*& best, int32_t& flaeche) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_height(o) >= 150 &&
      (lv_obj_get_scroll_top(o) > 6 || lv_obj_get_scroll_bottom(o) > 6)) {
    const int32_t a = lv_obj_get_width(o) * lv_obj_get_height(o);
    if (a > flaeche) { best = o; flaeche = a; }
  }
  const uint32_t n = lv_obj_get_child_count(o);
  for (uint32_t i = 0; i < n; ++i) sucheScroller(lv_obj_get_child(o, i), best, flaeche);
}

// Von oben nach unten: eine bildschirmfuellende Ebene (Dialog, Assistent) verdeckt alles darunter.
lv_obj_t* aktiverScroller() {
  lv_obj_t* schirm = lv_screen_active();
  const int32_t w = lv_obj_get_width(schirm), h = lv_obj_get_height(schirm);
  lv_obj_t* best = nullptr;
  int32_t flaeche = 0;
  for (int32_t i = static_cast<int32_t>(lv_obj_get_child_count(schirm)) - 1; i >= 0; --i) {
    lv_obj_t* k = lv_obj_get_child(schirm, i);
    if (lv_obj_has_flag(k, LV_OBJ_FLAG_HIDDEN)) continue;
    sucheScroller(k, best, flaeche);
    if (lv_obj_get_width(k) >= w && lv_obj_get_height(k) >= h && lv_obj_get_style_bg_opa(k, LV_PART_MAIN) > 0) break;
  }
  return best;
}

void pfeileNachfuehren(lv_timer_t*) {
  lv_obj_t* o = aktiverScroller();
  lv_area_t a = {};
  if (o) lv_obj_get_coords(o, &a);
  const int32_t bw = lv_obj_get_width(lv_screen_active());
  for (int i = 0; i < 2; ++i) {
    const bool noetig = o && (i ? lv_obj_get_scroll_bottom(o) : lv_obj_get_scroll_top(o)) > 6;
    if (!noetig) { lv_obj_add_flag(g_pfeil[i], LV_OBJ_FLAG_HIDDEN); continue; }
    int32_t x = a.x2 - 19;                       // halb im Rand, damit Knoepfe frei bleiben
    if (x > bw - 40) x = bw - 40;
    const int32_t y = i ? a.y2 - 72 : a.y1;
    if (lv_obj_get_x(g_pfeil[i]) != x || lv_obj_get_y(g_pfeil[i]) != y) lv_obj_set_pos(g_pfeil[i], x, y);
    lv_obj_remove_flag(g_pfeil[i], LV_OBJ_FLAG_HIDDEN);
  }
}

void pfeilGedrueckt(lv_event_t* e) {
  lv_obj_t* o = aktiverScroller();
  if (!o) return;
  const int32_t weg = lv_obj_get_height(o) * 2 / 3;
  lv_obj_scroll_by_bounded(o, 0, lv_event_get_user_data(e) ? -weg : weg, LV_ANIM_ON);
}

void pfeileAnlegen() {
  for (int i = 0; i < 2; ++i) {
    lv_obj_t* k = mkBox(lv_layer_top(), 0, 0, 40, 72, BLUE, 12, BLUE);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(k, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_ext_click_area(k, 10);
    lv_obj_add_event_cb(k, pfeilGedrueckt, LV_EVENT_CLICKED, i ? k : nullptr);
    lv_obj_t* l = lv_label_create(k);
    lv_label_set_text(l, i ? LV_SYMBOL_DOWN : LV_SYMBOL_UP);
    lv_obj_set_style_text_color(l, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_32, 0);
    lv_obj_center(l);
    g_pfeil[i] = k;
  }
  lv_timer_create(pfeileNachfuehren, 250, nullptr);
}
}  // namespace

// ------------------------- Ausrichtung -------------------------
// Vier Knoepfe: Quer, Hochkant 90, Quer 180, Hochkant 270. Die gespeicherte Wahl ist
// markiert; sie gilt nach dem naechsten Neustart (Puffer und Aufloesung stehen beim
// Start fest).
void KnausUi::addOrientRow(lv_obj_t* p, int32_t x, int32_t y, int32_t breite, int satz) {
  static const char* namen[4] = {"Quer", "Hochkant 90\xC2\xB0", "Quer 180\xC2\xB0", "Hochkant 270\xC2\xB0"};
  const bool zwei = breite < 560;   // schmal (Hochkant): 2 x 2, sonst eine Reihe
  const int32_t abstand = 12, bh = 56;
  const int32_t bw = zwei ? (breite - abstand) / 2 : (breite - 3 * abstand) / 4;
  const int gewaehlt = deviceSavedOrientation();
  for (int i = 0; i < 4; ++i) {
    const int32_t bx = x + (zwei ? (i % 2) : i) * (bw + abstand), by = y + (zwei ? (i / 2) * (bh + abstand) : 0);
    orientBtn_[satz][i] = mkAction(p, namen[i], bx, by, bw, bh, nullptr, onOrient, this);
    lv_obj_set_user_data(orientBtn_[satz][i], (void*)(intptr_t)i);
    if (i == gewaehlt) lv_obj_set_style_bg_color(orientBtn_[satz][i], lv_color_hex(SELECTED), 0);
  }
}

void KnausUi::onOrient(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->setOrientation((int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))));
}

void KnausUi::setOrientation(int o) {
  if (o < 0 || o > 3) return;
  const bool war = (o == deviceSavedOrientation());
  deviceSetOrientation(o);
  for (int i = 0; i < 4; ++i)
    for (int s = 0; s < 2; ++s)
      if (orientBtn_[s][i] && lv_obj_is_valid(orientBtn_[s][i]))
        lv_obj_set_style_bg_color(orientBtn_[s][i], lv_color_hex(i == o ? SELECTED : PANEL2), 0);
  if (o == deviceActiveOrientation()) { showToast(war ? "Ausrichtung unver\xC3\xA4ndert" : "Ausrichtung bleibt wie aktuell"); return; }
  showToast("Ausrichtung gespeichert - Display startet neu");
  deviceRequestRestart(1800);
}

// ------------------------- Sprache -------------------------
// Drei Knoepfe (Deutsch, English, Nederlands). Die Namen bleiben in der jeweiligen Sprache,
// damit man sie auch erkennt, wenn man die falsche eingestellt hat. Gilt nach dem Neustart.
void KnausUi::addLangRow(lv_obj_t* p, int32_t x, int32_t y, int32_t breite, int satz) {
  const int32_t abstand = satz == 0 ? 12 : 8, bw = (breite - 2 * abstand) / 3, bh = satz == 0 ? 56 : 48;
  const int gewaehlt = deviceLanguage();
  for (int i = 0; i < LANG_COUNT; ++i) {
    // Namen nicht uebersetzen: eigener Text ohne tr()
    lv_obj_t* b = mkAction(p, "", x + i * (bw + abstand), y, bw, bh, nullptr, onLang, this);
    lv_obj_t* l = lv_obj_get_child(b, 0);
    if (l) lv_label_set_text_static(l, i18nName((uint8_t)i));
    lv_obj_set_user_data(b, (void*)(intptr_t)(satz * 10 + i));
    langBtn_[satz][i] = b;
    if (i == gewaehlt) lv_obj_set_style_bg_color(b, lv_color_hex(SELECTED), 0);
  }
}

void KnausUi::onLang(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int v = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  self->setLanguage(v % 10);
}

void KnausUi::setLanguage(int sprache) {
  if (sprache < 0 || sprache >= LANG_COUNT) return;
  const bool war = (sprache == deviceLanguage());
  deviceSetLanguage(sprache);
  for (int s = 0; s < 2; ++s)
    for (int i = 0; i < LANG_COUNT; ++i)
      if (langBtn_[s][i] && lv_obj_is_valid(langBtn_[s][i]))
        lv_obj_set_style_bg_color(langBtn_[s][i], lv_color_hex(i == sprache ? SELECTED : PANEL2), 0);
  if (sprache == (int)i18nLanguage()) { showToast(war ? "Sprache unver\xC3\xA4ndert" : "Sprache bleibt wie aktuell"); return; }
  showToast("Sprache gespeichert - Display startet neu");
  deviceRequestRestart(1800);
}

// ------------------------- Hochkant (600 x 1024) -------------------------
// Aufbau: oben Titelzeile (70), dann der Seiteninhalt (884), unten die Navigation (70).
// Bisher ist die Uebersicht umgesetzt; die uebrigen Seiten zeigen einen Hinweis und den
// Weg zurueck. Dialoge (Gas, Kalibrierung, Assistent ...) sind noch Querformat.
void KnausUi::buildPortrait(lv_obj_t* screen) {
  constexpr int W = 600, BAR = 70, NAV = 70, SEITE = 1024 - BAR - NAV;
  // Titelzeile
  lv_obj_t* bar = mkBox(screen, 0, 0, W, BAR, BG, 0, BG);
  lv_obj_set_style_border_width(bar, 0, 0);
  pageTitle_ = mkLabel(bar, "Alles im Blick", 20, 12, TXT, &lv_font_montserrat_32);
  pageSubtitle_ = mkLabel(bar, "", 21, 43, MUTED, &uiFont14);
  buildWarnBadge(bar, 346, 11, 76);
  date_ = mkLabel(bar, "--.--.----", 424, 44, MUTED, &uiFont14);
  lv_obj_set_width(date_, 164);
  lv_obj_set_style_text_align(date_, LV_TEXT_ALIGN_RIGHT, 0);
  clock_ = mkLabel(bar, "--:--", 428, 10, TXT, &uiFont24);
  lv_obj_set_width(clock_, 160);
  lv_obj_set_style_text_align(clock_, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_width(pageSubtitle_, 320);
  lv_label_set_long_mode(pageSubtitle_, LV_LABEL_LONG_MODE_DOTS);

  // Navigation unten
  lv_obj_t* nav = mkBox(screen, 0, 1024 - NAV, W, NAV, RAIL, 0, LINE);
  static const char* caps[PAGE_COUNT] = {"\xC3\x9C" "bersicht", "Ausrichten", "Wasser/Gas", "Energie", "Verlauf", "Setup"};
  const lv_image_dsc_t* icons[PAGE_COUNT] = {&icon_home, &icon_level, &icon_water, &icon_bolt, &icon_chart, &icon_settings};
  const int bw = W / PAGE_COUNT;
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    lv_obj_t* b = lv_button_create(nav);
    const int ein = g_neuerLook ? 4 : 0;   // neuer Look: runde Tasten mit Abstand
    lv_obj_set_pos(b, i * bw + ein, ein); lv_obj_set_size(b, bw - 2 * ein, NAV - 2 * ein);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_radius(b, g_neuerLook ? 18 : 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    pressFeedback(b, PRESSED);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    navMarkers_[i] = mkBox(b, 0, 0, g_neuerLook ? 0 : bw, g_neuerLook ? 0 : 4, GREEN, 0, GREEN);
    navIcons_[i] = mkIcon(b, icons[i], (bw - 2 * ein - 28) / 2 - 2, 17, MUTED, 224);
    navLabels_[i] = mkLabel(b, caps[i], 0, 42 - ein, MUTED, &uiFont14);
    lv_obj_set_width(navLabels_[i], bw - 2 * ein);
    lv_obj_set_style_text_align(navLabels_[i], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(navLabels_[i], LV_OBJ_FLAG_HIDDEN);   // nur Symbole, wie in der Vorlage
    lv_obj_set_user_data(b, (void*)(intptr_t)i);
    lv_obj_add_event_cb(b, onNav, LV_EVENT_CLICKED, this);
    navBtns_[i] = b;
  }

  // Seiten
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    lv_obj_t* page = lv_obj_create(screen);
    lv_obj_set_pos(page, 0, BAR); lv_obj_set_size(page, W, SEITE);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(page, 0, 0);
    lv_obj_set_style_pad_all(page, 0, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    pages_[i] = page;
    if (i == HOME) continue;
    lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    switch (i) {
      case LEVEL: buildViewLevel(page, true); break;
      case WATER: buildViewWater(page, true); break;
      case ENERGY: buildViewEnergy(page, true); break;
      case HISTORY: buildViewHistory(page, true); break;
      case SETTINGS: portraitSettings(page); break;
      default: break;
    }
  }
  buildViewHome(pages_[HOME], true);
}

static void scrollSenkrecht(lv_obj_t* page) {
  lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(page, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
}

// Die Seiten uebernehmen die bereits gebauten Panels der Querformat-Oberflaeche
// (alle Zeiger bleiben gueltig) und ordnen sie fuer 600 x 884 neu an.
void KnausUi::portraitLevel(lv_obj_t* page) {
  lv_obj_t* src = landPages_[LEVEL];
  lv_obj_t* left = lv_obj_get_child(src, 0);
  lv_obj_t* rt = lv_obj_get_child(src, 1);
  lv_obj_t* rb = lv_obj_get_child(src, 2);
  // Drei Karten in voller Breite (568), die Zeichnung des Wohnwagens steht mittig darunter.
  lv_obj_set_parent(rt, page); setBox(rt, 16, 8, 568, 222);     // 1 Quer ausrichten
  setBox(lv_obj_get_child(rt, 3), 135, 132);                    // Fahrzeugkoerper mittig
  setBox(lv_obj_get_child(rt, 4), 162, 193);                    // LINKS
  setBox(lv_obj_get_child(rt, 5), 363, 193);                    // RECHTS
  lv_obj_set_parent(rb, page); setBox(rb, 16, 238, 568, 270);   // 2 Laengs ausrichten
  for (int i = 4; i <= 6; ++i) setBox(lv_obj_get_child(rb, i), 16, lv_obj_get_style_y(lv_obj_get_child(rb, i), LV_PART_MAIN), 536);
  lv_obj_set_parent(left, page); setBox(left, 16, 516, 568, 503);  // Wohnwagen von oben
  {
    const uint32_t nl = lv_obj_get_child_count(left);
    for (uint32_t i = 1; i < nl; ++i) {   // 0 = Titel; Zeichnung um 70 nach rechts (428 -> 568)
      lv_obj_t* c = lv_obj_get_child(left, i);
      lv_obj_set_x(c, lv_obj_get_style_x(c, LV_PART_MAIN) + 70);
    }
  }
  scrollSenkrecht(page);   // 1018 hoch: unten wegwischen
}

void KnausUi::portraitWater(lv_obj_t* page) {
  lv_obj_t* src = landPages_[WATER];
  lv_obj_t* tank = lv_obj_get_child(src, 0);
  lv_obj_t* rt = lv_obj_get_child(src, 2);
  lv_obj_t* rb = lv_obj_get_child(src, 3);
  lv_obj_set_parent(tank, page); setBox(tank, 16, 8, 278, 503);
  lv_obj_set_parent(gasPanel_, page); setBox(gasPanel_, 306, 8, 278, 503);
  lv_obj_set_parent(rt, page); setBox(rt, 16, 519, 278, 232);
  lv_obj_set_parent(rb, page); setBox(rb, 306, 519, 278, 263);
  for (int i = 0; i < 4; ++i)   // Zellen im schmaleren Panel
    setBox(lv_obj_get_child(rt, 1 + i), i % 2 ? 142 : 12, i < 2 ? 48 : 138, 124, 78);
  setBox(lv_obj_get_child(rb, 1), 12, 48, 124, 78);
  setBox(lv_obj_get_child(rb, 2), 142, 48, 124, 78);
  setBox(lv_obj_get_child(rb, 3), 12, 150, 254, 52);
}

void KnausUi::portraitEnergy(lv_obj_t* page) {
  lv_obj_t* src = landPages_[ENERGY];
  lv_obj_t* v = lv_obj_get_child(src, 0);
  lv_obj_t* b = lv_obj_get_child(src, 1);
  lv_obj_t* s = lv_obj_get_child(src, 2);
  lv_obj_t* u = lv_obj_get_child(src, 3);
  lv_obj_set_parent(v, page); setBox(v, 16, 8, 568, 140);
  setBox(lv_obj_get_child(v, 3), 184, 44, 184, 78);
  setBox(lv_obj_get_child(v, 4), 380, 44, 172, 78);
  lv_obj_set_parent(b, page); setBox(b, 16, 156, 568, 170);
  lv_obj_set_parent(s, page); setBox(s, 16, 334, 568, 170);
  for (int i = 0; i < 4; ++i) {
    setBox(lv_obj_get_child(b, 1 + i), 16 + i * 136, 44, 128, 78);
    setBox(lv_obj_get_child(s, 1 + i), 16 + i * 136, 44, 128, 78);
  }
  setBox(lv_obj_get_child(b, 5), 16, 132);
  setBox(lv_obj_get_child(s, 5), 16, 132);
  lv_obj_set_parent(u, page); setBox(u, 16, 512, 568, 246);
  setBox(lv_obj_get_child(u, 1), 16, 48, 300, 78);
  setBox(lv_obj_get_child(u, 2), 328, 48, 224, 78);
  setBox(lv_obj_get_child(u, 4), 16, 160, 262, 48);
  setBox(lv_obj_get_child(u, 5), 290, 160, 262, 48);
}

void KnausUi::portraitHistory(lv_obj_t* page) {
  lv_obj_t* src = landPages_[HISTORY];
  lv_obj_t* left = lv_obj_get_child(src, 0);
  lv_obj_t* right = lv_obj_get_child(src, 1);
  lv_obj_set_parent(left, page); setBox(left, 16, 8, 568, 470);
  for (int i = 0; i < 7; ++i) setBox(histTab_[i], 16 + i * 77, 44, 74, 40);
  setBox(histChart_, 16, 96, 536, 350);
  setBox(histEmptyLbl_, 40, 230);
  lv_obj_set_parent(right, page); setBox(right, 16, 486, 568, 356);
  for (int i = 0; i < 8; ++i) {
    const int32_t x = 16 + (i % 2) * 272, y = 99 + (i / 2) * 54;
    setBox(lv_obj_get_child(right, 3 + 2 * i), x, y);
    setBox(histAgg_[i], x, y + 21);
  }
  setBox(lv_obj_get_child(right, 19), 16, 322);
}

void KnausUi::portraitSettings(lv_obj_t* page) {
  scrollSenkrecht(page);
  lv_obj_set_parent(setHub_, page);
  for (int i = 0; i < kSetCats; ++i) {   // die Unterseiten sind schon 568 breit gebaut
    lv_obj_set_parent(setCat_[i], page);
    setBox(setCat_[i], 16, 0);
  }
}

void KnausUi::buildHomePortrait(lv_obj_t* page) {
  constexpr int KB = 568;   // Kartenbreite
  lv_obj_t* state = mkBox(page, 16, 0, KB, 48, PANEL2, 14, LINE);
  lv_obj_add_flag(state, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(state, onStatusOpen, LV_EVENT_CLICKED, this);
  homeStatusDot_ = mkBox(state, 16, 19, 10, 10, GREEN, 6, GREEN);
  homeStatusFirst_ = mkLabel(state, "Lade Daten", 36, 13, TXT, &uiFont16);
  mkBox(state, 194, 21, 5, 5, MUTED, 3, MUTED);
  homeStatusSecond_ = mkLabel(state, "Messwerte werden erwartet", 211, 13, MUTED, &uiFont16);

  auto card = [&](int y, int h, Page dest, const char* title, const lv_image_dsc_t* icon,
                  uint32_t iconColor, bool climateLink = false) {
    lv_obj_t* c = mkBox(page, 16, y, KB, h, PANEL, 22, LINE);
    pressFeedback(c);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(c, (void*)(intptr_t)(climateLink ? 200 : dest));
    lv_obj_add_event_cb(c, onHotspot, LV_EVENT_CLICKED, this);
    mkIcon(c, icon, 19, 17, iconColor, 288);
    mkLabel(c, title, 76, 18, TXT, &uiFont24);
    mkIcon(c, &icon_chevron, KB - 44, 23, MUTED, 192);
    return c;
  };
  auto linie = [&](lv_obj_t* c, int x, int y, int w, int h) { mkBox(c, x, y, w, h, LINE, 0, LINE); };
  const int x1 = 20, x2 = 200, x3 = 380;   // drei Spalten

  // Batterie
  lv_obj_t* batt = card(58, 205, ENERGY, "Batterie", &icon_battery, GREEN);
  bmsSoc_ = mkLabel(batt, "--%", 20, 60, TXT, &lv_font_montserrat_48);
  linie(batt, 20, 126, KB - 40, 1);
  linie(batt, 186, 140, 1, 58); linie(batt, 366, 140, 1, 58);
  bmsV_ = mkLabel(batt, "-- V", x1, 142, TXT, &uiFont20);
  mkLabel(batt, "Spannung", x1, 173, MUTED, &uiFont14);
  bmsA_ = mkLabel(batt, "-- A", x2, 142, TXT, &uiFont20);
  mkLabel(batt, "Strom", x2, 173, MUTED, &uiFont14);
  bmsRuntime_ = mkLabel(batt, "--", x3, 143, TXT, &uiFont18);
  bmsRuntimeCaption_ = mkLabel(batt, "Restzeit", x3, 173, MUTED, &uiFont14);
  batFill_ = mkGaugeSized(batt, 0, 508, 62, 40, 84, GREEN);

  // Wasser & Gas: zwei gleich gebaute Haelften
  lv_obj_t* wg = card(273, 215, WATER, "Wasser & Gas", &icon_water, BLUE);
  fwLiters_ = mkLabel(wg, "-- L", 20, 62, TXT, &lv_font_montserrat_48);
  linie(wg, 20, 134, KB - 40, 1);
  linie(wg, 284, 148, 1, 58);
  fwPct_ = mkLabel(wg, "--%", 20, 150, TXT, &uiFont20);
  fwRange_ = mkLabel(wg, "-- Tage", 74, 151, TXT, &uiFont18);
  mkLabel(wg, "Wasser - Reichweite", 20, 181, MUTED, &uiFont14);
  gasTile_ = mkBox(wg, 296, 54, 260, 76, PANEL, 0, PANEL);
  lv_obj_set_style_bg_opa(gasTile_, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(gasTile_, 0, 0);
  lv_obj_add_flag(gasTile_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(gasTile_, onGasDetail, LV_EVENT_CLICKED, this);
  gasKg_ = mkLabel(gasTile_, "-- kg", 0, 8, TXT, &lv_font_montserrat_48);
  gasTile2_ = mkBox(wg, 296, 146, 260, 62, PANEL, 0, PANEL);
  lv_obj_set_style_bg_opa(gasTile2_, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(gasTile2_, 0, 0);
  lv_obj_add_flag(gasTile2_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(gasTile2_, onGasDetail, LV_EVENT_CLICKED, this);
  gasPctOv_ = mkLabel(gasTile2_, "--%", 0, 4, TXT, &uiFont20);
  gasRangeOv_ = mkLabel(gasTile2_, "-- Tage", 54, 5, TXT, &uiFont18);
  gasCaption_ = mkLabel(gasTile2_, "Gas - Reichweite", 0, 35, MUTED, &uiFont14);
  tankFillHome_ = mkGaugeSized(wg, 1, 214, 56, 38, 68, BLUE);
  gasFillHome_ = mkGaugeSized(wg, 2, 516, 62, 36, 62, AMBER);

  // Wohnklima
  lv_obj_t* klima = card(498, 175, HISTORY, "Wohnklima", &icon_thermo, BLUE, true);
  linie(klima, 186, 70, 1, 90); linie(klima, 366, 70, 1, 90);
  auto temperatur = [&](int x, const char* name, lv_obj_t** halter, lv_obj_t** wert) {
    lv_obj_t* col = mkBox(klima, x, 71, 150, 88, PANEL, 0, PANEL);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
    mkLabel(col, name, 0, 0, MUTED, &uiFont16);
    *wert = mkLabel(col, "-- \xC2\xB0" "C", 0, 38, TXT, &uiFont24);
    *halter = col;
  };
  temperatur(x1, "Innen 1", &hsInside_, &coInside_);
  coInsideRh_ = mkLabel(hsInside_, "", 0, 68, MUTED, &uiFont14);
  coHoehe_ = mkLabel(klima, "", KB - 44 - 8 - 190, 27, MUTED, &uiFont14);
  lv_obj_set_width(coHoehe_, 190);
  lv_obj_set_style_text_align(coHoehe_, LV_TEXT_ALIGN_RIGHT, 0);
  temperatur(x2, deviceAwningLabel() ? "Vorzelt" : "Innen 2", &hsAwning_, &coAwning_);
  temperatur(x3, "Au\xC3\x9F" "en", &hsOutside_, &coOutside_);

  // Energie
  lv_obj_t* en = card(683, 175, ENERGY, "Energie", &icon_bolt, GREEN);
  linie(en, 186, 70, 1, 90); linie(en, 366, 70, 1, 90);
  mkLabel(en, "Solar", x1, 71, MUTED, &uiFont16);
  solW_ = mkLabel(en, "-- W", x1, 108, TXT, &uiFont24);
  mkLabel(en, "Landstrom", x2, 71, MUTED, &uiFont16);
  shoreW_ = mkLabel(en, "-- W", x2, 108, TXT, &uiFont24);
  shoreA_ = mkLabel(en, "-- A", x2, 144, MUTED, &uiFont14);
  shoreCostLbl_ = mkLabel(en, "Heute", x3, 71, MUTED, &uiFont16);
  shoreCost_ = mkLabel(en, "-- EUR", x3, 110, TXT, &uiFont20);
  mkLabel(en, "Stromkosten", x3, 144, MUTED, &uiFont14);

  linie(page, 16, 862, KB, 1);
  homeFooter_ = mkLabel(page, "Live-Daten", 394, 865, MUTED, &uiFont14);
  lv_obj_set_width(homeFooter_, 190);
  lv_obj_set_style_text_align(homeFooter_, LV_TEXT_ALIGN_RIGHT, 0);
}

// ------------------------- Uebersicht -------------------------
void KnausUi::buildHome(lv_obj_t* page) {
  // Zeile 1: Status. Zeile 2: eine Karte mit Batterie, Wasser und Gas. Zeile 3: Klima und Energie.
  lv_obj_t* state = mkBox(page, 0, 0, 984, 44, PANEL2, 14, LINE);
  lv_obj_add_flag(state, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(state, onStatusOpen, LV_EVENT_CLICKED, this);
  homeStatusDot_ = mkBox(state, 16, 17, 10, 10, GREEN, 6, GREEN);
  lv_obj_t* zeile = lv_obj_create(state);   // Text, Punkt, Text: waechst mit dem Inhalt
  lv_obj_set_pos(zeile, 36, 0); lv_obj_set_size(zeile, 700, 42);
  lv_obj_set_style_bg_opa(zeile, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(zeile, 0, 0);
  lv_obj_set_style_pad_all(zeile, 0, 0);
  lv_obj_set_style_pad_column(zeile, 10, 0);
  lv_obj_remove_flag(zeile, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(zeile, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(zeile, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(zeile, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  homeStatusFirst_ = mkLabel(zeile, "Lade Daten", 0, 0, TXT, &uiFont16);
  mkBox(zeile, 0, 0, 5, 5, MUTED, 3, MUTED);
  homeStatusSecond_ = mkLabel(zeile, "Messwerte werden erwartet", 0, 0, MUTED, &uiFont16);
  homeFooter_ = mkLabel(state, "Live-Daten", 984 - 16 - 190, 13, MUTED, &uiFont14);
  lv_obj_set_width(homeFooter_, 190);
  lv_obj_set_style_text_align(homeFooter_, LV_TEXT_ALIGN_RIGHT, 0);

  auto card = [&](int x, int y, int w, int h, Page dest, const char* title,
                  const lv_image_dsc_t* icon, uint32_t iconColor, bool climateLink = false) {
    lv_obj_t* c = mkBox(page, x, y, w, h, PANEL, 22, LINE);
    pressFeedback(c);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(c, (void*)(intptr_t)(climateLink ? 200 : dest));
    lv_obj_add_event_cb(c, onHotspot, LV_EVENT_CLICKED, this);
    mkIcon(c, icon, 19, 17, iconColor, 288);
    mkLabel(c, title, 76, 18, TXT, &uiFont24);
    mkIcon(c, &icon_chevron, w - 44, 23, MUTED, 192);
    return c;
  };
  auto divider = [&](lv_obj_t* c, int x, int y, int w, int h) {
    mkBox(c, x, y, w, h, LINE, 0, LINE);
  };

  // Abgeschaltete Sensoren verschwinden, die uebrigen Kacheln teilen sich die Breite (layoutHero()).
  lv_obj_t* hero = mkBox(page, 0, 52, 984, 212, PANEL, 24, LINE);
  auto tile = [&](int i, const char* title, const lv_image_dsc_t* icon, uint32_t col,
                  lv_event_cb_t cb, void* ud) {
    lv_obj_t* w = mkBox(hero, 6, 6, 324, 200, PANEL, 20, PANEL);
    lv_obj_set_style_bg_opa(w, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(w, 0, 0);
    lv_obj_set_style_bg_color(w, lv_color_hex(PANEL2), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(w, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_flag(w, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(w, ud);
    lv_obj_add_event_cb(w, cb, LV_EVENT_CLICKED, this);
    lv_obj_t* g = mkBox(w, 0, 0, 300, 200, PANEL, 0, PANEL);
    lv_obj_set_style_bg_opa(g, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g, 0, 0);
    lv_obj_remove_flag(g, LV_OBJ_FLAG_CLICKABLE);
    mkIcon(g, icon, 14, 14, col, 224);
    mkLabel(g, title, 50, 17, TXT, &uiFont20);
    heroTile_[i] = w;
    heroGrp_[i] = g;
    return g;
  };
  constexpr int32_t kTx = 100;   // linke Kante der Werte, rechts neben der Form

  lv_obj_t* gb = tile(0, "Batterie", &icon_battery, GREEN, onHotspot, (void*)(intptr_t)ENERGY);
  batFill_ = mkGaugeSized(gb, 0, 16, 64, 62, 122, GREEN);
  bmsSoc_ = mkLabel(gb, "--%", kTx, 40, TXT, &lv_font_montserrat_48);
  bmsV_ = mkLabel(gb, "-- V", kTx, 102, TXT, &uiFont20);
  bmsA_ = mkLabel(gb, "-- A", kTx, 128, TXT, &uiFont20);
  bmsRuntime_ = mkLabel(gb, "--", kTx, 156, TXT, &uiFont18);
  bmsRuntimeCaption_ = mkLabel(gb, "Restzeit", kTx, 178, MUTED, &uiFont14);

  lv_obj_t* gw = tile(1, "Wasser", &icon_water, BLUE, onHotspot, (void*)(intptr_t)WATER);
  tankFillHome_ = mkGaugeSized(gw, 1, 16, 64, 62, 122, BLUE);
  fwLiters_ = mkLabel(gw, "-- L", kTx, 40, TXT, &lv_font_montserrat_48);
  fwPct_ = mkLabel(gw, "--%", kTx, 102, TXT, &uiFont20);
  fwRange_ = mkLabel(gw, "-- Tage", kTx, 128, TXT, &uiFont18);
  mkLabel(gw, "Wasser - Reichweite", kTx, 156, MUTED, &uiFont14);

  lv_obj_t* gg = tile(2, "Gas", &icon_flame, AMBER, onGasDetail, nullptr);
  gasFillHome_ = mkGaugeSized(gg, 2, 16, 70, 62, 100, AMBER);
  auto gasBox = [&](int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t* t = mkBox(gg, x, y, w, h, PANEL, 0, PANEL);
    lv_obj_set_style_bg_opa(t, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(t, 0, 0);
    lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(t, onGasDetail, LV_EVENT_CLICKED, this);
    return t;
  };
  gasTile_ = gasBox(kTx, 34, 190, 64);
  gasKg_ = mkLabel(gasTile_, "-- kg", 0, 6, TXT, &lv_font_montserrat_48);
  gasTile2_ = gasBox(kTx, 100, 190, 96);
  gasPctOv_ = mkLabel(gasTile2_, "--%", 0, 2, TXT, &uiFont20);
  gasRangeOv_ = mkLabel(gasTile2_, "-- Tage", 0, 28, TXT, &uiFont18);
  gasCaption_ = mkLabel(gasTile2_, "Gas - Reichweite", 0, 56, MUTED, &uiFont14);
  layoutHero();

  lv_obj_t* climate = card(0, 276, 486, 182, HISTORY, "Wohnklima", &icon_thermo, BLUE, true);
  climDiv_[0] = mkBox(climate, 168, 68, 1, 100, LINE, 0, LINE);
  climDiv_[1] = mkBox(climate, 330, 68, 1, 100, LINE, 0, LINE);
  auto temperature = [&](int x, const char* name, lv_obj_t** holder, lv_obj_t** value) {
    lv_obj_t* col = mkBox(climate, x, 68, 136, 100, PANEL, 0, PANEL);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
    mkLabel(col, name, 0, 0, MUTED, &uiFont16);
    *value = mkLabel(col, "-- \xC2\xB0" "C", 0, 34, TXT, &uiFont24);
    *holder = col;
  };
  temperature(24, "Innen 1", &hsInside_, &coInside_);
  coInsideRh_ = mkLabel(hsInside_, "", 0, 66, MUTED, &uiFont14);
  coHoehe_ = mkLabel(climate, "", 486 - 44 - 8 - 190, 27, MUTED, &uiFont14);
  lv_obj_set_width(coHoehe_, 190);
  lv_obj_set_style_text_align(coHoehe_, LV_TEXT_ALIGN_RIGHT, 0);
  temperature(186, deviceAwningLabel() ? "Vorzelt" : "Innen 2", &hsAwning_, &coAwning_);
  temperature(348, "Au\xC3\x9F" "en", &hsOutside_, &coOutside_);

  lv_obj_t* energy = card(498, 276, 486, 182, ENERGY, "Energie", &icon_bolt, GREEN);
  divider(energy, 168, 68, 1, 100);
  divider(energy, 330, 68, 1, 100);
  mkLabel(energy, "Solar", 24, 68, MUTED, &uiFont16);
  solW_ = mkLabel(energy, "-- W", 24, 102, TXT, &uiFont24);
  mkLabel(energy, "Landstrom", 186, 68, MUTED, &uiFont16);
  shoreW_ = mkLabel(energy, "-- W", 186, 102, TXT, &uiFont24);
  shoreA_ = mkLabel(energy, "-- A", 186, 140, MUTED, &uiFont14);
  shoreCostLbl_ = mkLabel(energy, "Heute", 348, 68, MUTED, &uiFont16);
  shoreCost_ = mkLabel(energy, "-- EUR", 348, 104, TXT, &uiFont20);
  mkLabel(energy, "Stromkosten", 348, 140, MUTED, &uiFont14);
}

// Legt die Kacheln der Uebersichtskarte nach den eingeschalteten Sensoren: Batterie immer,
// Wasser und Gas nur wenn aktiv. Die sichtbaren Kacheln teilen sich die Kartenbreite.
void KnausUi::layoutHero() {
  const uint16_t mask = deviceModulesMask();
  const bool vis[3] = {true, moduleEnabled(mask, Module::Water),
                       moduleEnabled(mask, Module::Gas) && deviceGasSource() != GAS_SRC_OFF};
  heroSig_ = (uint32_t)mask << 8 | deviceGasSource();
  const int n = (vis[0] ? 1 : 0) + (vis[1] ? 1 : 0) + (vis[2] ? 1 : 0);
  const int tw = (heroW_ - 12) / n;
  int k = 0;
  for (int i = 0; i < 3; ++i) {
    if (!heroTile_[i]) continue;
    if (!vis[i]) { lv_obj_add_flag(heroTile_[i], LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_remove_flag(heroTile_[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(heroTile_[i], 6 + k * tw, 6);
    lv_obj_set_size(heroTile_[i], tw, heroH_ - 12);
    lv_obj_set_pos(heroGrp_[i], (tw - 180) / 2, (heroH_ - 12 - 260) / 2);
    ++k;
  }
}

// ---- Platzhalter-Seiten (Phase 2 fuellt sie mit voller Demo-Optik) ----
// ---- Phase-2-Helfer ----
static lv_obj_t* panelT(lv_obj_t* page, int32_t x, int32_t y, int32_t w, int32_t h, const char* title) {
  lv_obj_t* p = mkBox(page, x, y, w, h);
  if (title && *title) mkLabel(p, title, 16, 12, TXT, &uiFont18);
  return p;
}
static lv_obj_t* cellV(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                       const char* title, const char* val, uint32_t vcol, const lv_font_t* vfont) {
  lv_obj_t* c = g_neuerLook ? mkBox(parent, x, y, w, h, WELL, 18, WELL) : mkBox(parent, x, y, w, h, PANEL2, 12, LINE);
  mkLabel(c, title, 12, 10, MUTED, &uiFont14);
  return mkLabel(c, val, 12, 32, vcol, vfont);
}
static lv_obj_t* mkSwitch(lv_obj_t* parent, int32_t x, int32_t y, bool on) {
  lv_obj_t* tr = mkBox(parent, x, y, 46, 26, on ? GREEN : PRESSED, 13, on ? GREEN : PRESSED);
  lv_obj_t* kn = lv_obj_create(tr);
  lv_obj_set_size(kn, 18, 18); lv_obj_set_pos(kn, on ? 25 : 3, 3);
  lv_obj_set_style_bg_color(kn, lv_color_hex(0xffffff), 0);
  lv_obj_set_style_border_width(kn, 0, 0); lv_obj_set_style_radius(kn, 9, 0);
  lv_obj_remove_flag(kn, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(kn, LV_OBJ_FLAG_CLICKABLE);  // Klicks auf den Knopf zum Schalter durchreichen
  return tr;
}
static void onDemoBtn(lv_event_t* e) {
  const char* msg = (const char*)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  showToast(msg ? msg : "OK");
}
static void zeigeFrage(const char* titel, const char* text,
                       const char* jaText, lv_event_cb_t jaCb);

static void onZeroLevel(lv_event_t*) {
  showToast(deviceZeroLevel() ? "Nullpunkt gesetzt" : "Nullpunkt: Sensor offline");
}
// Kehrt nicht zurueck - deviceFactoryReset() startet das Geraet neu.
static void onFactoryResetGo(lv_event_t*) { deviceFactoryReset(); }
static void onFactoryReset(lv_event_t*) {
  zeigeFrage("Werkseinstellungen",
             "L\xC3\xB6scht auf Display UND Sensor ALLES: Passwort, WLAN, "
             "Kalibrierungen, gekoppelte Ger\xC3\xA4te, BLE-Bindung.\n"
             "Die Messdaten auf der SD-Karte bleiben erhalten.\n\n"
             "Beide Ger\xC3\xA4te starten neu, der Assistent beginnt von vorn. "
             "Das eigene WLAN startet; die Web-Konfiguration bleibt bis zum "
             "neuen Passwort gesperrt.\n\n"
             "Nicht r\xC3\xBC" "ckg\xC3\xA4ngig zu machen.",
             "Alles l\xC3\xB6schen", onFactoryResetGo);
}
static lv_obj_t* mkAction(lv_obj_t* parent, const char* text, int32_t x, int32_t y, int32_t w, int32_t h,
                          const char* toastMsg, lv_event_cb_t cb, void* ud) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(PANEL2), 0);
  lv_obj_set_style_border_color(b, lv_color_hex(LINE), 0);
  lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_radius(b, g_neuerLook ? 16 : 12, 0);
  pressFeedback(b, PRESSED);
  lv_obj_set_style_shadow_width(b, 0, 0);  // keine Theme-Schatten (Strich-/Kantenartefakte)
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* l = lv_label_create(b); lv_label_set_text(l, text);
  lv_obj_set_style_text_color(l, lv_color_hex(TXT), 0); lv_obj_set_style_text_font(l, &uiFont16, 0);
  lv_obj_center(l);
  lv_obj_set_user_data(b, (void*)toastMsg);
  lv_obj_add_event_cb(b, cb ? cb : onDemoBtn, LV_EVENT_CLICKED, ud);
  return b;
}

// --- Rueckfrage vor unwiderruflichen Aktionen -------------------------------
// Bewusst ein eigener Dialog und kein Toast: das Zuruecksetzen loescht auf
// BEIDEN Geraeten alles und laesst sich nicht rueckgaengig machen. Wer das
// versehentlich antippt, soll noch eine Wand davor haben.
static lv_obj_t* g_frage = nullptr;

static void frageSchliessen(lv_event_t*) {
  if (g_frage) { lv_obj_delete(g_frage); g_frage = nullptr; }
}

static void zeigeFrage(const char* titel, const char* text,
                       const char* jaText, lv_event_cb_t jaCb) {
  if (g_frage) return;
  // Auf die oberste Ebene, damit nichts dahinter bedienbar bleibt.
  g_frage = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_frage);
  lv_obj_set_size(g_frage, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(g_frage, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(g_frage, LV_OPA_70, 0);
  lv_obj_remove_flag(g_frage, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* k = lv_obj_create(g_frage);
  // 700x380 statt 560x260: der deutsche Text lief sonst unter die Knoepfe.
  lv_obj_set_size(k, g_hochkant ? 568 : 700, g_hochkant ? 520 : 380);
  lv_obj_center(k);
  lv_obj_set_style_bg_color(k, lv_color_hex(PANEL), 0);
  lv_obj_set_style_border_color(k, lv_color_hex(REDC), 0);
  lv_obj_set_style_border_width(k, 2, 0);
  lv_obj_set_style_radius(k, g_neuerLook ? 26 : 12, 0);
  lv_obj_set_style_shadow_width(k, 0, 0);
  lv_obj_remove_flag(k, LV_OBJ_FLAG_SCROLLABLE);

  mkLabel(k, titel, 24, 16, TXT, &uiFont20);
  lv_obj_t* l = mkLabel(k, text, 24, 58, TXT, &uiFont16);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(l, g_hochkant ? 520 : 640);

  const int32_t ky = g_hochkant ? 436 : 296, kw = g_hochkant ? 250 : 300, kx = g_hochkant ? 294 : 344;
  lv_obj_t* nein = mkAction(k, "Abbrechen", 24, ky, kw, 52, nullptr, frageSchliessen);
  (void)nein;
  lv_obj_t* ja = mkAction(k, jaText, kx, ky, kw, 52, nullptr, jaCb);
  lv_obj_set_style_bg_color(ja, lv_color_hex(DANGER), 0);
  lv_obj_set_style_bg_color(ja, lv_color_hex(DANGERP), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(ja, lv_color_hex(REDC), 0);
}

static void setSwitchState(lv_obj_t* tr, bool on) {
  if (!tr) return;
  lv_obj_set_style_bg_color(tr, lv_color_hex(on ? GREEN : PRESSED), 0);
  lv_obj_set_style_border_color(tr, lv_color_hex(on ? GREEN : PRESSED), 0);
  lv_obj_t* kn = lv_obj_get_child(tr, 0);
  if (kn) { lv_obj_set_x(kn, on ? 25 : 3); lv_obj_set_style_bg_color(kn, lv_color_hex(0xffffff), 0); }
}
// Dropdown im dunklen Theme (Auswahlliste + Feld), passend zu mkAction/mkSwitch.
static lv_obj_t* mkDrop(lv_obj_t* parent, int32_t x, int32_t y, int32_t w,
                        const char* options, uint16_t sel, lv_event_cb_t cb, void* ud) {
  lv_obj_t* d = lv_dropdown_create(parent);
  lv_obj_set_pos(d, x, y); lv_obj_set_size(d, w, 48);
  lv_dropdown_set_options(d, options);
  lv_dropdown_set_selected(d, sel);
  lv_obj_set_style_bg_color(d, lv_color_hex(PANEL2), 0);
  lv_obj_set_style_border_color(d, lv_color_hex(LINE), 0);
  lv_obj_set_style_border_width(d, 1, 0);
  lv_obj_set_style_radius(d, g_neuerLook ? 16 : 12, 0);
  lv_obj_set_style_text_color(d, lv_color_hex(TXT), 0);
  lv_obj_set_style_text_font(d, &uiFont16, 0);
  lv_obj_t* list = lv_dropdown_get_list(d);
  lv_obj_set_style_bg_color(list, lv_color_hex(WELL), 0);
  lv_obj_set_style_text_color(list, lv_color_hex(TXT), 0);
  lv_obj_set_style_text_font(list, &uiFont16, 0);
  lv_obj_set_style_border_color(list, lv_color_hex(LINE), 0);
  lv_obj_set_style_border_width(list, 1, 0);
  lv_obj_set_style_bg_color(list, lv_color_hex(SELECTED),
                            (lv_style_selector_t)LV_PART_SELECTED | (lv_style_selector_t)LV_STATE_CHECKED);
  if (cb) lv_obj_add_event_cb(d, cb, LV_EVENT_VALUE_CHANGED, ud);
  return d;
}
static void setRow(lv_obj_t* panel, int32_t y, const char* name, const char* sub, bool on) {
  mkLabel(panel, name, 16, y, TXT, &uiFont16);
  if (sub && *sub) mkLabel(panel, sub, 16, y + 22, MUTED, &uiFont14);
  mkSwitch(panel, 430, y + 2, on);
}

void KnausUi::buildLevel(lv_obj_t* page) {
  lv_obj_t* left = panelT(page, 12, 8, 428, 503, "Wohnwagen von oben");
  mkLabel(left, "HINTEN", 142, 43, MUTED, &uiFont14);
  // Top-View: Achsen laufen durch das Fahrzeug, die Deichsel liegt unten.
  lv_obj_t* van = mkBox(left, 55, 70, 222, 315, PANEL2, 36, CYAN);
  mkBox(van, 109, 14, 3, 286, DIM, 0, DIM);
  mkBox(van, 15, 156, 192, 3, DIM, 0, DIM);
  mkBox(van, 22, 30, 178, 58, PRESSED, 18, DIM);
  mkLabel(van, "WOHNWAGEN", 49, 46, TXT, &uiFont14);
  mkBox(left, 37, 210, 20, 63, PANEL2, 7, LINE);
  mkBox(left, 276, 210, 20, 63, PANEL2, 7, LINE);
  bigBubble_ = mkBox(van, 102, 147, 18, 18, AMBER, 9, TXT);
  mkBox(left, 162, 385, 6, 33, CYAN, 0, CYAN);
  mkLabel(left, "DEICHSEL / VORN", 86, 427, CYAN, &uiFont14);
  mkLabel(left, "Links / Rechts", 301, 97, MUTED, &uiFont14);
  bigLR_ = mkLabel(left, "-- mm", 301, 121, TXT, &uiFont20);
  mkLabel(left, "Vorn / Hinten", 301, 189, MUTED, &uiFont14);
  bigFB_ = mkLabel(left, "-- mm", 301, 213, TXT, &uiFont20);
  mkLabel(left, "Ziel", 301, 293, MUTED, &uiFont14);
  mkLabel(left, "+/- 5 mm", 301, 317, GREEN, &uiFont18);

  lv_obj_t* rt = panelT(page, 452, 8, 382, 221, "1  Quer ausrichten");
  lvlStatus_ = mkLabel(rt, "--", 16, 48, AMBER, &uiFont18);
  wedgeText_ = mkLabel(rt, "--", 16, 80, TXT, &uiFont16);
  lv_obj_t* body = mkBox(rt, 42, 132, 298, 43, PANEL2, 22, LINE);
  wheelBack_ = mkBox(body, 34, 29, 30, 30, PRESSED, 15, LINE);
  wheelFront_ = mkBox(body, 234, 29, 30, 30, PRESSED, 15, LINE);
  mkLabel(rt, "LINKS", 69, 193, MUTED, &uiFont14);
  mkLabel(rt, "RECHTS", 270, 193, MUTED, &uiFont14);

  lv_obj_t* rb = panelT(page, 452, 241, 382, 270, "2  Laengs ausrichten");
  lvlPitchText_ = mkLabel(rb, "--", 16, 40, AMBER, &uiFont18);
  mkLabel(rb, "Stuetzrad langsam nachstellen.", 16, 64, MUTED, &uiFont14);
  lvlDimLbl_ = mkLabel(rb, "Fahrzeug: -- x -- mm", 16, 86, TXT, &uiFont14);
  mkAction(rb, "Fahrzeugmasse eingeben", 16, 110, 350, 48, nullptr, onLevelCalOpen, this);
  mkAction(rb, "Einbaulage einlernen", 16, 162, 350, 48, nullptr, onLernOpen, this);
  mkAction(rb, "Aktuelle Position als Nullpunkt", 16, 214, 350, 48, nullptr, onZeroLevel);
}

void KnausUi::buildWater(lv_obj_t* page) {
  // Links: Frischwasser. Mitte: Gasflasche. Rechts: Verbrauch und Kalibrierung.
  lv_obj_t* left = panelT(page, 12, 8, 250, 503, "Frischwasser");
  mkBox(left, 54, 49, 40, 12, LINE2, 4, LINE2);   // Stutzen
  lv_obj_t* tank = mkBox(left, 20, 60, 108, 420, WELL, 16, LINE2);
  lv_obj_set_style_clip_corner(tank, true, 0);
  wTankFill_ = lv_obj_create(tank);
  lv_obj_set_style_bg_color(wTankFill_, lv_color_hex(BLUE), 0);
  lv_obj_set_style_bg_opa(wTankFill_, LV_OPA_80, 0);
  lv_obj_set_style_border_width(wTankFill_, 0, 0);
  lv_obj_set_style_radius(wTankFill_, 0, 0);
  lv_obj_remove_flag(wTankFill_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(wTankFill_, 106, 210);
  lv_obj_align(wTankFill_, LV_ALIGN_BOTTOM_MID, 0, -1);
  for (int i = 1; i <= 3; ++i) mkBox(tank, 106 - 18, 418 * i / 4 - 1, 16, 2, LINE2, 0, LINE2);   // Pegelstriche
  wLiters_ = mkLabel(left, "-- L", 142, 120, TXT, &uiFont24);
  wPct_ = mkLabel(left, "--%", 142, 158, BLUE, &uiFont20);
  wRange_ = mkLabel(left, "-- Tage", 142, 200, MUTED, &uiFont14);

  // Mitte: Gasflasche, gleich aufgebaut wie der Tank. Bei "Gas aus" ausgeblendet.
  gasPanel_ = panelT(page, 274, 8, 250, 503, "Gas");
  lv_obj_t* kragen = mkBox(gasPanel_, 54, 52, 40, 12, LINE2, 4, LINE2);
  (void)kragen;
  lv_obj_t* hals = mkBox(gasPanel_, 62, 62, 24, 28, WELL, 6, LINE2);
  (void)hals;
  lv_obj_t* flasche = mkBox(gasPanel_, 20, 88, 108, 322, WELL, 34, LINE2);
  lv_obj_add_flag(flasche, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_clip_corner(flasche, true, 0);
  lv_obj_add_event_cb(flasche, onGasDetail, LV_EVENT_CLICKED, this);
  gasFill_ = lv_obj_create(flasche);
  lv_obj_set_style_bg_color(gasFill_, lv_color_hex(AMBER), 0);
  lv_obj_set_style_bg_opa(gasFill_, LV_OPA_80, 0);
  lv_obj_set_style_border_width(gasFill_, 0, 0);
  lv_obj_set_style_radius(gasFill_, 0, 0);
  lv_obj_remove_flag(gasFill_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(gasFill_, LV_OBJ_FLAG_CLICKABLE);   // Antippen soll die Flasche treffen
  lv_obj_set_size(gasFill_, 106, 3);
  lv_obj_align(gasFill_, LV_ALIGN_BOTTOM_MID, 0, -1);
  gasBigKg_ = mkLabel(gasPanel_, "-- kg", 142, 100, TXT, &uiFont24);
  gasPct_ = mkLabel(gasPanel_, "--%", 142, 138, AMBER, &uiFont20);
  mkLabel(gasPanel_, "Reichweite", 142, 184, MUTED, &uiFont14);
  gasRange_ = mkLabel(gasPanel_, "-- Tage", 142, 206, CYAN, &uiFont20);
  gasBigRate_ = mkLabel(gasPanel_, "", 142, 244, MUTED, &uiFont14);
  gasBigNote_ = mkLabel(gasPanel_, "", 142, 264, MUTED, &uiFont14);
  gasBigSrc_ = mkLabel(gasPanel_, "", 142, 306, MUTED, &uiFont14);
  gasBigHint_ = mkLabel(gasPanel_, "", 142, 332, AMBER, &uiFont14);
  lv_label_set_long_mode(gasBigHint_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(gasBigHint_, 100);
  mkAction(gasPanel_, "Gas einrichten", 20, 428, 210, 52, nullptr, onGasOpen, this);

  // Rechts oben: Verbrauch heute (Seit 00:00 = echt gemessener Pegel-Rueckgang)
  lv_obj_t* rt = panelT(page, 536, 8, 286, 232, "Verbrauch heute");
  wConsumedToday_ = cellV(rt, 12, 48, 126, 78, "Seit 00:00", "-- L", TXT, &uiFont24);
  wRangeCell_ = cellV(rt, 148, 48, 126, 78, "Reichweite", "--", CYAN, &uiFont24);
  cellV(rt, 12, 138, 126, 78, "Bedarf/Tag", "11,4 L", MUTED, &uiFont24);
  cellV(rt, 148, 138, 126, 78, "Sensor", "A02YYUW", TXT, &uiFont16);
  // Rechts unten: Kalibrierung
  lv_obj_t* rb = panelT(page, 536, 248, 286, 263, "Kalibrierung");
  wCalCap_ = cellV(rb, 12, 48, 126, 78, "Tankvolumen", "-- L", TXT, &uiFont20);
  wCalDist_ = cellV(rb, 148, 48, 126, 78, "Leer-Distanz", "-- mm", TXT, &uiFont20);
  mkAction(rb, "Tank kalibrieren", 12, 150, 262, 52, nullptr, onWaterCalOpen, this);
}

void KnausUi::buildEnergy(lv_obj_t* page) {
  // Victron
  lv_obj_t* v = panelT(page, 12, 8, 404, 245, "Victron SmartSolar");
  mkLabel(v, "Datenquelle", 16, 48, MUTED, &uiFont14);
  mkLabel(v, "BLE + VE.Direct", 16, 68, CYAN, &uiFont16);
  mkLabel(v, "Ladephase", 208, 48, MUTED, &uiFont14);
  eSolPhase_ = mkLabel(v, "--", 208, 68, TXT, &uiFont16);
  eSolW_ = cellV(v, 16, 104, 180, 78, "PV Leistung", "-- W", AMBER, &uiFont24);
  eSolA_ = cellV(v, 208, 104, 180, 78, "Ladestrom", "-- A", TXT, &uiFont24);
  // BMS
  lv_obj_t* b = panelT(page, 428, 8, 406, 245, "JBD BMS / BLE");
  eBmsSoc_ = cellV(b, 16, 48, 181, 78, "SoC", "--%", GREEN, &uiFont24);
  eBmsV_ = cellV(b, 209, 48, 181, 78, "Spannung", "-- V", TXT, &uiFont24);
  eBmsA_ = cellV(b, 16, 138, 181, 78, "Strom", "-- A", TXT, &uiFont24);
  eBmsW_ = cellV(b, 209, 138, 181, 78, "Leistung", "-- W", TXT, &uiFont24);
  eBmsRuntime_ = mkLabel(b, "Restlaufzeit --", 16, 222, GREEN, &uiFont18);
  // Landstrom
  lv_obj_t* s = panelT(page, 12, 265, 404, 246, "Landstrom / Shelly");
  eShoreW_ = cellV(s, 16, 48, 180, 78, "Leistung", "-- W", TXT, &uiFont24);
  eShoreV_ = cellV(s, 208, 48, 180, 78, "Spannung", "-- V", TXT, &uiFont24);
  eShoreA_ = cellV(s, 16, 138, 180, 78, "Strom", "-- A", TXT, &uiFont24);
  eShoreCost_ = cellV(s, 208, 138, 180, 78, "Kosten heute", "-- EUR", AMBER, &uiFont20);
  eShoreDayKwh_ = mkLabel(s, "Heute: -- kWh", 16, 225, MUTED, &uiFont14);
  // Urlaubsmodus: kumulierte Landstromkosten seit Reisebeginn
  lv_obj_t* u = panelT(page, 428, 265, 406, 246, "Urlaubsmodus");
  urlaubCost_ = cellV(u, 16, 48, 220, 78, "Gesamtkosten", "-- EUR", AMBER, &uiFont24);
  urlaubPrice_ = cellV(u, 248, 48, 142, 78, "EUR/kWh", "--", TXT, &uiFont20);
  urlaubStart_ = mkLabel(u, "Start: --", 16, 132, MUTED, &uiFont14);
  mkAction(u, "Urlaub starten", 16, 160, 180, 48, nullptr, onResetTrip, this);
  mkAction(u, "Urlaub stoppen", 208, 160, 182, 48, nullptr, onStopTrip, this);
  urlaubState_ = mkLabel(u, "Laufender Urlaub", 16, 219, GREEN, &uiFont14);
}

void KnausUi::buildHistory(lv_obj_t* page) {
  lv_obj_t* left = panelT(page, 12, 8, 548, 503, "Verlauf / SD-Protokoll");
  static const char* tabs[7] = {"Temperatur", "Wasser", "Solar", "Landstrom", "Batterie", "Druck", "CO2"};
  for (int i = 0; i < 7; ++i) {
    histTab_[i] = mkAction(left, tabs[i], 16 + i * 74, 42, 71, 48, nullptr, onHistTab, this);
    lv_obj_set_style_text_font(lv_obj_get_child(histTab_[i], 0), &uiFont14, 0);   // sechs Reiter: kleinere Schrift
    lv_obj_set_user_data(histTab_[i], (void*)(intptr_t)i);
    if (g_neuerLook) lv_obj_set_style_radius(histTab_[i], 24, 0);
  }
  histChart_ = lv_chart_create(left);
  lv_obj_set_pos(histChart_, 16, 96);
  lv_obj_set_size(histChart_, 516, 384);
  lv_obj_set_style_bg_color(histChart_, lv_color_hex(WELL), 0);
  lv_obj_set_style_bg_opa(histChart_, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(histChart_, lv_color_hex(LINE), 0);
  lv_obj_set_style_border_width(histChart_, 1, 0);
  lv_obj_set_style_radius(histChart_, g_neuerLook ? 18 : 10, 0);
  lv_obj_set_style_line_color(histChart_, lv_color_hex(PANEL2), LV_PART_MAIN);
  lv_obj_remove_flag(histChart_, LV_OBJ_FLAG_SCROLLABLE);
  lv_chart_set_type(histChart_, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(histChart_, 4, 6);
  if (g_neuerLook) {
    lv_obj_set_style_line_color(histChart_, lv_color_hex(LINE), LV_PART_MAIN);
    lv_obj_set_style_line_width(histChart_, 1, LV_PART_MAIN);
    lv_obj_set_style_line_opa(histChart_, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_line_width(histChart_, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(histChart_, 0, 0, LV_PART_INDICATOR);
  }
  histSeries_ = lv_chart_add_series(histChart_, lv_color_hex(AMBER), LV_CHART_AXIS_PRIMARY_Y);
  histSeries2_ = lv_chart_add_series(histChart_, lv_color_hex(BLUE), LV_CHART_AXIS_PRIMARY_Y);
  histEmptyLbl_ = mkLabel(left, "Noch keine Verlaufsdaten (SD/Logging)", 40, 260, MUTED, &uiFont16);
  showHistory(0);  // echte Daten laden (beim Boot ggf. leer, Refresh beim Seitenaufruf)
  lv_obj_t* right = panelT(page, 572, 8, 262, 503, "Auswertung");
  histPeriodBtn_[0] = mkAction(right, "Heute", 16, 42, 109, 48, nullptr, onHistPeriod, this);
  histPeriodBtn_[1] = mkAction(right, "7 Tage", 136, 42, 109, 48, nullptr, onHistPeriod, this);
  lv_obj_set_user_data(histPeriodBtn_[0], (void*)(intptr_t)1);
  lv_obj_set_user_data(histPeriodBtn_[1], (void*)(intptr_t)7);
  if (g_neuerLook) { lv_obj_set_style_radius(histPeriodBtn_[0], 24, 0); lv_obj_set_style_radius(histPeriodBtn_[1], 24, 0); }
  const char* names[8] = {"Innen 1 min/max", deviceAwningLabel() ? "Vorzelt min/max" : "Innen 2 min/max",
                                 "Aussen min/max", "Batterie min/max",
                                 "Solar", "Landstrom", "Wasser-Delta", "Luftdruck min/max"};
  const uint32_t cols[8] = {BLUE, BLUE, BLUE, GREEN, AMBER, AMBER, CYAN, CYAN};
  for (int i = 0; i < 8; ++i) {
    const int32_t y = 97 + i * 47;
    lv_obj_t* name = mkLabel(right, names[i], 16, y, MUTED, &uiFont14);
    if (i == 7) histPressLbl_ = name;
    histAgg_[i] = mkLabel(right, "--", 16, y + 21, cols[i], &uiFont18);
  }
  mkLabel(right, "Beim Oeffnen aktualisiert", 16, 475, MUTED, &uiFont14);
}

// ============ Querformat: eigene Aufteilung fuer 984 x 458 ============
void KnausUi::buildLevelWide(lv_obj_t* page) {
  lv_obj_t* left = panelT(page, 0, 0, 480, 458, "Wohnwagen von oben");
  const int32_t ox = 26;   // die Zeichnung steht mittig in der breiteren Karte
  mkLabel(left, "HINTEN", 142 + ox, 43, MUTED, &uiFont14);
  lv_obj_t* van = mkBox(left, 55 + ox, 70, 222, 315, PANEL2, 36, CYAN);
  mkBox(van, 109, 14, 3, 286, DIM, 0, DIM);
  mkBox(van, 15, 156, 192, 3, DIM, 0, DIM);
  mkBox(van, 22, 30, 178, 58, PRESSED, 18, DIM);
  mkLabel(van, "WOHNWAGEN", 49, 46, TXT, &uiFont14);
  mkBox(left, 37 + ox, 210, 20, 63, PANEL2, 7, LINE);
  mkBox(left, 276 + ox, 210, 20, 63, PANEL2, 7, LINE);
  bigBubble_ = mkBox(van, 102, 147, 18, 18, AMBER, 9, TXT);
  mkBox(left, 162 + ox, 385, 6, 33, CYAN, 0, CYAN);
  mkLabel(left, "DEICHSEL / VORN", 86 + ox, 427, CYAN, &uiFont14);
  mkLabel(left, "Links / Rechts", 301 + ox, 97, MUTED, &uiFont14);
  bigLR_ = mkLabel(left, "-- mm", 301 + ox, 121, TXT, &uiFont20);
  mkLabel(left, "Vorn / Hinten", 301 + ox, 189, MUTED, &uiFont14);
  bigFB_ = mkLabel(left, "-- mm", 301 + ox, 213, TXT, &uiFont20);
  mkLabel(left, "Ziel", 301 + ox, 293, MUTED, &uiFont14);
  mkLabel(left, "+/- 5 mm", 301 + ox, 317, GREEN, &uiFont18);

  lv_obj_t* rt = panelT(page, 492, 0, 492, 222, "1  Quer ausrichten");
  lvlStatus_ = mkLabel(rt, "--", 16, 48, AMBER, &uiFont18);
  wedgeText_ = mkLabel(rt, "--", 16, 80, TXT, &uiFont16);
  lv_obj_t* body = mkBox(rt, 97, 132, 298, 43, PANEL2, 22, LINE);
  wheelBack_ = mkBox(body, 34, 29, 30, 30, PRESSED, 15, LINE);
  wheelFront_ = mkBox(body, 234, 29, 30, 30, PRESSED, 15, LINE);
  mkLabel(rt, "LINKS", 124, 193, MUTED, &uiFont14);
  mkLabel(rt, "RECHTS", 325, 193, MUTED, &uiFont14);

  lv_obj_t* rb = panelT(page, 492, 236, 492, 222, "2  Laengs ausrichten");
  lvlPitchText_ = mkLabel(rb, "--", 16, 40, AMBER, &uiFont18);
  mkLabel(rb, "Stuetzrad langsam nachstellen.", 16, 64, MUTED, &uiFont14);
  lvlDimLbl_ = mkLabel(rb, "Fahrzeug: -- x -- mm", 16, 86, TXT, &uiFont14);
  mkAction(rb, "Fahrzeugmasse eingeben", 16, 118, 230, 44, nullptr, onLevelCalOpen, this);
  mkAction(rb, "Einbaulage einlernen", 254, 118, 222, 44, nullptr, onLernOpen, this);
  mkAction(rb, "Aktuelle Position als Nullpunkt", 16, 168, 460, 44, nullptr, onZeroLevel);
}

void KnausUi::buildWaterWide(lv_obj_t* page) {
  // Drei Spalten: Frischwasser, Gas, rechts Verbrauch und Kalibrierung.
  lv_obj_t* left = panelT(page, 0, 0, 320, 458, "Frischwasser");
  waterPanel_ = left;
  mkBox(left, 60, 50, 44, 12, LINE2, 4, LINE2);   // Stutzen
  lv_obj_t* tank = mkBox(left, 24, 62, 116, 372, WELL, 18, LINE2);
  lv_obj_set_style_clip_corner(tank, true, 0);
  wTankFill_ = lv_obj_create(tank);
  lv_obj_set_style_bg_color(wTankFill_, lv_color_hex(BLUE), 0);
  lv_obj_set_style_bg_opa(wTankFill_, LV_OPA_80, 0);
  lv_obj_set_style_border_width(wTankFill_, 0, 0);
  lv_obj_set_style_radius(wTankFill_, 0, 0);
  lv_obj_remove_flag(wTankFill_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(wTankFill_, 114, 186);
  lv_obj_align(wTankFill_, LV_ALIGN_BOTTOM_MID, 0, -1);
  for (int i = 1; i <= 3; ++i) mkBox(tank, 114 - 18, 370 * i / 4 - 1, 16, 2, LINE2, 0, LINE2);   // Pegelstriche
  wLiters_ = mkLabel(left, "-- L", 160, 72, TXT, &lv_font_montserrat_32);
  wPct_ = mkLabel(left, "--%", 160, 120, BLUE, &uiFont24);
  mkLabel(left, "Reichweite", 160, 176, MUTED, &uiFont14);
  wRange_ = mkLabel(left, "-- Tage", 160, 198, CYAN, &uiFont20);

  gasPanel_ = panelT(page, 332, 0, 320, 458, "Gas");
  mkBox(gasPanel_, 62, 56, 40, 12, LINE2, 4, LINE2);   // Kragen
  mkBox(gasPanel_, 70, 66, 24, 28, WELL, 6, LINE2);     // Hals
  lv_obj_t* flasche = mkBox(gasPanel_, 24, 92, 116, 336, WELL, 38, LINE2);
  lv_obj_add_flag(flasche, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_clip_corner(flasche, true, 0);
  lv_obj_add_event_cb(flasche, onGasDetail, LV_EVENT_CLICKED, this);
  gasFill_ = lv_obj_create(flasche);
  lv_obj_set_style_bg_color(gasFill_, lv_color_hex(AMBER), 0);
  lv_obj_set_style_bg_opa(gasFill_, LV_OPA_80, 0);
  lv_obj_set_style_border_width(gasFill_, 0, 0);
  lv_obj_set_style_radius(gasFill_, 0, 0);
  lv_obj_remove_flag(gasFill_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(gasFill_, LV_OBJ_FLAG_CLICKABLE);   // Antippen soll die Flasche treffen
  lv_obj_set_size(gasFill_, 114, 3);
  lv_obj_align(gasFill_, LV_ALIGN_BOTTOM_MID, 0, -1);
  gasBigKg_ = mkLabel(gasPanel_, "-- kg", 160, 72, TXT, &lv_font_montserrat_32);
  gasPct_ = mkLabel(gasPanel_, "--%", 160, 120, AMBER, &uiFont24);
  mkLabel(gasPanel_, "Reichweite", 160, 176, MUTED, &uiFont14);
  gasRange_ = mkLabel(gasPanel_, "-- Tage", 160, 198, CYAN, &uiFont20);
  gasBigRate_ = mkLabel(gasPanel_, "", 160, 238, MUTED, &uiFont14);
  gasBigNote_ = mkLabel(gasPanel_, "", 160, 258, MUTED, &uiFont14);
  gasBigSrc_ = mkLabel(gasPanel_, "", 160, 296, MUTED, &uiFont14);
  gasBigHint_ = mkLabel(gasPanel_, "", 160, 322, AMBER, &uiFont14);
  lv_label_set_long_mode(gasBigHint_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(gasBigHint_, 148);
  mkAction(gasPanel_, "Gas einrichten", 160, 392, 148, 48, nullptr, onGasOpen, this);

  lv_obj_t* rt = panelT(page, 664, 0, 320, 222, "Verbrauch heute");
  wConsumedToday_ = cellV(rt, 12, 48, 144, 78, "Seit 00:00", "-- L", TXT, &uiFont24);
  wRangeCell_ = cellV(rt, 164, 48, 144, 78, "Reichweite", "--", CYAN, &uiFont24);
  cellV(rt, 12, 136, 144, 78, "Bedarf/Tag", "11,4 L", MUTED, &uiFont24);
  cellV(rt, 164, 136, 144, 78, "Sensor", "A02YYUW", TXT, &uiFont16);
  lv_obj_t* rb = panelT(page, 664, 236, 320, 222, "Kalibrierung");
  wCalCap_ = cellV(rb, 12, 48, 144, 78, "Tankvolumen", "-- L", TXT, &uiFont20);
  wCalDist_ = cellV(rb, 164, 48, 144, 78, "Leer-Distanz", "-- mm", TXT, &uiFont20);
  mkAction(rb, "Tank kalibrieren", 12, 142, 296, 52, nullptr, onWaterCalOpen, this);
}

void KnausUi::buildEnergyWide(lv_obj_t* page) {
  // Vier Karten, 2 x 2.
  lv_obj_t* v = panelT(page, 0, 0, 486, 223, "Victron SmartSolar");
  mkLabel(v, "Datenquelle", 16, 46, MUTED, &uiFont14);
  mkLabel(v, "BLE + VE.Direct", 16, 66, CYAN, &uiFont16);
  mkLabel(v, "Ladephase", 252, 46, MUTED, &uiFont14);
  eSolPhase_ = mkLabel(v, "--", 252, 66, TXT, &uiFont16);
  eSolW_ = cellV(v, 16, 108, 226, 94, "PV Leistung", "-- W", AMBER, &lv_font_montserrat_32);
  eSolA_ = cellV(v, 252, 108, 218, 94, "Ladestrom", "-- A", TXT, &lv_font_montserrat_32);

  lv_obj_t* b = panelT(page, 498, 0, 486, 223, "JBD BMS / BLE");
  eBatGauge_ = mkGaugeSized(b, 0, 22, 60, 52, 142, GREEN);
  eBmsSoc_ = cellV(b, 100, 46, 180, 74, "SoC", "--%", GREEN, &lv_font_montserrat_32);
  eBmsV_ = cellV(b, 290, 46, 180, 74, "Spannung", "-- V", TXT, &lv_font_montserrat_32);
  eBmsA_ = cellV(b, 100, 128, 180, 74, "Strom", "-- A", TXT, &lv_font_montserrat_32);
  eBmsW_ = cellV(b, 290, 128, 180, 74, "Leistung", "-- W", TXT, &lv_font_montserrat_32);
  eBmsRuntime_ = mkLabel(b, "Restlaufzeit --", 186, 14, GREEN, &uiFont18);
  lv_obj_set_width(eBmsRuntime_, 284);
  lv_obj_set_style_text_align(eBmsRuntime_, LV_TEXT_ALIGN_RIGHT, 0);

  lv_obj_t* s = panelT(page, 0, 235, 486, 223, "Landstrom / Shelly");
  eShoreW_ = cellV(s, 16, 42, 226, 68, "Leistung", "-- W", TXT, &uiFont24);
  eShoreV_ = cellV(s, 252, 42, 218, 68, "Spannung", "-- V", TXT, &uiFont24);
  eShoreA_ = cellV(s, 16, 116, 226, 68, "Strom", "-- A", TXT, &uiFont24);
  eShoreCost_ = cellV(s, 252, 116, 218, 68, "Kosten heute", "-- EUR", AMBER, &uiFont20);
  eShoreDayKwh_ = mkLabel(s, "Heute: -- kWh", 16, 192, MUTED, &uiFont14);

  lv_obj_t* u = panelT(page, 498, 235, 486, 223, "Urlaubsmodus");
  urlaubCost_ = cellV(u, 16, 42, 276, 70, "Gesamtkosten", "-- EUR", AMBER, &lv_font_montserrat_32);
  urlaubPrice_ = cellV(u, 304, 42, 166, 70, "EUR/kWh", "--", TXT, &uiFont24);
  urlaubStart_ = mkLabel(u, "Start: --", 16, 118, MUTED, &uiFont14);
  mkAction(u, "Urlaub starten", 16, 142, 226, 42, nullptr, onResetTrip, this);
  mkAction(u, "Urlaub stoppen", 252, 142, 218, 42, nullptr, onStopTrip, this);
  urlaubState_ = mkLabel(u, "Laufender Urlaub", 16, 192, GREEN, &uiFont14);
}

void KnausUi::buildHistoryWide(lv_obj_t* page) {
  lv_obj_t* left = panelT(page, 0, 0, 700, 458, "Verlauf / SD-Protokoll");
  static const char* tabs[7] = {"Temperatur", "Wasser", "Solar", "Landstrom", "Batterie", "Druck", "CO2"};
  for (int i = 0; i < 7; ++i) {
    histTab_[i] = mkAction(left, tabs[i], 16 + i * 96, 42, 92, 44, nullptr, onHistTab, this);
    lv_obj_set_user_data(histTab_[i], (void*)(intptr_t)i);
    if (g_neuerLook) lv_obj_set_style_radius(histTab_[i], 24, 0);
  }
  histChart_ = lv_chart_create(left);
  lv_obj_set_pos(histChart_, 16, 96);
  lv_obj_set_size(histChart_, 668, 342);
  lv_obj_set_style_bg_color(histChart_, lv_color_hex(WELL), 0);
  lv_obj_set_style_bg_opa(histChart_, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(histChart_, lv_color_hex(LINE), 0);
  lv_obj_set_style_border_width(histChart_, 1, 0);
  lv_obj_set_style_radius(histChart_, g_neuerLook ? 18 : 10, 0);
  lv_obj_set_style_line_color(histChart_, lv_color_hex(PANEL2), LV_PART_MAIN);
  lv_obj_remove_flag(histChart_, LV_OBJ_FLAG_SCROLLABLE);
  lv_chart_set_type(histChart_, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(histChart_, 4, 6);
  if (g_neuerLook) {
    lv_obj_set_style_line_color(histChart_, lv_color_hex(LINE), LV_PART_MAIN);
    lv_obj_set_style_line_width(histChart_, 1, LV_PART_MAIN);
    lv_obj_set_style_line_opa(histChart_, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_line_width(histChart_, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(histChart_, 0, 0, LV_PART_INDICATOR);
  }
  histSeries_ = lv_chart_add_series(histChart_, lv_color_hex(AMBER), LV_CHART_AXIS_PRIMARY_Y);
  histSeries2_ = lv_chart_add_series(histChart_, lv_color_hex(BLUE), LV_CHART_AXIS_PRIMARY_Y);
  histEmptyLbl_ = mkLabel(left, "Noch keine Verlaufsdaten (SD/Logging)", 40, 250, MUTED, &uiFont16);
  showHistory(0);  // echte Daten laden (beim Boot ggf. leer, Refresh beim Seitenaufruf)
  lv_obj_t* right = panelT(page, 712, 0, 272, 458, "Auswertung");
  histPeriodBtn_[0] = mkAction(right, "Heute", 16, 42, 112, 44, nullptr, onHistPeriod, this);
  histPeriodBtn_[1] = mkAction(right, "7 Tage", 144, 42, 112, 44, nullptr, onHistPeriod, this);
  lv_obj_set_user_data(histPeriodBtn_[0], (void*)(intptr_t)1);
  lv_obj_set_user_data(histPeriodBtn_[1], (void*)(intptr_t)7);
  if (g_neuerLook) { lv_obj_set_style_radius(histPeriodBtn_[0], 24, 0); lv_obj_set_style_radius(histPeriodBtn_[1], 24, 0); }
  const char* names[8] = {"Innen 1 min/max", deviceAwningLabel() ? "Vorzelt min/max" : "Innen 2 min/max",
                                 "Aussen min/max", "Batterie min/max",
                                 "Solar", "Landstrom", "Wasser-Delta", "Luftdruck min/max"};
  const uint32_t cols[8] = {BLUE, BLUE, BLUE, GREEN, AMBER, AMBER, CYAN, CYAN};
  for (int i = 0; i < 8; ++i) {
    const int32_t y = 92 + i * 41;
    lv_obj_t* name = mkLabel(right, names[i], 16, y, MUTED, &uiFont14);
    if (i == 7) histPressLbl_ = name;
    histAgg_[i] = mkLabel(right, "--", 16, y + 19, cols[i], &uiFont18);
  }
  mkLabel(right, "Beim Oeffnen aktualisiert", 16, 428, MUTED, &uiFont14);
}


// ===================== Neue Ansichten nach den Vorlagen =====================
// Jede Ansicht ist eine Seite aus grossen Karten. Die Anzeigen (Beschriftungen, Fuellflaechen,
// Schaltflaechen) kommen aus der unsichtbaren Datenebene und werden hierher umgehaengt, damit
// update() unveraendert weiterschreibt.
static lv_obj_t* vKarte(lv_obj_t* p, int32_t x, int32_t y, int32_t w, int32_t h) {
  return mkBox(p, x, y, w, h, PANEL, 28, LINE);
}
static lv_obj_t* vDurchsichtig(lv_obj_t* p, int32_t x, int32_t y, int32_t w, int32_t h) {
  lv_obj_t* o = lv_obj_create(p);
  lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
// gestrichelte Linie (waagerecht oder senkrecht) aus kurzen Balken
static lv_obj_t* vStrich(lv_obj_t* p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t col) {
  const bool wr = (y1 == y2);
  const int32_t len = wr ? (x2 - x1) : (y2 - y1);
  const int32_t l1 = len > 0 ? len : 1;
  lv_obj_t* hold = mkBox(p, wr ? x1 : x1 - 1, wr ? y1 - 1 : y1, wr ? l1 : 3, wr ? 3 : l1, BG, 0, BG);
  lv_obj_set_style_bg_opa(hold, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(hold, 0, 0);
  lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE);
  for (int32_t d = 0; d + 8 <= len; d += 14) {
    lv_obj_t* k = wr ? mkBox(hold, d, 0, 8, 3, col, 0, col) : mkBox(hold, 0, d, 3, 8, col, 0, col);
    lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
  }
  return hold;
}
// Winkelanzeige: grosse Zahl mit Gradzeichen in einer Reihe
static lv_obj_t* vWinkel(lv_obj_t* karte, int32_t x, int32_t y, lv_obj_t** zahl) {
  lv_obj_t* z = vDurchsichtig(karte, x, y, 200, 60);
  lv_obj_set_flex_flow(z, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(z, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(z, 6, 0);
  *zahl = mkLabel(z, "--", 0, 0, TXT, &lv_font_montserrat_48);
  lv_obj_t* ring = mkBox(z, 0, 0, 16, 16, PANEL, 8, MUTED);   // Gradzeichen
  lv_obj_set_style_border_width(ring, 4, 0);
  lv_obj_set_style_margin_top(ring, 10, 0);
  return z;
}

void KnausUi::buildViewHome(lv_obj_t* page, bool pt) {
  const int32_t x0 = pt ? 16 : 0, pw = pt ? 568 : 984;
  // Die Statuszeile entfaellt: der Status steht oben in der Kopfzeile (Tipp darauf oeffnet ihn).
  // Der alte Kasten bleibt unsichtbar als Datenebene; nur 'Demo-Daten' zieht in den Energiestreifen um.
  lv_obj_add_flag(lv_obj_get_parent(homeStatusDot_), LV_OBJ_FLAG_HIDDEN);

  // Karte mit drei Formen
  heroW_ = pt ? 568 : 640; heroH_ = pt ? 372 : 368;
  lv_obj_t* hero = vKarte(page, x0, 0, heroW_, heroH_);
  struct Spalte { lv_obj_t* form; lv_obj_t* zahl; const char* titel; lv_obj_t* sub1; lv_obj_t* sub2; lv_event_cb_t cb; void* ud; };
  const Spalte sp[3] = {
    {lv_obj_get_parent(lv_obj_get_parent(batFill_)), bmsSoc_, "Batterie", bmsV_, bmsRuntime_, onHotspot, (void*)(intptr_t)ENERGY},
    {lv_obj_get_parent(lv_obj_get_parent(tankFillHome_)), fwLiters_, "Wasser", fwPct_, fwRange_, onHotspot, (void*)(intptr_t)WATER},
    {lv_obj_get_parent(lv_obj_get_parent(gasFillHome_)), gasKg_, "Gas", gasPctOv_, gasRangeOv_, onGasDetail, nullptr}};
  for (int i = 0; i < 3; ++i) {
    lv_obj_t* col = vDurchsichtig(hero, 0, 0, 100, 100);
    pressFeedback(col);
    lv_obj_add_flag(col, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(col, sp[i].ud);
    lv_obj_add_event_cb(col, sp[i].cb, LV_EVENT_CLICKED, this);
    lv_obj_t* in = vDurchsichtig(col, 0, 0, 180, 260);
    lv_obj_remove_flag(in, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_parent(sp[i].form, in);
    // feste Masse aus dem Stil lesen: lv_obj_get_width() kennt neue Objekte erst nach dem ersten Layout
    setBox(sp[i].form, (180 - lv_obj_get_style_width(sp[i].form, LV_PART_MAIN)) / 2,
           8 + 128 - lv_obj_get_style_height(sp[i].form, LV_PART_MAIN));
    lv_obj_set_parent(sp[i].zahl, in); setBox(sp[i].zahl, 0, 146, 180);
    lv_obj_set_style_text_align(sp[i].zahl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* tl = mkLabel(in, sp[i].titel, 0, 208, MUTED, &uiFont16);
    lv_obj_set_width(tl, 180); lv_obj_set_style_text_align(tl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* row = vDurchsichtig(in, 0, 232, 180, 26);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_parent(sp[i].sub1, row); lv_obj_set_style_text_font(sp[i].sub1, &uiFont16, 0);
    lv_obj_set_parent(sp[i].sub2, row); lv_obj_set_style_text_font(sp[i].sub2, &uiFont16, 0);
    heroTile_[i] = col; heroGrp_[i] = in;
  }
  layoutHero();

  // Wohnklima als Tabelle
  const int32_t kx = pt ? 16 : 656, ky = pt ? 384 : 0, kw = pt ? 568 : 328, kh = pt ? 312 : 368;
  lv_obj_t* kl = vKarte(page, kx, ky, kw, kh);
  pressFeedback(kl);
  lv_obj_add_flag(kl, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(kl, (void*)(intptr_t)200);
  lv_obj_add_event_cb(kl, onHotspot, LV_EVENT_CLICKED, this);
  mkIcon(kl, &icon_thermo, 19, 17, BLUE, 288);
  mkLabel(kl, "Wohnklima", 76, 18, TXT, &uiFont24);
  mkIcon(kl, &icon_chevron, kw - 44, 23, MUTED, 192);
  climBaseY_ = 64; climStep_ = pt ? 56 : 62;
  const char* namen[4] = {"Innen", deviceAwningLabel() ? "Vorzelt" : "Innen 2", "Au\xC3\x9F" "en", "Wetter"};
  lv_obj_t* werte[4] = {coInside_, coAwning_, coOutside_, nullptr};
  for (int i = 0; i < 4; ++i) {
    lv_obj_t* z = vDurchsichtig(kl, 0, climBaseY_ + i * climStep_, kw, 42);
    lv_obj_remove_flag(z, LV_OBJ_FLAG_CLICKABLE);
    mkBox(z, 24, 0, kw - 48, 1, LINE, 0, LINE);
    mkLabel(z, namen[i], 24, 11, MUTED, &uiFont16);
    lv_obj_t* v = werte[i];
    if (i == 3) { homeWetter_ = mkLabel(z, "--", 0, 0, TXT, &uiFont18); v = homeWetter_; }
    else lv_obj_set_parent(v, z);
    lv_obj_set_style_text_font(v, &uiFont20, 0);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    const int32_t vw = i == 3 ? 214 : 190;   // die Wettertendenz braucht mehr Platz als eine Temperatur
    setBox(v, kw - 24 - vw, 9, vw);
    climRow_[i] = z;
  }
  if (coInsideRh_) { lv_obj_set_parent(coInsideRh_, climRow_[0]); setBox(coInsideRh_, 96, 14); }
  if (coHoehe_) {
    lv_obj_set_parent(coHoehe_, kl); setBox(coHoehe_, 24, kh - 32, kw - 48);
    lv_obj_set_style_text_align(coHoehe_, LV_TEXT_ALIGN_LEFT, 0);
  }
  // Neben der Ueberschrift ist nur in der breiten Karte Platz (vor dem Pfeil), sonst unten rechts.
  homeAc_ = mkAction(kl, "Klima", pt ? kw - 164 : kw - 120, pt ? 10 : kh - 56, 108, 44, nullptr, onAcOpen, this);
  lv_obj_add_flag(homeAc_, LV_OBJ_FLAG_HIDDEN);   // erst bei "Senden" und angelerntem Befehl
  // Quer steht CO2 ueber der Hoehe, damit es den Knopf nicht beruehrt.
  homeCo2_ = mkLabel(kl, "", pt ? kw - 24 - 150 : 24, pt ? kh - 32 : kh - 56, MUTED, &uiFont16);
  lv_obj_set_width(homeCo2_, 150);
  lv_obj_set_style_text_align(homeCo2_, pt ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
  layoutClimate();

  // Energie als Streifen
  const int32_t ey = pt ? 708 : 380, eh = pt ? 84 : 78;
  if (pt) mkAction(page, "Abfahrt", x0, 804, pw, 56, nullptr, onChecklistOpen, this);
  lv_obj_t* en = vKarte(page, x0, ey, pw, eh);
  pressFeedback(en);
  lv_obj_add_flag(en, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(en, (void*)(intptr_t)ENERGY);
  lv_obj_add_event_cb(en, onHotspot, LV_EVENT_CLICKED, this);
  homeCons_ = mkLabel(en, "-- W", 0, 0, TXT, &uiFont24);
  struct Zelle { lv_obj_t* wert; const char* kopf; };
  const Zelle ze[4] = {{solW_, "Solar"}, {homeCons_, "Verbrauch"}, {shoreW_, "Landstrom"}, {bmsA_, "Batteriestrom"}};
  const int32_t cwid = pw / 4;
  for (int i = 0; i < 4; ++i) {
    lv_obj_set_parent(ze[i].wert, en);
    lv_obj_set_style_text_font(ze[i].wert, &uiFont24, 0);
    lv_obj_set_style_text_align(ze[i].wert, LV_TEXT_ALIGN_CENTER, 0);
    setBox(ze[i].wert, i * cwid, pt ? 14 : 12, cwid);
    lv_obj_t* kopf = mkLabel(en, ze[i].kopf, i * cwid, pt ? 50 : 46, MUTED, &uiFont14);
    lv_obj_set_width(kopf, cwid); lv_obj_set_style_text_align(kopf, LV_TEXT_ALIGN_CENTER, 0);
    homeStripCell_[i][0] = ze[i].wert; homeStripCell_[i][1] = kopf;
  }
  homeStripW_ = pw;
  if (homeFooter_) {   // Demo-/Live-Hinweis
    if (!pt) {   // Querformat: ganz unten rechts am Displayrand, neben der Navigationspille
      lv_obj_set_parent(homeFooter_, lv_obj_get_parent(page));
      setBox(homeFooter_, 1024 - 14 - 190, 600 - 14 - 17, 190);
    } else {     // Hochformat: klein oben rechts im Energiestreifen
      lv_obj_set_parent(homeFooter_, en);
      setBox(homeFooter_, pw - 16 - 190, 2, 190);
    }
    lv_obj_set_style_text_align(homeFooter_, LV_TEXT_ALIGN_RIGHT, 0);
  }
}

void KnausUi::buildViewLevel(lv_obj_t* page, bool pt) {
  const int32_t cw = pt ? 568 : 484, ch = 300, pw = pt ? 568 : 984;
  lv_obj_t* a = vKarte(page, pt ? 16 : 0, pt ? 8 : 0, cw, ch);
  lv_obj_t* b = vKarte(page, pt ? 16 : 500, pt ? 320 : 0, cw, ch);
  mkLabel(a, "L\xC3\xA4ngs", 24, 20, MUTED, &uiFont16);
  mkLabel(b, "Quer", 24, 20, MUTED, &uiFont16);
  lv_obj_t* karten[2] = {a, b};
  for (lv_obj_t* c : karten) mkBox(c, 24, 154, cw - 48, 3, LINE2, 0, LINE2);   // Boden

  // Laengs: Seitenansicht mit Deichsel rechts, dreht sich um die Achse
  lvlRotP_ = vDurchsichtig(a, (cw - 250) / 2, 56, 250, 104);
  lv_obj_set_style_transform_pivot_x(lvlRotP_, 98, 0);
  lv_obj_set_style_transform_pivot_y(lvlRotP_, 79, 0);
  lvlBodyP_ = mkBox(lvlRotP_, 10, 14, 180, 66, PANEL2, 24, LINE2);
  lv_obj_set_style_border_width(lvlBodyP_, 3, 0);
  mkBox(lvlRotP_, 122, 28, 52, 26, PRESSED, 10, PRESSED);
  mkBox(lvlRotP_, 190, 52, 48, 6, LINE2, 3, LINE2);
  mkBox(lvlRotP_, 232, 52, 6, 46, LINE2, 3, LINE2);
  mkBox(lvlRotP_, 79, 60, 38, 38, WELL, 19, LINE2);
  vWinkel(a, 24, 182, &lvlAngP_);
  lvlCapP_ = mkLabel(a, "--", 24, 248, MUTED, &uiFont16);

  // Quer: Ansicht von hinten
  lvlRotR_ = vDurchsichtig(b, (cw - 200) / 2, 56, 200, 104);
  lv_obj_set_style_transform_pivot_x(lvlRotR_, 100, 0);
  lv_obj_set_style_transform_pivot_y(lvlRotR_, 98, 0);
  lvlBodyR_ = mkBox(lvlRotR_, 24, 8, 152, 84, PANEL2, 26, LINE2);
  lv_obj_set_style_border_width(lvlBodyR_, 3, 0);
  mkBox(lvlRotR_, 58, 22, 84, 34, PRESSED, 10, PRESSED);
  mkBox(lvlRotR_, 10, 62, 36, 36, WELL, 18, LINE2);
  mkBox(lvlRotR_, 154, 62, 36, 36, WELL, 18, LINE2);
  vWinkel(b, 24, 182, &lvlAngR_);
  lvlCapR_ = mkLabel(b, "--", 24, 248, MUTED, &uiFont16);

  // Leiste unten: Hinweis und Knoepfe
  const int32_t by = pt ? 632 : 316, bh = pt ? 220 : 142;
  lv_obj_t* bar = vKarte(page, pt ? 16 : 0, by, pw, bh);
  lvlHint_ = mkLabel(bar, "--", 24, 18, TXT, &uiFont18);
  lv_obj_set_width(lvlHint_, pw - 48);
  lv_label_set_long_mode(lvlHint_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_t* nullp = mkAction(bar, "Nullpunkt setzen", 24, pt ? 100 : 76, pt ? 262 : 300, 54, nullptr, onZeroLevel);
  lv_obj_set_style_bg_color(nullp, lv_color_hex(BLUE), 0);
  mkAction(bar, "Einrichten", pt ? 298 : 336, pt ? 100 : 76, pt ? 246 : 260, 54, nullptr, onLevelSetupOpen, this);
  if (lvlDimLbl_) { lv_obj_set_parent(lvlDimLbl_, bar); lv_obj_set_pos(lvlDimLbl_, pt ? 24 : 620, pt ? 170 : 92); }
}

void KnausUi::buildViewWater(lv_obj_t* page, bool pt) {
  const int32_t cw = pt ? 568 : 484, ch = pt ? 380 : 360;
  waterCardW_ = cw; waterFullW_ = pt ? cw : 984;
  const int32_t wx = pt ? 16 : 0, wy = pt ? 8 : 0, gx = pt ? 16 : 500, gy = pt ? 8 + ch + 12 : 0;
  // Gas-Zeiger vor dem Umhaengen holen
  lv_obj_t* gasBtn = lv_obj_get_child(gasPanel_, 12);
  // Wasserkarte (Kinder: 0 Titel, 1 Stutzen, 2 Tank, 3 Liter, 4 Prozent, 5 "Reichweite", 6 Wert)
  lv_obj_set_parent(waterPanel_, page); setBox(waterPanel_, wx, wy, cw, ch);
  auto W = [&](int i) { return lv_obj_get_child(waterPanel_, i); };
  const int32_t th = ch - 70 - 28;
  setBox(W(0), 24, 20);  setBox(W(1), 64, 58);  setBox(W(2), 28, 70, 116, th);
  setBox(W(3), 176, 64); setBox(W(4), 176, 128); setBox(W(5), 176, 184); setBox(W(6), 176, 206);
  lv_obj_set_style_text_font(W(3), &lv_font_montserrat_48, 0);
  for (int i = 1; i <= 3; ++i) setBox(lv_obj_get_child(W(2), i), 114 - 18, (th - 2) * i / 4 - 1);   // Pegelstriche
  // Gaskarte (Kinder: 0 Titel, 1 Kragen, 2 Hals, 3 Flasche, 4 kg, 5 Prozent, 6 "Reichweite", 7 Wert,
  // 8 Verbrauch, 9 Hinweis, 10 Quelle, 11 Warnung, 12 Knopf)
  lv_obj_set_parent(gasPanel_, page); setBox(gasPanel_, gx, gy, cw, ch);
  auto G = [&](int i) { return lv_obj_get_child(gasPanel_, i); };
  setBox(G(0), 24, 20);  setBox(G(1), 66, 58);  setBox(G(2), 74, 68);  setBox(G(3), 28, 94, 116, ch - 94 - 28);
  setBox(G(4), 176, 64); setBox(G(5), 176, 128); setBox(G(6), 176, 184); setBox(G(7), 176, 206);
  setBox(G(8), 176, 244); setBox(G(9), 176, 264);
  lv_obj_set_style_text_font(G(4), &lv_font_montserrat_48, 0);
  setBox(G(10), cw - 24 - 180, 22, 180); lv_obj_set_style_text_align(G(10), LV_TEXT_ALIGN_RIGHT, 0);
  setBox(G(11), 176, 288, cw - 176 - 24);
  // Leiste unten
  const int32_t by = pt ? 8 + ch + 12 + ch + 12 : ch + 16, bh = pt ? 84 : 82;
  lv_obj_t* bar = vKarte(page, pt ? 16 : 0, by, pt ? 568 : 984, bh);
  lv_obj_t* rb = lv_obj_get_parent(lv_obj_get_parent(wCalDist_));
  lv_obj_t* kal = lv_obj_get_child(rb, (int32_t)lv_obj_get_child_count(rb) - 1);
  lv_obj_set_parent(kal, bar); setBox(kal, 20, 14, pt ? 258 : 300, 54);
  lv_obj_set_parent(gasBtn, bar); setBox(gasBtn, pt ? 290 : 332, 14, pt ? 258 : 300, 54);
  if (!pt && wConsumedToday_) {
    mkLabel(bar, "Heute verbraucht", 680, 14, MUTED, &uiFont14);
    lv_obj_set_parent(wConsumedToday_, bar);
    lv_obj_set_style_text_font(wConsumedToday_, &uiFont24, 0);
    lv_obj_set_pos(wConsumedToday_, 680, 38);
  }
}

void KnausUi::buildViewEnergy(lv_obj_t* page, bool pt) {
  const int32_t fw = pt ? 568 : 596, fh = pt ? 340 : 330;
  lv_obj_t* flow = vKarte(page, pt ? 16 : 0, pt ? 8 : 0, fw, fh);
  mkLabel(flow, "Energiefluss", 24, 20, MUTED, &uiFont16);
  const int32_t cy = pt ? 120 : 112, cxs = pt ? 84 : 90, cxb = fw / 2, cxv = fw - cxs;
  auto kreis = [&](int32_t cx, int32_t y, int32_t d, uint32_t col, const char* cap, lv_obj_t* val, const lv_font_t* f) {
    lv_obj_t* c = mkBox(flow, cx - d / 2, y - d / 2, d, d, WELL, d / 2, col);
    lv_obj_set_style_border_width(c, 3, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* l = mkLabel(c, cap, 0, 14, MUTED, &uiFont14);
    lv_obj_set_width(l, d - 6);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    if (val) {
      lv_obj_set_parent(val, c);
      lv_obj_set_style_text_font(val, f, 0);
      lv_obj_align(val, LV_ALIGN_CENTER, 0, 12);
    }
    return c;
  };
  eLineSolar_ = vStrich(flow, cxs + 62, cy, cxb - 68, cy, DIM);
  vStrich(flow, cxb + 68, cy, cxv - 62, cy, DIM);
  eLineShore_ = vStrich(flow, cxb, cy + 66, cxb, cy + 88, DIM);
  flowCons_ = mkLabel(flow, "-- W", 0, 0, TXT, &uiFont20);
  eNodeSolar_ = kreis(cxs, cy, 112, AMBER, "Solar", eSolW_, &uiFont20);
  kreis(cxb, cy, 124, GREEN, "Batterie", eBmsSoc_, &lv_font_montserrat_32);
  kreis(cxv, cy, 112, LINE2, "Verbrauch", flowCons_, &uiFont20);
  eNodeShore_ = kreis(cxb, cy + 140, 100, BLUE, "Landstrom", eShoreW_, &uiFont18);
  lv_obj_add_flag(eNodeShore_, LV_OBJ_FLAG_CLICKABLE);   // Antippen: Auslastung und Absicherung
  lv_obj_add_event_cb(eNodeShore_, onShoreOpen, LV_EVENT_CLICKED, this);
  if (eBmsRuntime_) { lv_obj_set_parent(eBmsRuntime_, flow); setBox(eBmsRuntime_, fw - 24 - 284, 20); }
  eLadeModus_ = mkLabel(flow, "", 24, fh - 74, MUTED, &uiFont14);
  lv_obj_set_width(eLadeModus_, cxb - 90);
  lv_label_set_long_mode(eLadeModus_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_add_flag(eLadeModus_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(eLadeModus_, 12);
  lv_obj_add_event_cb(eLadeModus_, onLadeOpen, LV_EVENT_CLICKED, this);

  // Werte
  const int32_t vx = pt ? 16 : 612, vy = pt ? 360 : 0, vw = pt ? 568 : 372, vh = pt ? 300 : 330;
  lv_obj_t* vk = vKarte(page, vx, vy, vw, vh);
  mkLabel(vk, "Werte", 24, 20, MUTED, &uiFont16);
  struct Z { const char* name; lv_obj_t* val; Module mod; };
  const Z zeilen[7] = {{"Batterie Spannung", eBmsV_, Module::Bms}, {"Batterie Strom", eBmsA_, Module::Bms},
                       {"Batterie Leistung", eBmsW_, Module::Bms}, {"Solar Ladestrom", eSolA_, Module::Victron},
                       {"Landstrom Spannung", eShoreV_, Module::Shore}, {"Landstrom Strom", eShoreA_, Module::Shore},
                       {"Kosten heute", eShoreCost_, Module::Shore}};
  const int32_t step = pt ? 34 : 38;
  eRowStep_ = step;
  for (int i = 0; i < 7; ++i) {
    const int32_t y = 58 + i * step;
    eRow_[i].sep = mkBox(vk, 24, y - 6, vw - 48, 1, LINE, 0, LINE);
    eRow_[i].name = mkLabel(vk, zeilen[i].name, 24, y, MUTED, &uiFont16);
    eRow_[i].val = zeilen[i].val;
    eRow_[i].mod = (uint8_t)zeilen[i].mod;
    if (!i) lv_obj_add_flag(eRow_[i].sep, LV_OBJ_FLAG_HIDDEN);
    if (zeilen[i].val) {
      lv_obj_set_parent(zeilen[i].val, vk);
      lv_obj_set_style_text_font(zeilen[i].val, &uiFont18, 0);
      lv_obj_set_style_text_align(zeilen[i].val, LV_TEXT_ALIGN_RIGHT, 0);
      setBox(zeilen[i].val, vw - 24 - 170, y - 1, 170);
    }
  }

  // Streifen unten: Preis, Landstrom heute, Urlaubsmodus
  const int32_t sy = pt ? 672 : 346, sh = pt ? 200 : 112, sw = pt ? 568 : 984;
  lv_obj_t* st = vKarte(page, pt ? 16 : 0, sy, sw, sh);
  mkLabel(st, "Strompreis", 24, 18, MUTED, &uiFont14);
  if (urlaubPrice_) { lv_obj_set_parent(urlaubPrice_, st); lv_obj_set_style_text_font(urlaubPrice_, &uiFont24, 0); lv_obj_set_pos(urlaubPrice_, 24, 42); }
  mkLabel(st, "EUR/kWh", 100, 52, MUTED, &uiFont14);
  const int32_t kx = pt ? 24 : 330, ky = pt ? 86 : 18;
  eShoreDayName_ = mkLabel(st, "Landstrom heute", kx, ky, MUTED, &uiFont14);
  if (eShoreDayKwh_) { lv_obj_set_parent(eShoreDayKwh_, st); lv_obj_set_style_text_font(eShoreDayKwh_, &uiFont20, 0); lv_obj_set_pos(eShoreDayKwh_, kx, ky + 24); }
  mkAction(st, "Urlaubsmodus", pt ? 24 : sw - 24 - 260, pt ? 138 : 28, pt ? sw - 48 : 260, 56, nullptr, onVacationOpen, this);
}

void KnausUi::buildViewHistory(lv_obj_t* page, bool pt) {
  const int32_t pw = pt ? 568 : 984, x0 = pt ? 16 : 0;
  for (int i = 0; i < 7; ++i) {
    lv_obj_set_parent(histTab_[i], page);
    if (pt) setBox(histTab_[i], x0 + i * 81, 0, 78, 44); else setBox(histTab_[i], i * 104, 0, 100, 44);
    if (pt) lv_obj_set_style_text_font(lv_obj_get_child(histTab_[i], 0), &uiFont14, 0);   // sechs Reiter auf 568 px
  }
  for (int k = 0; k < 2; ++k) {
    lv_obj_set_parent(histPeriodBtn_[k], page);
    if (pt) setBox(histPeriodBtn_[k], x0 + k * 148, 52, 140, 44); else setBox(histPeriodBtn_[k], 744 + k * 124, 0, 116, 44);
  }
  const int32_t cy = pt ? 104 : 56, chh = pt ? 420 : 270;
  lv_obj_t* ck = vKarte(page, x0, cy, pw, chh);
  lv_obj_set_parent(histChart_, ck);
  setBox(histChart_, 16, 16, pw - 32, chh - 32);
  lv_obj_set_style_bg_opa(histChart_, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(histChart_, 0, 0);
  lv_obj_set_parent(histEmptyLbl_, ck); setBox(histEmptyLbl_, 40, chh / 2 - 12);
  // Kennzahlen
  const int32_t sy = pt ? 536 : 338, sh = pt ? 276 : 120;
  lv_obj_t* sk = vKarte(page, x0, sy, pw, sh);
  const char* names[8] = {"Innen 1 min/max", deviceAwningLabel() ? "Vorzelt min/max" : "Innen 2 min/max",
                          "Aussen min/max", "Batterie min/max", "Solar", "Landstrom", "Wasser-Delta", "Luftdruck min/max"};
  const int cols = pt ? 2 : 4;
  const int32_t cwid = (pw - 48) / cols, rowh = pt ? 64 : 52;
  for (int i = 0; i < 8; ++i) {
    const int32_t x = 24 + (i % cols) * cwid, y = 14 + (i / cols) * rowh;
    lv_obj_t* name = mkLabel(sk, names[i], x, y, MUTED, &uiFont14);
    if (i == 7) histPressLbl_ = name;
    lv_obj_set_parent(histAgg_[i], sk); setBox(histAgg_[i], x, y + 20);
  }
}

// ---- Dialoge: Ausrichten einrichten, Urlaubsmodus ----
void KnausUi::onLevelSetupOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openLevelSetupModal(); }
void KnausUi::onLvlSetupMass(lv_event_t* e) {
  lv_async_call([](void* p) { auto* k = static_cast<KnausUi*>(p); k->closeModal(); k->openLevelCalModal(); }, lv_event_get_user_data(e));
}
void KnausUi::onLvlSetupLern(lv_event_t* e) {
  lv_async_call([](void* p) { auto* k = static_cast<KnausUi*>(p); k->closeModal(); k->openLernModal(); }, lv_event_get_user_data(e));
}
void KnausUi::openLevelSetupModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t pw = g_hochkant ? 520 : 560, ph = 260;
  lv_obj_t* p = mkBox(modal_, ((g_hochkant ? 600 : 1024) - pw) / 2, 120, pw, ph, PANEL, 28, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Einrichten", 24, 18, TXT, &uiFont20);
  mkAction(p, "X", pw - 72, 8, 48, 48, nullptr, onCloseModal, this);
  mkAction(p, "Fahrzeugma\xC3\x9F" "e eingeben", 24, 84, pw - 48, 54, nullptr, onLvlSetupMass, this);
  mkAction(p, "Einbaulage einlernen", 24, 152, pw - 48, 54, nullptr, onLvlSetupLern, this);
}

void KnausUi::onVacationOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openVacationModal(); }
void KnausUi::openVacationModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t pw = g_hochkant ? 540 : 700, ph = 392;
  lv_obj_t* p = mkBox(modal_, ((g_hochkant ? 600 : 1024) - pw) / 2, 100, pw, ph, PANEL, 28, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Urlaubsmodus", 24, 18, TXT, &uiFont20);
  mkAction(p, "X", pw - 72, 8, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "Gesamtkosten", 24, 76, MUTED, &uiFont14);
  lv_obj_t* teile[3] = {urlaubCost_, urlaubStart_, urlaubState_};
  for (int i = 0; i < 3; ++i) if (teile[i]) { vacHome_[i] = lv_obj_get_parent(teile[i]); lv_obj_set_parent(teile[i], p); }
  if (urlaubCost_) { lv_obj_set_style_text_font(urlaubCost_, &lv_font_montserrat_32, 0); lv_obj_set_pos(urlaubCost_, 24, 98); }
  // Verbrauch seit Reisebeginn: Strom, Wasser, Gas nebeneinander
  const int32_t cw = (pw - 48) / 3;
  static const char* const kopf[3] = {"Strom", "Wasser", "Gas"};
  lv_obj_t** const wert[3] = {&vacKwh_, &vacWater_, &vacGas_};
  for (int i = 0; i < 3; ++i) {
    mkLabel(p, kopf[i], 24 + i * cw, 150, MUTED, &uiFont14);
    *wert[i] = mkLabel(p, "--", 24 + i * cw, 172, TXT, &uiFont20);
  }
  if (urlaubStart_) lv_obj_set_pos(urlaubStart_, 24, 216);
  if (urlaubState_) lv_obj_set_pos(urlaubState_, 24, 242);
  vacOpen_ = true;
  const int32_t bw = (pw - 64) / 2;
  mkAction(p, "Urlaub starten", 24, 286, bw, 54, nullptr, onResetTrip, this);
  mkAction(p, "Urlaub stoppen", 40 + bw, 286, bw, 54, nullptr, onStopTrip, this);
}

void KnausUi::buildSettings(lv_obj_t* page) {
  // Aufgeraeumt wie auf dem Handy: eine Einstiegsliste, jede Zeile oeffnet eine
  // Unterseite mit hoechstens fuenf Eintraegen; "< Zurueck" fuehrt zur Liste.
  static const char* titles[kSetCats] = {"Helligkeit und Abdunkeln", "Sprache und Ausrichtung", "Sensoren und Klima",
                                         "Zubeh\xC3\xB6r und Zuordnung", "WLAN und Handy", "Energie und Laden",
                                         "Ger\xC3\xA4t und Diagnose", "Wartung"};
  setHub_ = panelT(page, 101, 8, 644, 503, nullptr);
  if (g_neuerLook) {
    // Einstiegsliste als grosse Kacheln: Symbol, Titel, Zustand. Quer 2 x 4, hochkant eine Spalte.
    const bool pt = portrait_;
    static const lv_image_dsc_t* const sym[kSetCats] = {&icon_sun, &icon_display, &icon_thermo, &icon_bluetooth,
                                                       &icon_wifi, &icon_bolt, &icon_cpu, &icon_refresh};
    static const uint32_t fb[kSetCats] = {AMBER, BLUE, GREEN, BLUE, CYAN, GREEN, MUTED, AMBER};
    lv_obj_set_style_bg_opa(setHub_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(setHub_, 0, 0);
    lv_obj_set_style_pad_all(setHub_, 0, 0);
    setBox(setHub_, pt ? 16 : 0, 0, pt ? 568 : 984, pt ? 884 : 458);
    const int32_t kw = pt ? 568 : 486, kh = pt ? 100 : 104, gx = 12, gy = pt ? 12 : 10;
    for (int i = 0; i < kSetCats; ++i) {
      const int32_t x = pt ? 0 : (i % 2) * (kw + gx), y = (pt ? i : i / 2) * (kh + gy);
      lv_obj_t* row = mkBox(setHub_, x, y, kw, kh, PANEL, 24, LINE);
      pressFeedback(row);
      lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_user_data(row, (void*)(intptr_t)i);
      lv_obj_add_event_cb(row, onSettingsCat, LV_EVENT_CLICKED, this);
      lv_obj_t* kachel = mkBox(row, 18, (kh - 60) / 2, 60, 60, WELL, 18, WELL);
      lv_obj_remove_flag(kachel, LV_OBJ_FLAG_CLICKABLE);
      mkIcon(kachel, sym[i], 14, 14, fb[i], 288);
      mkLabel(row, titles[i], 96, (kh - 62) / 2, TXT, &uiFont20);
      hubSt_[i] = mkLabel(row, "", 96, (kh - 62) / 2 + 36, MUTED, &uiFont14);
      lv_obj_set_width(hubSt_[i], kw - 96 - 52);
      lv_label_set_long_mode(hubSt_[i], LV_LABEL_LONG_MODE_DOTS);
      mkIcon(row, &icon_chevron, kw - 42, (kh - 28) / 2, MUTED, 192);
    }
  } else
  {
  for (int i = 0; i < kSetCats; ++i) {
    lv_obj_t* row = mkBox(setHub_, 12, 8 + i * 61, 620, 54, PANEL2, 14, LINE);
    pressFeedback(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(row, (void*)(intptr_t)i);
    lv_obj_add_event_cb(row, onSettingsCat, LV_EVENT_CLICKED, this);
    mkLabel(row, titles[i], 18, 14, TXT, &uiFont18);
    hubSt_[i] = mkLabel(row, "", 270, 18, MUTED, &uiFont14);
    lv_obj_set_width(hubSt_[i], 290);
    lv_obj_set_style_text_align(hubSt_[i], LV_TEXT_ALIGN_RIGHT, 0);
    mkIcon(row, &icon_chevron, 620 - 40, 15, MUTED, 192);
  }
  }
  // ---------- Unterseiten im neuen Look ----------
  // Jede Unterseite: Kopf mit rundem Zurueck-Knopf, Symbolkachel und Titel, darunter Karten.
  // Hochkant stehen Bedienelemente unter dem Titel (eine Spalte, wird gewischt); quer sitzen sie
  // rechts in derselben Zeile, damit alles ohne Scrollen auf die Flaeche passt.
  const bool pt = portrait_;
  const int32_t W = pt ? 568 : 984, IN = 20, CW = W - 2 * IN, BH = 56;
  static const lv_image_dsc_t* const usym[kSetCats] = {&icon_sun, &icon_display, &icon_thermo, &icon_bluetooth,
                                                      &icon_wifi, &icon_bolt, &icon_cpu, &icon_refresh};
  static const uint32_t ufb[kSetCats] = {AMBER, BLUE, GREEN, BLUE, CYAN, GREEN, MUTED, AMBER};
  int32_t cy[kSetCats];
  for (int i = 0; i < kSetCats; ++i) {
    cy[i] = pt ? 76 : 70;
    lv_obj_t* c = mkBox(page, pt ? 16 : 0, 0, W, 458, BG, 0, BG);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    setCat_[i] = c;
    lv_obj_t* zur = mkAction(c, "", 0, 0, BH, BH, nullptr, onSettingsBack, this);
    lv_obj_set_style_radius(zur, BH / 2, 0);
    if (lv_obj_t* zl = lv_obj_get_child(zur, 0)) {
      lv_label_set_text_static(zl, "<");
      lv_obj_set_style_text_font(zl, &lv_font_montserrat_32, 0);
    }
    lv_obj_t* tile = mkBox(c, BH + 14, 0, BH, BH, PANEL, 18, LINE);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    mkIcon(tile, usym[i], 12, 12, ufb[i], 288);
    if (i == kSetGeraet) {   // versteckt: siebenmal auf das Symbol tippen oeffnet den Testmodus
      lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(tile, onTestTipp, LV_EVENT_CLICKED, this);
    }
    mkLabel(c, titles[i], 2 * BH + 28, 13, TXT, &uiFont24);
  }
  const int32_t ky = pt ? 0 : 7;     // in den niedrigen Querformat-Karten sitzt der Kopf etwas tiefer
  const int32_t RH = pt ? 156 : 88;  // Karte mit Titel, Hinweis und Knoepfen
  const int32_t GAP = pt ? 14 : 10;
  auto karte = [&](int cat, int32_t h, uint32_t col = PANEL, uint32_t rand = LINE) {
    lv_obj_t* k = mkBox(setCat_[cat], 0, cy[cat], W, h, col, 20, rand);
    lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
    cy[cat] += h + GAP;
    return k;
  };
  auto kopf = [&](lv_obj_t* k, const char* t, const char* hint, uint32_t hc = MUTED, int32_t dy = -1) -> lv_obj_t* {
    if (dy < 0) dy = ky;
    mkLabel(k, t, IN, 16 + dy, TXT, &uiFont18);
    return hint ? mkLabel(k, hint, IN, 44 + dy, hc, &uiFont14) : nullptr;
  };
  auto knopfB = [&](int n) -> int32_t {
    const int32_t w = (CW - (n - 1) * 12) / n;
    return (!pt && w > 300) ? 300 : w;
  };
  // Knopf idx von n: hochkant unter dem Text ueber die Kartenbreite, quer rechts in der Zeile.
  auto knopf = [&](lv_obj_t* k, const char* txt, int idx, int n, lv_event_cb_t cb) -> lv_obj_t* {
    const int32_t w = pt ? knopfB(n) : (n == 1 ? 280 : (n == 2 ? 200 : 150));
    const int32_t x = pt ? IN + idx * (w + 12) : W - IN - (n * w + (n - 1) * 12) + idx * (w + 12);
    return mkAction(k, txt, x, pt ? 80 : 16, w, BH, nullptr, cb, this);
  };
  auto drop = [&](lv_obj_t* k, int32_t x, int32_t y, int32_t w, const char* o, uint16_t sel, lv_event_cb_t cb) {
    lv_obj_t* d = mkDrop(k, x, y, w, o, sel, cb, this);
    lv_obj_set_height(d, BH);
    return d;
  };

  // ---------- Unterseite 0: Helligkeit und Abdunkeln ----------
  {
    brightnessPct_ = deviceLoadBrightness();
    autoDimOn_ = deviceLoadAutoDimOn();
    dimStartMin_ = deviceLoadAutoDimStart();
    dimEndMin_ = deviceLoadAutoDimEnd();
    dimNightPct_ = deviceLoadAutoDimNightPct();
    lv_obj_t* k = karte(0, pt ? 104 : 88);
    if (pt) kopf(k, "Helligkeit", nullptr); else mkLabel(k, "Helligkeit", IN, 33, TXT, &uiFont18);
    brightnessSlider_ = lv_slider_create(k);
    lv_obj_set_pos(brightnessSlider_, pt ? IN + 10 : 270, pt ? 64 : 36);
    lv_obj_set_size(brightnessSlider_, pt ? CW - 20 : W - IN - 280, 16);
    lv_slider_set_range(brightnessSlider_, 6, 100);
    lv_slider_set_value(brightnessSlider_, brightnessPct_, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(brightnessSlider_, lv_color_hex(PANEL2), LV_PART_MAIN);
    lv_obj_set_style_bg_color(brightnessSlider_, lv_color_hex(BLUE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(brightnessSlider_, lv_color_hex(0xffffff), LV_PART_KNOB);
    lv_obj_set_style_pad_all(brightnessSlider_, 10, LV_PART_KNOB);   // groesserer Griff, leichter zu treffen
    lv_obj_add_event_cb(brightnessSlider_, onBrightness, LV_EVENT_VALUE_CHANGED, this);
    lv_obj_add_event_cb(brightnessSlider_, onBrightness, LV_EVENT_RELEASED, this);
    // Automatisch abdunkeln: feste Zeiten oder Sonnenstand
    dimSun_ = deviceLoadDimSun();
    dimOrt_ = deviceLoadDimOrt(); if (dimOrt_ < 0 || dimOrt_ >= sonnenstand::kOrtAnzahl) dimOrt_ = 1;
    dimOff_ = deviceLoadDimOffset(); if (dimOff_ < 0) dimOff_ = 0; if (dimOff_ > 60) dimOff_ = 60;
    dimOff_ = (dimOff_ / 15) * 15;
    k = karte(0, pt ? 340 : 180);
    autoDimHint_ = kopf(k, "Automatisch abdunkeln", "Dimmt im Zeitfenster auf die Nacht-Helligkeit", MUTED, 0);
    if (autoDimHint_) {   // lange Hinweise werden gekuerzt, damit sie nie unter den Schalter laufen
      lv_obj_set_size(autoDimHint_, pt ? W - IN - 46 - 2 * IN : 370, 18);
      lv_label_set_long_mode(autoDimHint_, LV_LABEL_LONG_MODE_DOTS);
    }
    autoDimSwitch_ = mkSwitch(k, pt ? W - IN - 46 : 400, 20, autoDimOn_);
    lv_obj_add_flag(autoDimSwitch_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(autoDimSwitch_, 16);
    lv_obj_add_event_cb(autoDimSwitch_, onToggleAutoDim, LV_EVENT_CLICKED, this);
    const int32_t mw = pt ? knopfB(2) : 200;
    const int32_t mx = pt ? IN : W - IN - (2 * mw + 12), my = pt ? 80 : 10;
    dimModeBtn_[0] = mkAction(k, "Feste Zeiten", mx, my, mw, BH, nullptr, onDimMode, this);
    lv_obj_set_user_data(dimModeBtn_[0], (void*)(intptr_t)0);
    dimModeBtn_[1] = mkAction(k, "Sonnenstand", mx + mw + 12, my, mw, BH, nullptr, onDimMode, this);
    lv_obj_set_user_data(dimModeBtn_[1], (void*)(intptr_t)1);
    // 30-Minuten-Raster fuer Start/Ende (48 Eintraege).
    static char timeOpts[48 * 7] = "";
    if (!timeOpts[0]) {
      char* p = timeOpts;
      for (int m = 0; m < 24 * 60; m += 30)
        p += snprintf(p, 7, "%02d:%02d%s", m / 60, m % 60, m < 23 * 60 + 30 ? "\n" : "");
    }
    // Ortsliste (Gegenden statt Koordinaten), Namen aus sonnenstand::kOrte.
    static char ortOpts[sonnenstand::kOrtAnzahl * 28] = "";
    if (!ortOpts[0]) {
      char* q = ortOpts;
      for (int i = 0; i < sonnenstand::kOrtAnzahl; ++i)
        q += snprintf(q, 28, "%s%s", tr(sonnenstand::kOrte[i].name), i + 1 < sonnenstand::kOrtAnzahl ? "\n" : "");
    }
    // Hochkant zwei Spalten in zwei Zeilen; quer eine Zeile ueber die ganze Karte.
    // Die Nacht-Helligkeit steht immer an derselben Stelle (hochkant unten rechts, quer ganz links).
    const int32_t cwid = (CW - 12) / 2, c0 = IN, c1 = IN + cwid + 12;
    const int32_t sx = pt ? c0 : IN + 232, sy = pt ? 176 : 106, ex = pt ? c1 : IN + 464;
    const int32_t ox = sx, ow = pt ? CW : 464;
    const int32_t vx = pt ? c0 : IN + 708, vy = pt ? 268 : 106;
    const int32_t nx = pt ? c1 : IN, ny = pt ? 268 : 106, fw = pt ? cwid : 220;
    dimFestObj_[0] = mkLabel(k, "Startzeit", sx, sy - 22, MUTED, &uiFont14);
    dimStartDrop_ = dimFestObj_[1] = drop(k, sx, sy, fw, timeOpts, dimStartMin_ / 30, onAutoDimTime);
    dimFestObj_[2] = mkLabel(k, "Endzeit", ex, sy - 22, MUTED, &uiFont14);
    dimEndDrop_ = dimFestObj_[3] = drop(k, ex, sy, fw, timeOpts, dimEndMin_ / 30, onAutoDimTime);
    dimSunObj_[0] = mkLabel(k, "Ort (Gegend)", ox, sy - 22, MUTED, &uiFont14);
    dimOrtDrop_ = dimSunObj_[1] = drop(k, ox, sy, ow, ortOpts, dimOrt_, onDimSun);
    dimSunObj_[2] = mkLabel(k, "Vorlauf", vx, vy - 22, MUTED, &uiFont14);
    dimOffDrop_ = dimSunObj_[3] = drop(k, vx, vy, fw, "0 min\n15 min\n30 min\n45 min\n60 min", dimOff_ / 15, onDimSun);
    mkLabel(k, "Nacht-Helligkeit", nx, ny - 22, MUTED, &uiFont14);
    dimNightDrop_ = drop(k, nx, ny, fw, "10%\n20%\n30%\n40%\n50%\n60%", (dimNightPct_ / 10) - 1, onAutoDimTime);
    showDimMode();
  }

  // ---------- Unterseite 1: Sprache und Ausrichtung ----------
  {
    lv_obj_t* k = karte(1, pt ? 228 : 92);
    kopf(k, "Ausrichtung", "Wirkt nach dem Neustart des Displays");
    if (pt) addOrientRow(k, IN, 80, CW); else addOrientRow(k, W - IN - 596, 18, 596);
    k = karte(1, pt ? 164 : 92);
    kopf(k, "Sprache", "Wirkt nach dem Neustart des Displays.");
    if (pt) addLangRow(k, IN, 80, CW, 0); else addLangRow(k, W - IN - 534, 18, 534, 0);
  }

  // ---------- Unterseite 2: Sensoren ----------
  {
    static const char* snm[4] = {"Innen / BME280", "Au\xC3\x9F" "en / DS18B20", "Vorzelt / DS18B20", "Gas"};
    static const char* ssb[4] = {"I2C / Sensor ESP", "OneWire / Sensor ESP", "OneWire / Sensor ESP", "Waage, Mopeka oder Senso4s"};
    static const Module kSensorMod[4] = {Module::Inside, Module::Outside, Module::Awning, Module::Gas};
    { const uint16_t mask = deviceModulesMask();
      for (int i = 0; i < 4; ++i) sensorOn_[i] = moduleEnabled(mask, kSensorMod[i]); }
    auto sensorSchalter = [&](lv_obj_t* k, int i, int32_t x, int32_t y) {
      sensorSw_[i] = mkSwitch(k, x, y, sensorOn_[i]);
      lv_obj_add_flag(sensorSw_[i], LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_ext_click_area(sensorSw_[i], 16);
      lv_obj_set_user_data(sensorSw_[i], (void*)(intptr_t)i);
      lv_obj_add_event_cb(sensorSw_[i], onToggleSensor, LV_EVENT_CLICKED, this);
    };
    if (pt) {   // eine Karte mit vier Zeilen
      lv_obj_t* k = karte(2, 4 * 76 + 8);
      for (int i = 0; i < 4; ++i) {
        const int32_t y = 8 + i * 76;
        mkLabel(k, snm[i], IN, y + 14, TXT, &uiFont18);
        mkLabel(k, ssb[i], IN, y + 42, MUTED, &uiFont14);
        sensorSchalter(k, i, W - IN - 46, y + 25);
        if (i < 3) mkBox(k, IN, y + 75, CW, 1, LINE, 0, LINE);
      }
    } else {    // 2 x 2 Karten
      for (int i = 0; i < 4; ++i) {
        lv_obj_t* k = mkBox(setCat_[2], (i % 2) * 499, cy[2] + (i / 2) * 98, 485, 88, PANEL, 20, LINE);
        lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
        mkLabel(k, snm[i], IN, 16, TXT, &uiFont18);
        mkLabel(k, ssb[i], IN, 44, MUTED, &uiFont14);
        sensorSchalter(k, i, 485 - IN - 46, 31);
      }
      cy[2] += 2 * 98;
    }
    // Zweiter Innensensor (BME280/BMP280) am I2C-Anschluss des Displays: eigene Karte,
    // Einstellungen und Erkennungsstatus liegen im Untermenue.
    lv_obj_t* k = karte(2, pt ? 160 : 88);
    kopf(k, "Innen am Display (I2C)", nullptr);
    innenSub_ = mkLabel(k, "", IN, 44 + ky, MUTED, &uiFont14);
    if (pt) mkAction(k, "Einstellen", IN, 84, knopfB(1), BH, nullptr, onInnenOpen, this);
    else mkAction(k, "Einstellen", W - IN - 240, 16, 240, BH, nullptr, onInnenOpen, this);
    refreshInnenSub();
    k = karte(2, RH);
    kopf(k, "CO2-Sensor", "SCD41 an der Sensor-Box");
    knopf(k, "Einstellen", 0, 1, onCo2Open);
    k = karte(2, RH);
    kopf(k, "Klimaanlage (Infrarot)", "Anlernen und Senden \xC3\xBC" "ber den Anschluss GPIO");
    knopf(k, "Einstellen", 0, 1, onAcSettings);
  }

  // ---------- Unterseite 3: Zubehoer und Zuordnung ----------
  {
    lv_obj_t* k = karte(3, RH);
    kopf(k, "BLE Ger\xC3\xA4te", "Sensor-Hub koppeln");
    knopf(k, "Geraete suchen", 0, 1, onScanBle);
    // BMS und Victron haengen am Sensor-ESP, nicht am Display - die Suche laeuft dort.
    k = karte(3, RH);
    kopf(k, "Batterie und Solar", "JBD-BMS und Victron dem Sensor zuordnen");
    knopf(k, "BMS suchen", 0, 2, onPeriphBms);
    knopf(k, "Victron", 1, 2, onPeriphVictron);
    // Fuehler und Waage: die DS18B20 sehen gleich aus, die Zuordnung haengt an der ROM-Adresse.
    k = karte(3, RH);
    kopf(k, "F\xC3\xBChler und Waage", "DS18B20 zuordnen, Gas einrichten");
    knopf(k, "Temperatur", 0, 2, onRomOpen);
    knopf(k, "Gas", 1, 2, onGasOpen);
    k = karte(3, RH);
    kopf(k, "Abfahrts-Checkliste", "Punkte ausblenden und eigene erg\xC3\xA4nzen");
    knopf(k, "Bearbeiten", 0, 1, onChecklistSettings);
  }

  // ---------- Unterseite 4: WLAN und Handy ----------
  {
    lv_obj_t* k = karte(4, RH);
    kopf(k, "Eigener WLAN Access Point", "SSID + Passwort \xC3\xA4nderbar");
    knopf(k, "\xC3\x84ndern", 0, 1, onApOpen);
    k = karte(4, RH);
    kopf(k, "Externes WLAN", "Mit Camping-WiFi verbinden");
    knopf(k, "Netz waehlen", 0, 2, onWifiOpen);
    knopf(k, "Trennen", 1, 2, onWifiDisconnect);
    k = karte(4, RH);
    const bool pw = deviceWebPasswordSet();
    kopf(k, "Sicherheit",
         pw ? "Konfigurationsseite im Browser ist passwortgesch\xC3\xBCtzt" : "Ohne Passwort ist die Web-Konfiguration gesperrt",
         pw ? MUTED : AMBER);
    knopf(k, "Passwort", 0, 1, onSecurityOpen);
    k = karte(4, RH);
    kopf(k, "Handy-App (Bluetooth)", "Ohne WLAN mit dem Display verbinden");
    knopf(k, "Koppeln", 0, 1, onPhoneOpen);
  }

  // ---------- Unterseite 5: Energie ----------
  {
    lv_obj_t* k = karte(5, RH);
    kopf(k, "Victron Priorit\xC3\xA4t", "Quelle f\xC3\xBC" "r Solar-/Batteriewerte");
    static const char* vl[3] = {"Auto", "VE.Direct", "BLE"};
    victronSel_ = deviceVictronPrio();
    if (victronSel_ < 0 || victronSel_ > 2) victronSel_ = 0;
    for (int i = 0; i < 3; ++i) {
      vBtn_[i] = knopf(k, vl[i], i, 3, onVictronSel);
      lv_obj_set_user_data(vBtn_[i], (void*)(intptr_t)i);
      lv_obj_set_style_bg_color(vBtn_[i], lv_color_hex(i == victronSel_ ? SELECTED : PANEL2), 0);
    }
    k = karte(5, RH);
    kopf(k, "Shellys", "Landstrom und Ladeger\xC3\xA4t zuordnen");
    knopf(k, "Shelly ausw\xC3\xA4hlen", 0, 1, onShellyOpen);
    k = karte(5, RH);
    kopf(k, "Strompreis", "Preis pro kWh f\xC3\xBCr die Landstromkosten");
    priceCurLbl_ = mkLabel(k, "-- EUR/kWh", pt ? W - IN - 220 : W - IN - 280 - 12 - 200, pt ? 16 : 32, TXT, &uiFont20);
    lv_obj_set_width(priceCurLbl_, pt ? 220 : 200); lv_obj_set_style_text_align(priceCurLbl_, LV_TEXT_ALIGN_RIGHT, 0);
    knopf(k, "Strompreis \xC3\xA4ndern", 0, 1, onPriceOpen);
    k = karte(5, RH);
    kopf(k, "Warnungen", "Frost und Absicherung am Stellplatz");
    knopf(k, "Einstellen", 0, 1, onWarnSettings);
    k = karte(5, RH);
    kopf(k, "Ladesteuerung", "Ladeger\xC3\xA4t \xC3\xBC" "ber eigenen Shelly-Plug");
    knopf(k, "\xC3\x96" "ffnen", 0, 1, onLadeOpen);
  }

  // ---------- Unterseite 6: Geraet und Diagnose (nur Anzeige) ----------
  {
    // Hochkant eine Spalte mit vier Karten; quer zwei Spalten. Die Werte werden in refreshSystemInfo() gefuellt.
    const int32_t RP = 32, CWc = pt ? W : (W - 14) / 2;
    lv_obj_t* sy = setCat_[kSetGeraet];
    auto dk = [&](int32_t x, int32_t y, int rows, const char* t) {
      lv_obj_t* k = mkBox(sy, x, y, CWc, 64 + rows * RP, PANEL, 20, LINE);
      lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
      mkLabel(k, t, IN, 16, CYAN, &uiFont18);
      return k;
    };
    auto dr = [&](lv_obj_t* k, int row, const char* name, bool chip) {
      const int32_t y = 56 + row * RP, vw = chip ? 210 : 250;
      mkLabel(k, name, IN, y, MUTED, &uiFont16);
      lv_obj_t* v = mkLabel(k, "--", CWc - IN - vw, chip ? y - 4 : y, TXT, &uiFont16);
      lv_obj_set_width(v, vw);
      lv_obj_set_style_text_align(v, chip ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_RIGHT, 0);
      if (chip) {   // Zustand als Kapsel
        lv_obj_set_style_bg_color(v, lv_color_hex(WELL), 0);
        lv_obj_set_style_bg_opa(v, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(v, 14, 0);
        lv_obj_set_style_pad_ver(v, 4, 0);
      }
      return v;
    };
    const int32_t xr = CWc + 14;
    int32_t y = 76;
    lv_obj_t* k = dk(0, y, 6, "Display-ESP");
    sysTemp_ = dr(k, 0, "Temperatur", false);
    sysCpu_ = dr(k, 1, "CPU-Takt", false);
    sysRam_ = dr(k, 2, "RAM frei", false);
    sysPsram_ = dr(k, 3, "PSRAM frei", false);
    sysUptime_ = dr(k, 4, "Laufzeit", false);
    sysWifi_ = dr(k, 5, "WLAN", true);
    y += 64 + 6 * RP + 14;
    int32_t yr = y;
    if (!pt) yr = 76;
    k = dk(pt ? 0 : xr, yr, 1, "SD-Karte");
    sysSd_ = dr(k, 0, "Speicher", true);
    yr += 64 + RP + 14;
    k = dk(pt ? 0 : xr, yr, 3, "Sensor-ESP");
    sysSensorState_ = dr(k, 0, "Status", true);
    sysSensorRam_ = dr(k, 1, "RAM frei", false);
    sysSensorFw_ = dr(k, 2, "Firmware", false);
    yr += 64 + 3 * RP + 14;
    if (pt) y = yr;
    k = dk(0, y, 1, "Firmware Display");
    sysDispFw_ = dr(k, 0, "Version", false);
    cy[kSetGeraet] = y + 64 + RP;
  }

  // ---------- Unterseite 7: Wartung ----------
  {
    // Hochkant eine Spalte; quer links Funkupdate, Assistent und SD-Karte, rechts Demo und Werkseinstellungen.
    const int32_t w1 = pt ? W : 485, bw1 = w1 - 2 * IN;
    int32_t yL = cy[7], yR = cy[7];
    auto spalte = [&](bool rechts, int32_t h, uint32_t col = PANEL, uint32_t rand = LINE) {
      int32_t& yy = (pt || !rechts) ? yL : yR;
      lv_obj_t* k = mkBox(setCat_[7], (pt || !rechts) ? 0 : 499, yy, w1, h, col, 20, rand);
      lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
      yy += h + GAP;
      return k;
    };
    lv_obj_t* k = spalte(false, 120);
    mkAction(k, "Funkupdate 15 Min freigeben", IN, 16, bw1, BH, nullptr, onArmOta, this);
    mkLabel(k, "Danach in /konfig hochladen", IN, 84, MUTED, &uiFont14);
    k = spalte(false, 120);
    mkAction(k, "Assistent erneut starten", IN, 16, bw1, BH, nullptr, onWizRestart, this);
    mkLabel(k, "L\xC3\xB6scht keine bestehenden Einstellungen", IN, 84, MUTED, &uiFont14);
    k = spalte(false, 88);
    mkAction(k, "SD-Karte neu suchen", IN, 16, bw1, BH, nullptr, onSdRescan, this);
    k = spalte(true, 88);
    mkLabel(k, "Demo-Daten", IN, 16, TXT, &uiFont18);
    mkLabel(k, "Testwerte (BMS bleibt echt)", IN, 44, MUTED, &uiFont14);
    demoSwitch_ = mkSwitch(k, w1 - IN - 46, 31, demoOn_);
    lv_obj_add_flag(demoSwitch_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(demoSwitch_, 16);
    lv_obj_add_event_cb(demoSwitch_, onToggleDemo, LV_EVENT_CLICKED, this);
    // Rot abgesetzt: unwiderruflich, und die Rueckfrage kommt trotzdem noch. Die Beschriftung
    // steht unter ihrem eigenen Knopf - sonst las sich "loescht keine bestehenden Einstellungen"
    // wie eine Zusage fuer das Zuruecksetzen.
    k = spalte(true, 120, 0x2a1210, REDC);
    lv_obj_t* fr = mkAction(k, "Werkseinstellungen", IN, 16, bw1, BH, nullptr, onFactoryReset, this);
    lv_obj_set_style_bg_color(fr, lv_color_hex(DANGER), 0);
    lv_obj_set_style_bg_color(fr, lv_color_hex(DANGERP), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(fr, lv_color_hex(REDC), 0);
    mkLabel(k, "L\xC3\xB6scht ALLES auf beiden Ger\xC3\xA4ten", IN, 84, REDC, &uiFont14);
    cy[7] = yL > yR ? yL : yR;
  }

  // Hochkant waechst die Unterseite mit ihrem Inhalt (die Seite wird gewischt); quer sitzt sie in der Flaeche.
  for (int i = 0; i < kSetCats; ++i) lv_obj_set_height(setCat_[i], pt ? cy[i] : 458);
  showSettingsCat(-1);
  refreshSystemInfo();
}

// Unterseite einblenden (cat >= 0) oder die Einstiegsliste (cat = -1).
void KnausUi::showSettingsCat(int cat) {
  if (cat < -1 || cat >= kSetCats) return;
  setCatSel_ = cat;
  if (setHub_) (cat < 0) ? lv_obj_remove_flag(setHub_, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(setHub_, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < kSetCats; ++i)
    if (setCat_[i]) (i == cat) ? lv_obj_remove_flag(setCat_[i], LV_OBJ_FLAG_HIDDEN)
                               : lv_obj_add_flag(setCat_[i], LV_OBJ_FLAG_HIDDEN);
  if (cat < 0) refreshHubStatus();
  if (cat >= 0 && setCat_[cat]) lv_obj_scroll_to_y(setCat_[cat], 0, LV_ANIM_OFF);
  if (setHub_) { if (lv_obj_t* pg = lv_obj_get_parent(setHub_)) lv_obj_scroll_to_y(pg, 0, LV_ANIM_OFF); }
  // Vollflaechig neu zeichnen: verhindert Geister-/Strichartefakte, wenn die
  // grossen, deckungsgleichen Panels umgeschaltet werden (Direct-Mode,
  // 2 Framebuffer -> ganzen Screen invalidieren, damit beide Puffer aktualisiert).
  lv_obj_invalidate(lv_screen_active());
}

void KnausUi::onSettingsCat(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  self->showSettingsCat(i);
  if (i == kSetGeraet) self->refreshSystemInfo();  // System-Werte sofort beim Oeffnen
}

void KnausUi::onSettingsBack(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->showSettingsCat(-1);
}

// Zustandstext rechts in jeder Zeile der Einstiegsliste.
void KnausUi::refreshHubStatus() {
  if (!hubSt_[0]) return;
  auto set = [&](int i, const char* t) {
    if (!hubSt_[i]) return;
    const char* c = lv_label_get_text(hubSt_[i]);
    if (!c || strcmp(c, t) != 0) lv_label_set_text(hubSt_[i], t);
  };
  char b[96];
  snprintf(b, sizeof(b), autoDimOn_ ? tr("%d %%, Abdunkeln an") : "%d %%", (int)brightnessPct_);
  set(0, b);
  static const char* ori[4] = {"Quer", "Hochkant 90\xC2\xB0", "Quer 180\xC2\xB0", "Hochkant 270\xC2\xB0"};
  const int o = deviceSavedOrientation();
  snprintf(b, sizeof(b), "%s, %s", i18nName((uint8_t)deviceLanguage()), tr(ori[(o >= 0 && o < 4) ? o : 0]));
  set(1, b);
  int n = deviceInnenModus() != 0 ? 1 : 0;
  for (int i = 0; i < 4; ++i) if (sensorOn_[i]) ++n;
  snprintf(b, sizeof(b), tr("%d aktiv, CO2, Klimaanlage"), n);
  set(2, b);
  set(3, tr("BLE, BMS, Victron, F\xC3\xBChler, Gas"));
  set(4, tr("Eigenes Netz, externes Netz, Handy, Passwort"));
  snprintf(b, sizeof(b), tr("Shellys, Laden, Warnungen, %.2f EUR/kWh"), (double)last_.energyPricePerKwh);
  comma(b);
  set(5, b);
  snprintf(b, sizeof(b), "Cockpit %s", FIRMWARE_VERSION);
  set(6, b);
  set(7, tr("Update, Assistent, Zur\xC3\xBC" "cksetzen"));
}

// Echte Diagnose der System-Seite fuellen (nur wenn die Labels existieren).
void KnausUi::refreshSystemInfo() {
  if (!sysTemp_) return;
  DeviceDiag d; deviceGetDiag(d);
  char v[48];
  auto setIf = [](lv_obj_t* l, const char* s) {
    if (!l) return;
    const char* cur = lv_label_get_text(l);
    if (!cur || strcmp(cur, s) != 0) lv_label_set_text(l, s);
  };
  // Chip-Temperatur (interner SoC-Sensor). Farbe ab ~70/85 degC warnend.
  if (!isnan(d.chipTempC) && d.chipTempC > -40.0f && d.chipTempC < 150.0f) {
    snprintf(v, sizeof(v), "%.0f \xC2\xB0""C", (double)d.chipTempC); comma(v);
    setIf(sysTemp_, v);
    const uint32_t tc = d.chipTempC >= 85 ? REDC : d.chipTempC >= 70 ? AMBER : GREEN;
    lv_obj_set_style_text_color(sysTemp_, lv_color_hex(tc), 0);
  } else setIf(sysTemp_, "n/a");
  snprintf(v, sizeof(v), "%d MHz", d.cpuMhz); setIf(sysCpu_, v);
  snprintf(v, sizeof(v), "%lu / %lu KB", (unsigned long)(d.heapFree / 1024),
           (unsigned long)(d.heapTotal / 1024)); setIf(sysRam_, v);
  if (d.psramTotal > 0) {
    snprintf(v, sizeof(v), "%lu / %lu KB", (unsigned long)(d.psramFree / 1024),
             (unsigned long)(d.psramTotal / 1024)); setIf(sysPsram_, v);
  } else setIf(sysPsram_, "nicht verbaut");
  const uint32_t up = d.uptimeS;
  if (up >= 86400UL) snprintf(v, sizeof(v), "%lut %luh", (unsigned long)(up / 86400UL), (unsigned long)((up % 86400UL) / 3600UL));
  else snprintf(v, sizeof(v), "%luh %lum", (unsigned long)(up / 3600UL), (unsigned long)((up % 3600UL) / 60UL));
  setIf(sysUptime_, v);
  if (d.staConnected) { snprintf(v, sizeof(v), tr("verbunden (%s)"), empfangWort(d.staRssi)); setIf(sysWifi_, v); }
  else setIf(sysWifi_, "nur eigener AP");
  // SD: frei von gesamt. Unter 1 GB in MB, sonst in GB (mit Komma).
  if (d.sdOnline && d.sdTotalMb > 0) {
    if (d.sdTotalMb >= 1024)
      snprintf(v, sizeof(v), tr("%.1f / %.1f GB frei"), d.sdFreeMb / 1024.0, d.sdTotalMb / 1024.0);
    else
      snprintf(v, sizeof(v), tr("%llu / %llu MB frei"), (unsigned long long)d.sdFreeMb, (unsigned long long)d.sdTotalMb);
    comma(v); setIf(sysSd_, v);
    lv_obj_set_style_text_color(sysSd_, lv_color_hex(TXT), 0);
  } else {
    setIf(sysSd_, "nicht eingelegt");
    lv_obj_set_style_text_color(sysSd_, lv_color_hex(MUTED), 0);
  }
  // Sensor-ESP: Status (online + letztes Paket) und Firmware.
  if (last_.sensorOnline) {
    const uint32_t age = last_.lastSensorMs ? (millis() - last_.lastSensorMs) / 1000UL : 0;
    snprintf(v, sizeof(v), tr("online (vor %lus)"), (unsigned long)age); setIf(sysSensorState_, v);
    lv_obj_set_style_text_color(sysSensorState_, lv_color_hex(GREEN), 0);
  } else {
    setIf(sysSensorState_, "offline");
    lv_obj_set_style_text_color(sysSensorState_, lv_color_hex(REDC), 0);
  }
  setIf(sysSensorFw_, last_.sensorFirmware[0] ? last_.sensorFirmware : "--");
  if (last_.sensorOnline && last_.sensorHeapFreeKb > 0.5f) {
    snprintf(v, sizeof(v), "%lu KB", (unsigned long)(last_.sensorHeapFreeKb + 0.5f));
    setIf(sysSensorRam_, v);
  } else setIf(sysSensorRam_, "--");
  setIf(sysDispFw_, FIRMWARE_VERSION);
}

// ============================ Logik ============================
void KnausUi::showPage(Page page) {
  active_ = page;
  static const char* titles[PAGE_COUNT] = {"Alles im Blick", "Ausrichten", "Wasser & Gas", "Energie", "Verlauf", "Einstellungen"};
  static const char* subtitles[PAGE_COUNT] = {"Dein Wohnwagen auf einen Blick", "Zwei Schritte bis zur Waage", "Vorraete und Kalibrierung", "Batterie, Solar und Landstrom", "Die wichtigsten Werte ueber den Tag", "Ger\xC3\xA4te und System verwalten"};
  if (pageTitle_) {
    lv_label_set_text(pageTitle_, titles[page]);
    lv_obj_set_style_text_font(pageTitle_, page == HOME ? &lv_font_montserrat_32 : &uiFont24, 0);
    lv_obj_set_y(pageTitle_, page == HOME ? 12 : 10);
  }
  if (pageSubtitle_) {
    lv_label_set_text(pageSubtitle_, subtitles[page]);
    if (page == HOME) lv_obj_add_flag(pageSubtitle_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(pageSubtitle_, LV_OBJ_FLAG_HIDDEN);
  }
  if (page == HISTORY) showHistory(histActive_);  // beim Aufruf frische Verlaufsdaten laden
  if (page == SETTINGS) showSettingsCat(-1);      // Einstellungen beginnen immer bei der Liste
  for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
    if (pages_[i]) (i == page) ? lv_obj_remove_flag(pages_[i], LV_OBJ_FLAG_HIDDEN)
                               : lv_obj_add_flag(pages_[i], LV_OBJ_FLAG_HIDDEN);
    const bool act = (i == page);
    if (navIcons_[i]) lv_obj_set_style_image_recolor(navIcons_[i], lv_color_hex(act ? TXT : MUTED), 0);
    if (navLabels_[i]) lv_obj_set_style_text_color(navLabels_[i], lv_color_hex(act ? TXT : MUTED), 0);
    if (navMarkers_[i]) {
      if (act) lv_obj_remove_flag(navMarkers_[i], LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(navMarkers_[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (navBtns_[i]) {
      lv_obj_set_style_bg_color(navBtns_[i], lv_color_hex(g_neuerLook ? BLUE : PRESSED), 0);
      lv_obj_set_style_bg_opa(navBtns_[i], act ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
  }
  lv_obj_invalidate(lv_screen_active());  // ganzen Screen neu malen (beide FB, keine Reste)
}

void KnausUi::onNav(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  self->showPage((Page)i);
}

void KnausUi::onHotspot(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (code == 200) {          // Wohnklima-Karte: erst die Uebersicht, der Verlauf ist ein Knopf darin
    self->openClimateModal();
  } else if (code >= 100) {  // Detail-Toast (Temperatur inkl. Luftfeuchte)
    char t[160];
    // Ein BMP280 hat keinen Feuchtefuehler; der Wert kommt dann als NAN an.
    // Ohne diese Unterscheidung stuende "nan % rF" auf dem Schirm.
    if (isfinite(self->last_.humidity))
      snprintf(t, sizeof(t), tr("Innen %.1f \xC2\xB0""C / %.0f %% rF"),
               (double)self->last_.insideC, (double)self->last_.humidity);
    else
      snprintf(t, sizeof(t), tr("Innen %.1f \xC2\xB0""C (keine Luftfeuchte - BMP280)"),
               (double)self->last_.insideC);
    // Sind zwei Sensoren gewaehlt, beide Einzelwerte dazu.
    if (self->last_.innenModus != 0) {
      char z[80];
      snprintf(z, sizeof(z), tr("\nSensor-Box %.1f \xC2\xB0""C   Display %.1f \xC2\xB0""C"),
               (double)self->last_.boxInsideC, (double)self->last_.dispInsideC);
      strncat(t, z, sizeof(t) - strlen(t) - 1);
    }
    comma(t);
    showToast(t);
  } else {
    self->showPage((Page)code);  // Deep-Link
  }
}

// ---- BLE-Scan-Modal (Sensor koppeln) ----
void KnausUi::onScanBle(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openBleModal(); }
void KnausUi::onCloseModal(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->closeModal(); }

void KnausUi::closeModal() {
  if (!modal_) return;
  if (bleList_) {  // strdup'te MACs freigeben
    uint32_t n = lv_obj_get_child_count(bleList_);
    for (uint32_t i = 0; i < n; ++i) { void* ud = lv_obj_get_user_data(lv_obj_get_child(bleList_, i)); if (ud) free(ud); }
  }
  if (vacOpen_) {   // die Urlaubsanzeigen gehoeren der Datenebene, nicht dem Dialog
    if (urlaubCost_ && vacHome_[0]) lv_obj_set_parent(urlaubCost_, vacHome_[0]);
    if (urlaubStart_ && vacHome_[1]) lv_obj_set_parent(urlaubStart_, vacHome_[1]);
    if (urlaubState_ && vacHome_[2]) lv_obj_set_parent(urlaubState_, vacHome_[2]);
    vacOpen_ = false;
    vacKwh_ = vacWater_ = vacGas_ = nullptr;
  }
  if (phoneOpen_) phoneble::closePairing();   // das Kopplungsfenster gilt nur, solange der Dialog offen ist
  lv_obj_delete(modal_);
  modal_ = nullptr; bleList_ = nullptr; bleStatus_ = nullptr; bleScanning_ = false;
  // Status-Center-Zeiger invalidieren (Kinder wurden mit modal_ geloescht).
  statusOpen_ = false; statusLinkLbl_ = nullptr; statusDiagLbl_ = nullptr;
  for (int i = 0; i < kModuleCount; ++i) { statusRowState_[i] = nullptr; statusRowMsg_[i] = nullptr; }
  // Wasser-Kalibrier-Zeiger invalidieren.
  periphOpen_ = false; periphVerify_ = false;
  ladeOpen_ = false; ladeBody_ = ladeKopf_ = ladeInfo_ = nullptr;
  shellyOpen_ = false; shellyBody_ = nullptr;
  klimaBody_ = nullptr;
  periphVerifyLbl_ = nullptr; periphAcceptBtn_ = nullptr;
  romOpen_ = false; gasOpen_ = false; gasWartet_ = false;
  lernOpen_ = false; lernWartet_ = false; lernTimeout_ = false;
  lernStatus_ = nullptr; lernAchse_ = nullptr;
  gasRawLbl_ = nullptr; gasRefTA_ = nullptr;
  gasDetailOpen_ = false; gasDetailLbl_ = nullptr; gasDetailHint_ = nullptr;
  gasSignal_ = nullptr; gasSignalCap_ = nullptr; gasSignalLvl_ = -2;
  mopOpen_ = false; mopInfoLbl_ = nullptr; mopSensorLbl_ = nullptr;
  mopFillTA_ = mopEmptyTA_ = mopFullTA_ = mopWarnTA_ = mopBattTA_ = nullptr;
  gasTA_ = nullptr; gas11_ = gas5_ = nullptr;
  waterCalOpen_ = false; wCalCapTA_ = nullptr; wCalMeasLbl_ = nullptr;
  wCalEmptyLbl_ = nullptr; wCalFullLbl_ = nullptr;
  climateOpen_ = false; climSrc_ = nullptr;
  warnOpen_ = false; warnList_ = nullptr; warnFoot_ = nullptr;
  for (auto& o : wsTank_) o = nullptr;
  for (auto& o : wsAutark_) o = nullptr;
  for (auto& o : wsFrost_) o = nullptr;
  for (auto& o : wsFuse_) o = nullptr;
  shoreOpen_ = false; shA_ = shLimit_ = shFree_ = shBar_ = shNote_ = nullptr;
  ckList_ = ckProgress_ = ckBar_ = ckNameTA_ = nullptr;
  climCo2Name_ = climCo2_ = co2Status_ = nullptr;
  if (acDialog_ == 3) ir::lernAbbruch();
  acDialog_ = 0; acInfo_ = nullptr; acNameTA_ = nullptr;
  for (auto& o : co2ModeBtn_) o = nullptr;
  for (auto& o : co2AscBtn_) o = nullptr;
  for (auto& l : climVal_) l = nullptr;
  climBox_ = climDispName_ = climDisp_ = climBoxRh_ = climDispRh_ = nullptr;
  climPressName_ = climWetter_ = climWetterInfo_ = hoeheTA_ = nullptr;
  innenOpen_ = false; innenSw_ = innenStatus_ = innenNow_ = nullptr;
  phoneOpen_ = false; phoneCode_ = phoneRest_ = phoneInfo_ = nullptr;
  innenVarBtn_[0] = innenVarBtn_[1] = nullptr;
  // Fahrzeugmasse-Dialog-Zeiger invalidieren (lvlDimLbl_ liegt auf der Seite, bleibt).
  lvlWidthTA_ = nullptr; lvlLenTA_ = nullptr;
}


// ---- Zuordnung der DS18B20-Temperaturfuehler --------------------------------
// Die beiden Fuehler sehen gleich aus. Welcher draussen und welcher im Vorzelt
// haengt, laesst sich nur an der ROM-Adresse festmachen - die Reihenfolge am
// Bus kann sich beim Wiederanlauf aendern. Deshalb wird hier zugeordnet, und
// weil der aktuelle Messwert danebensteht, genuegt es, einen Fuehler in die
// Hand zu nehmen und zu sehen, welcher Wert steigt.

// Reihen tragen die ROM-Adresse als strdup(); vor jedem Neuaufbau freigeben,
// sonst leckt bei jeder Aktualisierung Speicher.
static void romListeLeeren(lv_obj_t* liste) {
  if (!liste) return;
  const uint32_t n = lv_obj_get_child_count(liste);
  for (uint32_t i = 0; i < n; ++i) {
    void* ud = lv_obj_get_user_data(lv_obj_get_child(liste, i));
    if (ud) free(ud);
  }
  lv_obj_clean(liste);
}

void KnausUi::onAwnLabel(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int v = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (v < 0 || v > 1 || v == deviceAwningLabel()) return;
  deviceSetAwningLabel(v);
  if (self)
    for (int i = 0; i < 2; ++i)
      if (self->awnBtn_[i] && lv_obj_is_valid(self->awnBtn_[i]))
        lv_obj_set_style_bg_color(self->awnBtn_[i], lv_color_hex(i == v ? SELECTED : PANEL2), 0);
  showToast("Beschriftung gespeichert - Display startet neu");
  deviceRequestRestart(1800);
}

void KnausUi::onRomOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openRomModal(); }

void KnausUi::openRomModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* panel = mkBox(modal_, 172, 90, 680, 420, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(panel, "Temperaturf\xC3\xBChler zuordnen", 24, 18, TXT, &uiFont20);
  mkAction(panel, "X", 618, 9, 48, 48, nullptr, onCloseModal, this);
  bleStatus_ = mkLabel(panel, "Einen F\xC3\xBChler in die Hand nehmen - der steigende Wert ist es.",
                       24, 56, CYAN, &uiFont14);
  // Wie heisst der zweite Fuehler in der Oberflaeche: "Innen 2" oder "Vorzelt"? Gilt nach dem Neustart.
  mkLabel(panel, "Zweiter F\xC3\xBChler hei\xC3\x9Ft:", 24, 96, MUTED, &uiFont14);
  {
    const int gewaehlt = deviceAwningLabel();
    static const char* const kName[2] = {"Innen 2", "Vorzelt"};
    for (int i = 0; i < 2; ++i) {
      awnBtn_[i] = mkAction(panel, kName[i], 240 + i * 150, 80, 140, 48, nullptr, onAwnLabel, this);
      lv_obj_set_user_data(awnBtn_[i], (void*)(intptr_t)i);
      if (i == gewaehlt) lv_obj_set_style_bg_color(awnBtn_[i], lv_color_hex(SELECTED), 0);
    }
  }
  bleList_ = mkBox(panel, 24, 134, 632, 266, WELL, 10, LINE);
  lv_obj_set_flex_flow(bleList_, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(bleList_, 6, 0);
  lv_obj_set_style_pad_row(bleList_, 6, 0);
  romOpen_ = true;
  romNextRefresh_ = 0;
  deviceRequestRomList();
}

void KnausUi::pollRomModal() {
  if (!modal_ || !romOpen_) return;
  if (romNextRefresh_ && static_cast<int32_t>(millis() - romNextRefresh_) < 0) return;
  romNextRefresh_ = millis() + 1500;
  deviceRequestRomList();                 // frische Messwerte anfordern
  DeviceRomSensor gefunden[6];
  const size_t n = deviceRomResults(gefunden, 6);
  if (bleStatus_)
    lv_label_set_text(bleStatus_, n ? "Einen F\xC3\xBChler in die Hand nehmen - der steigende Wert ist es."
                                    : "Kein Temperaturf\xC3\xBChler am OneWire-Bus gefunden.");
  romListeLeeren(bleList_);
  for (size_t i = 0; i < n; ++i) {
    lv_obj_t* row = mkBox(bleList_, 0, 0, 0, 64, PANEL2, 8, LINE);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 64);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(row, strdup(gefunden[i].rom));   // wird beim Leeren freigegeben

    mkLabel(row, gefunden[i].rom, 12, 8, TXT, &uiFont14);
    char wert[24];
    if (gefunden[i].tempC < -100.0F) snprintf(wert, sizeof(wert), "-- \xC2\xB0""C");
    else snprintf(wert, sizeof(wert), "%.1f \xC2\xB0""C", (double)gefunden[i].tempC);
    mkLabel(row, wert, 12, 34, CYAN, &uiFont18);

    const char* zuordnung = gefunden[i].istAussen ? "aktuell: Au\xC3\x9F" "en"
                          : gefunden[i].istVorzelt ? (deviceAwningLabel() ? "aktuell: Vorzelt" : "aktuell: Innen 2") : "nicht zugeordnet";
    mkLabel(row, zuordnung, 150, 36, MUTED, &uiFont14);

    lv_obj_t* bA = mkAction(row, "Au\xC3\x9F" "en", 340, 8, 130, 48, nullptr, onRomAssignOutside, this);
    lv_obj_set_user_data(bA, (void*)(intptr_t)0);
    lv_obj_t* bV = mkAction(row, deviceAwningLabel() ? "Vorzelt" : "Innen 2", 480, 8, 130, 48, nullptr, onRomAssignAwning, this);
    lv_obj_set_user_data(bV, (void*)(intptr_t)1);
  }
}

// Die ROM-Adresse haengt an der Reihe, nicht am Knopf - deshalb ueber den Vater.
static const char* romDerReihe(lv_event_t* e) {
  lv_obj_t* knopf = static_cast<lv_obj_t*>(lv_event_get_target(e));
  lv_obj_t* reihe = lv_obj_get_parent(knopf);
  return reihe ? (const char*)lv_obj_get_user_data(reihe) : nullptr;
}

void KnausUi::onRomAssignOutside(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* rom = romDerReihe(e);
  showToast(rom && deviceAssignRom(0, rom) ? "Als Au\xC3\x9F" "enf\xC3\xBChler gespeichert"
                                           : "Zuordnung fehlgeschlagen");
  if (self) self->romNextRefresh_ = millis() + 600;
}

void KnausUi::onRomAssignAwning(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* rom = romDerReihe(e);
  showToast(rom && deviceAssignRom(1, rom) ? (deviceAwningLabel() ? "Als Vorzeltf\xC3\xBChler gespeichert"
                                                           : "Als Innen-2-F\xC3\xBChler gespeichert")
                                           : "Zuordnung fehlgeschlagen");
  if (self) self->romNextRefresh_ = millis() + 600;
}


// ---- Zuordnung von JBD-BMS und Victron --------------------------------------
// Die Funksuche laeuft auf dem SENSOR-ESP: er ist das Geraet, das zu BMS und
// Victron Kontakt hat, nicht das Display. Das Display stoesst sie ueber ein
// BLE-Kommando an und liest das Ergebnis aus der Such-Charakteristik.
//
// Diese Zuordnung war bisher NUR ueber die Weboberflaeche moeglich - obwohl der
// Assistent in Schritt 5 ausdruecklich auf "die Einstellungen" verweist. Nach
// einem Zuruecksetzen ist die Weboberflaeche aber gar nicht erreichbar, weil der
// Access Point erst mit gesetztem Passwort startet. Deshalb jetzt am Display.

// Zeilen tragen die MAC als strdup(); vor jedem Neuaufbau freigeben.
static void periphListeLeeren(lv_obj_t* liste) {
  if (!liste) return;
  const uint32_t n = lv_obj_get_child_count(liste);
  for (uint32_t i = 0; i < n; ++i) {
    void* ud = lv_obj_get_user_data(lv_obj_get_child(liste, i));
    if (ud) free(ud);
  }
  lv_obj_clean(liste);
}

void KnausUi::onPeriphBms(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openPeripheralModal(0);
}
void KnausUi::onPeriphVictron(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openPeripheralModal(1);
}

void KnausUi::openPeripheralModal(uint8_t rolle) {
  closeModal();
  periphRole_ = rolle;
  const bool bms = rolle == 0;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* panel = mkBox(modal_, 172, 80, 680, 440, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  const bool gasSensor = rolle == BLE_DEV_MOPEKA || rolle == BLE_DEV_SENSO4S;
  mkLabel(panel, gasSensor ? "Gassensor zuordnen" : bms ? "JBD-BMS zuordnen" : "Victron zuordnen", 24, 18, TXT, &uiFont20);
  mkAction(panel, "X", 618, 9, 48, 48, nullptr, onCloseModal, this);
  bleStatus_ = mkLabel(panel, "Der Sensor sucht ... (etwa 8 Sekunden)", 24, 56, CYAN, &uiFont14);
  bleList_ = mkBox(panel, 24, 84, 632, 272, WELL, 10, LINE);
  lv_obj_set_flex_flow(bleList_, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(bleList_, 6, 0);
  lv_obj_set_style_pad_row(bleList_, 6, 0);
  mkAction(panel, "Zuordnung l\xC3\xB6schen", 24, 372, 250, 48, nullptr, onPeriphClear, this);
  readerSensor_ = readerDisplay_ = nullptr;
  if (gasSensor) {
    // Wer die Funk-Gassensoren mithoert: die Sensorbox (Vorgabe) oder das Display. Wo der
    // Empfang besser ist, haengt vom Einbauort ab - deshalb waehlbar.
    readerSensor_ = mkAction(panel, "Sensorbox liest", 290, 372, 178, 48, nullptr, onReaderSensor, this);
    readerDisplay_ = mkAction(panel, "Display liest", 476, 372, 178, 48, nullptr, onReaderDisplay, this);
    const bool dsp = deviceGasReader() == 1;
    lv_obj_set_style_bg_color(readerSensor_, lv_color_hex(dsp ? PANEL2 : SELECTED), 0);
    lv_obj_set_style_bg_color(readerDisplay_, lv_color_hex(dsp ? SELECTED : PANEL2), 0);
  } else {
    mkLabel(panel, bms ? "Ohne BMS bleibt die Batterieanzeige leer."
                       : "Victron per BLE braucht zusaetzlich den Schl\xC3\xBCssel.",
            292, 384, MUTED, &uiFont14);
  }
  periphOpen_ = true;
  periphNextRefresh_ = 0;
  if (!last_.sensorOnline && !(gasSensor && deviceGasReader() == 1)) {
    // Ohne Verbindung zum Sensor gibt es niemanden, der suchen koennte. Das
    // gehoert gesagt - sonst sucht der Nutzer den Fehler beim BMS.
    if (bleStatus_)
      lv_label_set_text(bleStatus_,
                        "Sensor-ESP nicht verbunden - erst unter \"BLE-Ger\xC3\xA4te\" koppeln.");
    return;
  }
  deviceScanPeripheral(rolle);   // Suchlauf auf dem Sensor (oder am Display) anstossen
}

void KnausUi::leserWaehlen(KnausUi* s, uint8_t leser) {
  if (!s || !s->modal_) return;
  if (deviceGasReader() == leser) return;
  deviceSetGasReader(leser);
  if (s->readerSensor_) lv_obj_set_style_bg_color(s->readerSensor_, lv_color_hex(leser ? PANEL2 : SELECTED), 0);
  if (s->readerDisplay_) lv_obj_set_style_bg_color(s->readerDisplay_, lv_color_hex(leser ? SELECTED : PANEL2), 0);
  s->periphNextRefresh_ = 0;
  if (leser == 0 && !s->last_.sensorOnline) {
    if (s->bleStatus_) lv_label_set_text(s->bleStatus_, "Sensor-ESP nicht verbunden - erst unter \"BLE-Ger\xC3\xA4te\" koppeln.");
    return;
  }
  deviceScanPeripheral(s->periphRole_);   // Liste neu aufbauen: die Suche laeuft jetzt beim neuen Leser
  showToast(leser ? "Das Display liest die Gassensoren mit" : "Die Sensorbox liest die Gassensoren mit");
}
void KnausUi::onReaderSensor(lv_event_t* e) { leserWaehlen(static_cast<KnausUi*>(lv_event_get_user_data(e)), 0); }
void KnausUi::onReaderDisplay(lv_event_t* e) { leserWaehlen(static_cast<KnausUi*>(lv_event_get_user_data(e)), 1); }

void KnausUi::pollPeripheralModal() {
  if (!modal_ || !periphOpen_) return;
  const bool gasLokal = (periphRole_ == BLE_DEV_MOPEKA || periphRole_ == BLE_DEV_SENSO4S) && deviceGasReader() == 1;
  if (!last_.sensorOnline && !gasLokal) return;   // Meldung steht schon, nicht ueberschreiben
  if (periphNextRefresh_ && static_cast<int32_t>(millis() - periphNextRefresh_) < 0) return;
  periphNextRefresh_ = millis() + 900;

  DevicePeripheral gefunden[6];
  bool laeuft = false;
  char gewaehlt[18] = {0};
  const size_t n = devicePeripheralResults(periphRole_, gefunden, 6, &laeuft, gewaehlt);

  if (bleStatus_) {
    if (laeuft) lv_label_set_text(bleStatus_, gasLokal ? "Das Display sucht ... (etwa 6 Sekunden)" : "Der Sensor sucht ... (etwa 8 Sekunden)");
    else if (n) lv_label_set_text(bleStatus_, "Ger\xC3\xA4t antippen, um es zuzuordnen:");
    else lv_label_set_text(bleStatus_, "Nichts gefunden. Ger\xC3\xA4t eingeschaltet und in Reichweite?");
  }

  periphListeLeeren(bleList_);
  for (size_t i = 0; i < n; ++i) {
    const bool aktiv = gewaehlt[0] && strcasecmp(gefunden[i].mac, gewaehlt) == 0;
    lv_obj_t* row = lv_button_create(bleList_);
    lv_obj_set_width(row, lv_pct(100)); lv_obj_set_height(row, 58);
    lv_obj_set_style_bg_color(row, lv_color_hex(aktiv ? SELECTED : PANEL2), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 8, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    mkLabel(row, gefunden[i].name[0] ? gefunden[i].name : "(ohne Namen)", 12, 8, TXT, &uiFont16);
    mkLabel(row, gefunden[i].mac, 12, 32, MUTED, &uiFont14);
    lv_obj_align(mkSignal(row, gefunden[i].rssi), LV_ALIGN_TOP_RIGHT, -14, 19);
    if (aktiv) lv_obj_align(mkLabel(row, "zugeordnet", 0, 0, GREEN, &uiFont14), LV_ALIGN_TOP_RIGHT, -57, 20);
    lv_obj_set_user_data(row, strdup(gefunden[i].mac));
    lv_obj_add_event_cb(row, onPeriphPick, LV_EVENT_CLICKED, this);
  }
}

void KnausUi::onPeriphPick(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* mac = (const char*)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (!self || !mac) return;
  // Erst probeweise verbinden, dann zeigen was dabei herauskommt. Gespeichert
  // wird die Adresse trotzdem schon - anders kann der Sensor sich nicht
  // verbinden. "Andere waehlen" macht das rueckgaengig.
  if (!deviceSelectPeripheral(self->periphRole_, mac)) { showToast("Zuordnung fehlgeschlagen"); return; }
  self->openPeripheralVerify(mac);
}

// ---- Probeverbindung bestaetigen -------------------------------------------
void KnausUi::openPeripheralVerify(const char* mac) {
  const uint8_t rolle = periphRole_;
  const bool bms = rolle == 0;
  closeModal();
  periphRole_ = rolle;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* panel = mkBox(modal_, 172, 110, 680, 380, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(panel, rolle == 3 ? "Ist das dein Gassensor?" : bms ? "Ist das deine Batterie?" : "Ist das dein Victron?", 24, 18, TXT, &uiFont20);
  mkLabel(panel, mac, 24, 54, MUTED, &uiFont14);
  periphVerifyLbl_ = mkLabel(panel, "Verbinde ...", 24, 92, CYAN, &uiFont18);
  lv_label_set_long_mode(periphVerifyLbl_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(periphVerifyLbl_, 630);
  mkLabel(panel, rolle == 3 ? "Vergleiche die H\xC3\xB6he mit dem F\xC3\xBCllstand deiner Flasche."
                 : bms ? "Vergleiche Zellenzahl, Kapazit\xC3\xA4t und Ladezustand mit deiner Batterie."
                     : "Vergleiche die Werte mit deinem Solarregler.",
          24, 232, MUTED, &uiFont14);
  // "Uebernehmen" bleibt gesperrt, solange keine Daten da sind - man soll nicht
  // etwas bestaetigen koennen, das man gar nicht gesehen hat.
  periphAcceptBtn_ = mkAction(panel, "\xC3\x9C" "bernehmen", 24, 292, 300, 52, nullptr, onPeriphAccept, this);
  lv_obj_add_state(periphAcceptBtn_, LV_STATE_DISABLED);
  if (bms) {   // vier Knoepfe: Bericht und Passwort helfen, wenn das BMS nicht antwortet
    lv_obj_set_width(periphAcceptBtn_, 150);
    mkAction(panel, "Andere w\xC3\xA4hlen", 184, 292, 150, 52, nullptr, onPeriphReject, this);
    mkAction(panel, "Bericht", 344, 292, 150, 52, nullptr, onBmsReport, this);
    mkAction(panel, "Passwort", 504, 292, 150, 52, nullptr, onBmsPassword, this);
  } else {
    mkAction(panel, "Andere w\xC3\xA4hlen", 344, 292, 300, 52, nullptr, onPeriphReject, this);
  }
  periphVerify_ = true;
  periphOpen_ = false;
  periphVerifyAt_ = millis();
}

void KnausUi::pollPeripheralVerify() {
  if (!modal_ || !periphVerify_ || !periphVerifyLbl_) return;
  const bool bms = periphRole_ == 0;
  const bool online = devicePeripheralOnline(periphRole_);
  char text[192];
  if (online) {
    if (periphRole_ == BLE_DEV_SENSO4S)
      snprintf(text, sizeof(text), tr("%.0f %%   Empfang %s"), (double)last_.gasPercent, empfangWort((int)last_.gasRssi));
    else if (periphRole_ == BLE_DEV_MOPEKA)
      snprintf(text, sizeof(text), tr("%.0f mm   Qualit\xC3\xA4t %u von 3   %.2f V Sensorbatterie"),
               (double)last_.gasHeightMm, (unsigned)last_.gasQuality, (double)(last_.gasSensorMilliV / 1000.0F));
    else if (bms)
      snprintf(text, sizeof(text), tr("%.2f V   %.0f %%   %u Zellen\n%.0f von %.0f Ah   %u Zyklen   %.0f \xC2\xB0""C"),
               (double)last_.batteryV, (double)last_.batterySoc, (unsigned)last_.cellCount,
               (double)last_.batteryRemainAh, (double)last_.batteryFullAh,
               (unsigned)last_.batteryCycles, (double)last_.batteryTemp);
    else if (std::isfinite(last_.solarPvV))
      snprintf(text, sizeof(text), tr("%.0f W   PV %.1f V   Batterie %.2f V"),
               (double)last_.solarW, (double)last_.solarPvV, (double)last_.solarBattV);
    else   // per Bluetooth meldet der Solarregler keine Panelspannung: nicht "nan" anzeigen
      snprintf(text, sizeof(text), tr("%.0f W   %.1f A   Batterie %.2f V"),
               (double)last_.solarW, (double)last_.solarA, (double)last_.solarBattV);
    lv_obj_remove_state(periphAcceptBtn_, LV_STATE_DISABLED);
  } else {
    // Warum keine Daten kommen, meldet der Sensor als Code (aelterer Sensor: kein Code).
    const uint8_t code = bms ? last_.bmsDiag : (periphRole_ == BLE_DEV_VICTRON ? last_.solarDiag : 0);
    const char* grund = peripheralDiagText(periphRole_, code);
    if (millis() - periphVerifyAt_ < 20000) {
      const unsigned long s = (unsigned long)((millis() - periphVerifyAt_) / 1000);
      char kopf[48];
      snprintf(kopf, sizeof(kopf), tr("Verbinde ... (%lu s)"), s);
      if (grund && s >= 6) snprintf(text, sizeof(text), "%s\n%s", kopf, tr(grund));
      else snprintf(text, sizeof(text), "%s", kopf);
    } else if (grund) {
      snprintf(text, sizeof(text), "%s\n%s", tr("Keine Daten."), tr(grund));
    } else {
      // Nach 20 s ohne Daten und ohne Grund ist es sehr wahrscheinlich das falsche Geraet -
      // etwa eine Steckdose, die nur einen Namen bewirbt.
      snprintf(text, sizeof(text), "%s", tr("Keine Daten. Vermutlich das falsche Ger\xC3\xA4t\noder es ist nicht in Reichweite."));
    }
  }
  lv_label_set_text(periphVerifyLbl_, text);
}

void KnausUi::onPeriphAccept(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  showToast("Zuordnung gespeichert");
  if (self) { self->periphVerify_ = false; self->closeModal(); }
}

void KnausUi::onBmsPassword(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (self) self->openBmsPasswordModal();
}

void KnausUi::openBmsPasswordModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 212, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "BMS-Passwort", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "Genau 6 Zeichen. Leer lassen = Werkspasswort 123123.", 24, 62, MUTED, &uiFont14);
  wifiTA_ = lv_textarea_create(p);   // dieselbe Eingabe wie beim WLAN-Passwort, hier sichtbar
  lv_textarea_set_one_line(wifiTA_, true);
  lv_textarea_set_max_length(wifiTA_, 6);
  lv_obj_set_pos(wifiTA_, 24, 86); lv_obj_set_size(wifiTA_, 640, 54);
  lv_obj_set_style_text_font(wifiTA_, &uiFont20, 0);
  mkAction(p, "Speichern", 700, 86, 200, 54, nullptr, onBmsPasswordSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_, 944, 348); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, wifiTA_);
}

void KnausUi::onBmsPasswordSave(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  const char* pw = self->wifiTA_ ? lv_textarea_get_text(self->wifiTA_) : "";
  const size_t n = pw ? strlen(pw) : 0;
  if (n != 0 && n != 6) { showToast("Bitte genau 6 Zeichen eingeben"); return; }
  const bool ok = deviceSetBmsPassword(pw ? pw : "");
  showToast(ok ? "Passwort gesendet, das BMS wird neu angemeldet" : "Senden fehlgeschlagen");
  self->closeModal();
}

void KnausUi::onBmsReport(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (self) self->openBmsReportModal();
}

void KnausUi::openBmsReportModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 24, 12, 976, 520, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "BMS-Bericht", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 912, 7, 48, 48, nullptr, onCloseModal, this);
  char text[520];
  if (deviceBmsReport(text, sizeof(text)) == 0)
    snprintf(text, sizeof(text), "%s", tr("Noch kein Bericht. Er entsteht, wenn das BMS etwa 20 Sekunden lang nicht antwortet."));
  lv_obj_t* l = mkLabel(p, text, 24, 66, CYAN, &uiFont16);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(l, 920);
}

void KnausUi::onPeriphReject(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  const uint8_t rolle = self->periphRole_;
  deviceClearPeripheral(rolle);      // Probeverbindung wieder aufheben
  self->periphVerify_ = false;
  self->openPeripheralModal(rolle);  // zurueck zur Liste
}

void KnausUi::onPeriphClear(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  deviceClearPeripheral(self->periphRole_);
  showToast("Zuordnung gel\xC3\xB6scht");
  self->periphNextRefresh_ = millis() + 500;
}

void KnausUi::openBleModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);  // Tap ausserhalb schliesst
  lv_obj_t* panel = mkBox(modal_, 232, 110, 560, 380, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);  // Klicks im Panel nicht schliessen
  mkLabel(panel, "BLE-Ger\xC3\xA4te suchen", 24, 18, TXT, &uiFont20);
  mkAction(panel, "X", 498, 9, 48, 48, nullptr, onCloseModal, this);
  bleStatus_ = mkLabel(panel, "Suche nach Sensoren ...", 24, 56, CYAN, &uiFont16);
  bleList_ = mkBox(panel, 24, 88, 512, 272, WELL, 10, LINE);
  lv_obj_set_flex_flow(bleList_, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(bleList_, 6, 0);
  lv_obj_set_style_pad_row(bleList_, 6, 0);
  deviceBleScan();
  bleScanning_ = true; bleScanSeen_ = false; bleScanStart_ = millis();
}

void KnausUi::pollBleModal() {
  if (!modal_ || !bleScanning_) return;
  if (deviceBleScanBusy()) { bleScanSeen_ = true; return; }
  if (!bleScanSeen_ && millis() - bleScanStart_ < 9000) return;  // auf Scan-Start warten
  bleScanning_ = false;
  DeviceBleFound found[8];
  const size_t n = deviceBleResults(found, 8);
  if (bleStatus_) lv_label_set_text(bleStatus_, n ? "Ger\xC3\xA4t zum Koppeln w\xC3\xA4hlen:" : "Kein Sensor gefunden");
  for (size_t i = 0; i < n; ++i) {
    lv_obj_t* row = lv_button_create(bleList_);
    lv_obj_set_width(row, lv_pct(100)); lv_obj_set_height(row, 56);
    lv_obj_set_style_bg_color(row, lv_color_hex(found[i].active ? SELECTED : PANEL2), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 8, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    mkLabel(row, found[i].name.length() ? found[i].name.c_str() : "Caravan-Sensor", 12, 8, TXT, &uiFont16);
    mkLabel(row, found[i].mac.c_str(), 12, 32, MUTED, &uiFont14);
    lv_obj_align(mkSignal(row, found[i].rssi), LV_ALIGN_TOP_RIGHT, -14, 19);
    lv_obj_set_user_data(row, strdup(found[i].mac.c_str()));
    lv_obj_add_event_cb(row, onBlePick, LV_EVENT_CLICKED, this);
  }
}

void KnausUi::onBlePick(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* mac = (const char*)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  const bool ok = mac && deviceSelectSensor(mac);
  self->closeModal();
  showToast(ok ? "Sensor gekoppelt" : "Kopplung fehlgeschlagen");
}

// Effektive Helligkeit ans PWM-Backlight geben: im Nachtfenster gilt die Nacht-
// Helligkeit, sonst die Slider-Helligkeit. Nie ganz aus (>=6%).
void KnausUi::applyDim() {
  int pct = autoDimActive_ ? dimNightPct_ : brightnessPct_;
  if (pct < 6) pct = 6;
  if (pct > 100) pct = 100;
  deviceSetBacklight(pct);
}

// Zeitfenster pruefen und bei Zustandswechsel neu dimmen (kein Flackern, da nur
// bei Wechsel). Ueber Mitternacht (Start > Ende) wird korrekt behandelt.
void KnausUi::applyAutoDim() {
  bool active = false;
  if (autoDimOn_) {
    const time_t now = time(nullptr);
    if (now > 1700000000) {  // NTP-Uhr gueltig
      struct tm tmv; localtime_r(&now, &tmv);
      const int cur = tmv.tm_hour * 60 + tmv.tm_min;
      if (dimSun_) {
        // Zeitversatz zu UTC aus der eingestellten Zeitzone ableiten (Sommerzeit
        // inklusive): Differenz zwischen lokaler und UTC-Tageszeit.
        struct tm gmv; gmtime_r(&now, &gmv);
        int versatz = cur - (gmv.tm_hour * 60 + gmv.tm_min);
        if (versatz > 720) versatz -= 1440;
        if (versatz < -720) versatz += 1440;
        const sonnenstand::Ort& ort = sonnenstand::ort(dimOrt_);
        const sonnenstand::Zeiten z = sonnenstand::berechne(tmv.tm_yday + 1, ort.breite, ort.laenge, versatz);
        active = sonnenstand::istNacht(z, cur, dimOff_);
        char t[64];
        if (z.art == sonnenstand::Art::Polartag) snprintf(t, sizeof(t), "Polartag - es wird nie abgedunkelt");
        else if (z.art == sonnenstand::Art::Polarnacht) snprintf(t, sizeof(t), "Polarnacht - immer abgedunkelt");
        else {
          const int von = (z.untergangMin + dimOff_) % 1440;
          const int bis = ((z.aufgangMin - dimOff_) % 1440 + 1440) % 1440;
          snprintf(t, sizeof(t), tr("Heute dunkel von %02d:%02d bis %02d:%02d"), von / 60, von % 60, bis / 60, bis % 60);
        }
        setDimHint(t);
      } else if (dimStartMin_ != dimEndMin_) {
        active = dimStartMin_ < dimEndMin_ ? (cur >= dimStartMin_ && cur < dimEndMin_)
                                           : (cur >= dimStartMin_ || cur < dimEndMin_);
      }
    } else if (dimSun_) {
      setDimHint("Uhr nicht gestellt - Sonnenstand unbekannt");
    }
  }
  // Frueher wurde applyDim() NUR bei einem Zustandswechsel gerufen. Die
  // Aufrufer erzwangen davor autoDimActive_=false; ergab die Neuberechnung
  // ebenfalls false, blieb die Helligkeit auf dem Nachtwert stehen, obwohl der
  // Zustand "aus" sagte. Der Zustand wird jetzt immer uebernommen, und die
  // Helligkeit immer dann neu gesetzt, wenn sie sich aendern koennte.
  const bool wechsel = (active != autoDimActive_);
  autoDimActive_ = active;
  if (wechsel || dimErzwingen_) { dimErzwingen_ = false; applyDim(); }
}

// Weboberflaeche oder Handy haben Helligkeit oder Abdunkeln geaendert: Regler und Werte neu laden.
void KnausUi::reloadDimFromDevice() {
  brightnessPct_ = deviceLoadBrightness();
  autoDimOn_ = deviceLoadAutoDimOn();
  dimStartMin_ = deviceLoadAutoDimStart();
  dimEndMin_ = deviceLoadAutoDimEnd();
  dimNightPct_ = deviceLoadAutoDimNightPct();
  dimSun_ = deviceLoadDimSun();
  dimOrt_ = deviceLoadDimOrt(); if (dimOrt_ < 0 || dimOrt_ >= sonnenstand::kOrtAnzahl) dimOrt_ = 1;
  dimOff_ = deviceLoadDimOffset(); if (dimOff_ < 0) dimOff_ = 0; if (dimOff_ > 60) dimOff_ = 60;
  dimOff_ = (dimOff_ / 15) * 15;
  if (brightnessSlider_) lv_slider_set_value(brightnessSlider_, brightnessPct_, LV_ANIM_OFF);
  if (autoDimSwitch_) setSwitchState(autoDimSwitch_, autoDimOn_);
  if (dimStartDrop_) lv_dropdown_set_selected(dimStartDrop_, dimStartMin_ / 30);
  if (dimEndDrop_) lv_dropdown_set_selected(dimEndDrop_, dimEndMin_ / 30);
  if (dimNightDrop_) lv_dropdown_set_selected(dimNightDrop_, (dimNightPct_ / 10) - 1);
  if (dimOrtDrop_) lv_dropdown_set_selected(dimOrtDrop_, dimOrt_);
  if (dimOffDrop_) lv_dropdown_set_selected(dimOffDrop_, dimOff_ / 15);
  showDimMode();
  dimErzwingen_ = true;
  applyAutoDim();
}

void KnausUi::onToggleAutoDim(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->autoDimOn_ = !self->autoDimOn_;
  setSwitchState(self->autoDimSwitch_, self->autoDimOn_);
  deviceSaveAutoDim(self->autoDimOn_, self->dimStartMin_, self->dimEndMin_, self->dimNightPct_);
  self->dimErzwingen_ = true;   // Helligkeit in jedem Fall neu anwenden
  self->showDimMode();          // Hinweiszeile zuruecksetzen, applyAutoDim ergaenzt sie bei "an"
  self->applyAutoDim();
  showToast(self->autoDimOn_ ? "Auto-Abdunkeln: an" : "Auto-Abdunkeln: aus");
}

void KnausUi::onAutoDimTime(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (self->dimStartDrop_) self->dimStartMin_ = lv_dropdown_get_selected(self->dimStartDrop_) * 30;
  if (self->dimEndDrop_) self->dimEndMin_ = lv_dropdown_get_selected(self->dimEndDrop_) * 30;
  if (self->dimNightDrop_) self->dimNightPct_ = (lv_dropdown_get_selected(self->dimNightDrop_) + 1) * 10;
  deviceSaveAutoDim(self->autoDimOn_, self->dimStartMin_, self->dimEndMin_, self->dimNightPct_);
  self->dimErzwingen_ = true;   // Fenster/Prozent geaendert -> Helligkeit neu anwenden
  self->applyAutoDim();
}

// Hinweiszeile unter dem Schalter; nur neu setzen, wenn sich der Text aendert.
void KnausUi::setDimHint(const char* text) {
  if (!autoDimHint_) return;
  const char* alt = lv_label_get_text(autoDimHint_);
  if (alt && strcmp(alt, text) == 0) return;
  lv_label_set_text(autoDimHint_, text);
}

// Je nach Modus die passenden Bedienelemente zeigen: Start/Ende oder Ort/Vorlauf.
// Die Nacht-Helligkeit gilt in beiden und bleibt an ihrem Platz.
void KnausUi::showDimMode() {
  for (lv_obj_t* o : dimFestObj_) if (o) { if (dimSun_) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); }
  for (lv_obj_t* o : dimSunObj_) if (o) { if (dimSun_) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }
  for (int i = 0; i < 2; ++i)
    if (dimModeBtn_[i]) lv_obj_set_style_bg_color(dimModeBtn_[i],
        lv_color_hex(((i == 1) == dimSun_) ? SELECTED : PANEL2), 0);
  setDimHint(dimSun_ ? "Dimmt nach Sonnenstand auf die Nacht-Helligkeit"
                     : "Dimmt im Zeitfenster auf die Nacht-Helligkeit");
}

void KnausUi::onDimMode(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const bool sun = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))) == 1;
  self->dimSun_ = sun;
  deviceSaveDimSun(self->dimSun_, self->dimOrt_, self->dimOff_);
  self->showDimMode();
  self->dimErzwingen_ = true;
  self->applyAutoDim();
  showToast(sun ? "Abdunkeln nach Sonnenstand" : "Abdunkeln nach festen Zeiten");
}

void KnausUi::onDimSun(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (self->dimOrtDrop_) self->dimOrt_ = (int)lv_dropdown_get_selected(self->dimOrtDrop_);
  if (self->dimOffDrop_) self->dimOff_ = 15 * (int)lv_dropdown_get_selected(self->dimOffDrop_);
  deviceSaveDimSun(self->dimSun_, self->dimOrt_, self->dimOff_);
  self->dimErzwingen_ = true;
  self->applyAutoDim();
}

void KnausUi::onBrightness(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  lv_obj_t* s = static_cast<lv_obj_t*>(lv_event_get_target(e));
  self->brightnessPct_ = lv_slider_get_value(s);
  self->applyDim();  // respektiert das Nachtfenster (dimmt nicht ueber die Nacht-Helligkeit hoch)
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) deviceSaveDisplay(self->brightnessPct_, deviceLoadNight());
}

void KnausUi::onToggleDemo(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->demoOn_ = !self->demoOn_;
  setSwitchState(self->demoSwitch_, self->demoOn_);
  deviceSetDemo(self->demoOn_);
  showToast(self->demoOn_ ? "Demo-Daten: an" : "Demo-Daten: aus");
}

// ---- Gaswaage-Kalibrierung ----
void KnausUi::onGasTare(lv_event_t*) { showToast(deviceGasTare() ? "Waage-Tara gesetzt" : "Sensor offline"); }
static void gasCapWaehlen(KnausUi* s, float kg, lv_obj_t* a, lv_obj_t* b, lv_obj_t* c, lv_obj_t* gewaehlt) {
  (void)s; (void)kg;
  lv_obj_t* alle[3] = {a, b, c};
  for (lv_obj_t* o : alle)
    if (o) lv_obj_set_style_bg_color(o, lv_color_hex(o == gewaehlt ? SELECTED : PANEL2), 0);
}
void KnausUi::onGasCap11(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e)); s->gasSelCap_ = 11.0F;
  gasCapWaehlen(s, 11.0F, s->gas11_, s->gas5_, nullptr, s->gas11_);
}
void KnausUi::onGasCap5(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e)); s->gasSelCap_ = 5.0F;
  gasCapWaehlen(s, 5.0F, s->gas11_, s->gas5_, nullptr, s->gas5_);
}
// Laufender Rohwert im Dialog, damit sichtbar ist, dass die Waage reagiert.
void KnausUi::pollGasModal() {
  if (!modal_ || !gasOpen_ || !gasRawLbl_) return;
  const float faktor = deviceGasScale();
  const bool kalibriert = faktor != 0.0F && faktor != 1.0F;
  char text[80];
  snprintf(text, sizeof(text), tr("Rohwert: %.0f   |   %s"), (double)deviceGasRaw(),
           kalibriert ? "kalibriert" : "noch nicht kalibriert");
  const char* cur = lv_label_get_text(gasRawLbl_);
  if (!cur || strcmp(cur, text) != 0) lv_label_set_text(gasRawLbl_, text);

  // Nach dem Kalibrieren auf den BELEG warten, statt Erfolg zu behaupten. Der
  // Sensor bricht bei "kaum Unterschied zur Tara" oder stummem HX711 ab und
  // meldet das nur im Serienmonitor - ohne diese Pruefung saehe der Nutzer am
  // Display eine Erfolgsmeldung fuer etwas, das nicht stattgefunden hat.
  if (!gasWartet_) return;
  if (kalibriert && faktor != gasFaktorVorher_) {
    gasWartet_ = false;
    char m[64];
    snprintf(m, sizeof(m), tr("Kalibriert: %.0f Rohwerte je kg"), (double)faktor);
    showToast(m);
  } else if (static_cast<int32_t>(millis() - gasWartetBis_) >= 0) {
    gasWartet_ = false;
    showToast("Kalibrierung hat NICHT gegriffen - Gewicht zu leicht oder Waage stumm");
  }
}

// Aus dem aufgelegten Referenzgewicht berechnet der Sensor, wie viele Rohwerte
// ein Kilogramm sind, und speichert das dauerhaft.
void KnausUi::onGasCalibrate(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self || !self->gasRefTA_) return;
  String eingabe = lv_textarea_get_text(self->gasRefTA_);
  eingabe.replace(',', '.');
  const float kg = eingabe.toFloat();
  if (kg < 0.5F) { showToast("Bitte das aufgelegte Gewicht in kg eintragen"); return; }
  self->gasFaktorVorher_ = deviceGasScale();
  self->gasWartet_ = true;
  self->gasWartetBis_ = millis() + 6000;
  deviceGasCalibrate(kg);
  showToast("Kalibrierung gesendet - warte auf Bestaetigung");
}

void KnausUi::onGasSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* txt = s->gasTA_ ? lv_textarea_get_text(s->gasTA_) : "";
  char buf[16]; snprintf(buf, sizeof(buf), "%s", txt ? txt : "");
  for (char* p = buf; *p; ++p) if (*p == ',') *p = '.';
  float tareKg = atof(buf);
  if (tareKg <= 0) { showToast("Bitte Leergewicht eingeben"); return; }
  const bool ok = deviceGasSetBottle(tareKg, s->gasSelCap_);
  showToast(ok ? "Gas-Kalibrierung gespeichert" : "Sensor offline");
  s->closeModal();
}

void KnausUi::openGasModal() {
  closeModal();
  bleList_ = nullptr; bleStatus_ = nullptr; bleScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  // Bedien-Panel OBEN, Tastenfeld UNTEN. Ein ZAHLEN-Feld braucht keine halbe
  // Bildschirmhoehe: vorher nahm es 348 von 600 Pixeln, waehrend der ganze
  // Bedienteil in 212 gepresst war und zwischen Schritt 4 und den Tasten
  // 16 Pixel blieben. Jetzt 280 oben, 288 unten - bei vier Tastenreihen sind
  // das immer noch 72 Pixel je Reihe, bequem fuer den Finger.
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 280, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Gas: Waage", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  addGasSourceRow(p);
  mkLabel(p, "1. Waage leer (ohne Flasche)", 24, 64, MUTED, &uiFont14);
  mkAction(p, "Waage leer kalibrieren", 24, 88, 260, 56, nullptr, onGasTare, this);
  mkLabel(p, "2. Flaschen-Leergewicht (kg)", 316, 64, MUTED, &uiFont14);
  gasTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(gasTA_, true);
  lv_textarea_set_accepted_chars(gasTA_, "0123456789.,");
  lv_textarea_set_max_length(gasTA_, 6);
  lv_textarea_set_placeholder_text(gasTA_, "z.B. 11.3");
  lv_obj_set_pos(gasTA_, 316, 88); lv_obj_set_size(gasTA_, 190, 56);
  lv_obj_set_style_text_font(gasTA_, &uiFont20, 0);
  lv_obj_add_event_cb(gasTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "3. Flaschengr\xC3\xB6\xC3\x9F" "e", 540, 64, MUTED, &uiFont14);
  gas11_ = mkAction(p, "11 kg", 540, 88, 66, 56, nullptr, onGasCap11, this);
  gas5_ = mkAction(p, "5 kg", 612, 88, 66, 56, nullptr, onGasCap5, this);
  mkAction(p, "Speichern", 762, 88, 158, 56, nullptr, onGasSave, this);
  // Schritt 4 ist neu und ZWINGEND: ohne ihn kennt der Sensor den Umrechnungs-
  // faktor zwischen Rohwert und Kilogramm nicht und die Gasanzeige bleibt leer.
  mkLabel(p, "4. Bekanntes Gewicht auflegen, dessen kg eintragen, dann kalibrieren:",
          24, 166, MUTED, &uiFont14);
  gasRefTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(gasRefTA_, true);
  lv_textarea_set_accepted_chars(gasRefTA_, "0123456789.,");
  lv_textarea_set_max_length(gasRefTA_, 6);
  lv_textarea_set_placeholder_text(gasRefTA_, "z.B. 24.0");
  lv_obj_set_pos(gasRefTA_, 24, 192); lv_obj_set_size(gasRefTA_, 190, 56);
  lv_obj_set_style_text_font(gasRefTA_, &uiFont20, 0);
  lv_obj_add_event_cb(gasRefTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkAction(p, "Kalibrieren", 226, 192, 180, 56, nullptr, onGasCalibrate, this);
  // Auf Hoehe der Knopfmitte, damit die Zeile nicht wie angeklebt wirkt.
  gasRawLbl_ = mkLabel(p, "Rohwert: --", 428, 210, CYAN, &uiFont16);
  gasOpen_ = true;
  gasWartet_ = false;
  // Keyboard direkt am unteren Bildschirmrand (voll sichtbar)
  // In kb_ und NICHT in eine oertliche Variable: onKbFocus greift darauf zu,
  // wenn der Nutzer das Feld wechselt. Ohne das blieb das Tastenfeld fest an
  // Feld 2 gebunden - eine Eingabe fuer Schritt 4 landete unbemerkt beim
  // Flaschen-Leergewicht und wurde von "Speichern" dauerhaft uebernommen.
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 288);
  lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, gasTA_);
  gasSelCap_ = 11.0F;
  lv_obj_set_style_bg_color(gas11_, lv_color_hex(SELECTED), 0);  // 11 kg vorgewaehlt
}

// ============================================================================
// Gas: Quelle (Aus / Waage / Mopeka), Messwerte, Mopeka-Einstellungen
// ============================================================================

// Welche Quelle gilt gerade? Der Sensor meldet die wirksame, solange er einen
// Bericht schickt; sonst (aelterer Sensor, Verbindung weg) gilt die Wahl am Display.
static uint8_t gasQuelleVon(const Telemetry& t) {
  return t.gasReportKnown ? t.gasSource : deviceGasSource();
}

// Zustand, den der Senso4s selbst meldet (BleLink.h: quality). nullptr = in Ordnung.
static const char* senso4sZustand(const Telemetry& t) {
  if (!t.gasReportKnown || !(t.gasFlags & GAS_FLAG_SEEN)) return nullptr;
  switch (t.gasQuality) {
    case 1: return "Nullabgleich fehlt - Flasche abnehmen und abgleichen";
    case 2: return "Sensorbatterie leer - bitte wechseln";
    case 3: return "Einrichtungsfehler - Leergewicht und Gasmenge pr\xC3\xBC" "fen";
    case 4: return "Sensor startet ...";
    default: return nullptr;
  }
}

// Warnungen der PLUS-Ausfuehrung als Text ("Neigung, Bewegung"); leer = keine.
static void senso4sWarnungen(uint8_t warn, char* out, size_t n) {
  out[0] = '\0';
  static const struct { uint8_t bit; const char* name; } kW[] = {{2, "Neigung"}, {4, "Bewegung"}, {1, "Temperatur"}};
  for (const auto& w : kW) {
    if (!(warn & w.bit)) continue;
    const size_t len = strlen(out);
    snprintf(out + len, n - len, "%s%s", len ? ", " : "", tr(w.name));
  }
}

// Kachel auf der Uebersicht: Quelle in der Unterzeile und Warnfarben. Die Warnung
// gilt nur fuer einen GUELTIGEN Wert - ohne Messung gibt es nichts zu warnen.
void KnausUi::updateGasTile(const Telemetry& t) {
  if (!gasWarnLoaded_) { deviceLoadGasWarn(gasLowPct_, gasBattPct_); gasWarnLoaded_ = true; }
  const uint8_t quelle = gasQuelleVon(t);
  const bool bekannt = (t.gasKgKnown || t.gasKnown) && !gasBad_;   // unplausible Werte loesen keine Warnung aus
  const bool niedrig = bekannt && gasLowPct_ > 0 && t.gasPercent <= (float)gasLowPct_;
  const int battNow = gasBatteriePct(t, quelle);
  const bool batt = (battNow >= 0 && gasBattPct_ > 0 && battNow <= gasBattPct_) ||
                    (quelle == GAS_SRC_SENSO4S && t.gasReportKnown && (t.gasFlags & GAS_FLAG_SEEN) && t.gasQuality == 2);
  if (gasCaption_) {
    char text[32];
    if (niedrig) snprintf(text, sizeof(text), "Gas - fast leer");
    else if (batt) snprintf(text, sizeof(text), "Gas - Batterie");
    else snprintf(text, sizeof(text), "Gas - Reichweite");
    const char* cur = lv_label_get_text(gasCaption_);
    if (!cur || strcmp(cur, text) != 0) lv_label_set_text(gasCaption_, text);
    lv_obj_set_style_text_color(gasCaption_, lv_color_hex(niedrig ? REDC : batt ? AMBER : MUTED), 0);
  }
  if (gasKg_) lv_obj_set_style_text_color(gasKg_, lv_color_hex(niedrig ? REDC : TXT), 0);
  // Beim ERSTEN Eintreten melden, nicht bei jedem Aktualisieren.
  if (niedrig && !gasWarnLow_) {
    char m[48]; snprintf(m, sizeof(m), tr("Gas niedrig: %.0f %%"), (double)t.gasPercent); showToast(m);
  }
  if (batt && !gasWarnBatt_) showToast("Gassensor: Batterie schwach");
  gasWarnLow_ = niedrig;
  gasWarnBatt_ = batt;
}

// Drei Knoepfe oben im Dialog; der gewaehlte ist hervorgehoben.
void KnausUi::addGasSourceRow(lv_obj_t* p) {
  const uint8_t q = deviceGasSource();
  lv_obj_t* b0 = mkAction(p, "Aus", 300, 4, 100, 48, nullptr, onGasSrcOff, this);
  lv_obj_t* b1 = mkAction(p, "Waage", 408, 4, 110, 48, nullptr, onGasSrcHx, this);
  lv_obj_t* b2 = mkAction(p, "Mopeka", 526, 4, 110, 48, nullptr, onGasSrcMop, this);
  lv_obj_t* b3 = mkAction(p, "Senso4s", 644, 4, 120, 48, nullptr, onGasSrcSen, this);
  lv_obj_t* sel = q == GAS_SRC_OFF ? b0 : q == GAS_SRC_HX711 ? b1 : q == GAS_SRC_MOPEKA ? b2 : b3;
  lv_obj_set_style_bg_color(sel, lv_color_hex(SELECTED), 0);
}

void KnausUi::setGasSource(uint8_t quelle) {
  const bool ok = deviceSetGasSource(quelle);
  sensorOn_[3] = quelle != GAS_SRC_OFF;
  if (sensorSw_[3]) setSwitchState(sensorSw_[3], sensorOn_[3]);
  applySensorVisibility();
  showToast(!ok ? "Gas-Quelle gespeichert - Sensor offline, wird beim Verbinden \xC3\xBC" "bernommen"
            : quelle == GAS_SRC_OFF ? "Gas: aus" : quelle == GAS_SRC_HX711 ? "Gas: Waage"
            : quelle == GAS_SRC_MOPEKA ? "Gas: Mopeka" : "Gas: Senso4s");
  if (quelle == GAS_SRC_OFF) closeModal();
  else if (quelle == GAS_SRC_HX711) openGasModal();
  else openMopekaModal();
}
void KnausUi::onGasSrcOff(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->setGasSource(GAS_SRC_OFF); }
void KnausUi::onGasSrcHx(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->setGasSource(GAS_SRC_HX711); }
void KnausUi::onGasSrcMop(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->setGasSource(GAS_SRC_MOPEKA); }
void KnausUi::onGasSrcSen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->setGasSource(GAS_SRC_SENSO4S); }

// "Gas" in den Einstellungen: der Dialog der gewaehlten Quelle. Bei "Aus" der
// der Waage, denn der enthaelt die Quellenwahl, mit der man wieder einschaltet.
void KnausUi::openGasSettings() {
  const uint8_t q = deviceGasSource();
  if (q == GAS_SRC_MOPEKA || q == GAS_SRC_SENSO4S) openMopekaModal(); else openGasModal();
}
void KnausUi::onGasOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openGasSettings(); }
void KnausUi::onGasDetail(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openGasDetail(); }

// ---- Messwerte (Kachel angetippt) ----------------------------------------------
// Liefert die Messwerte in `out` und eine Zeile Hinweis/Warnung in `hint`.
// Rueckgabe true = Warnung (rot), false = Hinweis (gelb) oder leer.
static bool gasDetailText(const Telemetry& t, int lowPct, int battPct,
                          char* out, size_t n, char* hint, size_t hn) {
  const uint8_t quelle = gasQuelleVon(t);
  const bool bekannt = t.gasKgKnown || t.gasKnown;
  char proz[40] = "--";
  if (bekannt) snprintf(proz, sizeof(proz), "%.0f %%   (%.1f kg)", (double)t.gasPercent, (double)t.gasKg);
  hint[0] = '\0';
  bool kritisch = false;
  const bool niedrig = bekannt && lowPct > 0 && t.gasPercent <= (float)lowPct;
  if (quelle == GAS_SRC_MOPEKA) {
    const bool gesehen = t.gasReportKnown && (t.gasFlags & GAS_FLAG_SEEN);
    const bool gueltig = t.gasReportKnown && (t.gasFlags & GAS_FLAG_VALID);
    char hoehe[24] = "--", temp[24] = "--", batt[40] = "--", qual[40] = "--", alter[32] = "--";
    if (gueltig) {
      snprintf(hoehe, sizeof(hoehe), "%.0f mm", (double)t.gasHeightMm);
      if (t.gasAgeS != 0xFFFF) snprintf(alter, sizeof(alter), tr("vor %u s"), (unsigned)t.gasAgeS);
    }
    if (gesehen) {
      snprintf(temp, sizeof(temp), "%d \xC2\xB0""C", (int)t.gasTempC);
      snprintf(batt, sizeof(batt), tr("%.2f V  (ca. %d %%)"), (double)(t.gasSensorMilliV / 1000.0F),
               mopekaBatteriePct(t.gasSensorMilliV));
      snprintf(qual, sizeof(qual), tr("%u von 3"), (unsigned)t.gasQuality);
    }
    const char* hinweis = "";
    if (!t.sensorOnline) hinweis = "Sensor-ESP nicht verbunden";
    else if (!t.gasReportKnown) hinweis = "Sensor meldet keine Gasdaten";
    else if (!(t.gasFlags & GAS_FLAG_PAIRED)) hinweis = "Kein Mopeka ausgew\xC3\xA4hlt - bitte unter Einstellungen ausw\xC3\xA4hlen";
    else if (!gesehen) hinweis = "Noch kein Paket vom Sensor geh\xC3\xB6rt";
    else if (!gueltig) hinweis = "Keine Daten (zu lange her oder Qualit\xC3\xA4t zu niedrig)";
    else if (!(t.gasFlags & GAS_FLAG_CALIBRATED)) hinweis = "H\xC3\xB6he gemessen - leer/voll noch nicht gespeichert";
    snprintf(out, n,
             tr("Quelle: Mopeka%s\nF\xC3\xBCllstand: %s\nF\xC3\xBC" "llh\xC3\xB6he: %s\nTemperatur: %s\nSensorbatterie: %s\nSignalqualit\xC3\xA4t: %s\nLetzte Messung: %s"),
             (t.gasFlags & GAS_FLAG_SIMULATION) ? " (Simulation)" : "", proz, hoehe, temp, batt, qual, alter);
    if (niedrig) { snprintf(hint, hn, tr("ACHTUNG: Gas niedrig (unter %d %%)"), lowPct); kritisch = true; }
    else if (gesehen && battPct > 0 && mopekaBatteriePct(t.gasSensorMilliV) <= battPct) {
      snprintf(hint, hn, "ACHTUNG: Sensorbatterie schwach"); kritisch = true;
    } else snprintf(hint, hn, "%s", hinweis);
  } else if (quelle == GAS_SRC_SENSO4S) {
    const bool gesehen = t.gasReportKnown && (t.gasFlags & GAS_FLAG_SEEN);
    const bool gueltig = t.gasReportKnown && (t.gasFlags & GAS_FLAG_VALID);
    char alter[32] = "--", batt[16] = "--", warn[64];
    if (gueltig && t.gasAgeS != 0xFFFF) snprintf(alter, sizeof(alter), tr("vor %u s"), (unsigned)t.gasAgeS);
    const int bp = gasBatteriePct(t, quelle);
    if (bp >= 0) snprintf(batt, sizeof(batt), "%d %%", bp);
    senso4sWarnungen(gesehen ? (t.gasHardwareId >> 4) & 7 : 0, warn, sizeof(warn));
    const char* hinweis = "";
    if (!t.sensorOnline) hinweis = "Sensor-ESP nicht verbunden";
    else if (!t.gasReportKnown) hinweis = "Sensor meldet keine Gasdaten";
    else if (!(t.gasFlags & GAS_FLAG_PAIRED)) hinweis = "Kein Senso4s ausgew\xC3\xA4hlt - bitte unter Einstellungen ausw\xC3\xA4hlen";
    else if (!gesehen) hinweis = "Noch kein Rundruf geh\xC3\xB6rt - Sensor in Reichweite?";
    else if (senso4sZustand(t)) hinweis = senso4sZustand(t);
    else if (!gueltig) hinweis = "Keine Daten (zuletzt vor zu langer Zeit)";
    snprintf(out, n, tr("Quelle: Senso4s%s\nF\xC3\xBCllstand: %s\nSensorbatterie: %s\nLetzte Messung: %s"),
             (t.gasFlags & GAS_FLAG_SIMULATION) ? " (Simulation)" : "", proz, batt, alter);
    if (niedrig) { snprintf(hint, hn, tr("ACHTUNG: Gas niedrig (unter %d %%)"), lowPct); kritisch = true; }
    else if (gesehen && bp >= 0 && battPct > 0 && bp <= battPct) {
      snprintf(hint, hn, "ACHTUNG: Sensorbatterie schwach"); kritisch = true;
    } else if (warn[0]) { snprintf(hint, hn, tr("ACHTUNG: Sensor meldet %s"), warn); kritisch = true; }
    else snprintf(hint, hn, "%s", hinweis);
  } else {
    const float faktor = t.gasScale;
    const bool kal = faktor != 0.0F && faktor != 1.0F;
    snprintf(out, n, tr("Quelle: Waage\nF\xC3\xBCllstand: %s\nRohwert: %.0f\nKalibrierung: %s"),
             proz, (double)t.gasRaw, kal ? "vorhanden" : "noch nicht kalibriert");
    if (niedrig) { snprintf(hint, hn, tr("ACHTUNG: Gas niedrig (unter %d %%)"), lowPct); kritisch = true; }
  }
  comma(out);
  return kritisch;
}

void KnausUi::openGasDetail() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  // Rechts neben der Navigation (die endet bei x = 190), damit sie nicht verdeckt wird.
  lv_obj_t* panel = mkBox(modal_, 277, 70, 660, 460, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(panel, "Gas", 24, 18, TXT, &uiFont20);
  mkAction(panel, "X", 596, 9, 48, 48, nullptr, onCloseModal, this);
  gasDetailLbl_ = mkLabel(panel, "", 24, 64, TXT, &uiFont18);
  lv_label_set_long_mode(gasDetailLbl_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(gasDetailLbl_, 612);
  lv_obj_set_style_text_line_space(gasDetailLbl_, 8, 0);
  gasDetailHint_ = mkLabel(panel, "", 24, 300, AMBER, &uiFont18);
  lv_label_set_long_mode(gasDetailHint_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(gasDetailHint_, 612);
  if (gasQuelleVon(last_) == GAS_SRC_SENSO4S) {
    mkLabel(panel, "Der Senso4s misst alle 15 Minuten. Leergewicht, Gasmenge und", 24, 356, MUTED, &uiFont14);
    mkLabel(panel, "Nullabgleich stellt man unter Einstellungen ein.", 24, 378, MUTED, &uiFont14);
  } else {
    mkLabel(panel, "Die Mopeka-Messung ist nur auf wenige Prozent genau; Rost oder", 24, 356, MUTED, &uiFont14);
    mkLabel(panel, "Schmutz am Flaschenboden k\xC3\xB6nnen sie zus\xC3\xA4tzlich verf\xC3\xA4lschen.", 24, 378, MUTED, &uiFont14);
  }
  mkAction(panel, "Einstellungen", 24, 402, 240, 50, nullptr, onGasOpen, this);
  gasDetailOpen_ = true;
  pollGasDetail();
}

// Empfangsbalken im Kopf des Gas-Details: nur bei Funk-Quellen (Mopeka, Senso4s).
void KnausUi::updateGasSignal() {
  if (!gasDetailLbl_) return;
  const uint8_t quelle = gasQuelleVon(last_);
  const bool funk = quelle == GAS_SRC_MOPEKA || quelle == GAS_SRC_SENSO4S;
  if (!funk) {
    if (gasSignal_) { lv_obj_delete(gasSignal_); gasSignal_ = nullptr; }
    if (gasSignalCap_) { lv_obj_delete(gasSignalCap_); gasSignalCap_ = nullptr; }
    gasSignalLvl_ = -2;
    return;
  }
  const bool gesehen = last_.gasReportKnown && (last_.gasFlags & GAS_FLAG_SEEN);
  const int rssi = gesehen ? (int)last_.gasRssi : -127;
  const int lvl = rssiBalken(rssi);
  // Beschriftung nennt, wer mithoert - die Balken gelten fuer dessen Empfang.
  const char* beschriftung = deviceGasReader() == 1 ? "Empfang: Display" : "Empfang: Sensorbox";
  if (gasSignalCap_) {
    const char* cur = lv_label_get_text(gasSignalCap_);
    if (!cur || strcmp(cur, tr(beschriftung)) != 0) {
      lv_label_set_text(gasSignalCap_, beschriftung);
      lv_obj_align(gasSignalCap_, LV_ALIGN_TOP_RIGHT, -122, 28);
    }
  }
  if (gasSignal_ && gasSignalLvl_ == lvl) return;
  lv_obj_t* panel = lv_obj_get_parent(gasDetailLbl_);
  if (gasSignal_) lv_obj_delete(gasSignal_);
  gasSignal_ = mkSignal(panel, rssi);
  lv_obj_align(gasSignal_, LV_ALIGN_TOP_RIGHT, -80, 24);
  if (!gasSignalCap_) {
    gasSignalCap_ = mkLabel(panel, beschriftung, 0, 0, MUTED, &uiFont14);
    lv_obj_align(gasSignalCap_, LV_ALIGN_TOP_RIGHT, -122, 28);
  }
  gasSignalLvl_ = lvl;
}

void KnausUi::pollGasDetail() {
  if (!modal_ || !gasDetailOpen_ || !gasDetailLbl_) return;
  updateGasSignal();
  char text[420], hint[120];
  const bool kritisch = gasDetailText(last_, gasLowPct_, gasBattPct_, text, sizeof(text), hint, sizeof(hint));
  const char* cur = lv_label_get_text(gasDetailLbl_);
  if (!cur || strcmp(cur, text) != 0) lv_label_set_text(gasDetailLbl_, text);
  if (gasDetailHint_) {
    const char* ch = lv_label_get_text(gasDetailHint_);
    if (!ch || strcmp(ch, hint) != 0) lv_label_set_text(gasDetailHint_, hint);
    lv_obj_set_style_text_color(gasDetailHint_, lv_color_hex(kritisch ? REDC : AMBER), 0);
  }
}

// ---- Gasflasche auf der Seite Wasser & Gas -------------------------------------
// Restreichweite: Kilogramm geteilt durch den Tagesverbrauch. Der wird aus dem
// Rueckgang seit Mitternacht GELERNT (geglaetteter Mittelwert ueber Tage, im
// Display gespeichert). Solange noch kein voller Tag gemessen wurde, gilt die
// Annahme von 0,4 kg/Tag (Kochen) - und die Anzeige sagt das ausdruecklich.
void KnausUi::updateGasPage(const Telemetry& t) {
  if (!gasPanel_) return;
  if (!gasRateLoaded_) { gasRateKgDay_ = deviceGasRate(); gasRateLoaded_ = true; }
  const bool kgOk = t.gasKgKnown && isfinite(t.gasKg) && !gasBad_;
  const bool pctOk = (t.gasKnown || t.gasKgKnown) && isfinite(t.gasPercent) && !gasBad_;

  // Verbrauch aus dem Fuellstandsverlauf der letzten 24 h (siehe GasVerbrauch.h). Die
  // Zeitbasis ist millis(): die Uhr wird nicht gebraucht.
  const uint32_t jetztMs = millis();
  if (kgOk && t.sensorOnline) {
    gasSchaetzer_.beobachte(jetztMs, t.gasKg);
    float tagesverbrauch;
    if (gasSchaetzer_.lerne(jetztMs, t.gasKg, tagesverbrauch)) {   // einmal je voller Tag
      gasRateKgDay_ = gasRateKgDay_ >= 0.05F ? 0.7F * gasRateKgDay_ + 0.3F * tagesverbrauch : tagesverbrauch;
      deviceSetGasRate(gasRateKgDay_);
    }
  }
  const gasverbrauch::Ergebnis verbrauch = gasSchaetzer_.schaetzen(jetztMs, kgOk ? t.gasKg : 0.0F, gasRateKgDay_);

  setNum(gasBigKg_, "%.1f kg", kgOk ? t.gasKg : NAN, "-- kg");
  setNum(gasPct_, "%.0f%%", pctOk ? t.gasPercent : NAN, "--%");

  const float rate = verbrauch.kgProTag;
  char b[40];
  if (kgOk) {
    const float tage = t.gasKg / rate;
    if (tage > 99.0F) snprintf(b, sizeof(b), "> 99 Tage");
    else snprintf(b, sizeof(b), tr("%.0f Tage"), (double)tage);
  } else snprintf(b, sizeof(b), "-- Tage");
  if (gasRange_) { const char* c = lv_label_get_text(gasRange_); if (!c || strcmp(c, b) != 0) lv_label_set_text(gasRange_, b); }
  setNum(gasPctOv_, "%.0f%%", pctOk ? t.gasPercent : NAN, "--%");
  setGaugeFill(gasFillHome_, pctOk ? t.gasPercent : NAN);
  if (gasRangeOv_) {
    char r[24];
    if (kgOk) { const float tg = t.gasKg / rate; if (tg > 99.0F) snprintf(r, sizeof(r), "> 99 Tage"); else snprintf(r, sizeof(r), tr("%.0f Tage"), (double)tg); }
    else snprintf(r, sizeof(r), "-- Tage");
    const char* c = lv_label_get_text(gasRangeOv_); if (!c || strcmp(c, r) != 0) lv_label_set_text(gasRangeOv_, r);
  }
  snprintf(b, sizeof(b), tr("%.2f kg/Tag"), (double)rate); comma(b);
  if (gasBigRate_) { const char* c = lv_label_get_text(gasBigRate_); if (!c || strcmp(c, b) != 0) lv_label_set_text(gasBigRate_, b); }
  static const char* kNotiz[] = {"(Annahme)", "(Langzeit)", "(wird gelernt)", "(letzte 24 h)"};
  const char* note = kNotiz[static_cast<uint8_t>(verbrauch.basis)];
  if (gasBigNote_) { const char* c = lv_label_get_text(gasBigNote_); if (!c || strcmp(c, note) != 0) lv_label_set_text(gasBigNote_, note); }
  const uint8_t quelle = gasQuelleVon(t);
  const char* src = quelle == GAS_SRC_MOPEKA ? "Mopeka" : quelle == GAS_SRC_SENSO4S ? "Senso4s" : "Waage";
  if (gasBigSrc_) { const char* c = lv_label_get_text(gasBigSrc_); if (!c || strcmp(c, src) != 0) lv_label_set_text(gasBigSrc_, src); }

  // Flasche fuellen; bei niedrigem Stand rot
  if (gasFill_) {
    const float pct = !pctOk ? 0.0F : (t.gasPercent < 0 ? 0.0F : t.gasPercent > 100 ? 100.0F : t.gasPercent);
    const int32_t innen = lv_obj_get_height(lv_obj_get_parent(gasFill_)) - 2;
    int32_t hh = (int32_t)(innen * pct / 100.0F); if (hh < 3) hh = 3;
    if (lv_obj_get_height(gasFill_) != hh) { lv_obj_set_height(gasFill_, hh); lv_obj_align(gasFill_, LV_ALIGN_BOTTOM_MID, 0, -1); }
    const bool niedrig = pctOk && gasLowPct_ > 0 && t.gasPercent <= (float)gasLowPct_;
    lv_obj_set_style_bg_color(gasFill_, lv_color_hex(niedrig ? REDC : AMBER), 0);
  }
  // Hinweis, wenn kein Wert da ist (kurz, passt in die schmale Spalte)
  if (gasBigHint_) {
    const char* h = "";
    if (!(t.gasKgKnown || t.gasKnown)) {
      if (!t.sensorOnline) h = "Sensor-ESP nicht verbunden";
      else if (quelle == GAS_SRC_MOPEKA) {
        if (!t.gasReportKnown) h = "Keine Gasdaten";
        else if (!(t.gasFlags & GAS_FLAG_PAIRED)) h = "Kein Sensor gew\xC3\xA4hlt";
        else if (!(t.gasFlags & GAS_FLAG_SEEN)) h = "Noch kein Paket";
        else if (!(t.gasFlags & GAS_FLAG_VALID)) h = "Keine g\xC3\xBCltige Messung";
        else if (!(t.gasFlags & GAS_FLAG_CALIBRATED)) h = "Leer/voll fehlt";
      } else if (quelle == GAS_SRC_SENSO4S) {
        if (!t.gasReportKnown) h = "Keine Gasdaten";
        else if (!(t.gasFlags & GAS_FLAG_PAIRED)) h = "Kein Sensor gew\xC3\xA4hlt";
        else if (!(t.gasFlags & GAS_FLAG_SEEN)) h = "Noch nicht abgefragt";
        else if (!(t.gasFlags & GAS_FLAG_VALID)) h = "Keine g\xC3\xBCltige Messung";
      } else h = "Waage nicht kalibriert";
    }
    const char* c = lv_label_get_text(gasBigHint_);
    if (!c || strcmp(c, h) != 0) lv_label_set_text(gasBigHint_, h);
  }
}

// ---- Mopeka-Einstellungen ------------------------------------------------------
static void mopekaFeldSetzen(lv_obj_t* ta, const char* fmt, float v) {
  if (!ta) return;
  char b[16]; snprintf(b, sizeof(b), fmt, (double)v);
  lv_textarea_set_text(ta, b);
}
static float mopekaFeldLesen(lv_obj_t* ta) {
  const char* txt = ta ? lv_textarea_get_text(ta) : "";
  char b[16]; snprintf(b, sizeof(b), "%s", txt ? txt : "");
  for (char* q = b; *q; ++q) if (*q == ',') *q = '.';
  return static_cast<float>(atof(b));
}

void KnausUi::openMopekaModal() {
  closeModal();
  bleList_ = nullptr; bleStatus_ = nullptr; bleScanning_ = false;
  if (!gasWarnLoaded_) { deviceLoadGasWarn(gasLowPct_, gasBattPct_); gasWarnLoaded_ = true; }
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const bool senso = deviceGasSource() == GAS_SRC_SENSO4S;   // Senso4s: Prozentwert kommt vom Sensor
  lv_obj_t* p = mkBox(modal_, 40, 8, 944, 312, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, senso ? "Gas: Senso4s" : "Gas: Mopeka", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  addGasSourceRow(p);

  auto feld = [&](int32_t x, int32_t y, int32_t w, const char* platzhalter, uint8_t maxLen) {
    lv_obj_t* ta = lv_textarea_create(p);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_accepted_chars(ta, "0123456789.,");
    lv_textarea_set_max_length(ta, maxLen);
    lv_textarea_set_placeholder_text(ta, platzhalter);
    lv_obj_set_pos(ta, x, y); lv_obj_set_size(ta, w, 52);
    lv_obj_set_style_text_font(ta, &uiFont20, 0);
    lv_obj_add_event_cb(ta, onKbFocus, LV_EVENT_FOCUSED, this);
    return ta;
  };

  // Zeile 1: Sensor, Flasche, Warnschwellen
  mopSensorLbl_ = mkLabel(p, "Sensor", 24, 58, MUTED, &uiFont14);
  mkAction(p, "Sensor w\xC3\xA4hlen", 24, 80, senso ? 190 : 200, 52, nullptr, onMopPick, this);
  senEmptyTA_ = senCapTA_ = senUseBtn_ = nullptr;
  mopFillTA_ = mopEmptyTA_ = mopFullTA_ = nullptr;
  if (senso) {
    // Der Senso4s rechnet selbst in Prozent; Leergewicht, Gasmenge und Nutzung stehen in ihm.
    mkLabel(p, "Leergewicht (kg)", 230, 58, MUTED, &uiFont14);
    senEmptyTA_ = feld(230, 80, 110, "10", 5);
    mkLabel(p, "Gasmenge (kg)", 350, 58, MUTED, &uiFont14);
    senCapTA_ = feld(350, 80, 110, "11", 5);
    mkLabel(p, "Nutzung", 470, 58, MUTED, &uiFont14);
    senUseBtn_ = mkAction(p, "Haushalt", 470, 80, 150, 52, nullptr, onSenUse, this);
    mkLabel(p, tr("Gas-Warnung (%)"), 636, 58, MUTED, &uiFont14);
    mopWarnTA_ = feld(636, 80, 120, "15", 3);
    mkLabel(p, tr("Batterie (%)"), 772, 58, MUTED, &uiFont14);
    mopBattTA_ = feld(772, 80, 132, "20", 3);
    mkAction(p, "Vom Sensor lesen", 24, 146, 210, 52, nullptr, onSenRead, this);
    mkAction(p, "Auf Sensor schreiben", 244, 146, 250, 52, nullptr, onSenWrite, this);
    mkAction(p, "Nullabgleich", 504, 146, 190, 52, nullptr, onSenZero, this);
    mkAction(p, "Speichern", 736, 146, 184, 52, nullptr, onMopSave, this);
    mopInfoLbl_ = mkLabel(p, "", 24, 214, CYAN, &uiFont16);
    mkLabel(p, "Nullabgleich: Flasche von der Waage nehmen, antippen, danach", 24, 248, MUTED, &uiFont14);
    mkLabel(p, "die Flasche wieder aufstellen. Die Werte stehen im Sensor selbst.", 24, 270, MUTED, &uiFont14);
  } else {
    mkLabel(p, "Flasche (Propan)", 244, 58, MUTED, &uiFont14);
    mkAction(p, "5 kg", 244, 80, 74, 52, nullptr, onMopCap5, this);
    mkAction(p, "11 kg", 324, 80, 74, 52, nullptr, onMopCap11, this);
    mkLabel(p, "F\xC3\xBCllgewicht (kg)", 498, 58, MUTED, &uiFont14);
    mopFillTA_ = feld(498, 80, 130, "z.B. 11", 6);
    mkLabel(p, tr("Gas-Warnung (%)"), 648, 58, MUTED, &uiFont14);
    mopWarnTA_ = feld(648, 80, 120, "15", 3);
    mkLabel(p, tr("Batterie (%)"), 788, 58, MUTED, &uiFont14);
    mopBattTA_ = feld(788, 80, 132, "20", 3);

    // Zeile 2: leer/voll
    mkLabel(p, "H\xC3\xB6he leer (mm)", 24, 146, MUTED, &uiFont14);
    mopEmptyTA_ = feld(24, 168, 140, "0", 6);
    mkAction(p, "Jetzt als LEER", 172, 168, 180, 52, nullptr, onMopMarkEmpty, this);
    mkLabel(p, "H\xC3\xB6he voll (mm)", 380, 146, MUTED, &uiFont14);
    mopFullTA_ = feld(380, 168, 140, "0", 6);
    mkAction(p, "Jetzt als VOLL", 528, 168, 180, 52, nullptr, onMopMarkFull, this);
    mkAction(p, "Speichern", 736, 168, 184, 52, nullptr, onMopSave, this);

    // Zeile 3: Live-Zeile und Hinweis
    mopInfoLbl_ = mkLabel(p, "", 24, 236, CYAN, &uiFont16);
    mkLabel(p, "Hinweis: Die Messung ist nur auf wenige Prozent genau; Rost oder Schmutz am Boden verf\xC3\xA4lschen sie.",
            24, 272, MUTED, &uiFont14);
  }

  // Startwerte aus dem letzten Bericht des Sensors und den Anzeige-Einstellungen.
  mopekaFeldSetzen(mopFillTA_, "%g", last_.gasFillKg > 0 ? last_.gasFillKg : 11.0F);
  mopekaFeldSetzen(mopEmptyTA_, "%.0f", last_.gasEmptyMm);
  mopekaFeldSetzen(mopFullTA_, "%.0f", last_.gasFullMm);
  mopekaFeldSetzen(mopWarnTA_, "%.0f", (float)gasLowPct_);
  mopekaFeldSetzen(mopBattTA_, "%.0f", (float)gasBattPct_);
  if (senso) { senUsage_ = 5; senso4sFelderFuellen(); senAction_ = 0xFF; senSeq_ = 0xFF; senZeroUntil_ = 0; }

  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 264);
  lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, senso ? senEmptyTA_ : mopFillTA_);
  mopOpen_ = true;
  mopRefreshAt_ = 0;
  pollMopekaModal();
}

static void senNutzungTextSetzen(lv_obj_t* btn, uint8_t m) {
  static const char* kNutzung[] = {"Haushalt", "BBQ", "Camping", "Caravanning", "Heizung", "Haushalt"};
  if (!btn) return;
  lv_obj_t* l = lv_obj_get_child(btn, 0);
  if (l) lv_label_set_text(l, kNutzung[m <= 5 ? m : 0]);
}

// Felder und Nutzung aus dem Bericht des Sensors uebernehmen (nur wenn er die Konfiguration kennt).
void KnausUi::senso4sFelderFuellen() {
  if (last_.gasEmptyMm >= 3.0F && last_.gasFullMm >= 0.5F) {
    mopekaFeldSetzen(senEmptyTA_, "%g", last_.gasEmptyMm);
    mopekaFeldSetzen(senCapTA_, "%g", last_.gasFullMm);
    if (last_.gasTempC >= 1 && last_.gasTempC <= 5) senUsage_ = static_cast<uint8_t>(last_.gasTempC);
  } else if (last_.gasReportKnown && (last_.gasFlags & GAS_FLAG_SEEN)) {
    const uint8_t m = last_.gasHardwareId & 0x07;
    if (m >= 1 && m <= 5) senUsage_ = m;
  }
  senNutzungTextSetzen(senUseBtn_, senUsage_);
}

// Meldung nach einer Verbindungsaktion (der Sensor zaehlt je Abschluss eine Nummer hoch).
void KnausUi::senso4sErgebnis(uint8_t code) {
  const uint8_t aktion = senAction_;
  senAction_ = 0xFF;
  switch (code) {
    case SENSO4S_OP_OK:
      if (aktion == 0) { senso4sFelderFuellen(); showToast("Vom Sensor gelesen"); }
      else if (aktion == 1) { senso4sFelderFuellen(); showToast("Auf den Sensor geschrieben"); }
      else if (aktion == 2) showToast("Nullabgleich fertig - Flasche wieder aufstellen");
      else showToast("Fertig");
      break;
    case SENSO4S_OP_NOT_HEARD: showToast("Sensor nicht geh\xC3\xB6rt - n\xC3\xA4her heran oder warten"); break;
    case SENSO4S_OP_BUSY_LINK: showToast("Kein freier Funkplatz - gleich noch mal"); break;
    case SENSO4S_OP_CONNECT_FAILED: showToast("Verbindung fehlgeschlagen - ist die Hersteller-App noch verbunden?"); break;
    case SENSO4S_OP_NO_SERVICE: showToast("Sensor antwortet nicht wie ein Senso4s"); break;
    case SENSO4S_OP_REJECTED: showToast("Sensor hat die \xC3\x84nderung abgelehnt"); break;
    case SENSO4S_OP_TIMEOUT: showToast("Keine Antwort vom Nullabgleich"); break;
    case SENSO4S_OP_ZERO_WARN: showToast("Nullabgleich nicht erfolgreich (Flasche noch auf der Waage?)"); break;
    default: showToast("Fehlgeschlagen"); break;
  }
}

void KnausUi::pollMopekaModal() {
  if (!modal_ || !mopOpen_) return;
  // Nach "Jetzt als LEER/VOLL" die vom Sensor gespeicherten Werte nachziehen.
  if (mopRefreshAt_ && static_cast<int32_t>(millis() - mopRefreshAt_) >= 0) {
    mopRefreshAt_ = 0;
    mopekaFeldSetzen(mopEmptyTA_, "%.0f", last_.gasEmptyMm);
    mopekaFeldSetzen(mopFullTA_, "%.0f", last_.gasFullMm);
  }
  if (deviceGasSource() == GAS_SRC_SENSO4S && last_.gasReportKnown) {
    const uint8_t seq = (last_.gasOp >> 4) & 0x03;
    const bool busy = (last_.gasOp & SENSO4S_BUSY_BIT) != 0;
    if (senSeq_ == 0xFF) senSeq_ = seq;                  // erster Blick: nichts melden
    else if (seq != senSeq_ && !busy) { senSeq_ = seq; senso4sErgebnis(last_.gasOp & 0x0F); }
  }
  if (mopSensorLbl_) {
    const char* z = !last_.gasReportKnown ? "Sensor"
                    : (last_.gasFlags & GAS_FLAG_PAIRED) ? "Sensor: ausgew\xC3\xA4hlt" : "Sensor: keiner ausgew\xC3\xA4hlt";
    const char* cur = lv_label_get_text(mopSensorLbl_);
    if (!cur || strcmp(cur, z) != 0) lv_label_set_text(mopSensorLbl_, z);
  }
  if (!mopInfoLbl_) return;
  char text[160];
  if (!last_.sensorOnline) snprintf(text, sizeof(text), "Sensor-ESP nicht verbunden");
  else if (!last_.gasReportKnown) snprintf(text, sizeof(text), "Der Sensor meldet keine Gasdaten (Firmware zu alt?)");
  else if (!(last_.gasFlags & GAS_FLAG_PAIRED)) snprintf(text, sizeof(text), deviceGasSource() == GAS_SRC_SENSO4S
           ? "Noch kein Senso4s ausgew\xC3\xA4hlt - \"Sensor w\xC3\xA4hlen\" antippen"
           : "Noch kein Mopeka ausgew\xC3\xA4hlt - \"Sensor w\xC3\xA4hlen\" antippen");
  else if (!(last_.gasFlags & GAS_FLAG_SEEN)) snprintf(text, sizeof(text), deviceGasSource() == GAS_SRC_SENSO4S
           ? "Ausgew\xC3\xA4hlt, aber noch kein Rundruf geh\xC3\xB6rt ..."
           : "Ausgew\xC3\xA4hlt, aber noch kein Paket geh\xC3\xB6rt ...");
  else if (deviceGasSource() == GAS_SRC_SENSO4S) {
    const int bp = gasBatteriePct(last_, GAS_SRC_SENSO4S);
    if (last_.gasOp & SENSO4S_BUSY_BIT) snprintf(text, sizeof(text), "Verbindung zum Sensor l\xC3\xA4uft ...");
    else if (senso4sZustand(last_)) snprintf(text, sizeof(text), "%s", senso4sZustand(last_));
    else if (!(last_.gasFlags & GAS_FLAG_VALID)) snprintf(text, sizeof(text), "Keine Daten (zuletzt vor zu langer Zeit)");
    else snprintf(text, sizeof(text), tr("%.0f %%   Batterie %d %%   Empfang %s   vor %u s"), (double)last_.gasPercent,
                  bp < 0 ? 0 : bp, empfangWort((int)last_.gasRssi), (unsigned)last_.gasAgeS);
  }
  else if (!(last_.gasFlags & GAS_FLAG_VALID)) snprintf(text, sizeof(text), tr("Keine g\xC3\xBCltige Messung (Qualit\xC3\xA4t %u von 3, Empfang %s)"),
                                                       (unsigned)last_.gasQuality, empfangWort((int)last_.gasRssi));
  else snprintf(text, sizeof(text), tr("H\xC3\xB6he %.0f mm   Qualit\xC3\xA4t %u von 3   Empfang %s   vor %u s"),
                (double)last_.gasHeightMm, (unsigned)last_.gasQuality, empfangWort((int)last_.gasRssi), (unsigned)last_.gasAgeS);
  const char* cur = lv_label_get_text(mopInfoLbl_);
  if (!cur || strcmp(cur, text) != 0) lv_label_set_text(mopInfoLbl_, text);
}

// Eine Flaschengroesse waehlen: Fuellgewicht setzen und die dafuer gemerkten Hoehen leer/voll
// in die Felder laden. Gibt es noch keine eingelernten Werte, kommen grobe Startwerte. Zum Sensor
// geht erst "Speichern" - wie bei jeder anderen Eingabe in diesem Dialog.
static void mopekaProfilLaden(KnausUi* s, lv_obj_t* fill, lv_obj_t* leer, lv_obj_t* voll, int kg) {
  (void)s;
  float l = 0, v = 0;
  const bool gelernt = deviceGasProfile(kg, l, v);
  mopekaFeldSetzen(fill, "%g", static_cast<float>(kg));
  mopekaFeldSetzen(leer, "%.0f", l);
  mopekaFeldSetzen(voll, "%.0f", v);
  showToast(gelernt ? "Gemerkte Werte dieser Flasche geladen - mit Speichern \xC3\xBC" "bernehmen"
                    : "Grobe Startwerte geladen - mit LEER/VOLL nachstellen und speichern");
}
void KnausUi::onMopCap5(lv_event_t* e) { auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e)); mopekaProfilLaden(s, s->mopFillTA_, s->mopEmptyTA_, s->mopFullTA_, 5); }
void KnausUi::onMopCap11(lv_event_t* e) { auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e)); mopekaProfilLaden(s, s->mopFillTA_, s->mopEmptyTA_, s->mopFullTA_, 11); }

void KnausUi::onMopPick(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (s) s->openPeripheralModal(deviceGasSource() == GAS_SRC_SENSO4S ? BLE_DEV_SENSO4S : BLE_DEV_MOPEKA);   // gleiche Liste wie BMS und Victron
}

void KnausUi::onMopMarkEmpty(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!(s->last_.gasFlags & GAS_FLAG_VALID)) { showToast("Keine g\xC3\xBCltige Messung zum \xC3\x9C" "bernehmen"); return; }
  showToast(deviceMopekaMark(false) ? "Aktuelle H\xC3\xB6he als LEER gespeichert" : "Sensor offline");
  s->mopRefreshAt_ = millis() + 1500;
}
void KnausUi::onMopMarkFull(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!(s->last_.gasFlags & GAS_FLAG_VALID)) { showToast("Keine g\xC3\xBCltige Messung zum \xC3\x9C" "bernehmen"); return; }
  showToast(deviceMopekaMark(true) ? "Aktuelle H\xC3\xB6he als VOLL gespeichert" : "Sensor offline");
  s->mopRefreshAt_ = millis() + 1500;
}

void KnausUi::onMopSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const bool senso = deviceGasSource() == GAS_SRC_SENSO4S;
  if (!senso) {
    const float fuell = mopekaFeldLesen(s->mopFillTA_);
    const float leer = mopekaFeldLesen(s->mopEmptyTA_);
    const float voll = mopekaFeldLesen(s->mopFullTA_);
    if (fuell < 0.5F) { showToast("Bitte das F\xC3\xBCllgewicht in kg eintragen"); return; }
    if (!(leer == 0.0F && voll == 0.0F) && !(voll > leer + 1.0F)) { showToast("\"Voll\" muss h\xC3\xB6her als \"leer\" liegen"); return; }
  }
  s->gasLowPct_ = static_cast<int>(mopekaFeldLesen(s->mopWarnTA_));
  s->gasBattPct_ = static_cast<int>(mopekaFeldLesen(s->mopBattTA_));
  deviceSaveGasWarn(s->gasLowPct_, s->gasBattPct_);
  deviceLoadGasWarn(s->gasLowPct_, s->gasBattPct_);   // auf den gespeicherten (begrenzten) Wert zurueck
  if (senso) {
    // Leergewicht, Gasmenge und Nutzung gehen nur ueber "Auf Sensor schreiben" in den Sensor.
    showToast("Gas-Einstellungen gespeichert");
    s->closeModal();
    return;
  }
  const bool ok = deviceMopekaSave(mopekaFeldLesen(s->mopFillTA_), mopekaFeldLesen(s->mopEmptyTA_), mopekaFeldLesen(s->mopFullTA_));
  showToast(ok ? "Gas-Einstellungen gespeichert" : "Sensor offline - nicht gespeichert");
  if (ok) s->closeModal();
}

void KnausUi::onSenUse(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  uint8_t m = static_cast<uint8_t>(s->senUsage_ + 1);
  if (m > 5) m = 1;
  const bool plus = !(s->last_.gasFlags & GAS_FLAG_SEEN) || (s->last_.gasHardwareId & 0x08);
  if (m == 3 && !plus) m = 4;   // Caravanning gibt es nur beim PLUS
  s->senUsage_ = m;
  senNutzungTextSetzen(s->senUseBtn_, m);
}
void KnausUi::onSenRead(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (deviceSenso4sAction(0, 0.0F, 0.0F, 0)) { s->senAction_ = 0; showToast("Wird an den Sensor gesendet ..."); }
  else showToast("Sensor offline");
}
void KnausUi::onSenWrite(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const float leer = mopekaFeldLesen(s->senEmptyTA_);
  const float gas = mopekaFeldLesen(s->senCapTA_);
  if (!(leer >= 3.0F && leer <= 45.0F)) { showToast("Leergewicht: 3 bis 45 kg"); return; }
  if (!(gas >= 0.5F && gas <= 30.0F)) { showToast("Gasmenge: 0,5 bis 30 kg"); return; }
  if (deviceSenso4sAction(1, leer, gas, s->senUsage_)) { s->senAction_ = 1; showToast("Wird an den Sensor gesendet ..."); }
  else showToast("Sensor offline");
}
// Der Nullabgleich geht nur mit leerer Waage: der erste Druck macht ihn scharf, der zweite
// innerhalb von 8 Sekunden fuehrt ihn aus.
void KnausUi::onSenZero(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const uint32_t now = millis();
  if (s->senZeroUntil_ && static_cast<int32_t>(s->senZeroUntil_ - now) > 0) {
    s->senZeroUntil_ = 0;
    if (deviceSenso4sAction(2, 0.0F, 0.0F, 0)) { s->senAction_ = 2; showToast("Wird an den Sensor gesendet ..."); }
    else showToast("Sensor offline");
    return;
  }
  s->senZeroUntil_ = now + 8000UL;
  if (!s->senZeroUntil_) s->senZeroUntil_ = 1;
  showToast("Flasche von der Waage nehmen und \"Nullabgleich\" noch einmal antippen");
}

// Keyboard folgt dem fokussierten Feld (fuer Dialoge mit mehreren Feldern)
void KnausUi::onKbFocus(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  lv_obj_t* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
  if (self->kb_) lv_keyboard_set_textarea(self->kb_, ta);
}

// ---- Wasser-Kalibrierung ----
// Leer/Voll werden aus dem aktuell gemessenen Abstand (last_.waterDistanceMm)
// per Knopf uebernommen. Der Sensor misst den Abstand zur Wasseroberflaeche:
// grosser Abstand = leer, kleiner Abstand = voll.
void KnausUi::onWaterCalOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openWaterCalModal(); }

// Aktualisiert die drei mm-Anzeigen (aus update() aufgerufen, solange offen).
static void wCalFmt(lv_obj_t* lbl, const char* prefix, float mm) {
  if (!lbl) return;
  char b[40];
  if (isnan(mm) || mm <= 0) snprintf(b, sizeof(b), "%s-- mm", prefix);
  else snprintf(b, sizeof(b), "%s%.0f mm", prefix, (double)mm);
  const char* cur = lv_label_get_text(lbl);
  if (!cur || strcmp(cur, b) != 0) lv_label_set_text(lbl, b);
}

void KnausUi::onWaterCalSetEmpty(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const float mm = s->last_.waterDistanceMm;
  if (isnan(mm) || mm <= 0) { showToast("Kein Abstand gemessen (Sensor?)"); return; }
  if (mm < 30) { showToast("Abstand in der Totzone des Sensors - nicht verwertbar"); return; }
  s->wCalEmptyMm_ = mm;
  wCalFmt(s->wCalEmptyLbl_, "Leer: ", s->wCalEmptyMm_);
  showToast("Leerpunkt uebernommen");
}
void KnausUi::onWaterCalSetFull(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const float mm = s->last_.waterDistanceMm;
  if (isnan(mm) || mm <= 0) { showToast("Kein Abstand gemessen (Sensor?)"); return; }
  if (mm < 30) { showToast("Abstand in der Totzone des Sensors - nicht verwertbar"); return; }
  s->wCalFullMm_ = mm;
  wCalFmt(s->wCalFullLbl_, "Voll: ", s->wCalFullMm_);
  showToast("Vollpunkt uebernommen");
}

void KnausUi::onWaterCalSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  char a[16];
  snprintf(a, sizeof(a), "%s", s->wCalCapTA_ ? lv_textarea_get_text(s->wCalCapTA_) : "");
  for (char* p = a; *p; ++p) if (*p == ',') *p = '.';
  const float capL = atof(a);
  if (capL <= 0) { showToast("Bitte Tankvolumen eingeben"); return; }
  if (s->wCalEmptyMm_ <= 0 || s->wCalFullMm_ <= 0) { showToast("Erst Leer und Voll messen"); return; }
  // deviceSaveTank validiert zusaetzlich (Mindestabstand 20 mm, Volumen 5..1000 L).
  const bool ok = deviceSaveTank(s->wCalEmptyMm_, s->wCalFullMm_, capL);
  showToast(ok ? "Wasser-Kalibrierung gespeichert" : "Werte ungueltig oder Sensor offline");
  if (ok) s->closeModal();
}

void KnausUi::openWaterCalModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  wCalEmptyMm_ = last_.tankEmptyMm; wCalFullMm_ = last_.tankFullMm;  // bisherige Werte vorbelegen
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 250, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Wasser-Kalibrierung", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);

  // 1) Tankvolumen (einziges Tippfeld)
  mkLabel(p, "1. Tankvolumen (Liter)", 24, 58, MUTED, &uiFont14);
  wCalCapTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(wCalCapTA_, true); lv_textarea_set_accepted_chars(wCalCapTA_, "0123456789.,");
  lv_textarea_set_max_length(wCalCapTA_, 5);
  char cap[12]; snprintf(cap, sizeof(cap), "%.0f", (double)last_.tankCapacityL); lv_textarea_set_text(wCalCapTA_, cap);
  lv_obj_set_pos(wCalCapTA_, 24, 84); lv_obj_set_size(wCalCapTA_, 200, 54); lv_obj_set_style_text_font(wCalCapTA_, &uiFont20, 0);
  lv_obj_add_event_cb(wCalCapTA_, onKbFocus, LV_EVENT_FOCUSED, this);

  // Live gemessener Abstand
  mkLabel(p, "Aktuell gemessen", 260, 58, MUTED, &uiFont14);
  wCalMeasLbl_ = mkLabel(p, "-- mm", 260, 82, CYAN, &uiFont24);

  // 2) Leer / 3) Voll per Knopf aus dem gemessenen Abstand uebernehmen
  mkLabel(p, "2. Tank leer -> messen", 470, 58, MUTED, &uiFont14);
  mkAction(p, "Leer messen", 470, 82, 200, 56, nullptr, onWaterCalSetEmpty, this);
  mkLabel(p, "3. Tank voll -> messen", 700, 58, MUTED, &uiFont14);
  mkAction(p, "Voll messen", 700, 82, 200, 56, nullptr, onWaterCalSetFull, this);
  wCalEmptyLbl_ = mkLabel(p, "Leer: -- mm", 470, 150, TXT, &uiFont16);
  wCalFullLbl_ = mkLabel(p, "Voll: -- mm", 700, 150, TXT, &uiFont16);
  wCalFmt(wCalEmptyLbl_, "Leer: ", wCalEmptyMm_);
  wCalFmt(wCalFullLbl_, "Voll: ", wCalFullMm_);

  mkLabel(p, "Tank vorher leeren bzw. fuellen, dann den jeweiligen Knopf druecken.", 24, 160, MUTED, &uiFont14);
  mkAction(p, "4. Speichern", 24, 186, 200, 54, nullptr, onWaterCalSave, this);

  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 300); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, wCalCapTA_);
  waterCalOpen_ = true;
}

// ---- Fahrzeugmasse (fuer Keil-/Stuetzrad-Berechnung) ----
void KnausUi::onLevelCalOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openLevelCalModal(); }
void KnausUi::onLevelCalSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  char a[16], b[16];
  snprintf(a, sizeof(a), "%s", s->lvlWidthTA_ ? lv_textarea_get_text(s->lvlWidthTA_) : "");
  snprintf(b, sizeof(b), "%s", s->lvlLenTA_ ? lv_textarea_get_text(s->lvlLenTA_) : "");
  for (char* p = a; *p; ++p) if (*p == ',') *p = '.';
  for (char* p = b; *p; ++p) if (*p == ',') *p = '.';
  const float widthMm = atof(a), lenMm = atof(b);
  if (widthMm < 1000 || widthMm > 4000 || lenMm < 1000 || lenMm > 20000) {
    showToast("Breite 1000-4000, L\xC3\xA4nge 1000-20000 mm"); return;
  }
  const bool ok = deviceSaveLevel(lenMm, widthMm);
  showToast(ok ? "Fahrzeugma\xC3\x9F" "e gespeichert" : "Sensor offline");
  if (ok) s->closeModal();
}

void KnausUi::openLevelCalModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 250, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Fahrzeugma\xC3\x9F" "e", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);

  mkLabel(p, "Fahrzeugbreite (mm)", 24, 58, MUTED, &uiFont14);
  lvlWidthTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(lvlWidthTA_, true); lv_textarea_set_accepted_chars(lvlWidthTA_, "0123456789.,");
  lv_textarea_set_max_length(lvlWidthTA_, 5);
  char w[12]; snprintf(w, sizeof(w), "%.0f", (double)last_.vehicleWidthMm); lv_textarea_set_text(lvlWidthTA_, w);
  lv_obj_set_pos(lvlWidthTA_, 24, 84); lv_obj_set_size(lvlWidthTA_, 200, 54); lv_obj_set_style_text_font(lvlWidthTA_, &uiFont20, 0);
  lv_obj_add_event_cb(lvlWidthTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Spurweite: Abstand der Reifen (Mitte zu Mitte)", 24, 150, MUTED, &uiFont14);

  mkLabel(p, "Fahrzeugl\xC3\xA4nge (mm)", 480, 58, MUTED, &uiFont14);
  lvlLenTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(lvlLenTA_, true); lv_textarea_set_accepted_chars(lvlLenTA_, "0123456789.,");
  lv_textarea_set_max_length(lvlLenTA_, 5);
  char l[12]; snprintf(l, sizeof(l), "%.0f", (double)last_.vehicleLengthMm); lv_textarea_set_text(lvlLenTA_, l);
  lv_obj_set_pos(lvlLenTA_, 480, 84); lv_obj_set_size(lvlLenTA_, 200, 54); lv_obj_set_style_text_font(lvlLenTA_, &uiFont20, 0);
  lv_obj_add_event_cb(lvlLenTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Abstand der Achse bis zum St\xC3\xBC" "tzrad", 480, 150, MUTED, &uiFont14);

  mkAction(p, "Speichern", 700, 188, 200, 54, nullptr, onLevelCalSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 300); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, lvlWidthTA_);
}


// ---- Strompreis (Einstellungen > Energie) ----
void KnausUi::onPriceOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openPriceModal(); }

void KnausUi::onPriceSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  char v[16]; snprintf(v, sizeof(v), "%s", s->priceTA_ ? lv_textarea_get_text(s->priceTA_) : "");
  for (char* p = v; *p; ++p) if (*p == ',') *p = '.';
  const float price = atof(v);
  if (price <= 0 || price > 10 || !deviceSetEnergyPrice(price)) {
    showToast("Strompreis 0,01 - 10,00 EUR/kWh");
    return;
  }
  showToast("Strompreis gespeichert");
  s->closeModal();
}

void KnausUi::openPriceModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 190, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Strompreis", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "Strompreis (EUR/kWh)", 24, 62, MUTED, &uiFont14);
  priceTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(priceTA_, true);
  lv_textarea_set_accepted_chars(priceTA_, "0123456789.,");
  lv_textarea_set_max_length(priceTA_, 5);
  char pr[12]; snprintf(pr, sizeof(pr), "%.2f", (double)last_.energyPricePerKwh); comma(pr);
  lv_textarea_set_text(priceTA_, pr);
  lv_obj_set_pos(priceTA_, 24, 88); lv_obj_set_size(priceTA_, 220, 54);
  lv_obj_set_style_text_font(priceTA_, &uiFont20, 0);
  lv_obj_add_event_cb(priceTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Erlaubt sind 0,01 bis 10,00", 270, 106, MUTED, &uiFont14);
  mkAction(p, "Speichern", 700, 118, 200, 54, nullptr, onPriceSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 300); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, priceTA_);
}

// ---- Urlaubsmodus (Landstromkosten seit Reisebeginn) ----
// Vor dem Start fragt ein Dialog, ob der eingestellte Strompreis fuer diesen Urlaub stimmt.
// Er zeigt den Wert gross; "Preis aendern" oeffnet die Eingabe, die ihn speichert und startet.
void KnausUi::onResetTrip(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openTripStartModal(false);
}
void KnausUi::onTripStartGo(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceResetTrip();
  self->closeModal();
  showToast("Neuer Urlaub gestartet");
}
void KnausUi::onTripPriceEdit(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openTripStartModal(true);
}
void KnausUi::onTripPriceGo(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  char v[16]; snprintf(v, sizeof(v), "%s", self->priceTA_ ? lv_textarea_get_text(self->priceTA_) : "");
  for (char* p = v; *p; ++p) if (*p == ',') *p = '.';
  const float price = atof(v);
  if (price <= 0 || price > 10 || !deviceSetEnergyPrice(price)) {
    showToast("Strompreis 0,01 - 10,00 EUR/kWh");
    return;
  }
  deviceResetTrip();
  self->closeModal();
  showToast("Neuer Urlaub gestartet");
}
void KnausUi::openTripStartModal(bool aendern) {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  char pr[16]; snprintf(pr, sizeof(pr), "%.2f", (double)last_.energyPricePerKwh); comma(pr);
  if (!aendern) {
    lv_obj_t* p = mkBox(modal_, 112, 130, 800, 330, PANEL, 22, LINE);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    mkLabel(p, "Urlaub starten", 24, 16, TXT, &uiFont20);
    mkAction(p, "X", 736, 7, 48, 48, nullptr, onCloseModal, this);
    lv_obj_t* fr = mkLabel(p, "Ist der Strompreis f\xC3\xBC" "r diesen Urlaub in Ordnung?", 24, 70, MUTED, &uiFont16);
    lv_obj_set_width(fr, 752); lv_label_set_long_mode(fr, LV_LABEL_LONG_MODE_WRAP);
    char big[32]; snprintf(big, sizeof(big), "%s EUR/kWh", pr);
    mkLabel(p, big, 24, 112, TXT, &lv_font_montserrat_48);
    lv_obj_t* hi = mkLabel(p, "Damit werden die Stromkosten dieses Urlaubs berechnet.", 24, 182, MUTED, &uiFont14);
    lv_obj_set_width(hi, 752); lv_label_set_long_mode(hi, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t* ja = mkAction(p, "Ja, Urlaub starten", 24, 248, 300, 56, nullptr, onTripStartGo, this);
    lv_obj_set_style_bg_color(ja, lv_color_hex(BLUE), 0); lv_obj_set_style_border_color(ja, lv_color_hex(BLUE), 0);
    mkAction(p, "Preis \xC3\xA4ndern", 340, 248, 220, 56, nullptr, onTripPriceEdit, this);
    mkAction(p, "Abbrechen", 576, 248, 200, 56, nullptr, onCloseModal, this);
    return;
  }
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 190, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Strompreis f\xC3\xBC" "r diesen Urlaub", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "Strompreis (EUR/kWh)", 24, 62, MUTED, &uiFont14);
  priceTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(priceTA_, true);
  lv_textarea_set_accepted_chars(priceTA_, "0123456789.,");
  lv_textarea_set_max_length(priceTA_, 5);
  lv_textarea_set_text(priceTA_, pr);
  lv_obj_set_pos(priceTA_, 24, 88); lv_obj_set_size(priceTA_, 220, 54);
  lv_obj_set_style_text_font(priceTA_, &uiFont20, 0);
  lv_obj_add_event_cb(priceTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Erlaubt sind 0,01 bis 10,00", 270, 106, MUTED, &uiFont14);
  lv_obj_t* go = mkAction(p, "Speichern und starten", 640, 118, 280, 54, nullptr, onTripPriceGo, this);
  lv_obj_set_style_bg_color(go, lv_color_hex(BLUE), 0); lv_obj_set_style_border_color(go, lv_color_hex(BLUE), 0);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 300); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, priceTA_);
}
static void onStopTripGo(lv_event_t*) {
  deviceStopTrip();
  frageSchliessen(nullptr);
  showToast("Urlaub beendet");
}
void KnausUi::onStopTrip(lv_event_t*) {
  zeigeFrage("Urlaub beenden", "Der aktuelle Urlaubsverbrauch wird mit dem Enddatum gespeichert.",
             "Urlaub beenden", onStopTripGo);
}

void KnausUi::shellyScanTick() {
  const bool laeuft = deviceShellyDetectBusy();
  if (shellyScanWar_ && !laeuft) {
    const String ip = deviceShellyDetectResult();
    if (ip.length()) { char m[48]; snprintf(m, sizeof(m), tr("Shelly gefunden: %s"), ip.c_str()); showToast(m); }
    else showToast("Kein Shelly gefunden");
  }
  shellyScanWar_ = laeuft;
}

// ---- WLAN „Netz waehlen" ----
void KnausUi::onWifiOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openWifiModal(); }

void KnausUi::openWifiModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* panel = mkBox(modal_, 232, 90, 560, 420, PANEL, 22, LINE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(panel, "WLAN-Netz w\xC3\xA4hlen", 24, 16, TXT, &uiFont20);
  mkAction(panel, "X", 498, 9, 48, 48, nullptr, onCloseModal, this);
  bleStatus_ = mkLabel(panel, "Suche nach Netzen ...", 24, 56, CYAN, &uiFont16);
  bleList_ = mkBox(panel, 24, 88, 512, 312, WELL, 10, LINE);
  lv_obj_set_flex_flow(bleList_, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(bleList_, 6, 0); lv_obj_set_style_pad_row(bleList_, 6, 0);
  wifiScanRetry_ = 0;
  wifiScanning_ = deviceStartWifiScan();
  wifiScanStart_ = millis();
  if (!wifiScanning_) lv_label_set_text(bleStatus_, "WLAN-Suche konnte nicht starten");
}

void KnausUi::pollWifiScan() {
  if (!modal_ || !wifiScanning_) return;
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING && millis() - wifiScanStart_ < 12000) return;
  if (n == WIFI_SCAN_RUNNING || n == WIFI_SCAN_FAILED) {
    WiFi.scanDelete();
    if (!wifiScanRetry_++) {
      wifiScanning_ = deviceStartWifiScan();
      wifiScanStart_ = millis();
      if (wifiScanning_) return;
    }
    wifiScanning_ = false;
    if (bleStatus_) lv_label_set_text(bleStatus_, "WLAN-Suche fehlgeschlagen. Bitte erneut versuchen.");
    return;
  }
  wifiScanning_ = false;
  if (n == 0) { if (bleStatus_) lv_label_set_text(bleStatus_, "Keine Netze gefunden"); WiFi.scanDelete(); return; }
  if (bleStatus_) lv_label_set_text(bleStatus_, "Netz zum Verbinden w\xC3\xA4hlen:");
  for (int i = 0; i < n && i < 12; ++i) {
    lv_obj_t* row = lv_button_create(bleList_);
    lv_obj_set_width(row, lv_pct(100)); lv_obj_set_height(row, 48);
    lv_obj_set_style_bg_color(row, lv_color_hex(PANEL2), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 8, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    mkLabel(row, WiFi.SSID(i).c_str(), 12, 14, TXT, &uiFont16);
    lv_obj_align(mkSignal(row, WiFi.RSSI(i)), LV_ALIGN_TOP_RIGHT, -14, 14);
    lv_obj_set_user_data(row, strdup(WiFi.SSID(i).c_str()));
    lv_obj_add_event_cb(row, onWifiPick, LV_EVENT_CLICKED, this);
  }
  WiFi.scanDelete();
}

void KnausUi::onWifiPick(lv_event_t* e) {  // SSID gewaehlt -> Passwort-Eingabe
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* ssid = (const char*)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (ssid) { strncpy(self->wifiSsid_, ssid, sizeof(self->wifiSsid_) - 1); self->wifiSsid_[sizeof(self->wifiSsid_) - 1] = '\0'; }
  self->closeModal();
  lv_obj_t* screen = lv_screen_active();
  self->modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(self->modal_, LV_OPA_60, 0);
  lv_obj_add_flag(self->modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(self->modal_, onCloseModal, LV_EVENT_CLICKED, self);
  lv_obj_t* p = mkBox(self->modal_, 40, 16, 944, 212, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  char t[64]; snprintf(t, sizeof(t), tr("Verbinden mit %s"), self->wifiSsid_);
  mkLabel(p, t, 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, self);
  mkLabel(p, "WLAN-Passwort", 24, 62, MUTED, &uiFont14);
  self->wifiTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(self->wifiTA_, true);
  lv_textarea_set_password_mode(self->wifiTA_, true);
  lv_obj_set_pos(self->wifiTA_, 24, 86); lv_obj_set_size(self->wifiTA_, 640, 54);
  lv_obj_set_style_text_font(self->wifiTA_, &uiFont20, 0);
  mkAction(p, "Verbinden", 700, 86, 200, 54, nullptr, onWifiConnect, self);
  self->kb_ = lv_keyboard_create(self->modal_);
  lv_keyboard_set_mode(self->kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(self->kb_, 944, 348); lv_obj_align(self->kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(self->kb_, self->wifiTA_);
}

void KnausUi::onWifiConnect(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* pass = self->wifiTA_ ? lv_textarea_get_text(self->wifiTA_) : "";
  const bool ok = deviceWifiConnect(self->wifiSsid_, pass ? pass : "");
  showToast(ok ? "Verbinde ..." : "Verbindung fehlgeschlagen");
  self->closeModal();
}

void KnausUi::onWifiDisconnect(lv_event_t*) {
  deviceWifiDisconnect();
  showToast("Externes WLAN entfernt; eigener AP bleibt aktiv");
}

// ---- Sensor-Schalter (Uebersicht ein/ausblenden) ----
void KnausUi::applySensorVisibility() {
  auto vis = [](lv_obj_t* o, bool on) { if (o) { if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); } };
  vis(hsInside_, sensorOn_[0]);
  vis(hsOutside_, sensorOn_[1]);
  vis(hsAwning_, sensorOn_[2]);
  vis(gasTile_, sensorOn_[3]);
  vis(gasPanel_, sensorOn_[3]);
  vis(gasTile2_, sensorOn_[3]);
  layoutClimate();
  layoutWaterPage();
}

// Energie: abgeschaltete Module (Solar, Landstrom, Batterie) verschwinden von der Uebersicht
// und der Energie-Seite; die uebrigen ruecken zusammen.
void KnausUi::layoutEnergy() {
  const uint16_t mask = deviceModulesMask();
  energySig_ = mask;
  auto an = [&](Module m) { return moduleEnabled(mask, m); };
  auto vis = [](lv_obj_t* o, bool on) {
    if (!o) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  };
  if (homeStripW_ > 0) {   // Streifen unten auf der Uebersicht: Solar, Verbrauch, Landstrom, Batteriestrom
    const bool on[4] = {an(Module::Victron), true, an(Module::Shore), an(Module::Bms)};
    const int n = (int)on[0] + (int)on[1] + (int)on[2] + (int)on[3];
    const int32_t cw = homeStripW_ / (n > 0 ? n : 1);
    int k = 0;
    for (int i = 0; i < 4; ++i) {
      for (int j = 0; j < 2; ++j) {
        lv_obj_t* o = homeStripCell_[i][j];
        if (!o) continue;
        vis(o, on[i]);
        if (on[i]) { lv_obj_set_x(o, k * cw); lv_obj_set_width(o, cw); }
      }
      if (on[i]) ++k;
    }
  }
  vis(eNodeSolar_, an(Module::Victron)); vis(eLineSolar_, an(Module::Victron));
  vis(eNodeShore_, an(Module::Shore));   vis(eLineShore_, an(Module::Shore));
  vis(eShoreDayName_, an(Module::Shore)); vis(eShoreDayKwh_, an(Module::Shore));
  int k = 0;   // Werte-Zeilen ohne Luecken
  for (int i = 0; i < 7; ++i) {
    if (!eRow_[i].name) continue;
    const bool on = an((Module)eRow_[i].mod);
    vis(eRow_[i].name, on); vis(eRow_[i].val, on); vis(eRow_[i].sep, on && k > 0);
    if (on) {
      const int32_t y = 58 + k * eRowStep_;
      lv_obj_set_y(eRow_[i].name, y);
      if (eRow_[i].val) lv_obj_set_y(eRow_[i].val, y - 1);
      if (eRow_[i].sep) lv_obj_set_y(eRow_[i].sep, y - 6);
      ++k;
    }
  }
}

// Klima-Karte (Querformat): die eingeschalteten Fuehler teilen sich die Breite.
void KnausUi::layoutClimate() {
  if (!climRow_[0]) return;
  const bool on[3] = {sensorOn_[0], sensorOn_[2], sensorOn_[1]};
  int k = 0;
  for (int i = 0; i < 3; ++i) {
    if (!climRow_[i]) continue;
    if (on[i]) { lv_obj_remove_flag(climRow_[i], LV_OBJ_FLAG_HIDDEN); lv_obj_set_y(climRow_[i], climBaseY_ + k * climStep_); ++k; }
    else lv_obj_add_flag(climRow_[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (climRow_[3]) lv_obj_set_y(climRow_[3], climBaseY_ + k * climStep_);
}

// Wasser-Seite (Querformat): ohne Gas wird die Wasser-Karte breit und ihr Inhalt rueckt in die Mitte.
void KnausUi::layoutWaterPage() {
  if (!waterPanel_) return;
  // Ohne Gas wird die Wasserkarte zur ganzen Seite breit (nur im Querformat, im Hochformat
  // steht sie ohnehin allein in ihrer Zeile) und der Inhalt rueckt in die Mitte.
  const int soll = (sensorOn_[3] || waterFullW_ <= waterCardW_) ? 0 : (waterFullW_ - waterCardW_) / 2 + 70;
  if (soll == waterShift_) return;
  const int dx = soll - waterShift_;
  const uint32_t n = lv_obj_get_child_count(waterPanel_);
  for (uint32_t i = 1; i < n; ++i) {   // Kind 0 ist die Ueberschrift
    lv_obj_t* c = lv_obj_get_child(waterPanel_, i);
    lv_obj_set_x(c, lv_obj_get_x(c) + dx);
  }
  lv_obj_set_width(waterPanel_, soll ? waterFullW_ : waterCardW_);
  waterShift_ = soll;
}
void KnausUi::onToggleSensor(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (i < 0 || i > 3) return;
  s->sensorOn_[i] = !s->sensorOn_[i];
  setSwitchState(s->sensorSw_[i], s->sensorOn_[i]);
  // Persistente Modul-Maske aktualisieren -> ueberlebt Neustart, konsistent mit Wizard.
  static const Module m[4] = {Module::Inside, Module::Outside, Module::Awning, Module::Gas};
  uint16_t mask = deviceModulesMask();
  if (s->sensorOn_[i]) mask |= moduleBit(m[i]); else mask &= (uint16_t)~moduleBit(m[i]);
  deviceSetModulesMask(mask);
  s->applySensorVisibility();
  showToast(s->sensorOn_[i] ? "Sensor an" : "Sensor aus (ausgeblendet)");
}
void KnausUi::onVictronSel(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (i < 0 || i > 2) return;
  s->victronSel_ = i;
  for (int k = 0; k < 3; ++k) if (s->vBtn_[k]) lv_obj_set_style_bg_color(s->vBtn_[k], lv_color_hex(k == i ? SELECTED : PANEL2), 0);
  deviceSetVictronPrio(i);  // an den Sensor senden + persistieren (erzwingt die Quelle)
  static const char* vn[3] = {"Auto", "VE.Direct", "BLE"};
  char t[40]; snprintf(t, sizeof(t), tr("Victron-Quelle: %s"), vn[i]); showToast(t);
}

// ---- AP-Konfiguration (SSID + Passwort) ----
void KnausUi::onApOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openApModal(); }
void KnausUi::onApSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* ssid = s->apSsidTA_ ? lv_textarea_get_text(s->apSsidTA_) : "";
  const char* pass = s->apPassTA_ ? lv_textarea_get_text(s->apPassTA_) : "";
  if (!ssid || strlen(ssid) < 1) { showToast("Bitte SSID eingeben"); return; }
  if (pass && strlen(pass) > 0 && strlen(pass) < 8) { showToast("Passwort min. 8 Zeichen"); return; }
  // Leeres Feld heisst hier ausdruecklich "Passwort unveraendert lassen" - der
  // AP wird dadurch NIE offen. Ein offener AP ist am Display gar nicht
  // einstellbar (openNetwork=false); das geht bewusst nur ueber die Web-API.
  const bool passProvided = pass && strlen(pass) > 0;
  const int rc = deviceSetApConfig(ssid, pass ? pass : "", passProvided, false);
  showToast(rc == 0 ? "AP gespeichert (Neustart des AP)"
          : rc == 2 ? "Passwort muss 8-63 Zeichen haben"
          : rc == 3 ? "AP ist offen - Passwort bitte setzen"
                    : "Fehlgeschlagen");
  s->closeModal();
}
// ---- Zugriffsschutz der Einstellungen (bewusst NUR hier, nicht ueber das Netz) ----
void KnausUi::onSecurityOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openSecurityModal(); }

// ---- Wohnklima-Uebersicht (Tipp auf die Klima-Karte der Startseite) ----
void KnausUi::onClimateHistory(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->closeModal();
  self->histActive_ = 0;
  self->showPage(HISTORY);
}

void KnausUi::openClimateModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 112, 24, 800, 548, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Wohnklima", 24, 14, TXT, &uiFont24);
  mkAction(p, "X", 736, 7, 48, 48, nullptr, onCloseModal, this);
  const char* name[6] = {"Innen 1", deviceAwningLabel() ? "Vorzelt" : "Innen 2", "Au\xC3\x9F" "en",
                         "Luftfeuchte", "Taupunkt", "Luftdruck"};
  for (int i = 0; i < 6; ++i) {
    const int32_t x = 24 + (i % 3) * 256, y = 70 + (i / 3) * 112;
    lv_obj_t* nl = mkLabel(p, name[i], x, y, MUTED, &uiFont16);
    if (i == 5) climPressName_ = nl;
    climVal_[i] = mkLabel(p, "--", x, y + 32, TXT, &uiFont24);
  }
  // Dritte Reihe: die beiden Innensensoren einzeln, damit man sieht, was jeder misst.
  mkLabel(p, "Sensor-Box", 24, 300, MUTED, &uiFont16);
  climBox_ = mkLabel(p, "--", 24, 332, TXT, &uiFont24);
  climDispName_ = mkLabel(p, "Display-Sensor", 280, 300, MUTED, &uiFont16);
  climDisp_ = mkLabel(p, "--", 280, 332, TXT, &uiFont24);
  climBoxRh_ = mkLabel(p, "", 24, 366, MUTED, &uiFont14);
  climDispRh_ = mkLabel(p, "", 280, 366, MUTED, &uiFont14);
  climCo2Name_ = mkLabel(p, "CO2", 536, 300, MUTED, &uiFont16);
  climCo2_ = mkLabel(p, "", 536, 332, TXT, &uiFont24);
  climVal_[6] = mkLabel(p, "", 24, 394, TXT, &uiFont16);
  // Wettertendenz aus dem Luftdruck, in Worten. Eine Tendenz, keine Vorhersage.
  climWetter_ = mkLabel(p, "", 24, 424, TXT, &uiFont16);
  climWetterInfo_ = mkLabel(p, "", 24, 450, MUTED, &uiFont14);
  mkAction(p, "Verlauf anzeigen", 24, 480, 260, 54, nullptr, onClimateHistory, this);
  mkAction(p, "H\xC3\xB6he einstellen", 300, 480, 260, 54, nullptr, onHoeheOpen, this);
  climateOpen_ = true;
  refreshClimateModal(last_);
}

void KnausUi::refreshClimateModal(const Telemetry& t) {
  if (!climVal_[0]) return;
  const SystemStatusReport rep = computeSystemStatus(t, deviceModulesMask(), millis());
  auto gueltig = [&](Module m) {
    const ModState st = rep.modules[static_cast<int>(m)].state;
    return st == ModState::Ok || st == ModState::Stale;
  };
  auto setT = [&](int i, const char* fmt, float v, bool ok, const char* leer) {
    char b[40];
    if (ok && std::isfinite(v)) snprintf(b, sizeof(b), fmt, (double)v); else snprintf(b, sizeof(b), "%s", leer);
    comma(b);
    const char* cur = lv_label_get_text(climVal_[i]);
    if (!cur || strcmp(cur, b) != 0) lv_label_set_text(climVal_[i], b);
  };
  const bool innen = gueltig(Module::Inside);
  setT(0, "%.1f \xC2\xB0""C", t.insideC, innen, "-- \xC2\xB0""C");
  setT(1, "%.1f \xC2\xB0""C", t.awningC, gueltig(Module::Awning), "-- \xC2\xB0""C");
  setT(2, "%.1f \xC2\xB0""C", t.outsideC, gueltig(Module::Outside), "-- \xC2\xB0""C");
  setT(3, "%.0f %%", t.humidity, innen, "--");
  const float ft = std::isfinite(t.feuchteTempC) ? t.feuchteTempC : t.insideC;
  const feuchte::Lage l = feuchte::bewerten(ft, t.humidity, t.outsideC);
  setT(4, "%.1f \xC2\xB0""C", std::isfinite(l.taupunkt) ? l.taupunkt : feuchte::taupunktC(ft, t.humidity), innen, "-- \xC2\xB0""C");
  // Luftdruck: mit gesetzter Hoehe auf Meereshoehe umgerechnet, wie ihn der Wetterbericht nennt
  const WetterInfo w = deviceWetter();
  const bool msl = w.hoeheM != wetter::kHoeheUnbekannt && std::isfinite(w.meeresHPa);
  setT(5, "%.0f hPa", msl ? w.meeresHPa : t.pressure, innen, "--");
  if (climPressName_) {
    const char* nm = msl ? tr("Luftdruck (Meeresh\xC3\xB6he)") : tr("Luftdruck");
    const char* cn = lv_label_get_text(climPressName_);
    if (!cn || strcmp(cn, nm) != 0) lv_label_set_text(climPressName_, nm);
  }
  // Die beiden Innensensoren einzeln. Die Sensor-Box zaehlt als messend, wenn ihr Modul
  // antwortet; der Display-Sensor, wenn er gewaehlt und erkannt ist.
  {
    const bool boxOk = t.sensorOnline && (t.moduleOnline & BLE_ONLINE_BME280) != 0 && std::isfinite(t.boxInsideC);
    char z[48];
    if (boxOk) { snprintf(z, sizeof(z), "%.1f \xC2\xB0""C", (double)t.boxInsideC); comma(z); } else snprintf(z, sizeof(z), "-- \xC2\xB0""C");
    lv_label_set_text(climBox_, z);
    if (t.innenModus == 0) snprintf(z, sizeof(z), "%s", tr("aus"));
    else if (t.dispInsideOk) { snprintf(z, sizeof(z), "%.1f \xC2\xB0""C", (double)t.dispInsideC); comma(z); }
    else snprintf(z, sizeof(z), "-- \xC2\xB0""C");
    lv_label_set_text(climDisp_, z);
    char nm[48];
    snprintf(nm, sizeof(nm), "%s%s", tr("Display-Sensor"),
             t.innenModus == 0 || !t.dispInsideTyp ? "" : (t.dispInsideTyp == 2 ? " (BME280)" : " (BMP280)"));
    lv_label_set_text(climDispName_, nm);
    // Luftfeuchte jedes Sensors einzeln (der BMP280 hat keine)
    char r1[40] = "", r2[40] = "";
    if (boxOk && std::isfinite(t.boxHumidity)) snprintf(r1, sizeof(r1), tr("%.0f %% rF"), (double)t.boxHumidity);
    if (t.innenModus != 0 && t.dispInsideOk) {
      if (std::isfinite(t.dispHumidity)) snprintf(r2, sizeof(r2), tr("%.0f %% rF"), (double)t.dispHumidity);
      else snprintf(r2, sizeof(r2), "%s", tr("keine Luftfeuchte"));
    }
    lv_label_set_text(climBoxRh_, r1);
    lv_label_set_text(climDispRh_, r2);
  }
  const char* hinweis;
  uint32_t farbe = TXT;
  switch (l.stufe) {
    case feuchte::Stufe::Akut:    hinweis = tr("Kondensation: Taupunkt an kalter Fl\xC3\xA4" "che erreicht"); farbe = REDC; break;
    case feuchte::Stufe::Warnung: hinweis = tr("Kondensationsgefahr: wenig Reserve zum Taupunkt"); farbe = AMBER; break;
    case feuchte::Stufe::Ok:      hinweis = tr("Kein Kondensationsrisiko"); farbe = GREEN; break;
    default:                      hinweis = tr("Keine Luftfeuchte vorhanden, daher keine Kondensationsbewertung"); farbe = MUTED; break;
  }
  // Hohes CO2 fuehrt auch ohne Feuchteproblem zu "Lueften".
  if (l.stufe != feuchte::Stufe::Akut && co2Gueltig(t) && t.co2Level) {
    hinweis = t.co2Level >= 2 ? tr("Jetzt l\xC3\xBC" "ften: CO2 sehr hoch") : tr("L\xC3\xBC" "ften empfohlen: CO2 erh\xC3\xB6ht");
    farbe = t.co2Level >= 2 ? REDC : AMBER;
  }
  const char* cur = lv_label_get_text(climVal_[6]);
  if (!cur || strcmp(cur, hinweis) != 0) lv_label_set_text(climVal_[6], hinweis);
  lv_obj_set_style_text_color(climVal_[6], lv_color_hex(farbe), 0);

  // Wettertendenz in Worten
  if (climWetter_ && climWetterInfo_) {
    const char* satz; uint32_t wf = TXT;
    switch (static_cast<wetter::Tendenz>(w.tendenz)) {
      case wetter::Tendenz::Gleich:             satz = tr("Voraussichtlich bleibt das Wetter gleich"); break;
      case wetter::Tendenz::Besser:             satz = tr("Voraussichtlich wird das Wetter besser"); wf = GREEN; break;
      case wetter::Tendenz::Schlechter:         satz = tr("Voraussichtlich wird das Wetter schlechter"); wf = AMBER; break;
      case wetter::Tendenz::SchnellSchlechter:  satz = tr("Voraussichtlich wird das Wetter schnell schlechter"); wf = REDC; break;
      default:
        satz = std::isfinite(w.stationHPa) ? tr("Wettertendenz: noch zu wenig Messwerte (etwa 1 Stunde)")
                                           : tr("Wettertendenz: kein Luftdruck vorhanden");
        wf = MUTED; break;
    }
    const char* cw = lv_label_get_text(climWetter_);
    if (!cw || strcmp(cw, satz) != 0) lv_label_set_text(climWetter_, satz);
    lv_obj_set_style_text_color(climWetter_, lv_color_hex(wf), 0);
    char info[160] = "";
    if (std::isfinite(w.dp3) && std::isfinite(w.stationHPa))
      snprintf(info, sizeof(info), tr("Druck\xC3\xA4nderung %+.1f hPa in 3 Stunden, gemessen \xC3\xBC" "ber %d Min., vor Ort %.0f hPa"),
               (double)w.dp3, (int)(w.spanS / 60), (double)w.stationHPa);
    else if (std::isfinite(w.stationHPa))
      snprintf(info, sizeof(info), tr("Luftdruck vor Ort %.0f hPa"), (double)w.stationHPa);
    comma(info);
    const char* ci = lv_label_get_text(climWetterInfo_);
    if (!ci || strcmp(ci, info) != 0) lv_label_set_text(climWetterInfo_, info);
  }
}

// ---- Hoehe ueber Meer (fuer den Luftdruck auf Meereshoehe) ----
void KnausUi::onHoeheOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openHoeheModal(); }

void KnausUi::onHoeheSave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  char v[12]; snprintf(v, sizeof(v), "%s", s->hoeheTA_ ? lv_textarea_get_text(s->hoeheTA_) : "");
  char* ende = nullptr;
  const long m = strtol(v, &ende, 10);
  if (!v[0] || *ende || !deviceSetHoeheM((int)m)) { showToast("H\xC3\xB6he -400 bis 5000 Meter"); return; }
  showToast("H\xC3\xB6he gespeichert");
  s->hoeheLesenAm_ = 0;
  s->openClimateModal();
}

void KnausUi::onHoeheClear(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceSetHoeheM(wetter::kHoeheUnbekannt);
  showToast("H\xC3\xB6he gel\xC3\xB6" "scht");
  s->hoeheLesenAm_ = 0;
  s->openClimateModal();
}

void KnausUi::openHoeheModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 190, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "H\xC3\xB6he \xC3\xBC" "ber Meer", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "H\xC3\xB6he in Metern", 24, 62, MUTED, &uiFont14);
  hoeheTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(hoeheTA_, true);
  lv_textarea_set_accepted_chars(hoeheTA_, "-0123456789");
  lv_textarea_set_max_length(hoeheTA_, 5);
  const int h = deviceHoeheM();
  char hb[12] = ""; if (h != wetter::kHoeheUnbekannt) snprintf(hb, sizeof(hb), "%d", h);
  lv_textarea_set_text(hoeheTA_, hb);
  lv_obj_set_pos(hoeheTA_, 24, 88); lv_obj_set_size(hoeheTA_, 220, 54);
  lv_obj_set_style_text_font(hoeheTA_, &uiFont20, 0);
  lv_obj_add_event_cb(hoeheTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Rechnet den Luftdruck auf Meeresh\xC3\xB6he um, wie ihn der Wetterbericht nennt.", 270, 80, MUTED, &uiFont14);
  mkLabel(p, "Erlaubt sind -400 bis 5000 Meter", 270, 106, MUTED, &uiFont14);
  mkAction(p, "H\xC3\xB6he l\xC3\xB6" "schen", 440, 118, 220, 54, nullptr, onHoeheClear, this);
  mkAction(p, "Speichern", 700, 118, 200, 54, nullptr, onHoeheSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(kb_, 944, 300); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, hoeheTA_);
}

// ---- Untermenue "Innen am Display" ----
// Kurzer Status unter der Zeile auf der Sensoren-Seite.
void KnausUi::refreshInnenSub() {
  if (!innenSub_) return;
  const int m = deviceInnenModus();
  const char* z = m == 1 ? tr("An: Mittelwert mit der Sensor-Box")
                : m == 2 ? tr("An: nur der Sensor am Display")
                         : tr("Aus");
  lv_label_set_text(innenSub_, z);
}

void KnausUi::onInnenOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openInnenModal(); }

void KnausUi::onInnenSwitch(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceSetInnenAn(deviceInnenModus() == 0);
  s->refreshInnenSub();
  s->refreshInnenModal(s->last_);
}

void KnausUi::onInnenVar(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int v = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  deviceSetInnenModus(v);          // Variante 1 = Mittelwert, 2 = nur Display; schaltet den Sensor ein
  s->refreshInnenSub();
  s->refreshInnenModal(s->last_);
}

void KnausUi::openInnenModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 172, 60, 680, 440, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Innen am Display", 24, 16, TXT, &uiFont20);
  mkAction(p, "X", 618, 9, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "BME280 oder BMP280 am I2C-Anschluss des Displays", 24, 58, MUTED, &uiFont14);
  mkLabel(p, "Sensor am Display verwenden", 24, 100, TXT, &uiFont16);
  innenSw_ = mkSwitch(p, 590, 100, deviceInnenModus() != 0);
  lv_obj_add_flag(innenSw_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(innenSw_, onInnenSwitch, LV_EVENT_CLICKED, this);
  innenStatus_ = mkLabel(p, "", 24, 140, CYAN, &uiFont14);
  mkLabel(p, "Innen 1 zeigt", 24, 190, MUTED, &uiFont14);
  const char* var[2] = {"Mittelwert beider", "Nur Display-Sensor"};
  for (int i = 0; i < 2; ++i) {
    innenVarBtn_[i] = mkAction(p, var[i], 24 + i * 316, 216, 304, 48, nullptr, onInnenVar, this);
    lv_obj_set_user_data(innenVarBtn_[i], (void*)(intptr_t)(i + 1));
  }
  innenNow_ = mkLabel(p, "", 24, 292, TXT, &uiFont16);
  mkLabel(p, "Ein Ausfall eines gew\xC3\xA4hlten Sensors wird nicht still ersetzt.", 24, 372, MUTED, &uiFont14);
  innenOpen_ = true;
  refreshInnenModal(last_);
}

void KnausUi::refreshInnenModal(const Telemetry& t) {
  if (!innenOpen_ || !innenStatus_) return;
  const int m = deviceInnenModus();
  setSwitchState(innenSw_, m != 0);
  for (int i = 0; i < 2; ++i)
    if (innenVarBtn_[i]) {
      const bool gewaehlt = (m == i + 1);
      lv_obj_set_style_bg_color(innenVarBtn_[i], lv_color_hex(gewaehlt ? SELECTED : PANEL2), 0);
      if (m == 0) lv_obj_add_state(innenVarBtn_[i], LV_STATE_DISABLED); else lv_obj_remove_state(innenVarBtn_[i], LV_STATE_DISABLED);
    }
  char b[160];
  uint32_t farbe = CYAN;
  if (m == 0) { snprintf(b, sizeof(b), "%s", tr("Aus: es wird nur der Sensor der Sensor-Box benutzt")); farbe = MUTED; }
  else if (t.dispInsideTyp == 2)
    snprintf(b, sizeof(b), tr("Erkannt: BME280 mit Luftfeuchte (Adresse 0x%02X)"), (unsigned)t.dispInsideAdr);
  else if (t.dispInsideTyp == 1)
    snprintf(b, sizeof(b), tr("Erkannt: BMP280 ohne Luftfeuchte (Adresse 0x%02X)"), (unsigned)t.dispInsideAdr);
  else { snprintf(b, sizeof(b), "%s", tr("Kein Sensor gefunden: Kabel, Anschluss und Adresse 0x76 oder 0x77 pr\xC3\xBC" "fen")); farbe = AMBER; }
  lv_label_set_text(innenStatus_, b);
  lv_obj_set_style_text_color(innenStatus_, lv_color_hex(farbe), 0);
  char z[160];
  if (m == 0) z[0] = '\0';
  else if (t.dispInsideOk && std::isfinite(t.humidity))
    snprintf(z, sizeof(z), tr("Jetzt: Innen 1 %.1f \xC2\xB0""C, Display-Sensor %.1f \xC2\xB0""C"), (double)t.insideC, (double)t.dispInsideC);
  else if (t.dispInsideOk)
    snprintf(z, sizeof(z), tr("Jetzt: Innen 1 %.1f \xC2\xB0""C, Display-Sensor %.1f \xC2\xB0""C"), (double)t.insideC, (double)t.dispInsideC);
  else snprintf(z, sizeof(z), "%s", tr("Display-Sensor liefert noch keine Werte"));
  comma(z);
  lv_label_set_text(innenNow_, z);
}

void KnausUi::onSdRescan(lv_event_t*) {
  showToast(deviceRescanSd() ? "SD-Karte wird gesucht"
                             : "SD-Karte ist schon bereit");
}

void KnausUi::onArmOta(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  showToast(deviceArmFirmwareUpdate() ? "Funkupdate fuer 15 Minuten freigegeben"
                                     : "Erst Web-Passwort setzen und AP pruefen");
  s->otaLastAt_ = 0;
  s->updateOta();   // Vollbild sofort zeigen
}

void KnausUi::onSecuritySave(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const char* p1 = s->secPass1TA_ ? lv_textarea_get_text(s->secPass1TA_) : "";
  const char* p2 = s->secPass2TA_ ? lv_textarea_get_text(s->secPass2TA_) : "";
  if (!p1 || strlen(p1) < 6 || strlen(p1) > 32) { showToast("Passwort: 6 bis 32 Zeichen"); return; }
  if (!p2 || strcmp(p1, p2) != 0) { showToast("Die beiden Eingaben sind verschieden"); return; }
  const bool ok = deviceSetWebPassword(p1);
  if (!ok) { showToast("Speichern fehlgeschlagen"); return; }
  s->closeModal();
  showToast("Einstellungen sind jetzt geschuetzt");
}

void KnausUi::onSecurityClear(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceSetWebPassword("");
  showToast("Schutz aus - Web-Konfiguration gesperrt");
  s->closeModal();
}

void KnausUi::onPhoneOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openPhoneModal(); }
void KnausUi::onPhoneNewCode(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  phoneble::openPairing();
  s->refreshPhoneModal();
}
void KnausUi::onPhoneForget(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  phoneble::forgetAll();
  s->refreshPhoneModal();
}

void KnausUi::openPhoneModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 336, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Handy koppeln", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "In der App \"Koppeln\" w\xC3\xA4hlen und diesen Code eingeben:", 24, 62, MUTED, &uiFont16);
  phoneCode_ = mkLabel(p, "--- ---", 24, 100, CYAN, &lv_font_montserrat_48);
  phoneRest_ = mkLabel(p, "", 24, 166, MUTED, &uiFont16);
  phoneInfo_ = mkLabel(p, "", 24, 198, TXT, &uiFont16);
  mkAction(p, "Neuer Code", 24, 250, 220, 56, nullptr, onPhoneNewCode, this);
  mkAction(p, "Alle entfernen", 260, 250, 240, 56, nullptr, onPhoneForget, this);
  mkLabel(p, "Jedes Handy braucht diesen Code nur einmal. Danach verbindet es sich allein.", 24, 312, MUTED, &uiFont14);
  phoneble::openPairing();
  phoneOpen_ = true;
  refreshPhoneModal();
}

void KnausUi::refreshPhoneModal() {
  if (!phoneOpen_ || !phoneCode_) return;
  char b[96];
  if (phoneble::pairingOpen()) {
    const uint32_t c = phoneble::pairingCode();
    snprintf(b, sizeof(b), "%03u %03u", (unsigned)(c / 1000), (unsigned)(c % 1000));
    lv_label_set_text(phoneCode_, b);
    lv_obj_set_style_text_color(phoneCode_, lv_color_hex(CYAN), 0);
    snprintf(b, sizeof(b), tr("Code noch %u s g\xC3\xBCltig"), (unsigned)phoneble::pairingSecondsLeft());
  } else {
    lv_label_set_text(phoneCode_, "--- ---");
    lv_obj_set_style_text_color(phoneCode_, lv_color_hex(MUTED), 0);
    snprintf(b, sizeof(b), "%s", tr("Kopplung geschlossen. \"Neuer Code\" starten."));
  }
  lv_label_set_text(phoneRest_, b);
  snprintf(b, sizeof(b), tr("Gekoppelte Handys: %d, verbunden: %d, sichtbar: %s"), phoneble::phoneCount(),
           phoneble::connectedCount(), phoneble::visible() ? tr("ja") : tr("nein"));
  lv_label_set_text(phoneInfo_, b);
}

void KnausUi::openSecurityModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 224, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Einstellungen sch\xC3\xBCtzen", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);

  const bool aktiv = deviceWebPasswordSet();
  secStateLbl_ = mkLabel(p, aktiv ? "Zurzeit: gesch\xC3\xBCtzt (Benutzer: admin)"
                                  : "Zurzeit: NICHT gesch\xC3\xBCtzt",
                         24, 48, aktiv ? GREEN : AMBER, &uiFont16);
  mkLabel(p, "Gilt f\xC3\xBCr die Konfigurationsseite im Browser. Die Wasserwaage-Seite",
          24, 72, MUTED, &uiFont14);
  mkLabel(p, "bleibt immer offen. Erreichbar nur \xC3\xBC" "ber den Caravan-WLAN-Zugang.",
          24, 92, MUTED, &uiFont14);

  mkLabel(p, "Neues Passwort (6-32)", 24, 118, MUTED, &uiFont14);
  secPass1TA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(secPass1TA_, true);
  lv_textarea_set_password_mode(secPass1TA_, true);
  lv_obj_set_pos(secPass1TA_, 24, 142); lv_obj_set_size(secPass1TA_, 300, 54);
  lv_obj_set_style_text_font(secPass1TA_, &uiFont20, 0);
  lv_obj_add_event_cb(secPass1TA_, onKbFocus, LV_EVENT_FOCUSED, this);

  mkLabel(p, "Wiederholen", 344, 118, MUTED, &uiFont14);
  secPass2TA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(secPass2TA_, true);
  lv_textarea_set_password_mode(secPass2TA_, true);
  lv_obj_set_pos(secPass2TA_, 344, 142); lv_obj_set_size(secPass2TA_, 300, 54);
  lv_obj_set_style_text_font(secPass2TA_, &uiFont20, 0);
  lv_obj_add_event_cb(secPass2TA_, onKbFocus, LV_EVENT_FOCUSED, this);

  mkAction(p, "Speichern", 664, 142, 130, 54, nullptr, onSecuritySave, this);
  if (aktiv) mkAction(p, "Schutz aus", 802, 142, 126, 54, nullptr, onSecurityClear, this);

  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_, 944, 330); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, secPass1TA_);
}

void KnausUi::openApModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 40, 16, 944, 212, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "WLAN Access Point \xC3\xA4ndern", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", 880, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "SSID", 24, 60, MUTED, &uiFont14);
  apSsidTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(apSsidTA_, true);
  lv_textarea_set_text(apSsidTA_, deviceApSsid().c_str());
  lv_obj_set_pos(apSsidTA_, 24, 84); lv_obj_set_size(apSsidTA_, 400, 54); lv_obj_set_style_text_font(apSsidTA_, &uiFont20, 0);
  lv_obj_add_event_cb(apSsidTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkLabel(p, "Passwort (min. 8 Zeichen)", 448, 60, MUTED, &uiFont14);
  apPassTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(apPassTA_, true);
  lv_textarea_set_password_mode(apPassTA_, true);
  lv_obj_set_pos(apPassTA_, 448, 84); lv_obj_set_size(apPassTA_, 320, 54); lv_obj_set_style_text_font(apPassTA_, &uiFont20, 0);
  lv_obj_add_event_cb(apPassTA_, onKbFocus, LV_EVENT_FOCUSED, this);
  mkAction(p, "Speichern", 800, 84, 120, 54, nullptr, onApSave, this);
  {
    const String pw = deviceApPassword();
    char pl[96];
    if (pw.length()) snprintf(pl, sizeof(pl), tr("Aktuelles Passwort: %s"), pw.c_str());
    else snprintf(pl, sizeof(pl), "%s", tr("Der Access Point ist offen (ohne Passwort)."));
    mkLabel(p, pl, 24, 158, MUTED, &uiFont16);
  }
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_, 944, 348); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, apSsidTA_);
}

void KnausUi::setSdOnline(bool online) { sdOnline_ = online; setDot(dotSd_, online); }

static uint32_t severityColor(Severity s);  // Definition im Status-Center-Abschnitt

// Dauer (Stunden) menschenlesbar: "45 min" / "12h 30min" / "2,1 Tage".
static void fmtDur(float h, char* b, size_t n) {
  if (isnan(h) || isinf(h) || h <= 0) { snprintf(b, n, "--"); return; }
  const long mins = (long)(h * 60.0f + 0.5f);
  if (mins < 60) snprintf(b, n, tr("%ld min"), mins);
  else if (h < 48.0f) snprintf(b, n, tr("%ldh %02ldmin"), mins / 60, mins % 60);
  else { char d[10]; snprintf(d, sizeof(d), "%.1f", h / 24.0f); for (char* p = d; *p; ++p) if (*p == '.') *p = ','; snprintf(b, n, tr("%s Tage"), d); }
}

// Die dritte Spalte der Startkarte ist schmal. Detailseiten behalten die
// minutengenaue Dauer; hier passt eine kurze, gut lesbare Angabe hinein.
static void fmtDurCompact(float h, char* b, size_t n) {
  if (!isfinite(h) || h <= 0) { snprintf(b, n, "--"); return; }
  if (h < 1.0f) snprintf(b, n, "%.0f min", (double)(h * 60.0f));
  else if (h < 48.0f) snprintf(b, n, tr("ca. %.0f h"), (double)h);
  else { snprintf(b, n, tr("%.1f Tage"), (double)(h / 24.0f)); comma(b); }
}


// ---- Kondensationswarnung -------------------------------------------------
// Eine einzelne Zahl deutsch formatieren. comma() darf NICHT auf einen ganzen
// Satz los: es ersetzt jeden Punkt durch ein Komma und macht aus
// "QUERLUEFTEN. Die" ein "QUERLUEFTEN, Die". Am Geraet aufgefallen.
static const char* zahl(char* puffer, size_t n, const char* fmt, float v) {
  snprintf(puffer, n, fmt, (double)v);
  comma(puffer);
  return puffer;
}

// Nur schreiben, wenn sich der Text wirklich geaendert hat - sonst zeichnet
// LVGL den Balken bei jedem Durchgang neu.
static void textWennAnders(lv_obj_t* l, const char* s) {
  if (!l) return;
  const char* cur = lv_label_get_text(l);
  if (!cur || strcmp(cur, s) != 0) lv_label_set_text(l, s);
}

// Grossflaechig und rot, auf Wunsch des Nutzers - und auf der obersten Ebene,
// damit sie auf jeder Seite sichtbar ist. Sie verdeckt bewusst NICHT die
// Bedienung: der Balken sitzt am unteren Rand ueber der Statuszeile und laesst
// sich antippen, um ihn bis zum naechsten Zustandswechsel wegzuklappen.
//
// Der eigentliche Wert steckt in der Handlungsempfehlung: Lueften hilft nur,
// wenn die Aussenluft absolut trockener ist. Ohne Aussen-Feuchtefuehler laesst
// sich das nur als Schranke sagen - kann die Aussenluft selbst bei 100 %
// weniger Wasser tragen als drinnen vorhanden ist, trocknet Lueften sicher.
// Sonst bleibt nur entfeuchten oder heizen.
void KnausUi::feuchteWarnung(const Telemetry& t) {
  // Feuchte gehoert zur Temperatur des Sensors, der sie gemessen hat (siehe Innen.h).
  const feuchte::Lage l = feuchte::bewerten(std::isfinite(t.feuchteTempC) ? t.feuchteTempC : t.insideC,
                                            t.humidity, t.outsideC);

  // Zustandswechsel hebt ein Wegklappen wieder auf: eine neue Lage soll der
  // Nutzer sehen, auch wenn er die vorige weggetippt hat.
  const uint8_t stufeJetzt = static_cast<uint8_t>(l.stufe);
  if (stufeJetzt != feuchteStufe_) { feuchteStufe_ = stufeJetzt; feuchteWeggeklappt_ = false; }

  const bool zeigen = (l.stufe == feuchte::Stufe::Akut || l.stufe == feuchte::Stufe::Warnung)
                      && !feuchteWeggeklappt_;
  if (!zeigen) {
    if (feuchteBanner_) { lv_obj_delete(feuchteBanner_); feuchteBanner_ = nullptr; feuchteText_ = nullptr; feuchteTat_ = nullptr; }
    return;
  }

  const bool akut = l.stufe == feuchte::Stufe::Akut;
  const uint32_t grund = akut ? 0xb3121f : 0x8a5a00;   // Rot bzw. gedecktes Orange
  if (!feuchteBanner_) {
    feuchteBanner_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(feuchteBanner_);
    lv_obj_set_size(feuchteBanner_, 1024, 118);
    lv_obj_set_pos(feuchteBanner_, 0, 446);
    lv_obj_set_style_bg_opa(feuchteBanner_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(feuchteBanner_, 3, 0);
    lv_obj_remove_flag(feuchteBanner_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(feuchteBanner_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(feuchteBanner_, onFeuchteWeg, LV_EVENT_CLICKED, this);
    feuchteText_ = mkLabel(feuchteBanner_, "", 24, 14, 0xffffff, &uiFont24);
    feuchteTat_  = mkLabel(feuchteBanner_, "", 24, 54, 0xffe6e6, &uiFont18);
    lv_label_set_long_mode(feuchteTat_, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(feuchteTat_, 976);
    lv_obj_set_style_max_height(feuchteTat_, 52, 0);   // nie ueber den Rand
  }
  lv_obj_set_style_bg_color(feuchteBanner_, lv_color_hex(grund), 0);
  lv_obj_set_style_border_color(feuchteBanner_, lv_color_hex(akut ? REDC : AMBER), 0);

  char z1[16], z2[16];
  char kopf[128];
  if (akut)
    snprintf(kopf, sizeof(kopf),
             tr("KONDENSWASSER - Taupunkt %s \xC2\xB0""C erreicht die kalten Fl\xC3\xA4" "chen"),
             zahl(z1, sizeof(z1), "%.1f", l.taupunkt));
  else
    snprintf(kopf, sizeof(kopf),
             tr("Feuchte wird kritisch - noch %s Grad bis zum Taupunkt (%s \xC2\xB0""C)"),
             zahl(z1, sizeof(z1), "%.1f", l.reserveK),
             zahl(z2, sizeof(z2), "%.1f", l.taupunkt));
  textWennAnders(feuchteText_, kopf);

  // Kurz genug fuer EINE Zeile. Die hochgestellte 3 fehlt im Zeichensatz und
  // erschien als Kaestchen - deshalb "g/m3" ausgeschrieben.
  char tat[176];
  if (!l.lueftenHilft && co2Gueltig(t) && t.co2Level)
    snprintf(tat, sizeof(tat), "%s", tr("L\xC3\x9C" "FTEN wegen CO2 - gegen die Feuchte zus\xC3\xA4tzlich heizen oder entfeuchten"));
  else if (l.lueftenHilft)
    snprintf(tat, sizeof(tat),
             tr("JETZT QUERL\xC3\x9C" "FTEN - drau\xC3\x9F" "en h\xC3\xB6" "chstens %s g/m3 Wasser, drinnen %s g/m3"),
             zahl(z1, sizeof(z1), "%.1f", l.aussenHoechstensGm3),
             zahl(z2, sizeof(z2), "%.1f", l.innenGm3));
  else
    snprintf(tat, sizeof(tat),
             tr("ENTFEUCHTEN ODER HEIZEN - L\xC3\xBC" "ften bringt nichts (drau\xC3\x9F" "en bis %s g/m3, drinnen %s g/m3)"),
             zahl(z1, sizeof(z1), "%.1f", l.aussenHoechstensGm3),
             zahl(z2, sizeof(z2), "%.1f", l.innenGm3));
  textWennAnders(feuchteTat_, tat);
}

void KnausUi::onFeuchteWeg(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (self) self->feuchteWeggeklappt_ = true;
}


// ---- Einbaulage einlernen ---------------------------------------------------
// Der Nullpunkt zieht nur einen VERSATZ ab. Sitzt das Modul verdreht, gekippt
// oder kopfueber, sind damit weder vertauschte Achsen noch ein falsches
// Vorzeichen zu heilen - genau dafuer dieser Dialog.
//
// Aus der Schwerkraft allein laesst sich "vorn" nicht ableiten. Das geht per
// kleiner, gemessener Bewegung oder durch Wahl einer markierten Sensorachse.
void KnausUi::onLernOpen(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openLernModal();
}

void KnausUi::openLernModal() {
  closeModal();
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 132, 54, 760, 492, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Einbaulage einlernen", 24, 16, TXT, &uiFont20);
  mkAction(p, "X", 696, 9, 48, 48, nullptr, onCloseModal, this);

  lv_obj_t* hin = mkLabel(p, "Erst ruhende Referenz aufnehmen, dann Vorderteil leicht anheben "
                             "oder die Sensorachse zur Deichsel w\xC3\xA4" "hlen.", 24, 56, MUTED, &uiFont14);
  lv_label_set_long_mode(hin, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(hin, 700);

  mkLabel(p, "1. Fahrzeug in Referenzlage 4 Sekunden ruhig stehen lassen", 24, 112, TXT, &uiFont16);
  mkAction(p, "Referenz aufnehmen", 24, 140, 320, 50, nullptr, onLernWaagerecht, this);

  mkLabel(p, "2a. St\xC3\xBC" "tzrad: Vorderteil anheben, 4 Sekunden ruhig halten", 24, 210, TXT, &uiFont16);
  mkAction(p, "Bewegung \xC3\xBC" "bernehmen", 24, 240, 320, 50, nullptr, onLernVorn, this);
  lv_obj_t* warn = mkLabel(p, "Der Sensor zeigt unten, ob die Bewegung klar "
                              "\xC3\xBC" "ber dem Messrauschen liegt.", 360, 248, MUTED, &uiFont14);
  lv_label_set_long_mode(warn, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(warn, 364);

  mkLabel(p, "2b. Ohne Anheben: markierte Sensorachse zur Deichsel", 24, 312, TXT, &uiFont16);
  lernAchse_ = mkDrop(p, 24, 340, 200, "+X\n-X\n+Y\n-Y\n+Z\n-Z", 0, nullptr, nullptr);
  mkAction(p, "Achse \xC3\xBC" "bernehmen", 244, 338, 280, 50, nullptr, onLernManuell, this);
  mkAction(p, "Beide umkehren", 536, 338, 198, 50, nullptr, onLernInvert, this);

  lernStatus_ = mkLabel(p, "", 24, 410, CYAN, &uiFont16);
  lv_label_set_long_mode(lernStatus_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(lernStatus_, 700);
  lernOpen_ = true;
  lernWartet_ = false;
  lernTimeout_ = false;
  pollLernModal();
}

void KnausUi::onLernWaagerecht(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  self->lernRevisionVorher_ = self->last_.levelLearnRevision;
  if (!deviceLearnLevel(0)) { showToast("Sensor offline"); return; }
  self->lernTimeout_ = false;
  self->lernWartet_ = true;
  self->lernWartetBis_ = millis() + 6000;
  textWennAnders(self->lernStatus_, "Referenz wird gemessen ...");
}

void KnausUi::onLernVorn(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  self->lernRevisionVorher_ = self->last_.levelLearnRevision;
  if (!deviceLearnLevel(1)) { showToast("Sensor offline"); return; }
  self->lernTimeout_ = false;
  self->lernWartet_ = true;
  self->lernWartetBis_ = millis() + 6000;
  textWennAnders(self->lernStatus_, "Bewegung wird gepr\xC3\xBC" "ft ...");
}

void KnausUi::onLernManuell(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self || !self->lernAchse_) return;
  const uint8_t axis = static_cast<uint8_t>(lv_dropdown_get_selected(self->lernAchse_));
  self->lernRevisionVorher_ = self->last_.levelLearnRevision;
  if (!deviceLearnLevel(2 + axis)) { showToast("Sensor offline"); return; }
  self->lernTimeout_ = false;
  self->lernWartet_ = true;
  self->lernWartetBis_ = millis() + 6000;
  textWennAnders(self->lernStatus_, "Sensorachse wird gepr\xC3\xBC" "ft ...");
}

void KnausUi::onLernInvert(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self) return;
  self->lernRevisionVorher_ = self->last_.levelLearnRevision;
  if (!deviceLearnLevel(8)) { showToast("Sensor offline"); return; }
  self->lernTimeout_ = false;
  self->lernWartet_ = true;
  self->lernWartetBis_ = millis() + 6000;
  textWennAnders(self->lernStatus_, "Beide Richtungen werden umgekehrt ...");
}

void KnausUi::pollLernModal() {
  if (!modal_ || !lernOpen_ || !lernStatus_) return;
  if (lernWartet_ && last_.levelLearnRevision == lernRevisionVorher_) {
    if (static_cast<int32_t>(millis() - lernWartetBis_) >= 0) {
      lernWartet_ = false;
      lernTimeout_ = true;
      textWennAnders(lernStatus_, "Keine Antwort vom Sensor. Verbindung pr\xC3\xBC" "fen.");
    }
    return;
  }
  if (lernWartet_) lernWartet_ = false;
  if (lernTimeout_) return;
  char b[180];
  switch (last_.levelLearnState) {
    case LEVEL_LEARN_REFERENCE_READY:
      snprintf(b, sizeof(b), tr("Referenz bereit. Bewegung: %.2f Grad, ben\xC3\xB6" "tigt: %.2f Grad."),
               (double)last_.levelMotionDeg, (double)last_.levelRequiredDeg);
      break;
    case LEVEL_LEARN_AUTO_OK:
      snprintf(b, sizeof(b), tr("Eingelernt mit %.2f Grad. Jetzt die Wasserwaage nullen."),
               (double)last_.levelLearnDeg);
      break;
    case LEVEL_LEARN_MANUAL_OK:
      snprintf(b, sizeof(b), "Sensorachse gespeichert. Jetzt die Wasserwaage nullen.");
      break;
    case LEVEL_LEARN_INVERT_OK:
      snprintf(b, sizeof(b), "Vorn/hinten und links/rechts umgekehrt. Jetzt die Wasserwaage nullen.");
      break;
    case LEVEL_LEARN_NOT_LEARNED:
      snprintf(b, sizeof(b), "Bitte zuerst die Einbaulage einlernen.");
      break;
    case LEVEL_LEARN_TOO_SMALL:
      snprintf(b, sizeof(b), tr("Noch zu wenig: %.2f Grad, ben\xC3\xB6" "tigt %.2f Grad. St\xC3\xBC" "tzrad etwas weiter drehen."),
               (double)last_.levelMotionDeg, (double)last_.levelRequiredDeg);
      break;
    case LEVEL_LEARN_UNSTABLE:
      snprintf(b, sizeof(b), "Messung unruhig. Fahrzeug still halten und erneut tippen.");
      break;
    case LEVEL_LEARN_NO_SENSOR:
      snprintf(b, sizeof(b), "Noch keine ruhenden Messwerte. Kurz warten und erneut tippen.");
      break;
    case LEVEL_LEARN_NO_REFERENCE:
      snprintf(b, sizeof(b), "Bitte zuerst die Referenz aufnehmen.");
      break;
    case LEVEL_LEARN_BAD_AXIS:
      snprintf(b, sizeof(b), "Diese Achse zeigt fast nach oben. Andere Achse w\xC3\xA4" "hlen.");
      break;
    default:
      if (last_.levelLearnDeg > 0)
        snprintf(b, sizeof(b), tr("Eingelernt mit %.2f Grad Bewegung."), (double)last_.levelLearnDeg);
      else if (last_.levelLearnDeg < 0)
        snprintf(b, sizeof(b), "Manuelle Sensorachse gespeichert.");
      else
        snprintf(b, sizeof(b), "Noch nicht eingelernt.");
  }
  comma(b);
  textWennAnders(lernStatus_, b);
}

void KnausUi::updateLevelView(float rollMm, float pitchMm, float widthMm, float lenMm) {
  if (!lvlAngP_ || !lvlAngR_) return;
  const bool have = isfinite(rollMm) && isfinite(pitchMm);
  const float w = widthMm > 100.0F ? widthMm : 2300.0F, l = lenMm > 100.0F ? lenMm : 7600.0F;
  const float rd = have ? atanf(rollMm / w) * 57.2958F : 0.0F;
  const float pd = have ? atanf(pitchMm / l) * 57.2958F : 0.0F;
  auto farbe = [](float mm) -> uint32_t { mm = fabsf(mm); return mm <= 5 ? GREEN : mm <= 10 ? AMBER : REDC; };
  const uint32_t cp = have ? farbe(pitchMm) : MUTED, cr = have ? farbe(rollMm) : MUTED;
  char b[24];
  if (have) { snprintf(b, sizeof(b), "%.1f", (double)fabsf(pd)); comma(b); } else snprintf(b, sizeof(b), "--");
  textWennAnders(lvlAngP_, b);
  if (have) { snprintf(b, sizeof(b), "%.1f", (double)fabsf(rd)); comma(b); } else snprintf(b, sizeof(b), "--");
  textWennAnders(lvlAngR_, b);
  lv_obj_set_style_text_color(lvlAngP_, lv_color_hex(cp), 0);
  lv_obj_set_style_text_color(lvlAngR_, lv_color_hex(cr), 0);
  textWennAnders(lvlCapP_, !have ? "Keine Neigungsdaten" : fabsf(pitchMm) <= 5 ? "eben"
                           : pitchMm > 0 ? "nach hinten geneigt" : "nach vorn geneigt");
  textWennAnders(lvlCapR_, !have ? "Keine Neigungsdaten" : fabsf(rollMm) <= 5 ? "eben"
                           : rollMm > 0 ? "nach links geneigt" : "nach rechts geneigt");
  if (lvlBodyP_) lv_obj_set_style_border_color(lvlBodyP_, lv_color_hex(cp), 0);
  if (lvlBodyR_) lv_obj_set_style_border_color(lvlBodyR_, lv_color_hex(cr), 0);
  // Die Zeichnungen neigen sich dreifach uebertrieben (sonst sind 1 Grad nicht zu sehen).
  auto neige = [](lv_obj_t* o, float deg) {
    if (!o) return;
    const int32_t r = (int32_t)(fmaxf(-12.0F, fminf(12.0F, -deg * 3.0F)) * 10.0F);
    if (lv_obj_get_style_transform_rotation(o, LV_PART_MAIN) != r) lv_obj_set_style_transform_rotation(o, r, 0);
  };
  neige(lvlRotP_, pd);
  neige(lvlRotR_, rd);
  if (lvlHint_) {
    char hh[160];
    const bool ok = have && fabsf(rollMm) <= 5 && fabsf(pitchMm) <= 5;
    if (!have) snprintf(hh, sizeof(hh), "%s", tr("Warte auf Neigungsdaten"));
    else if (ok) snprintf(hh, sizeof(hh), "%s", tr("Alles im Lot - beide Achsen im Zielbereich"));
    else {
      hh[0] = 0;
      if (fabsf(pitchMm) > 5) snprintf(hh, sizeof(hh), tr("Deichsel ca. %.0f mm %s"), (double)fabsf(pitchMm), pitchMm > 0 ? "tiefer" : "h\xC3\xB6her");
      if (fabsf(rollMm) > 5) {
        char k[80];
        snprintf(k, sizeof(k), tr("Keil unter %s Rad: ca. %.0f mm"), rollMm > 0 ? "linkes" : "rechtes", (double)fabsf(rollMm));
        if (hh[0]) strncat(hh, "\n", sizeof(hh) - strlen(hh) - 1);
        strncat(hh, k, sizeof(hh) - strlen(hh) - 1);
      }
    }
    textWennAnders(lvlHint_, hh);
    lv_obj_set_style_text_color(lvlHint_, lv_color_hex(!have ? MUTED : ok ? GREEN : AMBER), 0);
  }
}

void KnausUi::update(const Telemetry& t) {
  // Verlauf wird im Hintergrund berechnet: sobald neue Werte vorliegen und die Seite
  // offen ist, neu zeichnen. Aufwand hier: nur ein Zaehlervergleich.
  { static uint32_t gezeigteVersion = 0;
    const uint32_t v = deviceHistoryVersion();
    if (v != gezeigteVersion) {
      gezeigteVersion = v;
      if (active_ == HISTORY) showHistory(histActive_);
    } }
  shellyScanTick();   // Ergebnis der Shelly-Hintergrundsuche melden
  last_ = t;
  setDot(dotBle_, t.sensorOnline);
  setDot(dotSd_, sdOnline_);
  setDot(dotAp_, (WiFi.getMode() & WIFI_MODE_AP) != 0);
  setDot(dotWlan_, WiFi.status() == WL_CONNECTED);
  if (modal_ && bleScanning_) pollBleModal();   // BLE-Scan-Modal aktualisieren
  if (modal_ && romOpen_) pollRomModal();       // Messwerte der Fuehler mitlaufen lassen
  if (modal_ && gasOpen_) pollGasModal();       // Rohwert der Waage mitlaufen lassen
  if (modal_ && gasDetailOpen_) pollGasDetail();   // Gas-Messwerte
  if (modal_ && mopOpen_) pollMopekaModal();       // Mopeka-Einstellungen
  if (modal_ && lernOpen_) pollLernModal();     // Einbaulage einlernen
  if (modal_ && periphOpen_) pollPeripheralModal();    // BMS-/Victron-Auswahl
  if (modal_ && periphVerify_) pollPeripheralVerify();  // Probeverbindung
  if (modal_ && wifiScanning_) pollWifiScan();  // WLAN-Scan-Modal aktualisieren
  // Wasser-Kalibrierung: aktuell gemessenen Abstand live anzeigen (auch wenn der
  // Dialog aus dem Wizard geoeffnet wurde -> vor dem Wizard-Early-Return).
  if (modal_ && climateOpen_) refreshClimateModal(t);   // Wohnklima-Uebersicht live
  if (modal_ && innenOpen_) refreshInnenModal(t);        // Innen am Display live
  if (modal_ && phoneOpen_) refreshPhoneModal();         // Code und Restzeit
  if (modal_ && ladeOpen_) refreshLadeModal();
  refreshLadeModus();
  if (modal_ && klimaBody_) refreshKlima();
  if (modal_ && shellyOpen_) refreshShellyModal();
  if (modal_ && waterCalOpen_)
    wCalFmt(wCalMeasLbl_, "", (t.sensorOnline && !isnan(t.waterDistanceMm)) ? t.waterDistanceMm : NAN);
  // Waehrend der Wizard laeuft nur die Live-Status-Schritte auffrischen; die
  // (verdeckten) Hauptseiten muessen nicht neu gezeichnet werden.
  feuchteWarnung(t);   // vor dem Wizard-Ausstieg: die Warnung gilt immer
  refreshWarnBadge();
  if (modal_ && shoreOpen_) refreshShoreModal(t);
  refreshCo2(t);
  refreshAc();
  refreshTest();
  if (modal_ && ckList_ && checkliste::liste().version() != ckVersion_) fillChecklist();
  if (modal_ && warnOpen_ && warnz::liste().version() != warnVersion_) fillWarnList();
  if (wiz_ && !lv_obj_has_flag(wiz_, LV_OBJ_FLAG_HIDDEN)) { wizRefreshLive(); return; }
  char b[48];

  // Uhr
  time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm tmv; localtime_r(&now, &tmv);
    snprintf(b, sizeof(b), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    textWennAnders(clock_, b);
    static const char* days[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
    static const char* months[] = {"Jan.", "Feb.", "M\xC3\xA4r.", "Apr.", "Mai",
                                   "Jun.", "Jul.", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
    snprintf(b, sizeof(b), tr("%s, %d. %s %04d"),
             tr(days[tmv.tm_wday]), tmv.tm_mday, tr(months[tmv.tm_mon]), tmv.tm_year + 1900);
    textWennAnders(date_, b);
  }
  if (deviceDimGeneration() != dimGen_) { dimGen_ = deviceDimGeneration(); reloadDimFromDevice(); }
  // Automatisch abdunkeln: Zeitfenster ~alle 15 s pruefen (billig, dimmt nur bei
  // Wechsel). Braucht eine gueltige NTP-/Handy-Uhr.
  if (autoDimOn_ && (lastAutoDimMs_ == 0 || millis() - lastAutoDimMs_ > 15000)) {
    lastAutoDimMs_ = millis();
    applyAutoDim();
  }
  // System-Diagnose nur auffrischen, wenn die Kategorie sichtbar ist (~2 s).
  if (active_ == SETTINGS && setCatSel_ == kSetGeraet &&
      (lastSysInfoMs_ == 0 || millis() - lastSysInfoMs_ > 2000)) {
    lastSysInfoMs_ = millis();
    refreshSystemInfo();
  }
  // Zentraler Systemstatus einmal pro Takt berechnen -> speist SYS-Indikator,
  // Status-Center und das Ausblenden ungueltiger Messwerte ("—").
  const SystemStatusReport rep = computeSystemStatus(t, deviceModulesMask(), millis());
  gasBad_ = rep.modules[static_cast<int>(Module::Gas)].state == ModState::InvalidData;
  // Ein Wert wird nur angezeigt, wenn er gueltig (Ok) oder kurzfristig veraltet
  // (Stale, Last-Known-Good) ist; sonst "—" statt z.B. -127 degC.
  auto gate = [&](Module m, float v) -> float {
    const ModState st = rep.modules[static_cast<int>(m)].state;
    return (st == ModState::Ok || st == ModState::Stale) ? v : NAN;
  };

  sysSchwere_ = static_cast<uint8_t>(rep.overall);   // faerbt das Warnsymbol, siehe refreshWarnBadge()
  if (homeStatusFirst_) {
    const bool connected = t.sensorOnline;
    const bool healthy = connected && rep.overall <= Severity::Info;
    textWennAnders(homeStatusFirst_, healthy ? "Wohnwagen bereit"
                   : connected ? "Status prüfen" : "Daten fehlen");
    textWennAnders(homeStatusSecond_, healthy ? "Sensoren verbunden"
                   : connected ? "Systemstatus prüfen" : "Sensor nicht verbunden");
    textWennAnders(homeFooter_, t.simulation ? "Demo-Daten"
                   : connected ? "Live-Daten" : "Warte auf Sensordaten");
    const uint32_t c = healthy ? GREEN : connected ? AMBER : REDC;
    lv_obj_set_style_bg_color(homeStatusDot_, lv_color_hex(c), 0);
    lv_obj_set_style_border_color(homeStatusDot_, lv_color_hex(c), 0);
  }
  if (statusOpen_) refreshStatusModal();
  if (demoSwitch_ && t.simulation != demoOn_) { demoOn_ = t.simulation; setSwitchState(demoSwitch_, demoOn_); }

  // Callouts (ungueltig/offline -> "—")
  setNum(coInside_, "%.1f \xC2\xB0""C", gate(Module::Inside, t.insideC), "-- \xC2\xB0""C");
  if (coHoehe_ && (hoeheLesenAm_ == 0 || millis() - hoeheLesenAm_ > 2000)) {   // Hoehe nur gelegentlich aus dem Speicher lesen
    hoeheLesenAm_ = millis();
    const int h = deviceHoeheM();
    char hb[32] = "";
    if (h != wetter::kHoeheUnbekannt) snprintf(hb, sizeof(hb), tr("H\xC3\xB6he ca. %d m"), h);
    const char* ch = lv_label_get_text(coHoehe_);
    if (!ch || strcmp(ch, hb) != 0) lv_label_set_text(coHoehe_, hb);
    if (homeWetter_) {   // Wettertendenz in einem Wort
      const WetterInfo wi = deviceWetter();
      const char* wt; uint32_t wf = TXT;
      switch (static_cast<wetter::Tendenz>(wi.tendenz)) {
        case wetter::Tendenz::Gleich:            wt = "bleibt gleich"; break;
        case wetter::Tendenz::Besser:            wt = "wird besser"; wf = GREEN; break;
        case wetter::Tendenz::Schlechter:        wt = "wird schlechter"; wf = AMBER; break;
        case wetter::Tendenz::SchnellSchlechter: wt = "schnell schlechter"; wf = REDC; break;
        default: wt = std::isfinite(wi.stationHPa) ? "noch unklar" : "kein Luftdruck"; wf = MUTED; break;
      }
      textWennAnders(homeWetter_, wt);
      lv_obj_set_style_text_color(homeWetter_, lv_color_hex(wf), 0);
    }
  }
  if (coInsideRh_) {   // Luftfeuchte klein darunter; ohne Feuchtefuehler (BMP280) bleibt die Zeile leer
    char rh[24] = "";
    if (std::isfinite(gate(Module::Inside, t.insideC)) && std::isfinite(t.humidity))
      snprintf(rh, sizeof(rh), tr("%.0f %% rF"), (double)t.humidity);
    const char* cur = lv_label_get_text(coInsideRh_);
    if (!cur || strcmp(cur, rh) != 0) lv_label_set_text(coInsideRh_, rh);
  }
  setNum(coAwning_, "%.1f \xC2\xB0""C", gate(Module::Awning, t.awningC), "-- \xC2\xB0""C");
  setNum(coOutside_, "%.1f \xC2\xB0""C", gate(Module::Outside, t.outsideC), "-- \xC2\xB0""C");
  setNum(coWater_, "%.0f L", gate(Module::Water, t.waterLiters), "-- L");

  // Frischwasser (Uebersicht + Wasser-Seite)
  const float waterL = gate(Module::Water, t.waterLiters);
  const float waterP = gate(Module::Water, t.waterPercent);
  setNum(fwLiters_, "%.0f L", waterL, "-- L");
  setNum(wLiters_, "%.0f L", waterL, "-- L");
  setNum(fwPct_, "%.0f%%", waterP, "--%");
  setNum(wPct_, "%.0f%%", waterP, "--%");
  setBarPct(fwBar_, 164, waterP);
  setGaugeFill(tankFillHome_, waterP);
  setNum(fwRange_, tr("%.1f Tage"), isfinite(waterL) ? waterL / 11.4f : NAN, "-- Tage");
  setNum(wRange_, tr("%.1f Tage"), isfinite(waterL) ? waterL / 11.4f : NAN, "-- Tage");
  // Verbrauch heute: echter Pegel-Rueckgang seit Mitternacht (Reset bei Tageswechsel/Nachfuellen)
  if (wConsumedToday_) {
    if (!isfinite(waterL)) { setNum(wConsumedToday_, "%.0f L", NAN, "-- L"); }
    else {
      time_t now = time(nullptr); struct tm tmv; localtime_r(&now, &tmv);
      const int yday = tmv.tm_yday;
      if (waterBaselineYday_ != yday || waterMidnightL_ < 0 || waterL > waterMidnightL_ + 1.0f) {
        waterMidnightL_ = waterL; waterBaselineYday_ = yday;
      }
      float used = waterMidnightL_ - waterL; if (used < 0) used = 0;
      setNum(wConsumedToday_, "%.0f L", used, "-- L");
    }
  }
  setNum(wRangeCell_, tr("%.1f Tage"), isfinite(waterL) ? waterL / 11.4f : NAN, "--");
  // Wasser-Tankfuellung (Hoehe nach Prozent) - nur bei Aenderung
  if (wTankFill_) { float pct = !isfinite(waterP) ? 0 : (waterP < 0 ? 0 : waterP > 100 ? 100 : waterP);
    const int32_t innen = lv_obj_get_height(lv_obj_get_parent(wTankFill_)) - 2;
    int32_t hh = (int32_t)(innen * pct / 100.0f);
    if (lv_obj_get_height(wTankFill_) != hh) { lv_obj_set_height(wTankFill_, hh); lv_obj_align(wTankFill_, LV_ALIGN_BOTTOM_MID, 0, -1); } }
  // Kalibrierwerte (Wasser-Seite)
  setNum(wCalCap_, "%.0f L", t.tankCapacityL, "-- L");
  setNum(wCalDist_, "%.0f mm", t.tankEmptyMm, "-- mm");

  // Gas
  if ((t.gasKgKnown || t.gasKnown) && !gasBad_) {
    setNum(gasKg_, "%.1f kg", t.gasKg, "-- kg");
  } else {
    setNum(gasKg_, "%.1f kg", NAN, "-- kg");
  }
  updateGasPage(t);
  updateGasTile(t);

  // Aktuelle Fahrzeugmasse (Wasserwaage-Seite)
  if (lvlDimLbl_) {
    char dm[48];
    snprintf(dm, sizeof(dm), tr("Fahrzeug: %.0f x %.0f mm (B x L)"),
             (double)t.vehicleWidthMm, (double)t.vehicleLengthMm);
    const char* cur = lv_label_get_text(lvlDimLbl_);
    if (!cur || strcmp(cur, dm) != 0) lv_label_set_text(lvlDimLbl_, dm);
  }
  // Wasserwaage-Mini + gross
  const float rollMm = gate(Module::Level, t.rollMm);
  const float pitchMm = gate(Module::Level, t.pitchMm);
  setNum2(miniLR_, bigLR_, "%+.0f mm", rollMm, "-- mm");
  setNum2(miniFB_, bigFB_, "%+.0f mm", pitchMm, "-- mm");
  updateLevelView(rollMm, pitchMm, t.vehicleWidthMm, t.vehicleLengthMm);
  { const bool haveLvl = isfinite(rollMm) && isfinite(pitchMm);
    // Ampel: bis 5 mm gruen, bis 10 mm gelb, darueber rot.
    auto lvlColor = [](float mm) -> uint32_t { mm = fabsf(mm); return mm <= 5 ? GREEN : mm <= 10 ? AMBER : REDC; };
    const bool ok = haveLvl && fabsf(t.rollMm) <= 5 && fabsf(t.pitchMm) <= 5;
    if (miniHeadline_) {
      const int steps = !haveLvl ? 0 : (fabsf(t.rollMm) > 5) + (fabsf(t.pitchMm) > 5);
      const char* headline = !haveLvl ? "Noch keine\nNeigungsdaten." :
          steps == 0 ? "Alles im\nLot." : steps == 1 ? "Noch ein\nHandgriff." : "Noch zwei\nHandgriffe.";
      if (strcmp(lv_label_get_text(miniHeadline_), headline) != 0)
        lv_label_set_text(miniHeadline_, headline);
    }
    const char* st = !haveLvl ? "--" : ok ? "Eben" : "Ausgleichen";
    const uint32_t cRoll = !haveLvl ? MUTED : lvlColor(t.rollMm);
    const uint32_t cPitch = !haveLvl ? MUTED : lvlColor(t.pitchMm);
    const uint32_t cComb = !haveLvl ? MUTED : lvlColor(fmaxf(fabsf(t.rollMm), fabsf(t.pitchMm)));
    if (miniStatus_) {
      const char* s = !haveLvl ? "Sensorverbindung wird gepr\xC3\xBC""ft." :
                      ok ? "Dein Wohnwagen steht ruhig." : "Dann steht dein Wohnwagen ruhig.";
      if (strcmp(lv_label_get_text(miniStatus_), s) != 0) lv_label_set_text(miniStatus_, s);
    }
    if (miniAdvice_) {
      char tip[96];
      if (!haveLvl) snprintf(tip, sizeof(tip), "Warte auf Neigungsdaten");
      else if (ok) snprintf(tip, sizeof(tip), "Beide Achsen im Zielbereich");
      else if (fabsf(t.pitchMm) > 5 && fabsf(t.rollMm) > 5)
        snprintf(tip, sizeof(tip), tr("Deichsel %s %.0f mm  \xC2\xB7  Keil %s %.0f mm"),
                 t.pitchMm > 0 ? "tiefer" : "h\xC3\xB6her", (double)fabsf(t.pitchMm),
                 t.rollMm > 0 ? "links" : "rechts", (double)fabsf(t.rollMm));
      else if (fabsf(t.pitchMm) > 5)
        snprintf(tip, sizeof(tip), tr("Deichsel %s %.0f mm"),
                 t.pitchMm > 0 ? "tiefer" : "h\xC3\xB6her", (double)fabsf(t.pitchMm));
      else snprintf(tip, sizeof(tip), tr("Keil %s %.0f mm"),
                    t.rollMm > 0 ? "links" : "rechts", (double)fabsf(t.rollMm));
      const char* old = lv_label_get_text(miniAdvice_);
      if (!old || strcmp(old, tip) != 0) lv_label_set_text(miniAdvice_, tip);
    }
    if (lvlStatus_) { lv_label_set_text(lvlStatus_, st); lv_obj_set_style_text_color(lvlStatus_, lv_color_hex(cComb), 0); }
    // Keil-/Rad-Anzeige (Rad-Ausgleich, quer = rollMm; Konvention +LR -> linkes Rad wie Demo)
    const bool needWedge = haveLvl && fabsf(t.rollMm) > 5;
    const bool wLeft = t.rollMm > 0;
    if (wedgeText_) {
      char w[56];
      if (!haveLvl) snprintf(w, sizeof(w), "Keine Neigungsdaten");
      else if (!needWedge) snprintf(w, sizeof(w), "R\xC3\xA4""der eben - kein Keil n\xC3\xB6tig");
      else snprintf(w, sizeof(w), tr("Keil unter %s Rad: ca. %.0f mm"), wLeft ? "linkes" : "rechtes", (double)fabsf(t.rollMm));
      const char* cur = lv_label_get_text(wedgeText_);
      if (!cur || strcmp(cur, w) != 0) lv_label_set_text(wedgeText_, w);
      lv_obj_set_style_text_color(wedgeText_, lv_color_hex(cRoll), 0);
    }
    if (wheelBack_) lv_obj_set_style_bg_color(wheelBack_, lv_color_hex(needWedge && wLeft ? cRoll : PRESSED), 0);
    if (wheelFront_) lv_obj_set_style_bg_color(wheelFront_, lv_color_hex(needWedge && !wLeft ? cRoll : PRESSED), 0);
    // Deichsel-/Laengsausgleich: positiver Sensorwert = Deichsel steht zu hoch.
    const bool needJockey = haveLvl && fabsf(t.pitchMm) > 5;
    if (lvlPitchText_) {
      char w[56];
      if (!haveLvl) snprintf(w, sizeof(w), "Keine Neigungsdaten");
      else if (!needJockey) snprintf(w, sizeof(w), "Deichsel eben - kein Nachstellen");
      else snprintf(w, sizeof(w), tr("Deichsel ca. %.0f mm %s"), (double)fabsf(t.pitchMm), t.pitchMm > 0 ? "tiefer" : "h\xC3\xB6her");
      const char* cur = lv_label_get_text(lvlPitchText_);
      if (!cur || strcmp(cur, w) != 0) lv_label_set_text(lvlPitchText_, w);
      lv_obj_set_style_text_color(lvlPitchText_, lv_color_hex(cPitch), 0);
    }
    // Libelle: Position auf den Kreis begrenzen (nie herausfallen) + Ampelfarbe.
    if (bigBubble_)
      haveLvl ? lv_obj_remove_flag(bigBubble_, LV_OBJ_FLAG_HIDDEN)
              : lv_obj_add_flag(bigBubble_, LV_OBJ_FLAG_HIDDEN);
    if (haveLvl) {
      auto place = [](lv_obj_t* b, float roll, float pitch, float scale, float maxR, uint32_t col) {
        if (!b) return;
        // Positive Querabweichung bedeutet: links tief. Daher Libelle nach links.
        float dx = -roll * scale, dy = -pitch * scale;
        const float len = sqrtf(dx * dx + dy * dy);
        if (len > maxR && len > 0.01f) { dx *= maxR / len; dy *= maxR / len; }
        lv_obj_align(b, LV_ALIGN_CENTER, (int)dx, (int)dy);
        lv_obj_set_style_bg_color(b, lv_color_hex(col), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(col), 0);
      };
      place(miniBubble_, t.rollMm, t.pitchMm, 2.0f, 78.0f, cComb);
      place(bigBubble_, t.rollMm, t.pitchMm, 1.8f, 76.0f, cComb);
    } }

  // BMS
  const float batterySoc = gate(Module::Bms, t.batterySoc);
  const float batteryV = gate(Module::Bms, t.batteryV);
  const float batteryA = gate(Module::Bms, t.batteryA);
  const float batteryPower = gate(Module::Bms, t.batteryPower);
  setNum2(bmsSoc_, eBmsSoc_, "%.0f%%", batterySoc, "--%");
  setGaugeFill(batFill_, batterySoc);
  setGaugeFill(eBatGauge_, batterySoc);
  if (heroSig_ != ((uint32_t)deviceModulesMask() << 8 | deviceGasSource())) layoutHero();
  if (energySig_ != (uint32_t)deviceModulesMask()) layoutEnergy();
  setNum2(bmsV_, eBmsV_, "%.2f V", batteryV, "-- V");
  setNum2(bmsA_, eBmsA_, "%+.1f A", batteryA, "-- A");
  setNum2(bmsW_, eBmsW_, "%.0f W", batteryPower, "-- W");
  // Restlaufzeit: Kapazitaet vom BMS bevorzugen, sonst konfigurierte Nennkapazitaet
  // + SoC. Strom > 0 = laden -> "Voll in ...", < 0 = entladen -> "Rest ...".
  {
    const bool haveBat = isfinite(batterySoc) && isfinite(batteryV) && batteryV > 1.0f;
    const float fullAh = t.batteryFullAh > 1.0f ? t.batteryFullAh : deviceBatteryCapacityAh();
    const float remainAh = (t.batteryFullAh > 1.0f) ? t.batteryRemainAh
                         : (fullAh * (haveBat ? batterySoc : 0.0f) / 100.0f);
    // Strom glaetten (EMA ~ 10 s Zeitkonstante bei 1-Hz-Update), damit die
    // Restzeit bei schwankender Last nicht springt.
    if (haveBat && isfinite(batteryA)) battAEma_ = (battAEma_ > 1e8f) ? batteryA : (battAEma_ * 0.9f + batteryA * 0.1f);
    else battAEma_ = 1e9f;
    const float a = (battAEma_ > 1e8f) ? batteryA : battAEma_;
    char shrt[36], lng[52]; const char* homeCaption = "Restzeit"; uint32_t col = GREEN;
    if (!haveBat || !isfinite(a)) { snprintf(shrt, sizeof(shrt), "--"); snprintf(lng, sizeof(lng), "Restlaufzeit --"); col = MUTED; }
    else if (a > 0.05f) {  // laden
      const float hours = (fullAh - remainAh) / a;
      char d[24]; fmtDur(hours, d, sizeof(d));
      fmtDurCompact(hours, shrt, sizeof(shrt)); snprintf(lng, sizeof(lng), tr("Voll in %s"), d);
      homeCaption = "Voll in"; col = CYAN;
    } else if (a < -0.05f) {  // entladen -> nur bis zum Reserve-Puffer rechnen
      const float usableAh = remainAh - fullAh * (deviceBatteryReservePct() / 100.0f);
      if (usableAh <= 0.0f) {
        snprintf(shrt, sizeof(shrt), "Reserve!"); snprintf(lng, sizeof(lng), "Reserve erreicht"); col = REDC;
      } else {
        const float h = usableAh / (-a); char d[24]; fmtDur(h, d, sizeof(d));
        fmtDurCompact(h, shrt, sizeof(shrt)); snprintf(lng, sizeof(lng), tr("Restlaufzeit %s"), d);
        col = h < 3.0f ? REDC : h < 8.0f ? AMBER : GREEN;
      }
    } else { snprintf(shrt, sizeof(shrt), "Ruhe"); snprintf(lng, sizeof(lng), "Restlaufzeit: Ruhe"); col = MUTED; }
    if (bmsRuntime_) {
      textWennAnders(bmsRuntime_, shrt);
      textWennAnders(bmsRuntimeCaption_, homeCaption);
      lv_obj_set_style_text_color(bmsRuntime_, lv_color_hex(col), 0);
    }
    if (eBmsRuntime_) { const char* c = lv_label_get_text(eBmsRuntime_); if (!c || strcmp(c, lng)) lv_label_set_text(eBmsRuntime_, lng); lv_obj_set_style_text_color(eBmsRuntime_, lv_color_hex(col), 0); }
  }

  // Solar
  setNum2(solW_, eSolW_, "%.0f W", gate(Module::Victron, t.solarW), "-- W");
  setNum2(solA_, eSolA_, "%.1f A", gate(Module::Victron, t.solarA), "-- A");
  if (eSolPhase_) {   // Ladephase: Bulk/Absorption/Float ..., Fehler rot; ohne Verbindung "--"
    const bool vic = std::isfinite(gate(Module::Victron, 1.0F));
    uint32_t col = MUTED;
    if (vic) switch (solarphase::ton(t.solarState)) {
      case solarphase::Ton::Laedt: col = AMBER; break;
      case solarphase::Ton::Fertig: col = GREEN; break;
      case solarphase::Ton::Fehler: col = REDC; break;
      default: col = TXT; break;
    }
    textWennAnders(eSolPhase_, vic ? tr(solarphase::ui(t.solarState)) : "--");
    lv_obj_set_style_text_color(eSolPhase_, lv_color_hex(col), 0);
  }

  // Landstrom
  setNum2(shoreW_, eShoreW_, "%.0f W", gate(Module::Shore, t.shoreW), "-- W");
  if (flowCons_) {   // Verbrauch = Solar + Landstrom - Ladeleistung der Batterie (laden = positiv)
    const float sol = gate(Module::Victron, t.solarW), shr = gate(Module::Shore, t.shoreW);
    if (isfinite(sol) || isfinite(shr) || isfinite(batteryPower)) {
      float c = (isfinite(sol) ? sol : 0.0F) + (isfinite(shr) ? shr : 0.0F) - (isfinite(batteryPower) ? batteryPower : 0.0F);
      if (c < 0.0F) c = 0.0F;
      setNum(flowCons_, "%.0f W", c, "-- W");
    } else setNum(flowCons_, "%.0f W", NAN, "-- W");
    if (homeCons_) textWennAnders(homeCons_, lv_label_get_text(flowCons_));
  }
  // Netzspannung/-frequenz vom Shelly (0 = unbekannt -> "--").
  setNum2(shoreV_, eShoreV_, "%.0f V", gate(Module::Shore, t.shoreVoltage > 1 ? t.shoreVoltage : NAN), "-- V");
  setNum(eShoreA_, "%.2f A", t.shoreCurrentKnown ? gate(Module::Shore, t.shoreCurrent) : NAN, "-- A");
  setNum(shoreA_, "%.1f A", t.shoreCurrentKnown ? gate(Module::Shore, t.shoreCurrent) : NAN, "-- A");
  // "Kosten heute" kommt jetzt aus der TAGESenergie. Vorher stand hier der
  // Lebensdauerzaehler des Shelly mal Preis - also die Kosten aller je
  // gemessenen Energie. Ohne gueltige Uhr ist "heute" streng genommen "seit
  // dem Einschalten"; das wird in der Beschriftung kenntlich gemacht.
  setNum2(shoreCost_, eShoreCost_, "%.2f EUR",
          gate(Module::Shore, t.shoreCostToday), "-- EUR");
  if (shoreCostLbl_)
    textWennAnders(shoreCostLbl_, t.shoreDayKnown ? "Heute" : "Seit Start");
  if (eShoreDayKwh_) {
    char d[40]; snprintf(d, sizeof(d), t.shoreDayKnown ? tr("Heute: %.2f kWh") : tr("Seit Start: %.2f kWh"), (double)t.shoreKwhToday);
    comma(d); lv_label_set_text(eShoreDayKwh_, d);
  }
  // Urlaubsmodus: Energie seit Reisebeginn wird jetzt zentral gefuehrt.
  if (urlaubCost_) setNum(urlaubCost_, "%.2f EUR", t.shoreKwhTrip * t.energyPricePerKwh, "-- EUR");
  setNum(urlaubPrice_, "%.2f", t.energyPricePerKwh, "--");
  if (priceCurLbl_) {
    char pb[24]; snprintf(pb, sizeof(pb), "%.2f EUR/kWh", (double)t.energyPricePerKwh); comma(pb);
    lv_label_set_text(priceCurLbl_, pb);
  }
  if (homePrice_) { char pb[24]; snprintf(pb, sizeof(pb), "%.2f EUR", (double)t.energyPricePerKwh); comma(pb); textWennAnders(homePrice_, pb); }
  if (urlaubStart_) {
    char d[40];
    if (t.tripStartEpoch > 1700000000) {
      time_t start = t.tripStartEpoch; struct tm tmv; localtime_r(&start, &tmv);
      snprintf(d, sizeof(d), tr("Start: %02d.%02d.%04d"), tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900);
    } else snprintf(d, sizeof(d), "Startdatum unbekannt");
    const char* old = lv_label_get_text(urlaubStart_);
    if (!old || strcmp(old, d) != 0) lv_label_set_text(urlaubStart_, d);
  }
  if (urlaubState_) {
    char d[48];
    if (t.tripActive) snprintf(d, sizeof(d), tr("Urlaub laeuft: %.2f kWh"), (double)t.shoreKwhTrip);
    else if (t.tripStopEpoch > 1700000000) {
      time_t stop = t.tripStopEpoch; struct tm tmv; localtime_r(&stop, &tmv);
      snprintf(d, sizeof(d), tr("Beendet: %02d.%02d.%04d  %.2f kWh"), tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900, (double)t.shoreKwhTrip);
    } else snprintf(d, sizeof(d), "Kein Urlaub gestartet");
    comma(d);
    const char* old = lv_label_get_text(urlaubState_);
    if (!old || strcmp(old, d) != 0) lv_label_set_text(urlaubState_, d);
  }
  if (vacOpen_) {   // Verbrauch seit Reisebeginn im Dialog
    char b[32];
    if (vacKwh_) { snprintf(b, sizeof(b), "%.1f kWh", (double)t.shoreKwhTrip); comma(b); textWennAnders(vacKwh_, b); }
    if (vacWater_) {
      if (t.tripWaterKnown) { snprintf(b, sizeof(b), "%.0f L", (double)t.tripWaterL); comma(b); } else snprintf(b, sizeof(b), "--");
      textWennAnders(vacWater_, b);
    }
    if (vacGas_) {
      if (t.tripGasKnown) { snprintf(b, sizeof(b), "%.1f kg", (double)t.tripGasKg); comma(b); } else snprintf(b, sizeof(b), "--");
      textWennAnders(vacGas_, b);
    }
  }
}

void KnausUi::onHistTab(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  s->showHistory(i);
}

void KnausUi::onHistPeriod(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  s->histPeriod_ = (uint8_t)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  s->showHistory(s->histActive_);
}

// Chart und Kennzahlen verwenden dasselbe Zeitfenster. Luecken bleiben leer.
namespace {
constexpr int kAchseY = achse::kSchritte + 1;   // Wertbeschriftungen links
constexpr int kAchseX = 8;                      // Zeitbeschriftungen unten (7 Tage: 8 Striche)

// Rand um die Zeichenflaeche und die Beschriftungen darin; einmal je Diagramm angelegt.
void achsenAnlegen(lv_obj_t* chart) {
  lv_obj_set_style_pad_left(chart, 78, 0);
  lv_obj_set_style_pad_right(chart, 34, 0);
  lv_obj_set_style_pad_top(chart, 14, 0);
  lv_obj_set_style_pad_bottom(chart, 30, 0);
  if (lv_obj_get_child_count(chart) == kAchseY + kAchseX) return;
  for (int i = 0; i < kAchseY + kAchseX; ++i) {
    lv_obj_t* l = mkLabel(chart, "", 0, 0, MUTED, &uiFont14);
    lv_obj_set_width(l, i < kAchseY ? 70 : 60);
    lv_obj_set_style_text_align(l, i < kAchseY ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
  }
}

void achsenVerbergen(lv_obj_t* chart) {
  for (uint32_t i = 0; i < lv_obj_get_child_count(chart); ++i)
    lv_obj_add_flag(lv_obj_get_child(chart, i), LV_OBJ_FLAG_HIDDEN);
}

// a: Werteachse, teiler: Diagrammeinheiten je Messeinheit, start: Beginn des Zeitfensters
void achsenZeigen(lv_obj_t* chart, const achse::Achse& a, float teiler, const char* einheit,
                  long long start, int tage) {
  lv_obj_update_layout(chart);
  const int32_t w = lv_obj_get_content_width(chart), h = lv_obj_get_content_height(chart);
  const bool komma = teiler > 1.0F && a.schritt % static_cast<int32_t>(teiler) != 0;
  for (int i = 0; i < kAchseY; ++i) {   // i = 0 ist oben
    lv_obj_t* l = lv_obj_get_child(chart, i);
    char b[24];
    snprintf(b, sizeof(b), komma ? "%.1f %s" : "%.0f %s", (double)((a.oben() - i * a.schritt) / teiler), einheit);
    comma(b);
    lv_label_set_text(l, b);
    lv_obj_set_pos(l, -76, i * h / achse::kSchritte - 9);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
  }
  const int striche = tage == 7 ? kAchseX : 5;   // 7 Tage: je Tag, sonst alle 6 Stunden
  for (int i = 0; i < kAchseX; ++i) {
    lv_obj_t* l = lv_obj_get_child(chart, kAchseY + i);
    if (i >= striche || start <= 0) { lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN); continue; }
    const time_t t = static_cast<time_t>(start + static_cast<long long>(tage) * 86400 * i / (striche - 1));
    struct tm z = {};
    localtime_r(&t, &z);
    char b[16] = "";
    strftime(b, sizeof(b), tage == 7 ? "%d.%m." : "%H:%M", &z);
    lv_label_set_text(l, b);
    lv_obj_set_pos(l, i * w / (striche - 1) - 30, h + 8);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
  }
  lv_chart_set_div_line_count(chart, kAchseY, striche);
}
}  // namespace

void KnausUi::showHistory(int tab) {
  if (tab < 0 || tab > 6 || !histChart_ || !histSeries_ || !histSeries2_) return;
  histActive_ = tab;
  for (int k = 0; k < 7; ++k)
    if (histTab_[k]) lv_obj_set_style_bg_color(histTab_[k], lv_color_hex(k == tab ? SELECTED : (g_neuerLook ? WELL : PANEL2)), 0);
  for (int k = 0; k < 2; ++k)
    if (histPeriodBtn_[k]) lv_obj_set_style_bg_color(histPeriodBtn_[k], lv_color_hex(histPeriod_ == (k ? 7 : 1) ? SELECTED : (g_neuerLook ? WELL : PANEL2)), 0);

  HistoryData h;
  const bool ok = deviceLoadHistoryPeriod(h, histPeriod_) && h.available && h.count > 0;
  if (histAgg_[0]) {
    char b[40];
    const float low[4] = {h.insideMin, h.awningMin, h.outsideMin, h.batteryMin};
    const float high[4] = {h.insideMax, h.awningMax, h.outsideMax, h.batteryMax};
    for (int i = 0; i < 4; ++i) {
      if (ok && isfinite(low[i]) && isfinite(high[i]))
        snprintf(b, sizeof(b), i == 3 ? "%.0f / %.0f %%" : "%.1f / %.1f \xC2\xB0""C", (double)low[i], (double)high[i]);
      else snprintf(b, sizeof(b), "--");
      comma(b); lv_label_set_text(histAgg_[i], b);
    }
    if (ok) { snprintf(b, sizeof(b), "%.2f kWh", (double)h.solarKwh); comma(b); } else snprintf(b, sizeof(b), "--");
    lv_label_set_text(histAgg_[4], b);
    if (ok) { snprintf(b, sizeof(b), "%.2f kWh", (double)h.shoreKwh); comma(b); } else snprintf(b, sizeof(b), "--");
    lv_label_set_text(histAgg_[5], b);
    if (ok) { snprintf(b, sizeof(b), "%+.0f L", (double)h.waterDelta); comma(b); } else snprintf(b, sizeof(b), "--");
    lv_label_set_text(histAgg_[6], b);
    if (ok && isfinite(h.pressureMin) && isfinite(h.pressureMax)) snprintf(b, sizeof(b), "%.0f / %.0f hPa", (double)h.pressureMin, (double)h.pressureMax);
    else snprintf(b, sizeof(b), "--");
    lv_label_set_text(histAgg_[7], b);
    if (histPressLbl_) lv_label_set_text(histPressLbl_, ok && h.pressureSeaLevel ? tr("Luftdruck min/max (Meeresh\xC3\xB6he)") : tr("Luftdruck min/max"));
  }

  const float* src = nullptr;
  const float* secondary = nullptr;
  uint32_t col = AMBER;
  switch (tab) {
    case 1: src = ok ? h.water : nullptr; col = BLUE;  break;
    case 2: src = ok ? h.solar : nullptr; col = AMBER; break;
    case 3: src = ok ? h.shore : nullptr; col = GREEN; break;
    case 4: src = ok ? h.battery : nullptr; col = GREEN; break;
    case 5: src = ok ? h.pressure : nullptr; col = CYAN;  break;
    case 6: src = ok ? h.co2 : nullptr; col = GREEN; break;
    default: src = ok ? h.inside : nullptr; secondary = ok ? h.awning : nullptr; col = AMBER; break;
  }
  lv_chart_set_series_color(histChart_, histSeries_, lv_color_hex(col));
  lv_chart_set_series_color(histChart_, histSeries2_, lv_color_hex(BLUE));
  achsenAnlegen(histChart_);

  bool hasData = false;
  float mn = INFINITY, mx = -INFINITY;
  if (src) for (int i = 0; i < h.count; ++i) {
    if (isfinite(src[i])) { mn = fminf(mn, src[i]); mx = fmaxf(mx, src[i]); hasData = true; }
    if (secondary && isfinite(secondary[i])) { mn = fminf(mn, secondary[i]); mx = fmaxf(mx, secondary[i]); hasData = true; }
  }
  if (!hasData) {
    // Wird noch im Hintergrund gerechnet (nach dem Start oder beim ersten Aufruf), steht
    // das da, statt "keine Daten"; update() zeichnet neu, sobald das Ergebnis fertig ist.
    if (histEmptyLbl_) lv_label_set_text(histEmptyLbl_, deviceHistoryLoading() ? "Verlauf wird geladen ..."
        : tab == 4 ? "Noch keine Batteriedaten im Protokoll" : tab == 5 ? "Noch keine Luftdruckdaten im Protokoll" : tab == 6 ? "Noch keine CO2-Daten im Protokoll" : "Noch keine Verlaufsdaten im Zeitraum");
    if (histEmptyLbl_) lv_obj_remove_flag(histEmptyLbl_, LV_OBJ_FLAG_HIDDEN);
    achsenVerbergen(histChart_);
    lv_chart_set_point_count(histChart_, 1);
    lv_chart_set_axis_range(histChart_, LV_CHART_AXIS_PRIMARY_Y, 0, 1);
    lv_chart_set_series_value_by_id(histChart_, histSeries_, 0, LV_CHART_POINT_NONE);
    lv_chart_set_series_value_by_id(histChart_, histSeries2_, 0, LV_CHART_POINT_NONE);
    lv_chart_refresh(histChart_);
    return;
  }
  if (histEmptyLbl_) lv_obj_add_flag(histEmptyLbl_, LV_OBJ_FLAG_HIDDEN);
  const int n = h.count;
  // Temperatur und Druck in Zehnteln: beide bewegen sich oft nur um Bruchteile
  const float skala = tab == 0 || tab == 5 ? 10.0F : 1.0F;
  static const char* const einheit[7] = {"\xC2\xB0""C", "L", "W", "W", "%", "hPa", "ppm"};
  static const int32_t feinst[7] = {5, 1, 5, 5, 1, 10, 50};   // in Diagrammeinheiten
  const achse::Achse a = achse::berechne(mn * skala, mx * skala, feinst[tab],
                                         tab == 0 || tab == 5 ? -INFINITY : 0.0F, tab == 4 ? 100.0F : INFINITY);
  lv_chart_set_point_count(histChart_, n);
  lv_chart_set_axis_range(histChart_, LV_CHART_AXIS_PRIMARY_Y, a.unten, a.oben());
  achsenZeigen(histChart_, a, skala, einheit[tab], h.chartStartEpoch, histPeriod_ == 7 ? 7 : 1);
  for (int i = 0; i < n; ++i) {
    lv_chart_set_series_value_by_id(histChart_, histSeries_, i, isfinite(src[i]) ? (int32_t)lroundf(src[i] * skala) : LV_CHART_POINT_NONE);
    lv_chart_set_series_value_by_id(histChart_, histSeries2_, i, secondary && isfinite(secondary[i]) ? (int32_t)lroundf(secondary[i] * skala) : LV_CHART_POINT_NONE);
  }
  lv_chart_refresh(histChart_);
}

// ============================ Einrichtungs-Assistent ============================
// Vollbild-Overlay ueber der normalen UI. Opak + clickable -> die darunter
// liegende Navigation ist blockiert, solange der Wizard laeuft. Der Inhalt wird
// pro Schritt in wizBody_ neu aufgebaut; Chrome (Titel/Fortschritt/Footer) bleibt
// stehen. Jeder relevante Wert wird sofort ueber die vorhandenen device*-Bruecken
// persistiert -> ein Stromausfall setzt beim gespeicherten Schritt fort, ohne
// halbfertige Zustaende. setupCompleted wird erst im letzten Schritt gesetzt.

// ============================ Funkupdate-Vollbild ============================
// Sobald das Funkupdate am Display freigegeben ist, liegt dieses Bild ueber allem: es sagt,
// was zu tun ist, und zeigt dann Datei-Empfang und Fortschritt (Sensor ueber BLE oder Display).
// Es bleibt bis zum Ergebnis; ein Fehler bleibt stehen, bis er quittiert wird.

void KnausUi::onOtaClose(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceCancelFirmwareUpdate();
  s->otaHoldUntil_ = 0;
  s->otaLastAt_ = 0;
  s->updateOta();
}

void KnausUi::buildOtaOverlay(lv_obj_t* screen) {
  otaOv_ = mkBox(screen, 0, 0, g_hochkant ? 600 : 1024, g_hochkant ? 1024 : 600, BG, 0, BG);
  lv_obj_add_flag(otaOv_, LV_OBJ_FLAG_CLICKABLE);   // schluckt Touch
  lv_obj_add_flag(otaOv_, LV_OBJ_FLAG_HIDDEN);
  const int32_t ox = g_hochkant ? 20 : 40;
  const int32_t bw = g_hochkant ? 560 : 944;
  const int32_t ph = g_hochkant ? 560 : 380;         // Hoehe des Feldes
  otaBarW_ = bw - 48;
  mkLabel(otaOv_, "SMART CARAVAN", ox, 24, CYAN, &uiFont16);
  mkLabel(otaOv_, "Funkupdate", ox, 44, TXT, &uiFont24);
  lv_obj_t* panel = mkBox(otaOv_, ox, 100, bw, ph, PANEL, 22, LINE);
  otaHead_ = mkLabel(panel, "", 24, 24, TXT, &uiFont24);
  otaSub_ = mkLabel(panel, "", 24, 72, MUTED, &uiFont16);
  lv_obj_set_width(otaSub_, bw - 48);
  lv_label_set_long_mode(otaSub_, LV_LABEL_LONG_MODE_WRAP);
  const int32_t by = g_hochkant ? 250 : 190;
  otaFill_ = mkBar(panel, 24, by, otaBarW_, 20, CYAN);
  lv_obj_set_width(otaFill_, 0);
  otaPct_ = mkLabel(panel, "", 24, by + 34, TXT, &uiFont24);
  otaDetail_ = mkLabel(panel, "", 24, by + 74, MUTED, &uiFont16);
  otaTimer_ = mkLabel(panel, "", 24, ph - 44, MUTED, &uiFont16);
  otaBtn_ = mkAction(otaOv_, "Abbrechen", ox + bw - 200, 100 + ph + 20, 200, 56, nullptr, onOtaClose, this);
  otaBtnLbl_ = lv_obj_get_child(otaBtn_, 0);
}

void KnausUi::updateOta() {
  if (!otaOv_) return;
  const uint32_t now = millis();
  if (now - otaLastAt_ < 250) return;
  otaLastAt_ = now;
  const OtaView v = deviceOtaView();

  // "Fertig" nach einigen Sekunden von selbst schliessen (der Sensor startet neu);
  // Fehler bleiben, bis sie quittiert werden.
  if (v.phase != otaLastPhase_) {
    if (v.phase == 4) otaHoldUntil_ = now + 8000;
    otaLastPhase_ = v.phase;
  }
  const bool holdDone = v.phase == 4 && static_cast<int32_t>(now - otaHoldUntil_) < 0;
  const bool aktiv = v.phase == 1 || v.phase == 2 || v.phase == 3 || v.phase == 5 || holdDone ||
                     (v.phase == 0 && v.armed);
  const bool shown = !lv_obj_has_flag(otaOv_, LV_OBJ_FLAG_HIDDEN);
  if (!aktiv) {
    if (v.phase == 4) deviceCancelFirmwareUpdate();   // Anzeigezeit um: Ergebnis quittieren
    if (shown) lv_obj_add_flag(otaOv_, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (!shown) {
    lv_obj_remove_flag(otaOv_, LV_OBJ_FLAG_HIDDEN);
  }

  const char* head = "";
  const char* sub = "";
  uint32_t headColor = TXT;
  char pct[40] = "";
  char detail[64] = "";
  char timer[48] = "";
  int32_t fill = 0;
  const char* btn = "Abbrechen";
  bool btnShown = true;
  const uint32_t pctVal = v.total ? static_cast<uint32_t>(static_cast<uint64_t>(v.progress) * 100 / v.total) : 0;
  const bool target = v.sensorTarget;

  switch (v.phase) {
    case 0:   // freigegeben, wartet auf die Datei
      head = tr("Funkupdate bereit");
      sub = tr("Handy mit dem WLAN des Wohnwagens verbinden, im Browser 192.168.4.1/konfig öffnen und dort die signierte Update-Datei (.scu) hochladen. Das Display nicht ausschalten.");
      snprintf(timer, sizeof(timer), "%s %u:%02u", tr("Freigabe noch"), (unsigned)(v.armedLeftS / 60), (unsigned)(v.armedLeftS % 60));
      break;
    case 1:   // Datei kommt an
      head = tr("Datei wird empfangen");
      sub = tr("Bitte im WLAN bleiben und die Seite nicht schließen.");
      snprintf(pct, sizeof(pct), "%.1f MB", (double)v.progress / 1048576.0);
      btnShown = false;
      break;
    case 2:
      head = tr("Update wird vorbereitet");
      sub = tr(v.message);
      btnShown = false;
      break;
    case 3:
      head = tr(target ? "Sensor wird aktualisiert" : "Display wird aktualisiert");
      sub = tr(target ? "Nicht ausschalten. Die Übertragung läuft per Bluetooth und kann einige Minuten dauern."
                      : "Nicht ausschalten. Das Display startet danach von selbst neu.");
      fill = v.total ? static_cast<int32_t>(static_cast<uint64_t>(v.progress) * otaBarW_ / v.total) : 0;
      snprintf(pct, sizeof(pct), "%u %%", (unsigned)pctVal);
      snprintf(detail, sizeof(detail), "%u / %u KB", (unsigned)(v.progress / 1024), (unsigned)(v.total / 1024));
      btnShown = false;
      break;
    case 4:
      head = tr("Update abgeschlossen");
      headColor = GREEN;
      sub = tr(v.message);
      fill = otaBarW_;
      snprintf(pct, sizeof(pct), "100 %%");
      btn = "Schließen";
      break;
    default:   // 5 = Fehler
      head = tr("Update fehlgeschlagen");
      headColor = REDC;
      sub = tr(v.message);
      btn = "Schließen";
      break;
  }
  // Nur setzen, was sich aendert: jedes lv_label_set_text loest Neuzeichnen aus.
  auto setText = [](lv_obj_t* l, const char* t) {
    if (strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
  };
  setText(otaHead_, head);
  lv_obj_set_style_text_color(otaHead_, lv_color_hex(headColor), 0);
  setText(otaSub_, sub);
  setText(otaPct_, pct);
  setText(otaDetail_, detail);
  setText(otaTimer_, timer);
  if (lv_obj_get_width(otaFill_) != fill) lv_obj_set_width(otaFill_, fill);
  lv_obj_set_style_bg_color(otaFill_, lv_color_hex(v.phase == 5 ? REDC : v.phase == 4 ? GREEN : CYAN), 0);
  if (btnShown) lv_obj_remove_flag(otaBtn_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(otaBtn_, LV_OBJ_FLAG_HIDDEN);
  setText(otaBtnLbl_, tr(btn));
}

void KnausUi::buildWizard(lv_obj_t* screen) {
  wiz_ = mkBox(screen, 0, 0, g_hochkant ? 600 : 1024, g_hochkant ? 1024 : 600, BG, 0, BG);
  lv_obj_add_flag(wiz_, LV_OBJ_FLAG_CLICKABLE);   // schluckt Touch -> Nav blockiert
  lv_obj_add_flag(wiz_, LV_OBJ_FLAG_HIDDEN);

  const int32_t ox = g_hochkant ? 20 : 40;                  // linker Rand
  const int32_t bw = g_hochkant ? 560 : 944;                // Breite von Balken und Inhalt
  wizBarW_ = bw;
  mkLabel(wiz_, "SMART CARAVAN", ox, 24, CYAN, &uiFont16);
  wizTitle_ = mkLabel(wiz_, "Einrichtung", ox, 44, TXT, &uiFont24);
  wizStepLbl_ = mkLabel(wiz_, "", ox, 82, MUTED, &uiFont16);
  wizProgress_ = mkBar(wiz_, ox, 108, bw, 8, CYAN);

  wizBody_ = mkBox(wiz_, ox, 128, bw, g_hochkant ? 780 : 380, PANEL, 22, LINE);
  lv_obj_add_flag(wizBody_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(wizBody_, LV_DIR_VER);
  mkAction(wiz_, "?", ox + bw - 56, 36, 56, 56, nullptr, onWizHelp, this);

  if (g_hochkant) {
    wizBack_ = mkAction(wiz_, "Zur\xC3\xBC" "ck", 20, 940, 150, 56, nullptr, onWizBack, this);
    wizSkip_ = mkAction(wiz_, "\xC3\x9C" "berspringen", 190, 940, 190, 56, nullptr, onWizSkip, this);
    wizNext_ = mkAction(wiz_, "Weiter", 400, 940, 180, 56, nullptr, onWizNext, this);
  } else {
    wizBack_ = mkAction(wiz_, "Zur\xC3\xBC" "ck", 40, 524, 180, 56, nullptr, onWizBack, this);
    wizSkip_ = mkAction(wiz_, "\xC3\x9C" "berspringen", 560, 524, 200, 56, nullptr, onWizSkip, this);
    wizNext_ = mkAction(wiz_, "Weiter", 784, 524, 200, 56, nullptr, onWizNext, this);
  }
  if (g_neuerLook) {   // runde Knoepfe; der Hauptknopf ist blau
    lv_obj_t* kn[3] = {wizBack_, wizSkip_, wizNext_};
    for (lv_obj_t* k : kn) lv_obj_set_style_radius(k, 28, 0);
    lv_obj_set_style_bg_color(wizNext_, lv_color_hex(BLUE), 0);
    lv_obj_set_style_border_color(wizNext_, lv_color_hex(BLUE), 0);
    lv_obj_set_style_bg_color(wizProgress_, lv_color_hex(BLUE), 0);
  }
}

void KnausUi::startWizard() {
  if (!wiz_) return;
  wizModules_ = deviceModulesMask();
  int step = deviceSetupStep();
  if (step < 1 || step > kWizSteps) step = 1;
  lv_obj_remove_flag(wiz_, LV_OBJ_FLAG_HIDDEN);
  wizShowStep(step);
}

void KnausUi::wizFinish() {
  deviceSetSetupComplete(true);
  if (wiz_) lv_obj_add_flag(wiz_, LV_OBJ_FLAG_HIDDEN);
  showPage(HOME);
  showToast("Einrichtung abgeschlossen");
}

// Modul-Reihenfolge exakt wie enum Module (Bitpositionen der Aktiv-Maske).
static const Module kWizModuleOrder[9] = {
    Module::Inside, Module::Outside, Module::Awning, Module::Water, Module::Level,
    Module::Bms,    Module::Victron, Module::Shore,  Module::Gas};

// Schritte des Assistenten, gruppiert: Grundlagen, Verbindung, Ausstattung, Tanks und Sensoren,
// Strom, Schluss. Die Reihenfolge ist zugleich die Anzeige.
namespace {
enum : int { kWsWillkommen = 1, kWsAnzeige, kWsWlan, kWsHandy, kWsModule, kWsZusatz, kWsSensorbox, kWsBms, kWsVictron,
             kWsWasser, kWsGas, kWsFuehler, kWsWaage, kWsLandstrom, kWsLaden, kWsWarnungen, kWsAbschluss };

// Kurzanleitung hinter dem "?", in der Reihenfolge der Schritte.
static const char* const kWizHilfe[] = {
    "Du wirst Schritt f\303\274r Schritt durch die Einrichtung gef\303\274hrt.\n\"Weiter\" speichert, \"\303\234berspringen\" l\303\244sst einen Schritt aus, \"Zur\303\274ck\" geht einen Schritt zur\303\274ck.\nAlles l\303\244sst sich sp\303\244ter in den Einstellungen \303\244ndern.",
    "Helligkeit mit dem Schieber einstellen.\nSprache oder Ausrichtung \303\244ndern: Das Display startet danach neu. Den Assistenten findest du dann unter Einstellungen > Wartung.",
    "Das Display hat ein eigenes WLAN. In dieses kommen Handy, Laptop und die Shellys.\nName und Passwort stehen auf der ersten Karte - du brauchst sie sp\303\244ter f\303\274r die Shellys.\nDas externe WLAN ist freiwillig.",
    "1. App auf dem Handy installieren und Bluetooth einschalten.\n2. Hier \"Handy koppeln\" tippen.\n3. In der App das Display w\303\244hlen und den angezeigten Code eingeben.",
    "Schalte nur ein, was wirklich verbaut ist.\nF\303\274r ausgeschaltete Module werden die folgenden Schritte \303\274bersprungen.",
    "Schalte ein, was du zus\303\244tzlich verbaut hast, und tippe dann \"Einstellen\".\nCO2 geht erst, wenn die Sensor-Box verbunden ist.\nDie Klimaanlage braucht den IR-Anschluss am Display.",
    "Sensor-Box mit Strom versorgen und in die N\303\244he des Displays stellen.\n\"Ger\303\244te suchen\" tippen und die Box ausw\303\244hlen. Steht dort schon \"verbunden\", ist nichts zu tun.",
    "\"BMS suchen\" tippen und deine Batterie ausw\303\244hlen.\nDie Hersteller-App auf dem Handy vorher schlie\303\237en - ein BMS l\303\244sst meist nur eine Verbindung zu.",
    "\"Victron suchen\" tippen und den Regler w\303\244hlen.\nDen Schl\303\274ssel findest du in VictronConnect unter Produktinfo > Instant readout details.",
    "1. Tankvolumen in Litern eingeben.\n2. Tank ganz leeren, \"Leer messen\".\n3. Tank ganz f\303\274llen, \"Voll messen\".\n4. Speichern.",
    "W\303\244hle die Messart, die du verbaut hast.\nWaage: Leergewicht der Flasche eintragen (steht auf der Flasche).\nMopeka oder Senso4s: Sensor an der Flasche ausw\303\244hlen.",
    "\"F\303\274hler zuordnen\" tippen.\nEinen F\303\274hler in die Hand nehmen: Der Wert, der steigt, geh\303\266rt zu ihm. Dann \"Au\303\237en\" oder den zweiten Platz w\303\244hlen.",
    "1. Fahrzeugma\303\237e eingeben.\n2. Wohnwagen mit einer Wasserwaage genau eben stellen.\n3. \"Als Referenz setzen\" tippen.",
    "Shelly ins WLAN des Displays bringen:\n1. Shelly einstecken. Er \303\266ffnet ein eigenes WLAN \"Shelly...\".\n2. Handy mit diesem WLAN verbinden, im Browser 192.168.33.1 \303\266ffnen.\n3. Unter Wi-Fi Name und Passwort des Display-WLANs eintragen.\n4. Dort \"Static IP\" w\303\244hlen: IP 192.168.4.201, Netzmaske 255.255.255.0, Gateway 192.168.4.1.\n5. Kein Passwort auf dem Shelly setzen.\n6. Hier \"Shelly ausw\303\244hlen\" und beim Ger\303\244t \"Landstrom\".",
    "Du brauchst einen zweiten Shelly-Plug nur am Ladeger\303\244t.\n1. Plug einstecken, Handy mit dessen WLAN \"Shelly...\" verbinden, 192.168.33.1 \303\266ffnen.\n2. Unter Wi-Fi das Display-WLAN eintragen.\n3. \"Static IP\": 192.168.4.200, Netzmaske 255.255.255.0, Gateway 192.168.4.1. Kein Passwort setzen.\n4. Ladeger\303\244t in den Plug stecken.\n5. \"Shelly ausw\303\244hlen\", beim Plug \"Ladeger\303\244t\", Schalttest, Profil w\303\244hlen.",
    "Liegt der Wassertank au\303\237en, warnt das Display fr\303\274her vor Frost.\nDie Absicherung ist der Wert der Sicherung am Stellplatz, meist auf dem Stromkasten.",
    "Hier siehst du, welche Module Werte liefern.\n+ in Ordnung, ! bitte pr\303\274fen, - keine Daten.\n\"Abschlie\303\237en\" beendet den Assistenten.",
};
static_assert(sizeof(kWizHilfe) / sizeof(kWizHilfe[0]) == 17, "je Schritt ein Text");

// Schritte fuer nicht verbaute Module werden uebersprungen.
bool wizSchrittNoetig(int s, uint16_t m) {
  switch (s) {
    case kWsBms:
    case kWsLaden:     return moduleEnabled(m, Module::Bms);
    case kWsVictron:   return moduleEnabled(m, Module::Victron);
    case kWsWasser:    return moduleEnabled(m, Module::Water);
    case kWsGas:       return moduleEnabled(m, Module::Gas);
    case kWsFuehler:   return moduleEnabled(m, Module::Outside) || moduleEnabled(m, Module::Awning);
    case kWsWaage:     return moduleEnabled(m, Module::Level);
    case kWsLandstrom: return moduleEnabled(m, Module::Shore);
    default:           return true;
  }
}
}  // namespace

// Naechster sichtbarer Schritt in Richtung r (+1/-1), 0 = keiner.
int KnausUi::wizNachbar(int step, int r) const {
  const uint16_t m = deviceModulesMask();
  for (int s = step + r; s >= 1 && s <= kWizSteps; s += r)
    if (wizSchrittNoetig(s, m)) return s;
  return 0;
}

void KnausUi::wizShowStep(int step) {
  if (step < 1) step = 1;
  if (step > kWizSteps) step = kWizSteps;
  if (!wizSchrittNoetig(step, deviceModulesMask())) { const int n = wizNachbar(step, 1); step = n ? n : kWizSteps; }
  wizStep_ = step;
  deviceSetSetupStep(step);  // Fortschritt persistieren (abbruchfest)

  // Gezaehlt werden nur die sichtbaren Schritte.
  int nr = 0, von = 0;
  for (int s = 1; s <= kWizSteps; ++s)
    if (wizSchrittNoetig(s, deviceModulesMask())) { ++von; if (s <= step) ++nr; }
  char sl[32]; snprintf(sl, sizeof(sl), tr("Schritt %d von %d"), nr, von);
  lv_label_set_text(wizStepLbl_, sl);
  setBarPct(wizProgress_, wizBarW_, von > 1 ? (nr - 1) * 100.0f / (von - 1) : 100.0f);

  // Footer: Zurueck ab Schritt 2, Ueberspringen nur bei optionalen Schritten.
  const bool skippable = step == kWsWlan || step == kWsHandy || (step >= kWsSensorbox && step <= kWsWarnungen);
  if (step <= 1) lv_obj_add_flag(wizBack_, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(wizBack_, LV_OBJ_FLAG_HIDDEN);
  if (skippable) lv_obj_remove_flag(wizSkip_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(wizSkip_, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t* nlbl = lv_obj_get_child(wizNext_, 0);
  if (nlbl) lv_label_set_text(nlbl, step >= kWizSteps ? "Abschlie\xC3\x9F" "en" : "Weiter");

  // Body leeren + Zeiger invalidieren (Kinder wurden geloescht)
  lv_obj_clean(wizBody_);
  lv_obj_scroll_to_y(wizBody_, 0, LV_ANIM_OFF);
  wizLive_ = nullptr; wizBrightSlider_ = nullptr;
  for (int i = 0; i < 9; ++i) wizSw_[i] = nullptr;

  lv_obj_t* b = wizBody_;
  const bool pt = g_hochkant;
  const int32_t KW = (pt ? 560 : 944) - 32, IN = 20, KB = 300;
  int32_t cy = 14;

  // Karte wie in den Einstellungen: Titel, Erklaerung, Knoepfe (quer rechts, hochkant darunter).
  struct Kn { const char* text; lv_event_cb_t cb; void* ud; };
  auto karte = [&](const char* titel, const char* hint, std::initializer_list<Kn> knoepfe, int liveZeilen = 0) {
    const int n = static_cast<int>(knoepfe.size());
    const int32_t knBreite = (!pt && n) ? KB + IN : 0;
    const int32_t tw = KW - 2 * IN - knBreite;
    lv_obj_t* k = mkBox(b, 16, cy, KW, 60, WELL, 16, LINE);
    lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
    int32_t y = 14;
    auto absatz = [&](const char* text, uint32_t farbe, const lv_font_t* f) {
      lv_obj_t* l = mkLabel(k, text, IN, y, farbe, f);
      lv_obj_set_width(l, tw);
      lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
      lv_obj_update_layout(l);
      y += lv_obj_get_height(l) + 8;
      return l;
    };
    if (titel) absatz(titel, TXT, &uiFont18);
    if (hint) absatz(hint, MUTED, &uiFont14);
    if (liveZeilen) {
      wizLive_ = mkLabel(k, "...", IN, y, TXT, &uiFont16);
      lv_obj_set_width(wizLive_, tw);
      lv_label_set_long_mode(wizLive_, LV_LABEL_LONG_MODE_WRAP);
      y += liveZeilen * lv_font_get_line_height(&uiFont16) + 6;
    }
    int32_t by = pt ? y + 4 : 14;
    for (const Kn& kn : knoepfe) {
      mkAction(k, kn.text, pt ? IN : KW - IN - KB, by, pt ? KW - 2 * IN : KB, 56, nullptr, kn.cb, kn.ud);
      by += 66;
    }
    int32_t h = y + 6;
    if (n && by + 4 > h) h = by + 4;
    lv_obj_set_height(k, h);
    cy += h + 10;
    return k;
  };
  // Karte, in die eine fertige Knopfreihe gesetzt wird.
  auto reihe = [&](const char* titel, int32_t h) {
    lv_obj_t* k = mkBox(b, 16, cy, KW, h, WELL, 16, LINE);
    lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
    mkLabel(k, titel, IN, 14, TXT, &uiFont18);
    cy += h + 10;
    return k;
  };

  switch (step) {
    case kWsWillkommen:
      lv_label_set_text(wizTitle_, "Willkommen bei Smart Caravan");
      karte("Dieser Assistent richtet die wichtigsten Komponenten deines Wohnwagens gemeinsam ein.",
            "Du kannst jeden Schritt sp\xC3\xA4ter in den Einstellungen \xC3\xA4ndern und den Assistenten jederzeit erneut starten.", {});
      karte("Tippe auf \"Weiter\", um zu beginnen.", "Oben rechts erkl\xC3\xA4rt das ? jeden Schritt.", {});
      break;
    case kWsAnzeige: {
      lv_label_set_text(wizTitle_, "Anzeige");
      lv_obj_t* k = reihe("Displayhelligkeit", 96);
      wizBrightSlider_ = lv_slider_create(k);
      lv_obj_set_pos(wizBrightSlider_, IN + 8, 58); lv_obj_set_size(wizBrightSlider_, KW - 2 * IN - 16, 16);
      lv_slider_set_range(wizBrightSlider_, 6, 100);
      lv_slider_set_value(wizBrightSlider_, deviceLoadBrightness(), LV_ANIM_OFF);
      lv_obj_set_style_bg_color(wizBrightSlider_, lv_color_hex(PANEL2), LV_PART_MAIN);
      lv_obj_set_style_bg_color(wizBrightSlider_, lv_color_hex(BLUE), LV_PART_INDICATOR);
      lv_obj_set_style_bg_color(wizBrightSlider_, lv_color_hex(0xffffff), LV_PART_KNOB);
      lv_obj_set_style_pad_all(wizBrightSlider_, 10, LV_PART_KNOB);
      lv_obj_add_event_cb(wizBrightSlider_, onWizBright, LV_EVENT_VALUE_CHANGED, this);
      k = reihe("Sprache", 116);
      addLangRow(k, IN, 48, KW - 2 * IN, 1);
      k = reihe("Ausrichtung", pt ? 190 : 124);
      addOrientRow(k, IN, 50, KW - 2 * IN, 1);
      break;
    }
    case kWsWlan: {
      lv_label_set_text(wizTitle_, "WLAN und Zugang");
      char ap[200];
      const String pw = deviceApPassword();
      if (pw.length()) snprintf(ap, sizeof(ap), "%s: %s\n%s: %s", tr("Name"), deviceApSsid().c_str(), tr("Passwort"), pw.c_str());
      else snprintf(ap, sizeof(ap), "%s: %s\n%s", tr("Name"), deviceApSsid().c_str(), tr("Der Access Point ist offen (ohne Passwort)."));
      karte("Eigenes WLAN des Displays", ap, {{"AP-Name / Passwort \xC3\xA4ndern", onApOpen, this}});
      karte("Externes WLAN", "Optional: mit dem Camping-WLAN verbinden.", {{"Externes WLAN verbinden", onWifiOpen, this}});
      // Zugriffsschutz wird bewusst nur lokal gesetzt - deshalb hier und nicht in der Weboberflaeche.
      karte("Einstellungen sch\xC3\xBCtzen",
            deviceWebPasswordSet() ? "Konfigurationsseite ist passwortgesch\xC3\xBCtzt."
                                   : "Ohne Passwort ist die Web-Konfiguration gesperrt.",
            {{deviceWebPasswordSet() ? "Passwort \xC3\xA4ndern" : "Einstellungen sch\xC3\xBCtzen", onSecurityOpen, this}});
      break;
    }
    case kWsHandy:
      lv_label_set_text(wizTitle_, "Handy-App");
      karte("Mit der Handy-App brauchst du kein WLAN: Sie verbindet sich per Bluetooth.",
            "Koppeln geht jetzt oder sp\xC3\xA4ter unter Einstellungen > WLAN und Handy.",
            {{"Handy koppeln", onPhoneOpen, this}}, 2);
      break;
    case kWsModule: {
      lv_label_set_text(wizTitle_, "Sensoren & Module");
      karte("Aktiviere nur, was tats\xC3\xA4""chlich verbaut ist.",
            "Deaktivierte Module erscheinen nicht im Dashboard, melden keine Fehler und ihr Schritt wird hier \xC3\xBC" "bersprungen.", {});
      for (int i = 0; i < 9; ++i) {
        const int col = pt ? 0 : i / 5;
        const int row = pt ? i : i % 5;
        const int x = 30 + col * 460;
        const int y = cy + 6 + row * (pt ? 54 : 56);
        lv_obj_t* kz = mkBox(b, x - 14, y - 6, pt ? 528 : 452, 46, WELL, 16, LINE);
        lv_obj_remove_flag(kz, LV_OBJ_FLAG_CLICKABLE);
        mkLabel(b, moduleName(kWizModuleOrder[i]), x, y + 6, TXT, &uiFont16);
        const bool on = moduleEnabled(wizModules_, kWizModuleOrder[i]);
        wizSw_[i] = mkSwitch(b, x + (pt ? 440 : 356), y, on);
        lv_obj_add_flag(wizSw_[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(wizSw_[i], (void*)(intptr_t)i);
        lv_obj_add_event_cb(wizSw_[i], onWizModuleToggle, LV_EVENT_CLICKED, this);
      }
      break;
    }
    case kWsZusatz: {
      lv_label_set_text(wizTitle_, "Zusatzsensoren");
      const char* titel[3] = {"Innensensor am Display", "CO2-Sensor", "Klimaanlage (Infrarot)"};
      const char* was[3] = {"BME280 oder BMP280 am I2C-Anschluss des Displays.",
                            "SCD41 an der Sensor-Box. Die Box muss daf\xC3\xBCr verbunden sein.",
                            "Anlernen und Senden \xC3\xBC" "ber den Anschluss GPIO des Displays."};
      const bool an[3] = {deviceInnenModus() != 0, last_.co2Mode == 0, ir::genutzt()};
      const lv_event_cb_t ziel[3] = {onInnenOpen, onCo2Open, onAcSettings};
      for (int i = 0; i < 3; ++i) {
        lv_obj_t* k = reihe(titel[i], pt ? 180 : 100);
        lv_obj_t* h = mkLabel(k, was[i], IN, 46, MUTED, &uiFont14);
        lv_obj_set_width(h, pt ? KW - 2 * IN : KW - 360);
        lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_t* sw = mkSwitch(k, KW - IN - (pt ? 60 : 270), pt ? 14 : 34, an[i]);
        lv_obj_add_flag(sw, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(sw, 14);
        lv_obj_set_user_data(sw, (void*)(intptr_t)i);
        lv_obj_add_event_cb(sw, onZusatzSwitch, LV_EVENT_CLICKED, this);
        mkAction(k, "Einstellen", pt ? IN : KW - IN - 170, pt ? 112 : 22, pt ? KW - 2 * IN : 170, 56, nullptr, ziel[i], this);
      }
      break;
    }
    case kWsSensorbox:
      lv_label_set_text(wizTitle_, "Sensor-Box");
      karte("Verbindung zur Sensor-Box", "Sie wird per Bluetooth gekoppelt. Die Suche l\xC3\xA4uft im Hintergrund.",
            {{"Ger\xC3\xA4te suchen", onScanBle, this}}, 2);
      break;
    case kWsBms:
      lv_label_set_text(wizTitle_, "Batterie / JBD-BMS");
      karte("Batterie zuordnen", "Die Sensor-Box sucht, nicht das Display - das dauert ein paar Sekunden.",
            {{"BMS suchen", onPeriphBms, this}}, 3);
      break;
    case kWsVictron:
      lv_label_set_text(wizTitle_, "Victron Solar");
      karte("Solarregler zuordnen", "F\xC3\xBCr Bluetooth wird zus\xC3\xA4tzlich der Schl\xC3\xBCssel aus der VictronConnect-App gebraucht.",
            {{"Victron suchen", onPeriphVictron, this}}, 3);
      break;
    case kWsWasser: {
      lv_label_set_text(wizTitle_, "Frischwassertank");
      char cap[64]; snprintf(cap, sizeof(cap), tr("Aktuelle Tankgr\xC3\xB6\xC3\x9F" "e: %.0f L"), (double)last_.tankCapacityL);
      karte(cap, "Volumen eingeben, leer messen, voll messen, speichern.", {{"Tank kalibrieren", onWaterCalOpen, this}});
      break;
    }
    case kWsGas:
      lv_label_set_text(wizTitle_, "Gasflasche");
      karte("Gas messen", "W\xC3\xA4hle, womit gemessen wird: Waage, Mopeka oder Senso4s.", {{"Gas einrichten", onGasOpen, this}});
      break;
    case kWsFuehler:
      lv_label_set_text(wizTitle_, "Temperaturf\xC3\xBChler");
      karte("F\xC3\xBChler zuordnen", "Ein F\xC3\xBChler wird erkannt, indem du ihn anfasst: sein Wert steigt.",
            {{"F\xC3\xBChler zuordnen", onRomOpen, this}}, 3);
      deviceRequestRomList();
      break;
    case kWsWaage:
      lv_label_set_text(wizTitle_, "Digitale Wasserwaage");
      karte("Fahrzeugma\xC3\x9F" "e", "Sie bestimmen, wie viel unterlegt oder am St\xC3\xBCtzrad gedreht wird.",
            {{"Fahrzeugma\xC3\x9F" "e eingeben", onLevelCalOpen, this}});
      karte("Nullpunkt", "Wohnwagen eben ausrichten und die aktuelle Position \xC3\xBC" "bernehmen.",
            {{"Als Referenz setzen", onZeroLevel, nullptr}}, 1);
      break;
    case kWsLandstrom: {
      lv_label_set_text(wizTitle_, "Landstrom");
      karte("Stromz\xC3\xA4hler (Shelly)", "Der Shelly, \xC3\xBC" "ber den der gesamte Landstrom l\xC3\xA4uft.",
            {{"Shelly ausw\xC3\xA4hlen", onShellyOpen, this}}, 2);
      karte("Strompreis", "F\xC3\xBCr die Landstromkosten.", {{"Strompreis \xC3\xA4ndern", onPriceOpen, this}});
      karte("Absicherung Stellplatz", "F\xC3\xBCr die Warnung bei zu hoher Last.", {{"Absicherung w\xC3\xA4hlen", onShoreOpen, this}});
      break;
    }
    case kWsLaden:
      lv_label_set_text(wizTitle_, "Ladesteuerung");
      karte("Ladeger\xC3\xA4t automatisch schalten (optional)",
            "Braucht einen eigenen Shelly-Plug nur am Ladeger\xC3\xA4t. Ohne ihn diesen Schritt \xC3\xBC" "berspringen.",
            {{"Ladesteuerung einrichten", onLadeOpen, this}}, 2);
      break;
    case kWsWarnungen:
      lv_label_set_text(wizTitle_, "Warnungen");
      karte("Frost, Tank und Absicherung", "Liegt der Wassertank innen oder au\xC3\x9F" "en, und ab welcher Temperatur soll gewarnt werden?",
            {{"Einstellen", onWarnSettings, this}}, 2);
      break;
    case kWsAbschluss:
      lv_label_set_text(wizTitle_, "Abschluss");
      karte("\xC3\x9C" "bersicht der aktiven Komponenten", nullptr, {}, 11);
      break;
    default: break;
  }
  wizRefreshLive();
}

void KnausUi::onZusatzSwitch(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  lv_obj_t* sw = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(sw);
  bool an = false;
  if (i == 0) {
    deviceSetInnenAn(deviceInnenModus() == 0);
    self->refreshInnenSub();
    an = deviceInnenModus() != 0;
  } else if (i == 1) {
    const bool war = self->last_.co2Mode == 0;
    an = !war;
    if (!deviceCo2Config(war, self->last_.co2Asc != 0)) { showToast("Sensor-Box nicht erreichbar"); an = war; }
    else self->last_.co2Mode = an ? 0 : 1;   // bis die Sensor-Box den neuen Stand meldet
  } else {
    ir::setzeGenutzt(!ir::genutzt());
    an = ir::genutzt();
  }
  setSwitchState(sw, an);
}

bool KnausUi::wizCommitStep(int step) {
  switch (step) {
    case kWsAnzeige:  // Helligkeit persistieren (live bereits angewandt)
      if (wizBrightSlider_) deviceSaveDisplay((int)lv_slider_get_value(wizBrightSlider_), deviceLoadNight());
      return true;
    case kWsModule:   // Modul-Maske speichern + Uebersicht-Sichtbarkeit angleichen
      deviceSetModulesMask(wizModules_);
      sensorOn_[0] = moduleEnabled(wizModules_, Module::Inside);
      sensorOn_[1] = moduleEnabled(wizModules_, Module::Outside);
      sensorOn_[2] = moduleEnabled(wizModules_, Module::Awning);
      sensorOn_[3] = moduleEnabled(wizModules_, Module::Gas);
      applySensorVisibility();
      return true;
    default:
      return true;
  }
}

void KnausUi::wizRefreshLive() {
  if (!wiz_ || lv_obj_has_flag(wiz_, LV_OBJ_FLAG_HIDDEN) || !wizLive_) return;
  const uint16_t mask = deviceModulesMask();
  const SystemStatusReport r = computeSystemStatus(last_, mask, millis());
  char t[220];
  if (wizStep_ == kWsSensorbox) {  // Sensor-Hub-Kopplung: Status schon vor dem Suchen zeigen
    if (last_.sensorOnline) snprintf(t, sizeof(t), "Sensor-Hub bereits verbunden - kein Suchen n\xC3\xB6tig.");
    else snprintf(t, sizeof(t), "Noch kein Sensor-Hub verbunden.");
    lv_obj_set_style_text_color(wizLive_, lv_color_hex(last_.sensorOnline ? GREEN : AMBER), 0);
  } else if (wizStep_ == kWsBms) {  // BMS
    const ModuleStatus& m = r.modules[(int)Module::Bms];
    if (m.state == ModState::Ok)
      snprintf(t, sizeof(t), tr("BMS verbunden\n%.2f V  |  %.0f %% SoC  |  %d Zellen"),
               (double)last_.batteryV, (double)last_.batterySoc, (int)last_.cellCount);
    else
      snprintf(t, sizeof(t), tr("BMS: %s\n(%s)"), modStateName(m.state), tr(m.message));
    comma(t);
  } else if (wizStep_ == kWsVictron) {  // Victron
    const ModuleStatus& m = r.modules[(int)Module::Victron];
    if (m.state == ModState::Ok)
      snprintf(t, sizeof(t), tr("Victron verbunden\n%.0f W Solar  |  %.1f V Batterie"),
               (double)last_.solarW, (double)last_.solarBattV);
    else
      snprintf(t, sizeof(t), tr("Victron: %s\n(%s)"), modStateName(m.state), tr(m.message));
    comma(t);
  } else if (wizStep_ == kWsWaage) {  // Wasserwaage
    const ModuleStatus& m = r.modules[(int)Module::Level];
    if (m.state == ModState::Ok)
      snprintf(t, sizeof(t), tr("Neigung: L/R %+.0f mm  |  V/H %+.0f mm"),
               (double)last_.rollMm, (double)last_.pitchMm);
    else
      snprintf(t, sizeof(t), tr("Sensor: %s (%s)"), modStateName(m.state), m.message);
    comma(t);
  } else if (wizStep_ == kWsFuehler) {  // Temperaturfuehler
    DeviceRomSensor rs[8];
    const size_t n = deviceRomResults(rs, 8);
    bool aussen = false, vorzelt = false;
    for (size_t i = 0; i < n; ++i) { aussen = aussen || rs[i].istAussen; vorzelt = vorzelt || rs[i].istVorzelt; }
    snprintf(t, sizeof(t), tr("F\xC3\xBChler gefunden: %d\n%s: %s\n%s: %s"), (int)n,
             tr("Au\xC3\x9F" "en"), aussen ? tr("zugeordnet") : tr("nicht zugeordnet"),
             deviceAwningLabel() ? tr("Vorzelt") : tr("Innen 2"), vorzelt ? tr("zugeordnet") : tr("nicht zugeordnet"));
  } else if (wizStep_ == kWsHandy) {  // Handy-App
    const int n = phoneble::phoneCount();
    if (n > 0) snprintf(t, sizeof(t), tr("Gekoppelte Handys: %d"), n);
    else snprintf(t, sizeof(t), "%s", tr("Noch kein Handy gekoppelt."));
    lv_obj_set_style_text_color(wizLive_, lv_color_hex(n > 0 ? GREEN : AMBER), 0);
  } else if (wizStep_ == kWsAbschluss) {  // Zusammenfassung
    int n = 0;
    n += snprintf(t + n, sizeof(t) - n, tr("Gesamtstatus: %s\n"), severityName(r.overall));
    for (int i = 0; i < 9 && n < (int)sizeof(t) - 40; ++i) {
      const Module id = kWizModuleOrder[i];
      if (!moduleEnabled(mask, id)) continue;
      const ModuleStatus& m = r.modules[(int)id];
      n += snprintf(t + n, sizeof(t) - n, "%s %s\n",
                    (m.state == ModState::Ok ? "+" : m.severity == Severity::Warning ? "!" : "-"),
                    moduleName(id));
    }
  } else if (wizStep_ == kWsLandstrom) {
    const String h = deviceShellyHost();
    if (h.length()) snprintf(t, sizeof(t), tr("Shelly: %s"), h.c_str());
    else snprintf(t, sizeof(t), "%s", tr("Noch kein Shelly eingetragen."));
    const size_t n = strlen(t);
    char pr[64];
    snprintf(pr, sizeof(pr), tr("Strompreis: %.2f EUR/kWh"), (double)last_.energyPricePerKwh);
    comma(pr);
    snprintf(t + n, sizeof(t) - n, "\n%s", pr);
  } else if (wizStep_ == kWsLaden) {
    const ladest::Status l = ladest::status();
    if (!l.eingerichtet) snprintf(t, sizeof(t), "%s", tr("Noch kein Plug eingerichtet"));
    else snprintf(t, sizeof(t), "%s\n%s", l.ip, tr(l.bestaetigt ? "Eingerichtet und getestet" : "Schalttest fehlt noch"));
  } else if (wizStep_ == kWsWarnungen) {
    const warnz::Einstellungen& w = warnz::einstellungen();
    snprintf(t, sizeof(t), tr("Tank: %s\nAlarm ab %.0f \xC2\xB0""C, %d A"), tr(w.tankAussen ? "Au\xC3\x9F" "en" : "Innen"),
             (double)w.frostAlarmC, w.absicherungA);
  } else {
    return;
  }
  const char* cur = lv_label_get_text(wizLive_);
  if (!cur || strcmp(cur, t) != 0) lv_label_set_text(wizLive_, t);
}

// --- Wizard-Callbacks ---
void KnausUi::onWizNext(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (s->wizStep_ >= kWizSteps) { s->wizFinish(); return; }
  if (!s->wizCommitStep(s->wizStep_)) return;   // Validierung fehlgeschlagen -> bleiben
  const int n = s->wizNachbar(s->wizStep_, 1);
  s->wizShowStep(n ? n : kWizSteps);
}
void KnausUi::onWizBack(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int n = s->wizNachbar(s->wizStep_, -1);
  if (n) s->wizShowStep(n);
}
void KnausUi::onWizSkip(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int n = s->wizNachbar(s->wizStep_, 1);
  if (n) s->wizShowStep(n);
}
void KnausUi::onWizModuleToggle(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  if (i < 0 || i >= 9) return;
  s->wizModules_ ^= moduleBit(kWizModuleOrder[i]);
  setSwitchState(s->wizSw_[i], moduleEnabled(s->wizModules_, kWizModuleOrder[i]));
}
void KnausUi::onWizBright(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (s->wizBrightSlider_) {
    s->brightnessPct_ = (int)lv_slider_get_value(s->wizBrightSlider_);
    deviceSetBacklight(s->brightnessPct_);
    if (s->brightnessSlider_) lv_slider_set_value(s->brightnessSlider_, s->brightnessPct_, LV_ANIM_OFF);
  }
}
void KnausUi::onWizRestart(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  deviceSetSetupStep(1);   // von vorne, aber bestehende Einstellungen bleiben
  s->startWizard();
}

// ============================ Status-Center ============================
// Zeigt pro Modul Zustand + Ursache (aus computeSystemStatus) und darunter die
// Systemdiagnose. Wird nur aktualisiert, solange es sichtbar ist (statusOpen_).

static uint32_t severityColor(Severity s) {
  switch (s) {
    case Severity::Ok:       return GREEN;  // GREEN
    case Severity::Warning:  return AMBER;  // AMBER
    case Severity::Error:
    case Severity::Critical: return REDC;  // REDC
    default:                 return MUTED;  // MUTED (Info)
  }
}

void KnausUi::onStatusOpen(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openStatusModal();
}

void KnausUi::openStatusModal() {
  closeModal();
  bleList_ = nullptr; bleScanning_ = false; wifiScanning_ = false;
  lv_obj_t* screen = lv_screen_active();
  modal_ = mkModal(screen);
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  lv_obj_t* p = mkBox(modal_, 112, 40, 800, 520, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Systemstatus", 24, 16, TXT, &uiFont20);
  mkAction(p, "X", 738, 7, 48, 48, nullptr, onCloseModal, this);
  statusLinkLbl_ = mkLabel(p, "", 24, 52, MUTED, &uiFont16);
  for (int i = 0; i < kModuleCount; ++i) {
    const int y = 88 + i * 32;
    mkLabel(p, moduleName(static_cast<Module>(i)), 24, y, TXT, &uiFont16);
    statusRowState_[i] = mkLabel(p, "", 300, y, MUTED, &uiFont16);
    statusRowMsg_[i] = mkLabel(p, "", 440, y, MUTED, &uiFont14);
  }
  lv_obj_t* db = mkBox(p, 24, 392, 752, 112, WELL, 10, LINE);
  statusDiagLbl_ = mkLabel(db, "", 12, 10, MUTED, &uiFont14);
  lv_label_set_long_mode(statusDiagLbl_, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(statusDiagLbl_, 728);
  statusOpen_ = true;
  refreshStatusModal();
}

void KnausUi::refreshStatusModal() {
  if (!modal_ || !statusOpen_) return;
  const uint16_t mask = deviceModulesMask();
  const SystemStatusReport r = computeSystemStatus(last_, mask, millis());

  if (statusLinkLbl_) {
    char b[96];
    if (r.sensorAgeMs == UINT32_MAX) snprintf(b, sizeof(b), tr("Sensor-ESP: %s"), linkStateName(r.link));
    else snprintf(b, sizeof(b), tr("Sensor-ESP: %s (Kontakt vor %lus)"), linkStateName(r.link),
                  (unsigned long)(r.sensorAgeMs / 1000UL));
    const char* cur = lv_label_get_text(statusLinkLbl_);
    if (!cur || strcmp(cur, b) != 0) lv_label_set_text(statusLinkLbl_, b);
    lv_obj_set_style_text_color(statusLinkLbl_, lv_color_hex(
        r.link == LinkState::Online ? GREEN : r.link == LinkState::Unstable ? AMBER : REDC), 0);
  }

  for (int i = 0; i < kModuleCount; ++i) {
    const ModuleStatus& m = r.modules[i];
    uint32_t c = (m.state == ModState::Disabled) ? DIM : severityColor(m.severity);
    if (statusRowState_[i]) {
      const char* s = modStateName(m.state);
      const char* cur = lv_label_get_text(statusRowState_[i]);
      if (!cur || strcmp(cur, s) != 0) lv_label_set_text(statusRowState_[i], s);
      lv_obj_set_style_text_color(statusRowState_[i], lv_color_hex(c), 0);
    }
    if (statusRowMsg_[i]) {
      const char* msg = tr(m.message);
      const char* cur = lv_label_get_text(statusRowMsg_[i]);
      if (!cur || strcmp(cur, msg) != 0) lv_label_set_text(statusRowMsg_[i], msg);
    }
  }

  if (statusDiagLbl_) {
    DeviceDiag d; deviceGetDiag(d);
    char sd[40];
    if (d.sdOnline) snprintf(sd, sizeof(sd), tr("online (%llu GB frei)"), (unsigned long long)(d.sdFreeMb / 1024ULL));
    else snprintf(sd, sizeof(sd), "offline");
    char b[320];
    snprintf(b, sizeof(b),
             tr("%s""Heap frei %lu KB (min %lu)   PSRAM frei %lu KB\n"
             "Uptime %luh %lum   CPU %d MHz   WLAN %s\n"
             "Stack-Reserve UI %lu B / Sensor %lu B\n"
             "SD %s   Firmware %s / Sensor %s"),
             deviceSafeMode() ? "SAFE-MODE aktiv (BLE/Shelly aus)\n" : "",
             (unsigned long)(d.heapFree / 1024), (unsigned long)(d.heapMin / 1024), (unsigned long)(d.psramFree / 1024),
             (unsigned long)(d.uptimeS / 3600UL), (unsigned long)((d.uptimeS % 3600UL) / 60UL), d.cpuMhz,
             d.staConnected ? "verbunden" : "nur AP",
             (unsigned long)d.loopStackFree, (unsigned long)d.sensorStackFree,
             sd, FIRMWARE_VERSION, last_.sensorFirmware[0] ? last_.sensorFirmware : "?");
    const char* cur = lv_label_get_text(statusDiagLbl_);
    if (!cur || strcmp(cur, b) != 0) lv_label_set_text(statusDiagLbl_, b);
  }
}


// ---- Warnliste --------------------------------------------------------------
static uint32_t warnFarbe(warn::Stufe s) {
  return s == warn::Stufe::Alarm ? REDC : s == warn::Stufe::Warnung ? AMBER
       : s == warn::Stufe::Hinweis ? CYAN : MUTED;
}

void KnausUi::buildWarnBadge(lv_obj_t* bar, int32_t x, int32_t y, int32_t w) {
  warnBtn_ = mkBox(bar, x, y, w, 48, PANEL, 14, LINE);
  pressFeedback(warnBtn_);
  lv_obj_add_flag(warnBtn_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(warnBtn_, onWarnOpen, LV_EVENT_CLICKED, this);
  warnBtnLbl_ = mkLabel(warnBtn_, LV_SYMBOL_WARNING, 0, 0, MUTED, &uiFont20);
  lv_obj_align(warnBtnLbl_, LV_ALIGN_CENTER, 0, 0);
}

void KnausUi::refreshWarnBadge() {
  if (!warnBtn_) return;
  const warn::Liste& l = warnz::liste();
  const uint8_t n = l.offen();
  char b[24];
  if (n) snprintf(b, sizeof(b), LV_SYMBOL_WARNING "  %u", (unsigned)n);
  else snprintf(b, sizeof(b), LV_SYMBOL_WARNING);
  textWennAnders(warnBtnLbl_, b);
  // Systemzustand mit anzeigen: ein Fehler ist immer rot, eine Stoerung mindestens orange.
  const Severity sys = static_cast<Severity>(sysSchwere_);
  uint32_t c = n ? warnFarbe(l.hoechsteOffen()) : DIM;
  if (sys >= Severity::Error) c = REDC;
  else if (sys == Severity::Warning && c != REDC) c = AMBER;
  const bool auffaellig = n || sys >= Severity::Warning;
  lv_obj_set_style_text_color(warnBtnLbl_, lv_color_hex(c), 0);
  lv_obj_set_style_border_color(warnBtn_, lv_color_hex(auffaellig ? c : LINE), 0);
}

void KnausUi::onWarnOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openWarnModal(); }

void KnausUi::onWarnAck(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  lv_obj_t* knopf = static_cast<lv_obj_t*>(lv_event_get_target(e));
  warnz::quittiere(static_cast<warn::Id>((intptr_t)lv_obj_get_user_data(knopf)));
  // Die Liste wird beim naechsten Takt neu gezeichnet: hier darf der ausloesende Knopf
  // nicht geloescht werden, waehrend sein Ereignis noch laeuft.
  lv_obj_add_flag(knopf, LV_OBJ_FLAG_HIDDEN);
  self->refreshWarnBadge();
}

void KnausUi::openWarnModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  // Breite selbst passend waehlen: die Liste wird spaeter neu gefuellt, eine nachtraegliche
  // Stauchung fuer Hochkant wuerde die neuen Zeilen nicht erreichen.
  const int32_t W = g_hochkant ? 560 : 800, H = g_hochkant ? 760 : 540;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 130 : 30, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Warnungen", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  const int32_t bw = g_hochkant ? 150 : 180;
  mkAction(p, "Einstellungen", W - 64 - 8 - bw, 7, bw, 48, nullptr, onWarnSettings, this);
  mkAction(p, "Systemstatus", W - 64 - 16 - 2 * bw, 7, bw, 48, nullptr, onStatusOpen, this);
  warnList_ = mkBox(p, 16, 64, W - 32, H - 64 - 56, WELL, 14, LINE);
  lv_obj_add_flag(warnList_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(warnList_, LV_DIR_VER);
  warnFoot_ = mkLabel(p, "", 24, H - 42, MUTED, &uiFont14);
  lv_obj_set_width(warnFoot_, W - 48);
  lv_label_set_long_mode(warnFoot_, LV_LABEL_LONG_MODE_DOTS);
  warnOpen_ = true;
  fillWarnList();
}

void KnausUi::fillWarnList() {
  if (!warnList_) return;
  const warn::Liste& l = warnz::liste();
  warnVersion_ = l.version();
  lv_obj_clean(warnList_);
  const int32_t W = g_hochkant ? 560 : 800, ZW = W - 32 - 16, ZH = 132, KW = 150;
  warn::Id r[warn::kAnzahl];
  const uint8_t n = l.sortiert(r);
  for (uint8_t i = 0; i < n; ++i) {
    const warn::Zustand& z = l.zustand(r[i]);
    warnz::Text x;
    warnz::text(r[i], last_, x);
    lv_obj_t* row = mkBox(warnList_, 7, 8 + i * (ZH + 8), ZW, ZH, PANEL2, 14, LINE);
    const uint32_t farbe = warnFarbe(z.stufe);
    mkBox(row, 8, 12, 6, ZH - 24, farbe, 3, farbe);
    auto zeile = [&](const char* text, int32_t y, uint32_t col, const lv_font_t* f) {
      lv_obj_t* o = mkLabel(row, text, 24, y, col, f);
      lv_obj_set_size(o, ZW - 24 - KW - 24, lv_font_get_line_height(f));
      lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_DOTS);
    };
    zeile(x.titel, 10, z.quittiert ? MUTED : TXT, &uiFont18);
    zeile(x.tat, 36, z.quittiert ? MUTED : TXT, &uiFont16);
    zeile(x.detail, 62, MUTED, &uiFont14);
    lv_obj_set_height(lv_obj_get_child(row, -1), 2 * lv_font_get_line_height(&uiFont14));   // Zusatz darf umbrechen
    char info[64] = "";
    if (z.startEpoch) {
      const time_t s = z.startEpoch;
      struct tm tmv; localtime_r(&s, &tmv);
      snprintf(info, sizeof(info), tr("seit %02d:%02d"), tmv.tm_hour, tmv.tm_min);
    }
    if (z.keineDaten) snprintf(info + strlen(info), sizeof(info) - strlen(info), "%s%s", info[0] ? "  " : "", tr("keine Daten"));
    zeile(info, 104, z.keineDaten ? AMBER : MUTED, &uiFont14);
    if (z.quittiert) {
      mkLabel(row, "quittiert", ZW - KW, 46, MUTED, &uiFont16);
    } else {
      lv_obj_t* k = mkAction(row, "Quittieren", ZW - KW - 12, 28, KW, 56, nullptr, onWarnAck, this);
      lv_obj_set_user_data(k, (void*)(intptr_t)r[i]);
    }
  }
  if (!n) mkLabel(warnList_, "Keine Warnungen", 24, 24, MUTED, &uiFont18);
  // Pruefungen ohne aktuelle Messwerte nennen: sie sind nicht "alles gut".
  char fuss[256] = "";
  for (uint8_t i = 0; i < warn::kAnzahl; ++i) {
    const warn::Id id = static_cast<warn::Id>(i);
    const warn::Zustand& z = l.zustand(id);
    if (!z.vorhanden || !z.keineDaten || z.aktiv()) continue;
    const size_t len = strlen(fuss);
    snprintf(fuss + len, sizeof(fuss) - len, "%s%s", len ? ", " : "", tr(warnz::kurzname(id)));
  }
  char b[300] = "";
  if (fuss[0]) snprintf(b, sizeof(b), tr("Keine Daten: %s"), fuss);
  textWennAnders(warnFoot_, b);
}

// ---- Einstellungen der Warnungen --------------------------------------------
void KnausUi::onWarnSettings(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openWarnSettings(); }
void KnausUi::onShoreOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openShoreModal(); }

void KnausUi::addFuseRow(lv_obj_t* p, int32_t y, int32_t breite) {
  const int32_t bw = (breite - 4 * 10) / 5;
  for (int i = 0; i < 5; ++i) {
    char t[8]; snprintf(t, sizeof(t), "%d A", warnregel::kAbsicherungen[i]);
    wsFuse_[i] = mkAction(p, t, 24 + i * (bw + 10), y, bw, 56, nullptr, onFuse, this);
    lv_obj_set_user_data(wsFuse_[i], (void*)(intptr_t)warnregel::kAbsicherungen[i]);
  }
}

// Markiert die gewaehlten Knoepfe und schreibt die Schwellen.
void KnausUi::showWarnSettings() {
  const warnz::Einstellungen& e = warnz::einstellungen();
  for (int i = 0; i < 2; ++i)
    if (wsTank_[i]) lv_obj_set_style_bg_color(wsTank_[i], lv_color_hex((i == 1) == e.tankAussen ? SELECTED : PANEL2), 0);
  for (int i = 0; i < 2; ++i)
    if (wsAutark_[i]) lv_obj_set_style_bg_color(wsAutark_[i], lv_color_hex((i == 1) == e.autark ? SELECTED : PANEL2), 0);
  for (int i = 0; i < 5; ++i)
    if (wsFuse_[i]) lv_obj_set_style_bg_color(wsFuse_[i],
        lv_color_hex(warnregel::kAbsicherungen[i] == e.absicherungA ? SELECTED : PANEL2), 0);
  const float v[3] = {e.frostHinweisC, e.frostWarnungC, e.frostAlarmC};
  for (int i = 0; i < 3; ++i) {
    if (!wsFrost_[i]) continue;
    char b[16]; snprintf(b, sizeof(b), "%.0f \xC2\xB0""C", (double)v[i]);
    textWennAnders(wsFrost_[i], b);
  }
}

void KnausUi::onTankPlace(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  warnz::Einstellungen w = warnz::einstellungen();
  w.tankAussen = lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))) != nullptr;
  warnz::setzeEinstellungen(w);
  self->showWarnSettings();
}

void KnausUi::onAutark(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  warnz::Einstellungen w = warnz::einstellungen();
  w.autark = lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))) != nullptr;
  warnz::setzeEinstellungen(w);
  self->showWarnSettings();
}

// user_data: 2*Zeile + Richtung (0 = tiefer, 1 = hoeher)
void KnausUi::onFrostStep(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  const float d = (code & 1) ? 1.0F : -1.0F;
  warnz::Einstellungen w = warnz::einstellungen();
  if (code / 2 == 0) w.frostHinweisC += d;
  else if (code / 2 == 1) w.frostWarnungC += d;
  else w.frostAlarmC += d;
  if (!warnz::setzeEinstellungen(w)) showToast("Alarm darf nicht \xC3\xBC" "ber der Warnung liegen (-10 bis 10 \xC2\xB0""C)");
  self->showWarnSettings();
}

void KnausUi::onFuse(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  warnz::Einstellungen w = warnz::einstellungen();
  w.absicherungA = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  warnz::setzeEinstellungen(w);
  self->showWarnSettings();
  if (self->shoreOpen_) self->refreshShoreModal(self->last_);
}

void KnausUi::openWarnSettings() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = 520;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 220 : 40, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Warnungen einstellen", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  mkLabel(p, "Tank liegt", 24, 84, TXT, &uiFont18);
  for (int i = 0; i < 2; ++i) {
    wsTank_[i] = mkAction(p, i ? "Au\xC3\x9F" "en" : "Innen", W - 24 - 2 * 130 - 10 + i * 140, 68, 130, 52, nullptr, onTankPlace, this);
    lv_obj_set_user_data(wsTank_[i], (void*)(intptr_t)i);
  }
  static const char* name[3] = {"Hinweis ab (Au\xC3\x9F" "en)", "Warnung ab", "Alarm ab"};
  for (int i = 0; i < 3; ++i) {
    const int32_t y = 130 + i * 60;
    mkLabel(p, name[i], 24, y + 16, TXT, &uiFont18);
    lv_obj_t* m = mkAction(p, "-", W - 24 - 56 - 110 - 56, y, 56, 52, nullptr, onFrostStep, this);
    lv_obj_set_user_data(m, (void*)(intptr_t)(2 * i));
    wsFrost_[i] = mkLabel(p, "", W - 24 - 56 - 105, y + 14, TXT, &uiFont20);
    lv_obj_set_width(wsFrost_[i], 100);
    lv_obj_set_style_text_align(wsFrost_[i], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* pl = mkAction(p, "+", W - 24 - 56, y, 56, 52, nullptr, onFrostStep, this);
    lv_obj_set_user_data(pl, (void*)(intptr_t)(2 * i + 1));
  }
  mkLabel(p, "Absicherung Stellplatz", 24, 326, TXT, &uiFont18);
  addFuseRow(p, 360, W - 48);
  mkLabel(p, "Autarkes Stehen", 24, 440, TXT, &uiFont18);
  lv_obj_t* hint = mkLabel(p, "Keine Meldung, wenn ein Shelly fehlt", 24, 468, MUTED, &uiFont14);
  lv_obj_set_width(hint, W - 24 - 2 * 130 - 40);
  for (int i = 0; i < 2; ++i) {
    wsAutark_[i] = mkAction(p, i ? "An" : "Aus", W - 24 - 2 * 130 - 10 + i * 140, 440, 130, 52, nullptr, onAutark, this);
    lv_obj_set_user_data(wsAutark_[i], (void*)(intptr_t)i);
  }
  showWarnSettings();
}

// ---- Kurzanleitung ("?") --------------------------------------------------
// Eigene Ebene ueber Assistent oder Dialog: Schliessen laesst beides, wie es war.
void KnausUi::openHilfe(const char* titel, const char* text) {
  if (hilfe_) return;
  hilfe_ = mkBox(lv_screen_active(), 0, 0, g_hochkant ? 600 : 1024, g_hochkant ? 1024 : 600, 0x000000, 0, 0x000000);
  lv_obj_set_style_bg_opa(hilfe_, LV_OPA_70, 0);
  lv_obj_add_flag(hilfe_, LV_OBJ_FLAG_CLICKABLE);
  const int32_t W = g_hochkant ? 560 : 800, H = g_hochkant ? 760 : 520;
  lv_obj_t* p = mkBox(hilfe_, g_hochkant ? 20 : 112, g_hochkant ? 130 : 40, W, H, PANEL, 22, LINE);
  mkLabel(p, "Kurzanleitung", 24, 14, CYAN, &uiFont16);
  mkLabel(p, titel, 24, 38, TXT, &uiFont24);
  mkAction(p, "X", W - 72, 10, 56, 56, nullptr, onHilfeZu, this);
  lv_obj_t* box = mkBox(p, 16, 84, W - 32, H - 100, WELL, 14, LINE);
  lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  lv_obj_t* l = mkLabel(box, text, 18, 16, TXT, &uiFont18);
  lv_obj_set_width(l, W - 32 - 36);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_line_space(l, 6, 0);
}
void KnausUi::onHilfeZu(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (s->hilfe_) lv_obj_delete_async(s->hilfe_);
  s->hilfe_ = nullptr;
}
void KnausUi::onWizHelp(lv_event_t* e) {
  auto* s = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = s->wizStep_ - 1;
  if (i >= 0 && i < kWizSteps) s->openHilfe(lv_label_get_text(s->wizTitle_), kWizHilfe[i]);
}
void KnausUi::onLadeHelp(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openHilfe("Ladesteuerung", kWizHilfe[kWsLaden - 1]);
}

// ---- Shellys zuordnen: Landstrom und Ladegeraet ----------------------------
namespace {
enum : int { kShSuchen = 1, kShLandWeg, kShLadeWeg, kShSchalttest, kShLand = 20, kShLade = 40 };

uint32_t shellyKennung() {
  const ladest::Status s = ladest::status();
  ladest::Fund f[ladest::kMaxFunde];
  const int n = ladest::funde(f, ladest::kMaxFunde);
  uint32_t k = 2166136261U;
  auto misch = [&k](uint32_t v) { k = (k ^ v) * 16777619U; };
  auto text = [&](const char* c) { for (; *c; ++c) misch(static_cast<uint8_t>(*c)); misch(0); };
  misch(s.sucht); misch(s.eingerichtet); misch(s.bestaetigt); misch(n);
  misch(WiFi.softAPgetStationNum());
  text(s.ip); text(deviceShellyHost().c_str());
  for (int i = 0; i < n; ++i) { text(f[i].ip); text(f[i].id); }
  return k ? k : 1;
}
}  // namespace

void KnausUi::onShellyOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openShellyModal(); }

void KnausUi::openShellyModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = g_hochkant ? 760 : 540;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 130 : 30, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Shellys zuordnen", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  mkAction(p, "?", W - 120, 7, 48, 48, nullptr, onLadeHelp, this);
  shellyBody_ = mkBox(p, 16, 64, W - 32, H - 80, WELL, 14, LINE);
  lv_obj_add_flag(shellyBody_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(shellyBody_, LV_DIR_VER);
  shellyOpen_ = true;
  shellyStand_ = 0;
  ladest::sucheAnfordern();
  refreshShellyModal();
}

void KnausUi::refreshShellyModal() {
  if (!shellyBody_) return;
  const uint32_t k = shellyKennung();
  if (k != shellyStand_) { shellyStand_ = k; buildShellyBody(); }
}

// Wird nur aus refreshShellyModal() gerufen - nie aus einem Knopf, der dabei geloescht wuerde.
void KnausUi::buildShellyBody() {
  lv_obj_clean(shellyBody_);
  const ladest::Status s = ladest::status();
  const String land = deviceShellyHost();
  const int32_t W = (g_hochkant ? 560 : 800) - 32;
  auto knopf = [&](const char* txt, int32_t x, int32_t y, int32_t w, int code, bool an) {
    lv_obj_t* k = mkAction(shellyBody_, txt, x, y, w, 52, nullptr, onShellyRolle, this);
    lv_obj_set_user_data(k, (void*)(intptr_t)code);
    if (an) lv_obj_set_style_bg_color(k, lv_color_hex(SELECTED), 0);
  };
  char z[96];
  snprintf(z, sizeof(z), tr("Landstrom: %s"), land.length() ? land.c_str() : tr("keiner"));
  mkLabel(shellyBody_, z, 16, 26, TXT, &uiFont18);
  if (land.length()) knopf("Abw\xC3\xA4hlen", W - 176, 10, 160, kShLandWeg, false);
  snprintf(z, sizeof(z), tr("Ladeger\xC3\xA4t: %s"), s.eingerichtet ? s.ip : tr("keiner"));
  mkLabel(shellyBody_, z, 16, 88, TXT, &uiFont18);
  if (s.eingerichtet) knopf("Abw\xC3\xA4hlen", W - 176, 72, 160, kShLadeWeg, false);
  knopf(s.sucht ? "Suche l\xC3\xA4uft ..." : "Neu suchen", 16, 136, 260, kShSuchen, false);
  if (s.eingerichtet && !s.bestaetigt) knopf("Weiter zum Schalttest", 288, 136, 300, kShSchalttest, true);

  ladest::Fund f[ladest::kMaxFunde];
  const int n = ladest::funde(f, ladest::kMaxFunde);
  int32_t y = 204;
  if (!n && !s.sucht) {
    mkLabel(shellyBody_, "Kein Shelly gefunden", 16, y, MUTED, &uiFont16);
    // Sagt, wo zu suchen ist: Sind die Shellys ueberhaupt in diesem WLAN?
    const int dran = WiFi.softAPgetStationNum();
    snprintf(z, sizeof(z), tr("Ger\xC3\xA4te im WLAN des Displays: %d"), dran);
    mkLabel(shellyBody_, z, 16, y + 30, dran ? TXT : AMBER, &uiFont16);
    lv_obj_t* h = mkLabel(shellyBody_, dran ? "Verbunden, aber keiner antwortet als Shelly. Gleich noch einmal suchen."
                                           : "Kein Ger\xC3\xA4t verbunden. Shellys in das WLAN des Displays bringen.",
                          16, y + 60, MUTED, &uiFont16);
    lv_obj_set_width(h, W - 32);
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
  }
  for (int i = 0; i < n; ++i) {
    snprintf(z, sizeof(z), "%s   %s", f[i].typ, f[i].ip);
    mkLabel(shellyBody_, z, 16, y + (g_hochkant ? 4 : 16), TXT, &uiFont18);
    const int32_t by = g_hochkant ? y + 34 : y, bw = g_hochkant ? 240 : 170;
    const int32_t x1 = g_hochkant ? 16 : W - 16 - 2 * bw - 10;
    const bool istLand = land == f[i].ip, istLade = s.eingerichtet && strcmp(s.ip, f[i].ip) == 0;
    knopf("Landstrom", x1, by, bw, kShLand + i, istLand);
    if (f[i].schaltbar) knopf("Ladeger\xC3\xA4t", x1 + bw + 10, by, bw, kShLade + i, istLade);
    y += g_hochkant ? 100 : 62;
  }
}

void KnausUi::onShellyRolle(lv_event_t* e) {
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  ladest::Fund f[ladest::kMaxFunde];
  const int n = ladest::funde(f, ladest::kMaxFunde);
  const ladest::Status s = ladest::status();
  if (code == kShSuchen) { if (!s.sucht) ladest::sucheAnfordern(); }
  else if (code == kShLandWeg) ladest::setzeLandstrom("");
  else if (code == kShLadeWeg) ladest::entfernen();
  else if (code == kShSchalttest) {
    lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openLadeModal(); }, lv_event_get_user_data(e));
  } else if (code >= kShLade && code - kShLade < n) {
    const ladest::Fund& g = f[code - kShLade];
    // Nochmal antippen waehlt ab.
    if (s.eingerichtet && strcmp(s.ip, g.ip) == 0) ladest::entfernen();
    else if (!ladest::zuweisen(g.ip, true)) showToast("Nicht m\xC3\xB6glich");
  } else if (code >= kShLand && code - kShLand < n) {
    const ladest::Fund& g = f[code - kShLand];
    if (!ladest::setzeLandstrom(deviceShellyHost() == g.ip ? "" : g.ip)) showToast("Nicht m\xC3\xB6glich");
  }
}

// ---- Ladesteuerung: Plug am Ladegeraet -------------------------------------
namespace {
enum : int { kLadeSuchen = 1, kLadeTest, kLadeBestaetigen, kLadeEntfernen, kLadeVollAuto, kLadeVollJetzt,
             kLadeMinTief, kLadeMinHoch, kLadeMaxTief, kLadeMaxHoch, kLadeAuswahl,
             kLadeAbfAn, kLadeAbfAus, kLadeZielM, kLadeZielP, kLadeProfil = 40 };

const char* ladeGrund(lade::Grund g) {
  switch (g) {
    case lade::Grund::Aus:          return "Automatik aus";
    case lade::Grund::KeineDaten:   return "Keine Werte vom BMS - zur Sicherheit wird geladen";
    case lade::Grund::Notladung:    return "Notladung: Batterie fast leer";
    case lade::Grund::VollJetzt:    return "L\xC3\xA4" "dt voll auf Wunsch";
    case lade::Grund::Vollladung:   return "Regelm\xC3\xA4\xC3\x9F" "ige Vollladung";
    case lade::Grund::UnterMinimum: return "L\xC3\xA4" "dt bis zum oberen Ziel";
    case lade::Grund::ImFenster:    return "Ladestand im Fenster";
    case lade::Grund::ObenErreicht: return "Ziel erreicht";
    case lade::Grund::SolarReicht:  return "Solar liefert, Netzladen wartet";
    case lade::Grund::ZuKalt:       return "Batterie zu kalt zum Laden";
    case lade::Grund::Abfahrt:      return "Bereit zur Abfahrt";
  }
  return "";
}
const char* ladeBefund(lade::Befund b) {
  switch (b) {
    case lade::Befund::Laedt:                return "Ladeger\xC3\xA4t arbeitet";
    case lade::Befund::VerbrauchFrisstAlles: return "Verbrauch h\xC3\xB6her als die Ladeleistung";
    case lade::Befund::Fertig:               return "Batterie voll";
    case lade::Befund::LaedtNicht:           return "Ladeger\xC3\xA4t l\xC3\xA4" "dt nicht - bitte pr\xC3\xBC" "fen";
    default:                                 return "";
  }
}
// "morgen 09:00" bzw. "05.01. 09:00", auf volle Viertelstunden gerundet.
void ladeZeitpunkt(uint32_t epoche, char* ziel, size_t n) {
  const time_t t = static_cast<time_t>((epoche + 450) / 900 * 900), jetzt = time(nullptr), morgen = jetzt + 86400;
  struct tm a, h, m;
  localtime_r(&t, &a); localtime_r(&jetzt, &h); localtime_r(&morgen, &m);
  if (a.tm_yday == h.tm_yday && a.tm_year == h.tm_year) snprintf(ziel, n, "%s %02d:%02d", tr("heute"), a.tm_hour, a.tm_min);
  else if (a.tm_yday == m.tm_yday && a.tm_year == m.tm_year) snprintf(ziel, n, "%s %02d:%02d", tr("morgen"), a.tm_hour, a.tm_min);
  else snprintf(ziel, n, "%02d.%02d. %02d:%02d", a.tm_mday, a.tm_mon + 1, a.tm_hour, a.tm_min);
}
uint32_t ladeKennung(const ladest::Status& s) {
  ladest::Fund f[ladest::kMaxFunde];
  const int n = ladest::funde(f, ladest::kMaxFunde);
  uint32_t k = 2166136261U;
  auto misch = [&k](uint32_t v) { k = (k ^ v) * 16777619U; };
  misch(s.eingerichtet); misch(s.bestaetigt); misch(s.sucht); misch(s.testet); misch(s.testFertig);
  misch(static_cast<uint32_t>(s.profil)); misch(s.eigenMin); misch(s.eigenMax); misch(s.vollAuto); misch(s.vollJetzt); misch(n); misch(s.abfahrt); misch(s.abfahrtZiel);
  for (int i = 0; i < n; ++i) for (const char* c = f[i].id; *c; ++c) misch(*c);
  return k ? k : 1;
}
}  // namespace

void KnausUi::refreshLadeModus() {
  if (!eLadeModus_) return;
  const ladest::Status s = ladest::status();
  char t[160] = "";
  if (s.eingerichtet && s.bestaetigt) {
    static const char* name[5] = {"Aus", "Standzeit", "Reisebereit", "Winter", "Eigenes"};
    const int p = static_cast<int>(s.profil);
    const char* zustand = !s.online ? "Plug nicht erreichbar" : s.plugAn ? "l\xC3\xA4" "dt" : "pausiert";
    snprintf(t, sizeof(t), "%s %s\n%s", tr("Laden:"), tr(name[p >= 0 && p < 5 ? p : 0]), tr(zustand));
    if (s.online && !s.plugAn && s.ladenAb) {
      char wann[32];
      ladeZeitpunkt(s.ladenAb, wann, sizeof(wann));
      snprintf(t + strlen(t), sizeof(t) - strlen(t), tr("\nbis ca. %s"), wann);
    } else if (s.online && !s.plugAn && s.profil != lade::Profil::Aus && s.grund != lade::Grund::ZuKalt) {
      const lade::Fenster f = lade::fensterFuer(s.profil, {s.eigenMin, s.eigenMax});
      snprintf(t + strlen(t), sizeof(t) - strlen(t), tr("\nbis unter %u %%"), f.min);
    }
  }
  textWennAnders(eLadeModus_, t);
}

void KnausUi::openAbfahrtModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  const int32_t W = 480, H = 520;
  lv_obj_t* p = mkBox(modal_, ((g_hochkant ? 600 : 1024) - W) / 2, g_hochkant ? 250 : 40, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Abfahrt", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, [](lv_event_t* e) {
    lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openLadeModal(); }, lv_event_get_user_data(e));
  }, this);
  mkLabel(p, "Tag . Monat     Stunde : Minute", 24, 66, MUTED, &uiFont16);
  abfFeld_ = mkLabel(p, "", 24, 90, CYAN, &lv_font_montserrat_32);
  abfEingabe_[0] = '\0';
  static const char* taste[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "<", "0", "OK"};
  for (int i = 0; i < 12; ++i) {
    lv_obj_t* k = mkAction(p, taste[i], 24 + (i % 3) * 148, 146 + (i / 3) * 90, 136, 78, nullptr, onAbfahrtTaste, this);
    lv_obj_set_user_data(k, (void*)(intptr_t)i);
    if (lv_obj_t* l = lv_obj_get_child(k, 0)) lv_obj_set_style_text_font(l, &lv_font_montserrat_32, 0);
    if (i == 11) lv_obj_set_style_bg_color(k, lv_color_hex(SELECTED), 0);
  }
  zeigeAbfahrtEingabe();
}

void KnausUi::zeigeAbfahrtEingabe() {
  char z[9] = {'_', '_', '_', '_', '_', '_', '_', '_', 0};
  memcpy(z, abfEingabe_, strlen(abfEingabe_));
  char t[32];
  snprintf(t, sizeof(t), "%c%c.%c%c.     %c%c:%c%c", z[0], z[1], z[2], z[3], z[4], z[5], z[6], z[7]);
  if (abfFeld_) lv_label_set_text(abfFeld_, t);
}

void KnausUi::onAbfahrtTaste(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  size_t n = strlen(self->abfEingabe_);
  if (i == 9) { if (n) self->abfEingabe_[n - 1] = '\0'; }
  else if (i == 11) {
    const uint32_t zeit = lade::abfahrtAus(self->abfEingabe_, time(nullptr));
    if (!zeit) { showToast("Datum oder Uhrzeit ung\xC3\xBCltig"); return; }
    ladest::setzeAbfahrt(zeit, ladest::status().abfahrtZiel);
    lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openLadeModal(); }, self);
    return;
  } else if (n < 8) {
    self->abfEingabe_[n] = i == 10 ? '0' : static_cast<char>('1' + i);
    self->abfEingabe_[n + 1] = '\0';
  }
  self->zeigeAbfahrtEingabe();
}

void KnausUi::onLadeOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openLadeModal(); }

void KnausUi::openLadeModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = g_hochkant ? 760 : 540;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 130 : 30, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Ladesteuerung", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  mkAction(p, "?", W - 120, 7, 48, 48, nullptr, onLadeHelp, this);
  ladeKopf_ = mkLabel(p, "", 24, 66, TXT, &uiFont20);
  ladeInfo_ = mkLabel(p, "", 24, 98, MUTED, &uiFont16);
  lv_obj_set_width(ladeKopf_, W - 48); lv_obj_set_width(ladeInfo_, W - 48);
  lv_label_set_long_mode(ladeInfo_, LV_LABEL_LONG_MODE_WRAP);
  ladeBody_ = mkBox(p, 16, 150, W - 32, H - 166, WELL, 14, LINE);
  lv_obj_add_flag(ladeBody_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(ladeBody_, LV_DIR_VER);
  ladeOpen_ = true;
  ladeStand_ = 0;
  refreshLadeModal();
}

void KnausUi::refreshLadeModal() {
  if (!ladeBody_) return;
  const ladest::Status s = ladest::status();
  char a[128] = "", b[192] = "";
  if (!s.eingerichtet) snprintf(a, sizeof(a), "%s", tr("Noch kein Plug eingerichtet"));
  else if (s.falschesGeraet) snprintf(a, sizeof(a), "%s", tr("Unter der Adresse antwortet ein anderes Ger\xC3\xA4t"));
  else if (s.passwort) snprintf(a, sizeof(a), "%s", tr("Der Plug ist passwortgesch\xC3\xBCtzt"));
  else if (!s.online) snprintf(a, sizeof(a), "%s", tr("Plug nicht erreichbar (Landstrom?)"));
  else { snprintf(a, sizeof(a), tr(s.plugAn ? "Ladeger\xC3\xA4t ein, %.0f W" : "Ladeger\xC3\xA4t aus, %.0f W"), static_cast<double>(s.watt)); }
  textWennAnders(ladeKopf_, a);
  if (s.eingerichtet && s.bestaetigt) {
    const char* bef = ladeBefund(s.befund);
    char soc[16] = "--";
    if (s.bmsGueltig) snprintf(soc, sizeof(soc), "%.0f %%", static_cast<double>(s.soc));
    snprintf(b, sizeof(b), "%s  |  %s%s%s", soc, tr(ladeGrund(s.grund)), bef[0] ? "  |  " : "", bef[0] ? tr(bef) : "");
    if (s.ladenAb && !s.plugAn) {
      char wann[32];
      ladeZeitpunkt(s.ladenAb, wann, sizeof(wann));
      snprintf(b + strlen(b), sizeof(b) - strlen(b), tr("  |  L\xC3\xA4" "dt voraussichtlich %s"), wann);
    }
  }
  textWennAnders(ladeInfo_, b);
  const uint32_t k = ladeKennung(s);
  if (k != ladeStand_) { ladeStand_ = k; buildLadeBody(); }
}

// Wird nur aus refreshLadeModal() gerufen - nie aus einem Knopf, der dabei geloescht wuerde.
void KnausUi::buildLadeBody() {
  lv_obj_clean(ladeBody_);
  const ladest::Status s = ladest::status();
  const int32_t W = (g_hochkant ? 560 : 800) - 32, IW = W - 32;
  auto knopf = [&](const char* txt, int32_t x, int32_t y, int32_t w, int code, bool an) {
    lv_obj_t* k = mkAction(ladeBody_, txt, x, y, w, 56, nullptr, onLade, this);
    lv_obj_set_user_data(k, (void*)(intptr_t)code);
    if (an) lv_obj_set_style_bg_color(k, lv_color_hex(SELECTED), 0);
    return k;
  };
  auto hinweis = [&](const char* txt, int32_t y) {
    lv_obj_t* l = mkLabel(ladeBody_, txt, 16, y, MUTED, &uiFont16);
    lv_obj_set_width(l, IW);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  };
  if (!s.eingerichtet) {
    hinweis("Den Shelly-Plug am Ladeger\xC3\xA4t in das WLAN des Displays bringen, dann suchen.", 12);
    knopf("Shelly ausw\xC3\xA4hlen", 16, 66, 300, kLadeAuswahl, false);
    return;
  }
  char z[96]; snprintf(z, sizeof(z), "%s   %s", s.typ, s.ip);
  mkLabel(ladeBody_, z, 16, 12, MUTED, &uiFont16);
  if (!s.bestaetigt) {
    hinweis("Schalttest: Das Ladeger\xC3\xA4t geht 8 Sekunden aus und wieder an.", 42);
    knopf(s.testet ? "Test l\xC3\xA4uft ..." : "Schalttest starten", 16, 92, 260, kLadeTest, false);
    if (s.testFertig) {
      hinweis("Hat das Ladeger\xC3\xA4t aus- und wieder eingeschaltet?", 166);
      knopf("Ja, hat reagiert", 16, 200, 260, kLadeBestaetigen, true);
    }
    knopf("Plug entfernen", 16, 280, 260, kLadeEntfernen, false);
    return;
  }
  static const char* name[5] = {"Aus", "Standzeit", "Reisebereit", "Winter", "Eigenes"};
  const int spalten = g_hochkant ? 3 : 5;
  const int32_t bw = (IW - (spalten - 1) * 8) / spalten;
  for (int i = 0; i < 5; ++i)
    knopf(name[i], 16 + (i % spalten) * (bw + 8), 44 + (i / spalten) * 64, bw, kLadeProfil + i,
          static_cast<int>(s.profil) == i);
  int32_t y = g_hochkant ? 180 : 116;
  if (s.profil == lade::Profil::Aus) {
    hinweis("Automatik aus: Das Ladeger\xC3\xA4t bleibt eingeschaltet.", y);
  } else {
    const lade::Fenster f = lade::fensterFuer(s.profil, {s.eigenMin, s.eigenMax});
    snprintf(z, sizeof(z), tr("L\xC3\xA4" "dt unter %u %%, schaltet bei %u %% ab"), f.min, f.max);
    mkLabel(ladeBody_, z, 16, y, TXT, &uiFont18);
  }
  y += 36;
  if (s.profil == lade::Profil::Eigenes) {
    static const char* was[2] = {"Laden unter", "Abschalten bei"};
    for (int i = 0; i < 2; ++i) {
      const int32_t yy = y + i * 64;
      mkLabel(ladeBody_, was[i], 16, yy + 18, TXT, &uiFont18);
      knopf("-", W - 16 - 56 - 100 - 56, yy, 56, i ? kLadeMaxTief : kLadeMinTief, false);
      snprintf(z, sizeof(z), "%u %%", i ? s.eigenMax : s.eigenMin);
      lv_obj_t* v = mkLabel(ladeBody_, z, W - 16 - 56 - 100, yy + 16, TXT, &uiFont20);
      lv_obj_set_width(v, 100);
      lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
      knopf("+", W - 16 - 56, yy, 56, i ? kLadeMaxHoch : kLadeMinHoch, false);
    }
    y += 136;
  }
  const int32_t hw = (IW - 8) / 2;
  knopf(s.vollAuto ? "Vollladung alle 3 Wochen: ein" : "Vollladung alle 3 Wochen: aus", 16, y, hw, kLadeVollAuto, s.vollAuto);
  knopf("Jetzt voll laden", 24 + hw, y, hw, kLadeVollJetzt, s.vollJetzt);
  y += 66;
  snprintf(z, sizeof(z), tr("Letzte Vollladung vor %u Tagen"), s.tageSeitVoll);
  mkLabel(ladeBody_, z, 16, y, MUTED, &uiFont14);
  y += 30;
  // Abfahrtsplanung: bis zu diesem Zeitpunkt soll der Ladestand erreicht sein.
  const time_t uhr = time(nullptr);
  if (s.profil != lade::Profil::Aus) {
    mkLabel(ladeBody_, "Abfahrt planen", 16, y + 6, TXT, &uiFont18);
    y += 36;
    if (uhr < 1700000000) {
      hinweis("Ohne Uhrzeit nicht m\xC3\xB6glich.", y);
      y += 40;
    } else if (!s.abfahrt) {
      knopf("Abfahrt festlegen", 16, y, 300, kLadeAbfAn, false);
      y += 70;
    } else {
      const time_t t = static_cast<time_t>(s.abfahrt);
      struct tm tmv; localtime_r(&t, &tmv);
      char wann[32];
      strftime(wann, sizeof(wann), "%d.%m.  %H:%M", &tmv);
      snprintf(z, sizeof(z), tr("%s Uhr, mindestens %u %%"), wann, s.abfahrtZiel);
      mkLabel(ladeBody_, z, 16, y, CYAN, &uiFont20);
      y += 38;
      static const char* txt[4] = {"\xC3\x84ndern", "Ziel -", "Ziel +", "L\xC3\xB6schen"};
      static const int code[4] = {kLadeAbfAn, kLadeZielM, kLadeZielP, kLadeAbfAus};
      const int sp = g_hochkant ? 2 : 4;
      const int32_t aw = (IW - (sp - 1) * 8) / sp;
      for (int n = 0; n < 4; ++n) knopf(txt[n], 16 + (n % sp) * (aw + 8), y + (n / sp) * 64, aw, code[n], false);
      y += ((4 + sp - 1) / sp) * 64 + 6;
    }
  }
  knopf("Plug entfernen", 16, y, 260, kLadeEntfernen, false);
}

void KnausUi::onLade(lv_event_t* e) {
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e)));
  const ladest::Status s = ladest::status();
  // Der Dialogwechsel loescht den ausloesenden Knopf - deshalb erst nach dem Ereignis.
  if (code == kLadeAuswahl) {
    lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openShellyModal(); }, lv_event_get_user_data(e));
    return;
  }
  if (code >= kLadeProfil) { ladest::setzeProfil(code - kLadeProfil); return; }
  switch (code) {
    case kLadeAbfAn:
      lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openAbfahrtModal(); }, lv_event_get_user_data(e));
      break;
    case kLadeAbfAus:  ladest::setzeAbfahrt(0, s.abfahrtZiel); break;
    case kLadeZielM:   ladest::setzeAbfahrt(s.abfahrt, s.abfahrtZiel - 5); break;
    case kLadeZielP:   ladest::setzeAbfahrt(s.abfahrt, s.abfahrtZiel + 5); break;
    case kLadeSuchen:      if (!s.sucht) ladest::sucheAnfordern(); break;
    case kLadeTest:        if (!ladest::testStarten() && !s.testet) showToast("Plug nicht erreichbar"); break;
    case kLadeBestaetigen: ladest::bestaetigen(); break;
    case kLadeEntfernen:   ladest::entfernen(); break;
    case kLadeVollAuto:    ladest::setzeVollAuto(!s.vollAuto); break;
    case kLadeVollJetzt:   ladest::setzeVollJetzt(!s.vollJetzt); break;
    case kLadeMinTief:     ladest::setzeEigenes(s.eigenMin - 5, s.eigenMax); break;
    case kLadeMinHoch:     ladest::setzeEigenes(s.eigenMin + 5, s.eigenMax); break;
    case kLadeMaxTief:     ladest::setzeEigenes(s.eigenMin, s.eigenMax - 5); break;
    case kLadeMaxHoch:     ladest::setzeEigenes(s.eigenMin, s.eigenMax + 5); break;
    default: break;
  }
}

// ---- Landstrom: Auslastung --------------------------------------------------
void KnausUi::openShoreModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = 420;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 260 : 90, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "Landstrom", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  const int32_t sp = (W - 48) / 3;
  static const char* kopf[3] = {"Aktueller Strom", "Grenze", "Freie Leistung"};
  lv_obj_t** wert[3] = {&shA_, &shLimit_, &shFree_};
  for (int i = 0; i < 3; ++i) {
    mkLabel(p, kopf[i], 24 + i * sp, 72, MUTED, &uiFont16);
    *wert[i] = mkLabel(p, "--", 24 + i * sp, 100, TXT, &uiFont24);
  }
  shBarW_ = W - 48;
  shBar_ = mkBar(p, 24, 156, shBarW_, 20, GREEN);
  shNote_ = mkLabel(p, "", 24, 192, MUTED, &uiFont16);
  mkLabel(p, "Absicherung Stellplatz", 24, 236, TXT, &uiFont18);
  addFuseRow(p, 268, W - 48);
  lv_obj_t* h = mkLabel(p, "Nur eine Warnung: der Shelly wird nicht geschaltet und ersetzt keine Sicherung.", 24, 346, MUTED, &uiFont14);
  lv_obj_set_width(h, W - 48);
  lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
  shoreOpen_ = true;
  showWarnSettings();
  refreshShoreModal(last_);
}

void KnausUi::refreshShoreModal(const Telemetry& t) {
  if (!shA_) return;
  const int grenze = warnz::einstellungen().absicherungA;
  const float a = warnz::landstromStromA(t), frei = warnz::landstromFreiW(t);
  char b[48];
  if (std::isfinite(a)) snprintf(b, sizeof(b), "%.1f A", (double)a); else snprintf(b, sizeof(b), "-- A");
  comma(b); textWennAnders(shA_, b);
  snprintf(b, sizeof(b), "%d A", grenze); textWennAnders(shLimit_, b);
  if (std::isfinite(frei)) snprintf(b, sizeof(b), "%.0f W", (double)frei); else snprintf(b, sizeof(b), "-- W");
  textWennAnders(shFree_, b);
  const float pct = std::isfinite(a) ? a * 100.0F / grenze : 0.0F;
  setBarPct(shBar_, shBarW_, pct);
  lv_obj_set_style_bg_color(shBar_, lv_color_hex(pct >= 95 ? REDC : pct >= 80 ? AMBER : GREEN), 0);
  if (std::isfinite(a)) snprintf(b, sizeof(b), tr("Auslastung %.0f %%"), (double)pct);
  else snprintf(b, sizeof(b), "%s", tr("keine Daten"));
  textWennAnders(shNote_, b);
}

// ---- Abfahrts-Checkliste ----------------------------------------------------
void KnausUi::onChecklistSettings(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->ckEdit_ = true;
  self->openChecklist();
}

void KnausUi::onChecklistOpen(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->ckEdit_ = false;
  self->openChecklist();
}

void KnausUi::openChecklist() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_color(modal_, lv_color_hex(BG), 0);
  const int32_t W = g_hochkant ? 568 : 1000, H = g_hochkant ? 992 : 576;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 16 : 12, g_hochkant ? 16 : 12, W, H, PANEL, 22, LINE);
  mkLabel(p, "Abfahrts-Checkliste", 24, 14, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 8, 52, 52, nullptr, onCloseModal, this);
  const int32_t by = g_hochkant ? 72 : 8, rechts = g_hochkant ? W - 16 : W - 76;
  mkAction(p, "Zur\xC3\xBC" "cksetzen", rechts - 190, by, 190, 52, nullptr, onChecklistReset, this);
  mkAction(p, ckEdit_ ? "Fertig" : "Bearbeiten", rechts - 190 - 12 - 170, by, 170, 52, nullptr, onChecklistEdit, this);
  if (ckEdit_) mkAction(p, "Eigener Punkt", rechts - 190 - 12 - 170 - 12 - 170, by, 170, 52, nullptr, onChecklistAdd, this);
  const int32_t py = g_hochkant ? 140 : 56;
  ckProgress_ = mkLabel(p, "", 24, py - (g_hochkant ? 0 : 8), MUTED, &uiFont16);
  ckBarW_ = W - 48;
  ckBar_ = mkBar(p, 24, py + 24, ckBarW_, 10, GREEN);
  const int32_t ly = py + 46;
  ckList_ = mkBox(p, 12, ly, W - 24, H - ly - 12, WELL, 14, LINE);
  lv_obj_add_flag(ckList_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(ckList_, LV_DIR_VER);
  fillChecklist();
}

void KnausUi::fillChecklist() {
  if (!ckList_) return;
  const check::Liste& l = checkliste::liste();
  ckVersion_ = l.version();
  const int32_t scroll = lv_obj_get_scroll_y(ckList_);
  lv_obj_clean(ckList_);
  const int spalten = g_hochkant ? 1 : 2;
  const int32_t LW = (g_hochkant ? 568 : 1000) - 24, RW = (LW - 8 - (spalten - 1) * 8 - 8) / spalten, RH = 62;
  check::Punkt p;
  int k = 0;
  for (int i = 0; i < l.anzahl(); ++i) {
    if (!l.punkt(i, p) || (p.aus && !ckEdit_)) continue;
    lv_obj_t* row = mkBox(ckList_, 6 + (k % spalten) * (RW + 8), 8 + (k / spalten) * (RH + 8), RW, RH, PANEL2, 14, LINE);
    ++k;
    pressFeedback(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(row, (void*)(intptr_t)i);
    lv_obj_add_event_cb(row, onChecklistRow, LV_EVENT_CLICKED, this);
    const uint32_t kreis = p.an ? GREEN : WELL;
    lv_obj_t* c = mkBox(row, 14, 14, 34, 34, kreis, 17, p.an ? GREEN : DIM);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    if (p.an) lv_obj_align(mkLabel(c, LV_SYMBOL_OK, 0, 0, TXT, &uiFont18), LV_ALIGN_CENTER, 0, 0);
    const char* hinweis = checkliste::stromHinweis(p);
    const int32_t platz = RW - 62 - (ckEdit_ ? (p.eigen ? 232 : 130) : 12);
    lv_obj_t* n = mkLabel(row, p.name, 62, hinweis[0] ? 10 : 20, p.aus ? DIM : (p.an ? MUTED : TXT), &uiFont18);
    lv_obj_set_size(n, platz, lv_font_get_line_height(&uiFont18));
    lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
    if (hinweis[0]) mkLabel(row, hinweis, 62, 36, p.gesperrt ? AMBER : MUTED, &uiFont14);
    if (ckEdit_) {
      mkLabel(row, p.aus ? "ausgeblendet" : "sichtbar", RW - (p.eigen ? 230 : 120), 22, p.aus ? AMBER : MUTED, &uiFont14);
      if (p.eigen) {
        lv_obj_t* weg = mkAction(row, "L\xC3\xB6schen", RW - 112, 6, 104, 50, nullptr, onChecklistDelete, this);
        lv_obj_set_user_data(weg, (void*)(intptr_t)i);
      }
    }
  }
  lv_obj_update_layout(ckList_);
  lv_obj_scroll_to_y(ckList_, scroll, LV_ANIM_OFF);
  int fertig = 0, gesamt = 0;
  l.fortschritt(fertig, gesamt);
  char b[40];
  snprintf(b, sizeof(b), tr("%d von %d erledigt"), fertig, gesamt);
  textWennAnders(ckProgress_, b);
  setBarPct(ckBar_, ckBarW_, gesamt ? fertig * 100.0F / gesamt : 0.0F);
}

// Erst nach dem Ereignis neu aufbauen: die angetippte Zeile gehoert zur Liste.
void KnausUi::checklistRefreshCb(void* self) { static_cast<KnausUi*>(self)->fillChecklist(); }

void KnausUi::onChecklistRow(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  check::Punkt p;
  if (!checkliste::liste().punkt(i, p)) return;
  if (self->ckEdit_) checkliste::blende(p.id, !p.aus);
  else if (!checkliste::hake(p.id, !p.an)) showToast("Landstrom noch verbunden");
  lv_async_call(checklistRefreshCb, self);
}

void KnausUi::onChecklistDelete(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int i = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  check::Punkt p;
  if (checkliste::liste().punkt(i, p) && p.eigen) checkliste::loesche(p.id);
  lv_async_call(checklistRefreshCb, self);
}

void KnausUi::onChecklistEdit(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  self->ckEdit_ = !self->ckEdit_;
  self->openChecklist();
}

void KnausUi::onChecklistReset(lv_event_t* e) {
  static KnausUi* ziel = nullptr;
  ziel = static_cast<KnausUi*>(lv_event_get_user_data(e));
  zeigeFrage("Checkliste zur\xC3\xBC" "cksetzen", "Alle Haken werden entfernt. Die Punkte selbst bleiben.",
             "Zur\xC3\xBC" "cksetzen", [](lv_event_t*) {
               checkliste::zuruecksetzen();
               frageSchliessen(nullptr);
               lv_async_call(checklistRefreshCb, ziel);
             });
}

void KnausUi::onChecklistAdd(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openChecklistName(); }

void KnausUi::openChecklistName() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 16 : 40, 16, g_hochkant ? 568 : 944, 180, PANEL, 22, LINE);
  const int32_t W = g_hochkant ? 568 : 944;
  mkLabel(p, "Eigener Punkt", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  ckNameTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(ckNameTA_, true);
  lv_textarea_set_max_length(ckNameTA_, 30);
  lv_obj_set_pos(ckNameTA_, 24, 80); lv_obj_set_size(ckNameTA_, W - 48 - 172, 56);
  lv_obj_set_style_text_font(ckNameTA_, &uiFont20, 0);
  mkAction(p, "Speichern", W - 24 - 160, 80, 160, 56, nullptr, onChecklistSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_, g_hochkant ? 584 : 944, 348); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, ckNameTA_);
}

void KnausUi::onChecklistSave(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self->ckNameTA_) return;
  if (!checkliste::neu(lv_textarea_get_text(self->ckNameTA_))) { showToast("Name fehlt oder Liste ist voll"); return; }
  self->ckEdit_ = true;
  self->openChecklist();
}

// ---- CO2 ---------------------------------------------------------------------
static uint32_t co2Farbton(uint8_t level) { return level >= 2 ? REDC : level == 1 ? AMBER : GREEN; }

void KnausUi::refreshCo2(const Telemetry& t) {
  char b[64] = "";
  const bool ok = co2Gueltig(t);
  if (ok) snprintf(b, sizeof(b), "CO2 %u ppm", static_cast<unsigned>(t.co2Ppm));
  if (homeCo2_) {   // ohne Sensor wird nichts angezeigt
    textWennAnders(homeCo2_, b);
    lv_obj_set_style_text_color(homeCo2_, lv_color_hex(co2Farbton(t.co2Level)), 0);
  }
  if (climCo2_ && climCo2Name_) {
    if (ok) {
      snprintf(b, sizeof(b), "%u ppm", static_cast<unsigned>(t.co2Ppm));
      lv_obj_remove_flag(climCo2Name_, LV_OBJ_FLAG_HIDDEN);
    } else { b[0] = '\0'; lv_obj_add_flag(climCo2Name_, LV_OBJ_FLAG_HIDDEN); }
    textWennAnders(climCo2_, b);
    lv_obj_set_style_text_color(climCo2_, lv_color_hex(co2Farbton(t.co2Level)), 0);
  }
  // Rueckmeldung der Sensor-Box zu einem Befehl
  if (t.co2Known && t.co2Seq != co2SeqSeen_) {
    co2SeqSeen_ = t.co2Seq;
    if (t.co2LastCmd == BLE_CMD_CO2_CALIBRATE) {
      showToast(t.co2Result == CO2_RESULT_OK ? "CO2-Kalibrierung ausgef\xC3\xBChrt"
                : t.co2Result == CO2_RESULT_TOO_EARLY ? "Erst 3 Minuten an Frischluft messen lassen"
                : t.co2Result == CO2_RESULT_NO_SENSOR ? "Kein CO2-Sensor gefunden"
                : "CO2-Kalibrierung fehlgeschlagen");
    }
  }
  if (!co2Status_) return;
  const char* z = !t.sensorOnline || !t.co2Known ? "Sensor-Box nicht verbunden oder ohne CO2-Unterst\xC3\xBCtzung"
                : t.co2State == CO2_STATE_OFF ? "Abgeschaltet"
                : t.co2State == CO2_STATE_MISSING ? "Kein Sensor gefunden"
                : t.co2State == CO2_STATE_STARTING ? "Sensor startet ..."
                : t.co2State == CO2_STATE_ERROR ? "Sensorfehler" : "Sensor bereit";
  if (ok) snprintf(b, sizeof(b), "%s: %u ppm", tr(z), static_cast<unsigned>(t.co2Ppm));
  else snprintf(b, sizeof(b), "%s", tr(z));
  textWennAnders(co2Status_, b);
  for (int i = 0; i < 2; ++i) {
    if (co2ModeBtn_[i]) lv_obj_set_style_bg_color(co2ModeBtn_[i], lv_color_hex(t.co2Known && (t.co2Mode != 0) == (i == 1) ? SELECTED : PANEL2), 0);
    if (co2AscBtn_[i]) lv_obj_set_style_bg_color(co2AscBtn_[i], lv_color_hex(t.co2Known && (t.co2Asc != 0) == (i == 0) ? SELECTED : PANEL2), 0);
  }
}

void KnausUi::onCo2Open(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openCo2Modal(); }

void KnausUi::openCo2Modal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = 460;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 112, g_hochkant ? 220 : 70, W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, "CO2-Sensor", 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  co2Status_ = mkLabel(p, "", 24, 70, TXT, &uiFont18);
  lv_obj_set_width(co2Status_, W - 48);
  lv_label_set_long_mode(co2Status_, LV_LABEL_LONG_MODE_DOTS);
  mkLabel(p, "Betrieb", 24, 130, TXT, &uiFont18);
  mkLabel(p, "Selbstkalibrierung", 24, 196, TXT, &uiFont18);
  static const char* modus[2] = {"Automatisch", "Aus"};
  static const char* asc[2] = {"An", "Aus"};
  for (int i = 0; i < 2; ++i) {
    co2ModeBtn_[i] = mkAction(p, modus[i], W - 24 - 2 * 140 - 10 + i * 150, 114, 140, 52, nullptr, onCo2Mode, this);
    lv_obj_set_user_data(co2ModeBtn_[i], (void*)(intptr_t)i);
    co2AscBtn_[i] = mkAction(p, asc[i], W - 24 - 2 * 140 - 10 + i * 150, 180, 140, 52, nullptr, onCo2Asc, this);
    lv_obj_set_user_data(co2AscBtn_[i], (void*)(intptr_t)i);
  }
  mkAction(p, "An Frischluft kalibrieren", 24, 260, 320, 56, nullptr, onCo2Calibrate, this);
  lv_obj_t* h = mkLabel(p, "CO2 ist nicht CO. Der Wert ersetzt keinen CO-Melder.", 24, 350, MUTED, &uiFont16);
  lv_obj_set_width(h, W - 48);
  lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
  refreshCo2(last_);
}

void KnausUi::onCo2Mode(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const bool aus = lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))) != nullptr;
  if (!deviceCo2Config(aus, self->last_.co2Asc != 0)) showToast("Sensor-Box nicht erreichbar");
}

void KnausUi::onCo2Asc(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const bool an = lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(e))) == nullptr;
  if (!deviceCo2Config(self->last_.co2Mode != 0, an)) showToast("Sensor-Box nicht erreichbar");
}

void KnausUi::onCo2Calibrate(lv_event_t*) {
  zeigeFrage("An Frischluft kalibrieren",
             "Den Sensor mindestens 3 Minuten im Freien laufen lassen, nicht anhauchen.\n\n"
             "Danach wird der aktuelle Messwert auf 425 ppm gesetzt.",
             "Kalibrieren", [](lv_event_t*) {
               if (!deviceCo2Calibrate(425)) showToast("Sensor-Box nicht erreichbar");
               frageSchliessen(nullptr);
             });
}

// ---- Klimaanlage (Infrarot) -------------------------------------------------
namespace { ir::Modus g_acZielModus = ir::Modus::Aus; KnausUi* g_acUi = nullptr; int g_acZielSlot = -1; }

void KnausUi::onAcOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openAcPanel(); }
static const char* const kAcHilfe =
    "SO LERNST DU AN\nDie Fernbedienung schickt mit \"SET\" alles auf einmal: Modus, Temperatur und L\303\274fterstufe.\n1. Oben auf \"Anlernen\" tippen, Empf\303\244nger am Anschluss GPIO.\n2. Fernbedienung vom Display WEGDREHEN.\n3. Modus, 19 Grad und L\303\274fterstufe einstellen.\n4. Beim passenden Befehl auf \"Anlernen\" tippen.\n5. Auf den Empf\303\244nger richten, \"SET\" dr\303\274cken, auf Nachfrage noch einmal.\n\nDAS BRAUCHST DU\nK\303\274hlen Stufe 1, 2, 3: Modus K\303\274hlen, 19 Grad.\nL\303\274ften: Modus L\303\274ften.\nHeizen (nur mit Heizung): Modus Heizen, 26 Grad.\n\n\"AUS\" GEHT ANDERS\nDie Ein/Aus-Taste schickt abwechselnd aus und ein. Bei laufender Fernbedienung: auf den Empf\303\244nger richten, Ein/Aus. Wegdrehen, Ein/Aus (wieder an). Auf den Empf\303\244nger richten, Ein/Aus.\n\nDANACH\nSender anstecken, oben auf \"Senden\". Pr\303\274fen, ob \"K\303\274hlen Stufe 1\" die Anlage auch aus dem Stand-by einschaltet.\nMeldet das Display \"Aufnahmen weichen ab\", beide Male kurz hintereinander dr\303\274cken.";

void KnausUi::onAcHelp(lv_event_t* e) {
  static_cast<KnausUi*>(lv_event_get_user_data(e))->openHilfe("Klimaanlage anlernen", kAcHilfe);
}
void KnausUi::onAcSettings(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openAcSettings(); }

// Gemeinsamer Rahmen der drei Dialoge.
static lv_obj_t* acRahmen(lv_obj_t* modal, const char* titel, int32_t W, int32_t H, lv_event_cb_t zu, void* ud) {
  lv_obj_t* p = mkBox(modal, g_hochkant ? (600 - W) / 2 : (1024 - W) / 2, g_hochkant ? (1024 - H) / 2 : (600 - H) / 2,
                      W, H, PANEL, 22, LINE);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  mkLabel(p, titel, 24, 16, TXT, &uiFont24);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, zu, ud);
  return p;
}

void KnausUi::openAcHand() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = 520;
  lv_obj_t* p = acRahmen(modal_, "Klimaanlage", W, H, onCloseModal, this);
  const int spalten = g_hochkant ? 2 : 3;
  const int32_t bw = (W - 48 - (spalten - 1) * 12) / spalten;
  lv_obj_t* box = mkBox(p, 12, 64, W - 24, H - 64 - 110, PANEL, 0, PANEL);
  lv_obj_set_style_border_width(box, 0, 0);
  lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  int k = 0;
  for (int i = 0; i < ir::kAnzahl; ++i) {
    if (!ir::belegt(i)) continue;
    const String n = ir::name(i);
    lv_obj_t* b = mkAction(box, n.c_str(), 12 + (k % spalten) * (bw + 12), (k / spalten) * 76, bw, 64, nullptr, onAcSend, this);
    lv_obj_set_user_data(b, (void*)(intptr_t)i);
    ++k;
  }
  acInfo_ = mkLabel(p, "", 24, H - 100, TXT, &uiFont16);
  lv_obj_set_width(acInfo_, W - 48);
  lv_label_set_long_mode(acInfo_, LV_LABEL_LONG_MODE_WRAP);
  acDialog_ = 1;
  refreshAc();
}

namespace {
enum : int { kKlAn = 1, kKlWunschM, kKlWunschP, kKlNachtM, kKlNachtP, kKlTagM, kKlTagP, kKlVonM, kKlVonP, kKlBisM, kKlBisP,
             kKlHeizen, kKlHand, kKlEinrichten, kKlUebernehmen };

const char* klimaBefehlText(klima::Befehl b) {
  switch (b) {
    case klima::Befehl::Aus:      return "Anlage aus";
    case klima::Befehl::Kuehlen1: return "K\xC3\xBChlen Stufe 1";
    case klima::Befehl::Kuehlen2: return "K\xC3\xBChlen Stufe 2";
    case klima::Befehl::Kuehlen3: return "K\xC3\xBChlen Stufe 3";
    case klima::Befehl::Kuehlen4: return "K\xC3\xBChlen Stufe 4";
    case klima::Befehl::Heizen:   return "Heizen";
    case klima::Befehl::Lueften:  return "L\xC3\xBC" "ften";
    default:                      return "wartet";
  }
}
}  // namespace

void KnausUi::openAcPanel() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  lv_obj_add_flag(modal_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modal_, onCloseModal, LV_EVENT_CLICKED, this);
  const int32_t W = g_hochkant ? 560 : 800, H = g_hochkant ? 760 : 540;
  lv_obj_t* p = acRahmen(modal_, "Klimaanlage", W, H, onCloseModal, this);
  klimaBody_ = mkBox(p, 16, 64, W - 32, H - 80, WELL, 14, LINE);
  lv_obj_add_flag(klimaBody_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(klimaBody_, LV_DIR_VER);
  klimaStand_ = 0;
  refreshKlima();
}

void KnausUi::refreshKlima() {
  if (!klimaBody_) return;
  const klimast::Status s = klimast::status();
  const klima::Einstellung& e = klimast::einstellung();
  uint32_t k = 2166136261U;
  auto misch = [&k](uint32_t v) { k = (k ^ v) * 16777619U; };
  misch(s.an); misch(static_cast<uint32_t>(s.lage)); misch(static_cast<uint32_t>(s.gesendet) + 2); misch(s.nacht);
  misch(std::isfinite(s.innen) ? static_cast<uint32_t>(s.innen * 10 + 1000) : 0);
  misch(std::isfinite(s.aussen) ? static_cast<uint32_t>(s.aussen * 10 + 1000) : 0);
  misch(e.wunsch); misch(e.heizen); misch(e.nachtVon); misch(e.nachtBis); misch(e.nachtStufe); misch(e.tagStufe);
  if (!k) k = 1;
  if (k != klimaStand_) { klimaStand_ = k; buildKlimaBody(); }
}

// Wird nur aus refreshKlima() gerufen - nie aus einem Knopf, der dabei geloescht wuerde.
void KnausUi::buildKlimaBody() {
  const int32_t oben = lv_obj_get_scroll_y(klimaBody_);
  lv_obj_clean(klimaBody_);
  const klimast::Status s = klimast::status();
  const klima::Einstellung& e = klimast::einstellung();
  const int32_t W = (g_hochkant ? 560 : 800) - 32, IW = W - 32;
  auto knopf = [&](const char* txt, int32_t x, int32_t y, int32_t w, int code, bool an) {
    lv_obj_t* b = mkAction(klimaBody_, txt, x, y, w, 56, nullptr, onKlima, this);
    lv_obj_set_user_data(b, (void*)(intptr_t)code);
    if (an) lv_obj_set_style_bg_color(b, lv_color_hex(SELECTED), 0);
  };
  auto zeile = [&](const char* txt, int32_t y, uint32_t farbe, const lv_font_t* f) {
    lv_obj_t* l = mkLabel(klimaBody_, txt, 16, y, farbe, f);
    lv_obj_set_width(l, IW);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  };
  auto stufe = [&](const char* name, const char* wert, int32_t y, int minus) {
    mkLabel(klimaBody_, name, 16, y + 18, TXT, &uiFont18);
    knopf("-", W - 16 - 56 - 110 - 56, y, 56, minus, false);
    lv_obj_t* v = mkLabel(klimaBody_, wert, W - 16 - 56 - 110, y + 16, TXT, &uiFont20);
    lv_obj_set_width(v, 110);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    knopf("+", W - 16 - 56, y, 56, minus + 1, false);
  };

  char z[160], w[16];
  knopf(s.an ? "Automatik ein" : "Automatik aus", 16, 12, IW, kKlAn, s.an);
  snprintf(w, sizeof(w), "%u \xC2\xB0""C", e.wunsch);
  stufe("Wunschtemperatur", w, 80, kKlWunschM);

  char innen[16] = "--", aussen[16] = "--";
  if (std::isfinite(s.innen)) { snprintf(innen, sizeof(innen), "%.1f \xC2\xB0""C", static_cast<double>(s.innen)); comma(innen); }
  if (std::isfinite(s.aussen)) { snprintf(aussen, sizeof(aussen), "%.0f \xC2\xB0""C", static_cast<double>(s.aussen)); }
  snprintf(z, sizeof(z), tr("Innen %s   |   Au\xC3\x9F" "en %s"), innen, aussen);
  zeile(z, 146, TXT, &uiFont18);

  const char* lage = "";
  uint32_t farbe = CYAN;
  switch (s.lage) {
    case klimast::Lage::Aus:            lage = "Automatik aus"; farbe = MUTED; break;
    case klimast::Lage::KeinSenden:     lage = "IR steht nicht auf \"Senden\" - bitte einrichten"; farbe = AMBER; break;
    case klimast::Lage::NichtAngelernt: lage = "Bitte zuerst \"Aus\" und mindestens eine K\xC3\xBChlstufe anlernen"; farbe = AMBER; break;
    case klimast::Lage::KeinLandstrom:  lage = "Kein Landstrom - Automatik wartet"; farbe = AMBER; break;
    case klimast::Lage::KeinWert:       lage = "Keine Innentemperatur"; farbe = AMBER; break;
    case klimast::Lage::Laeuft:         lage = klimaBefehlText(s.gesendet); break;
    case klimast::Lage::LandstromKnapp: lage = "Landstrom reicht gerade nicht - Automatik wartet"; farbe = AMBER; break;
  }
  snprintf(z, sizeof(z), "%s%s", tr(lage), s.nacht ? tr("  (Nachtruhe)") : "");
  zeile(z, 176, farbe, &uiFont18);

  int32_t y = 212;
  const int rat = klima::empfehlung(s.aussen, e.wunsch);
  if (rat) {
    snprintf(z, sizeof(z), tr("Drau\xC3\x9F" "en ist es sehr hei\xC3\x9F. Empfehlung: %d \xC2\xB0""C - schont Strom und Kreislauf. Rollos schlie\xC3\x9F" "en."), rat);
    zeile(z, y, AMBER, &uiFont16);
    snprintf(z, sizeof(z), tr("%d \xC2\xB0""C \xC3\xBC" "bernehmen"), rat);
    knopf(z, 16, y + 52, 300, kKlUebernehmen, false);
    y += 120;
  } else if (std::isfinite(s.aussen) && s.aussen < klima::kAussenZuKalt) {
    zeile("Unter 16 \xC2\xB0""C au\xC3\x9F" "en k\xC3\xBChlt die Anlage nicht.", y, MUTED, &uiFont16);
    y += 36;
  }

  snprintf(w, sizeof(w), tr("Stufe %u"), e.tagStufe);
  stufe("Tags h\xC3\xB6" "chstens", w, y, kKlTagM); y += 64;
  snprintf(w, sizeof(w), tr("Stufe %u"), e.nachtStufe);
  stufe("Nachts h\xC3\xB6" "chstens", w, y, kKlNachtM); y += 64;
  snprintf(w, sizeof(w), "%u:00", e.nachtVon);
  stufe("Nachtruhe ab", w, y, kKlVonM); y += 64;
  snprintf(w, sizeof(w), "%u:00", e.nachtBis);
  stufe("Nachtruhe bis", w, y, kKlBisM); y += 70;
  knopf(e.heizen ? "Heizung vorhanden: ja" : "Heizung vorhanden: nein", 16, y, IW, kKlHeizen, e.heizen); y += 66;
  const int32_t hw = (IW - 8) / 2;
  knopf("Von Hand senden", 16, y, hw, kKlHand, false);
  knopf("Einrichten / Anlernen", 24 + hw, y, hw, kKlEinrichten, false);
  lv_obj_update_layout(klimaBody_);
  lv_obj_scroll_to_y(klimaBody_, oben, LV_ANIM_OFF);
}

void KnausUi::onKlima(lv_event_t* ev) {
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(ev)));
  klima::Einstellung e = klimast::einstellung();
  switch (code) {
    case kKlAn:      klimast::schalte(!klimast::status().an); return;
    case kKlHand:
      lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openAcHand(); }, lv_event_get_user_data(ev));
      return;
    case kKlEinrichten:
      lv_async_call([](void* u) { static_cast<KnausUi*>(u)->openAcSettings(); }, lv_event_get_user_data(ev));
      return;
    case kKlWunschM: --e.wunsch; break;
    case kKlWunschP: ++e.wunsch; break;
    case kKlUebernehmen: {
      const int rat = klima::empfehlung(klimast::status().aussen, e.wunsch);
      if (rat) e.wunsch = static_cast<uint8_t>(rat);
      break;
    }
    case kKlTagM:    if (e.tagStufe > 1) --e.tagStufe; break;
    case kKlTagP:    ++e.tagStufe; break;
    case kKlNachtM:  if (e.nachtStufe > 1) --e.nachtStufe; break;
    case kKlNachtP:  ++e.nachtStufe; break;
    case kKlVonM:    e.nachtVon = (e.nachtVon + 23) % 24; break;
    case kKlVonP:    e.nachtVon = (e.nachtVon + 1) % 24; break;
    case kKlBisM:    e.nachtBis = (e.nachtBis + 23) % 24; break;
    case kKlBisP:    e.nachtBis = (e.nachtBis + 1) % 24; break;
    case kKlHeizen:  e.heizen = !e.heizen; break;
    default: break;
  }
  klimast::setze(e);
}

void KnausUi::refreshAc() {
  if (homeAc_) {
    const bool zeigen = ir::genutzt();
    if (zeigen) lv_obj_remove_flag(homeAc_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(homeAc_, LV_OBJ_FLAG_HIDDEN);
  }
  if (!modal_ || !acDialog_) return;
  if (acDialog_ == 3) {
    if (!acInfo_ || ir::version() == acVersion_) return;
    acVersion_ = ir::version();
    const char* s = "";
    switch (ir::lernStand()) {
      case ir::Lernen::Erste: s = "Fernbedienung auf den Empf\xC3\xA4nger richten und \"SET\" dr\xC3\xBC" "cken. Hilfe: ?"; break;
      case ir::Lernen::Zweite: s = "Erkannt. Jetzt dieselbe Taste noch einmal dr\xC3\xBC" "cken."; break;
      case ir::Lernen::Gespeichert: s = "Gespeichert."; break;
      case ir::Lernen::Abweichung: s = "Die beiden Aufnahmen weichen ab. Bitte wiederholen."; break;
      case ir::Lernen::Zeit: s = "Kein Signal empfangen. Bitte wiederholen."; break;
      default: s = "Aufnahme nicht m\xC3\xB6glich."; break;
    }
    lv_label_set_text(acInfo_, s);
    return;
  }
  if (acDialog_ != 1 || !acInfo_) return;
  char b[240] = "";
  const int z = ir::zuletzt();
  if (z >= 0) {
    const String n = ir::name(z);
    snprintf(b, sizeof(b), tr("Zuletzt gesendet: %s"), tr(n.c_str()));
    if (ir::zuletztEpoch()) {
      const time_t s = ir::zuletztEpoch();
      struct tm tmv; localtime_r(&s, &tmv);
      snprintf(b + strlen(b), sizeof(b) - strlen(b), " (%02d:%02d)", tmv.tm_hour, tmv.tm_min);
    }
  } else snprintf(b, sizeof(b), "%s", tr("Noch nichts gesendet"));
  const uint32_t rest = ir::sperreRestMs() / 1000U;
  if (rest) {
    char c[64]; snprintf(c, sizeof(c), tr("Einschalten wieder in %u:%02u"), (unsigned)(rest / 60), (unsigned)(rest % 60));
    snprintf(b + strlen(b), sizeof(b) - strlen(b), "\n%s", c);
  } else {
    const char* r = ir::reaktion() == irlogik::Reaktion::Wartet ? "Warte auf Reaktion im Stromverbrauch ..."
                  : ir::reaktion() == irlogik::Reaktion::Gestartet ? "Vermutlich gestartet"
                  : ir::reaktion() == irlogik::Reaktion::NichtErkannt ? "Keine Reaktion erkannt" : "";
    if (r[0]) snprintf(b + strlen(b), sizeof(b) - strlen(b), "\n%s", tr(r));
  }
  textWennAnders(acInfo_, b);
}

void KnausUi::acSenden(int slot) {
  switch (ir::sende(slot)) {
    case ir::Senden::Ok: break;
    case ir::Senden::Gesperrt: showToast("Nach \"Aus\" 3 Minuten warten"); break;
    default: showToast("Senden nicht m\xC3\xB6glich"); break;
  }
  refreshAc();
}

void KnausUi::onAcSend(lv_event_t* e) {
  klimast::handbetrieb();   // wer selbst sendet, uebernimmt
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int slot = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  const float frei = warnz::landstromFreiW(self->last_);
  if (slot != ir::kAus && !ir::sperreRestMs() && std::isfinite(frei) && frei < ir::bedarfW()) {
    g_acUi = self; g_acZielSlot = slot;
    static char text[220];
    snprintf(text, sizeof(text), tr("Frei sind etwa %.0f W, die Klimaanlage braucht etwa %d W. Die Sicherung am Stellplatz kann ausl\xC3\xB6sen."),
             (double)frei, ir::bedarfW());
    zeigeFrage("Landstrom reicht voraussichtlich nicht", text, "Trotzdem senden", [](lv_event_t*) {
      frageSchliessen(nullptr);
      if (g_acUi) g_acUi->acSenden(g_acZielSlot);
    });
    return;
  }
  self->acSenden(slot);
}

void KnausUi::openAcSettings() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  const int32_t W = g_hochkant ? 568 : 960, H = g_hochkant ? 940 : 560;
  lv_obj_t* p = acRahmen(modal_, "Klimaanlage (Infrarot)", W, H, onCloseModal, this);
  static const char* modi[3] = {"Aus", "Anlernen", "Senden"};
  mkAction(p, "?", W - 120, 7, 48, 48, nullptr, onAcHelp, this);
  const int32_t mw = (W - 48 - 24) / 3;
  for (int i = 0; i < 3; ++i) {
    lv_obj_t* b = mkAction(p, modi[i], 24 + i * (mw + 12), 64, mw, 52, nullptr, onAcMode, this);
    lv_obj_set_user_data(b, (void*)(intptr_t)i);
    if (static_cast<int>(ir::modus()) == i) lv_obj_set_style_bg_color(b, lv_color_hex(SELECTED), 0);
  }
  // Bedarf, Reaktionsschwelle, Traegerfrequenz
  const int werte[3] = {ir::bedarfW(), ir::reaktionW(), ir::traegerKHz()};
  static const char* wn[3] = {"Bedarf der Anlage", "Reaktion ab", "Tr\xC3\xA4ger"};
  for (int i = 0; i < 3; ++i) {
    const int32_t x = g_hochkant ? 24 : 24 + i * 308, y = g_hochkant ? 128 + i * 60 : 150;
    mkLabel(p, wn[i], x, g_hochkant ? y + 13 : 124, TXT, &uiFont18);
    const int32_t bx = g_hochkant ? W - 24 - 190 : x + 20;
    lv_obj_t* m = mkAction(p, "-", bx, y, 46, 46, nullptr, onAcStep, this);
    lv_obj_set_user_data(m, (void*)(intptr_t)(2 * i));
    char b[16]; snprintf(b, sizeof(b), i == 2 ? "%d kHz" : "%d W", werte[i]);
    lv_obj_t* l = mkLabel(p, b, bx + 48, y + 14, TXT, &uiFont16);
    lv_obj_set_width(l, 82); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* pl = mkAction(p, "+", bx + 132, y, 46, 46, nullptr, onAcStep, this);
    lv_obj_set_user_data(pl, (void*)(intptr_t)(2 * i + 1));
  }
  const int32_t ly = g_hochkant ? 316 : 210;
  lv_obj_t* box = mkBox(p, 12, ly, W - 24, H - ly - 72, WELL, 14, LINE);
  lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  int k = 0;
  const int32_t zw = W - 24 - 24;
  for (int i = 0; i < ir::kAnzahl; ++i) {
    if (!ir::vorhanden(i)) continue;
    lv_obj_t* z = mkBox(box, 8, 8 + k * 64, zw, 58, PANEL2, 12, LINE);
    const String n = ir::name(i);
    mkLabel(z, n.c_str(), 16, 8, TXT, &uiFont18);
    mkLabel(z, ir::belegt(i) ? "angelernt" : "noch nicht angelernt", 16, 34, ir::belegt(i) ? GREEN : MUTED, &uiFont14);
    if (ir::modus() != ir::Modus::Aus && (ir::modus() == ir::Modus::Anlernen || ir::belegt(i))) {
      lv_obj_t* a = mkAction(z, ir::modus() == ir::Modus::Anlernen ? "Anlernen" : "Testen", zw - 264, 5, 128, 46, nullptr, onAcCmd, this);
      lv_obj_set_user_data(a, (void*)(intptr_t)i);
    }
    if (ir::belegt(i) || i >= ir::kVorgaben) {
      lv_obj_t* d = mkAction(z, "L\xC3\xB6schen", zw - 128, 5, 120, 46, nullptr, onAcDelete, this);
      lv_obj_set_user_data(d, (void*)(intptr_t)i);
    }
    ++k;
  }
  mkAction(p, "Eigener Befehl", 24, H - 62, 220, 50, nullptr, onAcAdd, this);
  acDialog_ = 2;
}

// Dialog erst nach dem Ereignis neu aufbauen (der ausloesende Knopf gehoert dazu).
void KnausUi::acRebuildCb(void* self) { static_cast<KnausUi*>(self)->openAcSettings(); }

void KnausUi::onAcMode(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const auto ziel = static_cast<ir::Modus>((int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e))));
  if (ziel == ir::modus()) return;
  if (ziel == ir::Modus::Aus) { ir::setzeModus(ziel); lv_async_call(acRebuildCb, self); return; }
  g_acUi = self; g_acZielModus = ziel;
  // Der Pin wird erst nach dieser Bestaetigung umgestellt.
  zeigeFrage("Bitte umstecken",
             ziel == ir::Modus::Senden
                 ? "Jetzt den IR-Sender an den Anschluss GPIO stecken (3V3, GND, GP6).\n\nErst nach dem Best\xC3\xA4tigen wird der Anschluss zum Ausgang."
                 : "Jetzt den IR-Empf\xC3\xA4nger (3,3 V) an den Anschluss GPIO stecken (3V3, GND, GP6).",
             "Ist gesteckt", [](lv_event_t*) {
               ir::setzeModus(g_acZielModus);
               frageSchliessen(nullptr);
               if (g_acUi) lv_async_call(acRebuildCb, g_acUi);
             });
}

void KnausUi::onAcCmd(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int slot = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  if (ir::modus() == ir::Modus::Anlernen) self->openAcLearn(slot);
  else self->acSenden(slot);
}

void KnausUi::onAcDelete(lv_event_t* e) {
  g_acUi = static_cast<KnausUi*>(lv_event_get_user_data(e));
  g_acZielSlot = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  zeigeFrage("Befehl l\xC3\xB6schen", "Das angelernte Signal wird entfernt.", "L\xC3\xB6schen", [](lv_event_t*) {
    ir::loesche(g_acZielSlot);
    frageSchliessen(nullptr);
    if (g_acUi) lv_async_call(acRebuildCb, g_acUi);
  });
}

void KnausUi::onAcStep(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  const int d = (code & 1) ? 1 : -1;
  if (code / 2 == 0) ir::setzeBedarfW(ir::bedarfW() + d * 100);
  else if (code / 2 == 1) ir::setzeReaktionW(ir::reaktionW() + d * 50);
  else {
    static const int f[4] = {36, 38, 40, 56};
    int i = 0; while (i < 3 && f[i] != ir::traegerKHz()) ++i;
    ir::setzeTraegerKHz(f[(i + d + 4) % 4]);
  }
  lv_async_call(acRebuildCb, self);
}

void KnausUi::openAcLearn(int slot) {
  closeModal();
  acSlot_ = slot;
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  const int32_t W = g_hochkant ? 560 : 700, H = 320;
  const String n = ir::name(slot);
  lv_obj_t* p = acRahmen(modal_, n.c_str(), W, H, onAcSettings, this);
  mkAction(p, "?", W - 120, 7, 48, 48, nullptr, onAcHelp, this);
  acInfo_ = mkLabel(p, "", 24, 84, TXT, &uiFont18);
  lv_obj_set_width(acInfo_, W - 48);
  lv_label_set_long_mode(acInfo_, LV_LABEL_LONG_MODE_WRAP);
  mkAction(p, "Wiederholen", 24, H - 80, 220, 56, nullptr, onAcRetry, this);
  mkAction(p, "Fertig", W - 24 - 220, H - 80, 220, 56, nullptr, onAcSettings, this);
  acDialog_ = 3;
  ir::lernStart(slot);
  acVersion_ = ir::version() - 1;
  refreshAc();
}

void KnausUi::onAcRetry(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  ir::lernStart(self->acSlot_);
}

void KnausUi::onAcAdd(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openAcName(); }

void KnausUi::openAcName() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  const int32_t W = g_hochkant ? 568 : 944;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 16 : 40, 16, W, 180, PANEL, 22, LINE);
  mkLabel(p, "Eigener Befehl", 24, 14, TXT, &uiFont20);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onAcSettings, this);
  acNameTA_ = lv_textarea_create(p);
  lv_textarea_set_one_line(acNameTA_, true);
  lv_textarea_set_max_length(acNameTA_, 20);
  lv_obj_set_pos(acNameTA_, 24, 80); lv_obj_set_size(acNameTA_, W - 48 - 172, 56);
  lv_obj_set_style_text_font(acNameTA_, &uiFont20, 0);
  mkAction(p, "Speichern", W - 24 - 160, 80, 160, 56, nullptr, onAcSave, this);
  kb_ = lv_keyboard_create(modal_);
  lv_keyboard_set_mode(kb_, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_, g_hochkant ? 584 : 944, 348); lv_obj_align(kb_, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_keyboard_set_textarea(kb_, acNameTA_);
}

void KnausUi::onAcSave(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (!self->acNameTA_) return;
  if (ir::neuerBefehl(lv_textarea_get_text(self->acNameTA_)) < 0) { showToast("Name fehlt oder Liste ist voll"); return; }
  self->openAcSettings();
}

// ---- Versteckter Testmodus --------------------------------------------------
void KnausUi::onTestTipp(lv_event_t* e) {
  auto* self = static_cast<KnausUi*>(lv_event_get_user_data(e));
  if (millis() - self->testTippAt_ > 1500) self->testTipps_ = 0;
  self->testTippAt_ = millis();
  if (++self->testTipps_ >= 7) { self->testTipps_ = 0; self->openTestModal(); }
}
void KnausUi::onTestOpen(lv_event_t* e) { static_cast<KnausUi*>(lv_event_get_user_data(e))->openTestModal(); }
void KnausUi::testRebuildCb(void* self) { static_cast<KnausUi*>(self)->openTestModal(); }

// Deutliche Kennzeichnung ueber allen Seiten, solange simuliert wird.
void KnausUi::refreshTest() {
  const uint32_t rest = testmodus::stand().restMs(millis()) / 1000U;
  if (!rest) {
    if (testMarke_) { lv_obj_delete(testMarke_); testMarke_ = nullptr; }
    return;
  }
  if (!testMarke_) {
    testMarke_ = mkAction(lv_layer_top(), "TEST", g_hochkant ? 180 : 392, 2, 240, 34, nullptr, onTestOpen, this);
    lv_obj_set_style_bg_color(testMarke_, lv_color_hex(REDC), 0);
  }
  char b[24]; snprintf(b, sizeof(b), "TEST %u:%02u", (unsigned)(rest / 60), (unsigned)(rest % 60));
  if (lv_obj_t* l = lv_obj_get_child(testMarke_, 0)) textWennAnders(l, b);
}

void KnausUi::openTestModal() {
  closeModal();
  modal_ = mkModal(lv_screen_active());
  lv_obj_set_style_bg_opa(modal_, LV_OPA_60, 0);
  const int32_t W = g_hochkant ? 560 : 640, H = 540;
  lv_obj_t* p = mkBox(modal_, g_hochkant ? 20 : 192, g_hochkant ? 240 : 30, W, H, PANEL, 22, LINE);
  mkLabel(p, "Testmodus (simulierte Werte)", 24, 16, AMBER, &uiFont20);
  mkAction(p, "X", W - 64, 7, 48, 48, nullptr, onCloseModal, this);
  auto& s = testmodus::stand();
  static const char* namen[5] = {"Au\xC3\x9F" "entemperatur", "Innentemperatur", "Wasserstand", "Landstrom", "CO2"};
  static const char* fmt[5] = {"%d \xC2\xB0""C", "%d \xC2\xB0""C", "%d %%", "%d W", "%d ppm"};
  const int werte[5] = {s.aussenC, s.innenC, s.wasserProzent, s.landstromW, s.co2Ppm};
  for (int i = 0; i < 5; ++i) {
    const int32_t y = 72 + i * 70;
    mkLabel(p, namen[i], 24, y + 16, TXT, &uiFont18);
    lv_obj_t* m = mkAction(p, "-", W - 300, y, 72, 56, nullptr, onTestStep, this);
    lv_obj_set_user_data(m, (void*)(intptr_t)(2 * i));
    char b[24]; snprintf(b, sizeof(b), fmt[i], werte[i]);
    lv_obj_t* l = mkLabel(p, b, W - 222, y + 18, TXT, &uiFont18);
    lv_obj_set_width(l, 124); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* pl = mkAction(p, "+", W - 96, y, 72, 56, nullptr, onTestStep, this);
    lv_obj_set_user_data(pl, (void*)(intptr_t)(2 * i + 1));
  }
  mkAction(p, s.aktiv(millis()) ? "Test beenden" : "Test starten (10 Minuten)", 24, H - 76, W - 48, 56, nullptr, onTestStart, this);
}

void KnausUi::onTestStep(lv_event_t* e) {
  const int code = (int)(intptr_t)lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
  const int d = (code & 1) ? 1 : -1;
  auto& s = testmodus::stand();
  switch (code / 2) {
    case 0: s.aussenC = constrain(s.aussenC + d, -20, 40); break;
    case 1: s.innenC = constrain(s.innenC + d, -10, 40); break;
    case 2: s.wasserProzent = constrain(s.wasserProzent + d * 5, 0, 100); break;
    case 3: s.landstromW = constrain(s.landstromW + d * 100, 0, 4000); break;
    default: s.co2Ppm = constrain(s.co2Ppm + d * 100, 400, 3000); break;
  }
  lv_async_call(testRebuildCb, lv_event_get_user_data(e));
}

void KnausUi::onTestStart(lv_event_t* e) {
  auto& s = testmodus::stand();
  if (s.aktiv(millis())) s.ende(); else s.start(millis());
  lv_async_call(testRebuildCb, lv_event_get_user_data(e));
}
