#pragma once
/*
 * Akkuueberwachung fuer 1x Makita 18 V (5S, 18 V nominal, 21 V voll)
 * (fuer 2x in Reihe: V_FULL 41.5, V_EMPTY 30, V_WARN 33, V_CUTOFF 31, V_RELEASE 33.5)
 *
 * Spannungsteiler:  Akku+ (nach Schalter) -- 120 kOhm --+-- GPIO 34
 *                                                       |
 *                                            8,2 kOhm  + 100 nF parallel
 *                                                       |
 *                                                      GND
 * 21 V ergeben ca. 1,34 V am ADC (max. messbar ca. 48 V). GPIO 34 gehoert zu ADC1 und funktioniert auch bei aktivem WLAN.
 *
 * Makita-Akkus schalten ohne Werkzeug bei Unterspannung nicht selbst ab. Deshalb sperrt die
 * Firmware den Motor unter V_CUTOFF (3,1 V pro Zelle) und gibt ihn erst ueber V_RELEASE wieder frei.
 * Unter V_NONE (z.B. nur USB angeschlossen) wird nichts gesperrt.
 */
#include <Arduino.h>
#include <Preferences.h>

namespace akku {

// Spannungsteiler eingebaut? Ohne Teiler auf false setzen, sonst liest der offene Pin
// zufaellige Werte und kann den Motor faelschlich sperren.
constexpr bool     MESSUNG    = true;

constexpr int      PIN        = 34;
constexpr float    R1         = 120000.0f;
constexpr float    R2         = 8200.0f;
constexpr float    V_FULL     = 20.8f;
constexpr float    V_EMPTY    = 15.0f;
constexpr float    V_WARN     = 16.5f;   // 3,3 V/Zelle: Warnung
constexpr float    V_CUTOFF   = 15.5f;   // 3,1 V/Zelle: Motor sperren
constexpr float    V_RELEASE  = 17.0f;   // erst darueber wieder freigeben
constexpr float    V_NONE     = 8.0f;    // darunter: kein Akku angeschlossen
constexpr uint32_t CUTOFF_MS  = 2000;    // so lange muss die Spannung zu tief sein

static float    cal = 1.0f;              // Korrekturfaktor (mit "vcal <Volt>" einstellen)
static float    volts = 0;
static bool     low = false;
static uint32_t belowSince = 0;
static Preferences prefs;

static float readRaw() {
  if (!MESSUNG) return 0;
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN);
  return mv / 16.0f / 1000.0f * (R1 + R2) / R2;
}

static void begin() {
  analogSetPinAttenuation(PIN, ADC_11db);
  prefs.begin("akku", false);
  cal = prefs.getFloat("cal", 1.0f);
  if (cal < 0.8f || cal > 1.2f) cal = 1.0f;
  volts = readRaw() * cal;
}

static bool present() { return volts >= V_NONE; }
static bool blocked() { return low; }

// alle 100 ms aufrufen; gibt true zurueck, wenn gerade abgeschaltet werden muss
static bool update() {
  static uint32_t last = 0;
  if (millis() - last < 100) return false;
  last = millis();
  volts = volts * 0.8f + readRaw() * cal * 0.2f;          // leicht glaetten
  if (!present()) { low = false; belowSince = 0; return false; }
  if (!low) {
    if (volts < V_CUTOFF) {
      if (!belowSince) belowSince = millis();
      else if (millis() - belowSince > CUTOFF_MS) { low = true; return true; }
    } else belowSince = 0;
  } else if (volts > V_RELEASE) { low = false; belowSince = 0; }
  return false;
}

static int percent() {
  if (!present()) return -1;
  float p = (volts - V_EMPTY) / (V_FULL - V_EMPTY) * 100.0f;   // grob linear
  return constrain((int)(p + 0.5f), 0, 100);
}

static const char *state() {
  if (!MESSUNG) return "Messung aus";
  if (!present()) return "kein Akku (USB)";
  if (low) return "LEER - Motor gesperrt";
  if (volts < V_WARN) return "fast leer";
  return "ok";
}

// mit dem Multimeter gemessene Akkuspannung eingeben -> Korrekturfaktor speichern
static String calibrate(float measured) {
  float raw = readRaw();
  if (raw < V_NONE) return "Kein Akku erkannt - Kalibrierung nicht moeglich.";
  float c = measured / raw;
  if (c < 0.8f || c > 1.2f) return "Faktor unplausibel - Spannungsteiler pruefen.";
  cal = c;
  prefs.putFloat("cal", cal);
  volts = raw * cal;
  char buf[80];
  snprintf(buf, sizeof buf, "Akkuanzeige kalibriert (Faktor %.3f), jetzt %.2f V.", cal, volts);
  return buf;
}

static const char *json() {   // Teil fuer /status
  static char buf[120];
  snprintf(buf, sizeof buf, "\"vbat\":%.2f,\"vpct\":%d,\"vstate\":\"%s\",\"vlow\":%s,\"vwarn\":%s",
           volts, percent(), state(), low ? "true" : "false",
           (present() && volts < V_WARN) ? "true" : "false");
  return buf;
}

}  // namespace akku
