#pragma once
// Regeln der Klima-Automatik. Reine Logik, geprueft in tests/host/test_klimaauto.cpp.
//
// Die Klimaanlage wird nur per Infrarot bedient und meldet nichts zurueck. Deshalb ist das
// Display der Thermostat: Es waehlt aus wenigen angelernten Befehlen (Kuehlen in vier Stufen,
// Heizen, Lueften, Aus) nach der gemessenen Innentemperatur. Die Anlage selbst steht beim
// Anlernen auf 19 Grad (Kuehlen) bzw. 26 Grad (Heizen) - das bleibt als Grenze, falls das
// Display ausfaellt.
#include <cmath>
#include <cstdint>

namespace klima {

// Reihenfolge = Speicherplaetze der IR-Vorgaben.
enum class Befehl : int8_t { Nichts = -1, Aus = 0, Kuehlen1, Kuehlen2, Kuehlen3, Heizen, Kuehlen4, Lueften };
enum class Phase : uint8_t { Ruhe, Kuehlt, Heizt };

constexpr int kWunschMin = 19, kWunschMax = 28;
constexpr float kAussenZuKalt = 16.0F;       // darunter kuehlt die FreshJet laut Handbuch nicht
constexpr uint32_t kPhaseMindestS = 600;     // Kompressor: nicht haeufiger an/aus
constexpr uint32_t kStufeMindestS = 300;

struct Einstellung {
  uint8_t wunsch = 23;
  bool heizen = false;                        // Anlage hat eine Heizung
  uint8_t nachtVon = 22, nachtBis = 7;
  uint8_t nachtStufe = 2, tagStufe = 3;       // hoechste Luefterstufe 1..4
};

struct Eingang {
  float innen = NAN, aussen = NAN;
  int stunde = -1;                            // -1 = Uhrzeit unbekannt
  uint8_t belegt = 0;                         // Bit je Befehl: angelernt
};

struct Zustand {
  Phase phase = Phase::Ruhe;
  uint8_t stufe = 1;
  uint32_t seitPhaseS = kPhaseMindestS, seitStufeS = kStufeMindestS;
};

inline bool hat(uint8_t belegt, Befehl b) { return b != Befehl::Nichts && (belegt & (1u << static_cast<int>(b))); }

inline bool istNacht(const Einstellung& s, int stunde) {
  if (stunde < 0 || s.nachtVon == s.nachtBis) return false;
  return s.nachtVon < s.nachtBis ? (stunde >= s.nachtVon && stunde < s.nachtBis)
                                 : (stunde >= s.nachtVon || stunde < s.nachtBis);
}

inline Befehl kuehlBefehl(int stufe) {
  switch (stufe) {
    case 1: return Befehl::Kuehlen1;
    case 2: return Befehl::Kuehlen2;
    case 3: return Befehl::Kuehlen3;
    default: return Befehl::Kuehlen4;
  }
}

// Naechstliegende angelernte Stufe, zuerst nach unten (leiser).
inline Befehl kuehlen(uint8_t belegt, int stufe) {
  for (int s = stufe; s >= 1; --s) if (hat(belegt, kuehlBefehl(s))) return kuehlBefehl(s);
  for (int s = stufe + 1; s <= 4; ++s) if (hat(belegt, kuehlBefehl(s))) return kuehlBefehl(s);
  return Befehl::Nichts;
}

// Was soll die Anlage jetzt tun? Nichts = keine gueltige Temperatur oder kein passender Befehl.
inline Befehl entscheide(const Einstellung& s, const Eingang& e, Zustand& z, uint32_t dtS) {
  auto add = [dtS](uint32_t& v) { v = v > 0xFFFFFFFFu - dtS ? 0xFFFFFFFFu : v + dtS; };
  add(z.seitPhaseS); add(z.seitStufeS);
  if (!std::isfinite(e.innen)) return Befehl::Nichts;

  const float ab = e.innen - static_cast<float>(s.wunsch);
  const bool kuehlbar = !std::isfinite(e.aussen) || e.aussen >= kAussenZuKalt;
  Phase neu = z.phase;
  if (z.phase == Phase::Kuehlt && (ab <= -0.5F || !kuehlbar)) neu = Phase::Ruhe;
  if (z.phase == Phase::Heizt && (ab >= 0.3F || !s.heizen)) neu = Phase::Ruhe;
  if (z.phase == Phase::Ruhe) {
    // Mit Heizung groesserer Abstand, damit die Anlage nicht hin und her schaltet.
    if (kuehlbar && ab >= (s.heizen ? 1.5F : 0.5F)) neu = Phase::Kuehlt;
    else if (s.heizen && ab <= -0.8F) neu = Phase::Heizt;
  }
  if (neu != z.phase && z.seitPhaseS >= kPhaseMindestS) {
    z.phase = neu;
    z.seitPhaseS = 0;
    z.seitStufeS = kStufeMindestS;
  }

  const bool nacht = istNacht(s, e.stunde);
  if (z.phase == Phase::Heizt) return hat(e.belegt, Befehl::Heizen) ? Befehl::Heizen : Befehl::Nichts;
  if (z.phase == Phase::Kuehlt) {
    const int hoechst = nacht ? s.nachtStufe : s.tagStufe;
    int soll = ab >= 5.0F ? 4 : ab >= 3.0F ? 3 : ab >= 1.5F ? 2 : 1;
    if (soll > hoechst) soll = hoechst;
    if (soll != z.stufe && (z.seitStufeS >= kStufeMindestS || z.stufe > hoechst)) {
      z.stufe = static_cast<uint8_t>(soll);
      z.seitStufeS = 0;
    }
    if (z.stufe > hoechst) z.stufe = static_cast<uint8_t>(hoechst);
    return kuehlen(e.belegt, z.stufe);
  }
  // Ziel erreicht: tags leise umwaelzen, nachts ganz aus.
  if (!nacht && hat(e.belegt, Befehl::Lueften)) return Befehl::Lueften;
  return hat(e.belegt, Befehl::Aus) ? Befehl::Aus : Befehl::Nichts;
}

// Bei grosser Hitze: empfohlene Wunschtemperatur, 0 = kein Hinweis.
inline int empfehlung(float aussen, int wunsch) {
  if (!std::isfinite(aussen) || aussen < 30.0F) return 0;
  int e = static_cast<int>(std::lround(aussen)) - 7;
  if (e > kWunschMax) e = kWunschMax;
  return wunsch < e - 1 ? e : 0;
}

}  // namespace klima
