/*
 * Bremsdreirad – Akku-Messung testen (GPIO 34)
 * ------------------------------------------------------------
 * Nur ESP32 + Spannungsteiler noetig, kein Motor, kein Treiber.
 *
 *   VBAT --- R1 120k ---+--- R2 8,2k --- GND
 *                       |
 *                       +--- 100 nF --- GND
 *                       +--- GPIO 34
 *
 *  - WLAN "Bremsdreirad" (Passwort physik123) -> http://192.168.4.1
 *  - Seriell (115200 Baud): jede Sekunde eine Zeile mit den Messwerten
 *  - Kalibrieren: mit dem Multimeter die Akkuspannung messen und den Wert
 *    auf der Webseite eintragen (oder seriell "cal 20.85").
 *    Der Faktor wird gespeichert und auch vom Hauptprogramm benutzt.
 *
 * Erwartete Werte am Pin (GPIO 34) bei 120k/8,2k:
 *    21 V -> 1,34 V    18 V -> 1,15 V    15 V -> 0,96 V    42 V -> 2,68 V
 * Max. messbar ca. 48 V (3,1 V am Pin). Mehr darf am Teiler nie anliegen!
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

constexpr int   PIN = 34;
constexpr float R1 = 120000.0f;
constexpr float R2 = 8200.0f;
constexpr float TEILER = (R1 + R2) / R2;   // ca. 15,63

const char *AP_SSID = "Bremsdreirad";
const char *AP_PASS = "physik123";

WebServer server(80);
Preferences prefs;

float cal = 1.0f;          // Kalibrierfaktor (gleicher Speicher wie akku.h)
int   rawLast = 0;         // ADC-Rohwert 0..4095
float pinMv = 0;           // Spannung am Pin (mV, intern kalibriert)
float vbat = 0;            // berechnete Akkuspannung
float vFilt = 0;           // geglaettet
float vMin = 1e9, vMax = 0;
uint32_t samples = 0;

void messen() {
  uint32_t mv = 0, raw = 0;
  for (int i = 0; i < 32; i++) {
    mv  += analogReadMilliVolts(PIN);
    raw += analogRead(PIN);
  }
  pinMv   = mv / 32.0f;
  rawLast = raw / 32;
  vbat    = pinMv / 1000.0f * TEILER * cal;
  vFilt   = (samples == 0) ? vbat : vFilt * 0.8f + vbat * 0.2f;
  samples++;
  if (samples > 5) {                       // erste Werte nach dem Start ignorieren
    if (vFilt < vMin) vMin = vFilt;
    if (vFilt > vMax) vMax = vFilt;
  }
}

String bewertung() {
  if (pinMv < 50)    return "kein Signal – Teiler/Akku angeschlossen? (Pin ~0 V)";
  if (pinMv > 3050)  return "ACHTUNG: Pin am Anschlag – Spannung zu hoch oder R2 fehlt!";
  if (vFilt < 8)     return "sehr niedrig – evtl. nur USB, Akku aus oder Teiler falsch";
  if (vFilt < 26)    return "passt zu 1× Makita 18 V (15–21 V)";
  return "passt zu 2× Makita in Reihe (30–42 V)";
}

void setCal(float gemessen) {
  if (gemessen <= 0 || vbat <= 0) return;
  float neu = cal * gemessen / vFilt;
  if (neu < 0.8f || neu > 1.2f) {
    Serial.printf("Kalibrierung abgelehnt: Faktor %.3f ausserhalb 0,8..1,2 – Verdrahtung pruefen\n", neu);
    return;
  }
  cal = neu;
  prefs.putFloat("cal", cal);
  vFilt = gemessen; vMin = 1e9; vMax = 0;
  Serial.printf("Kalibriert: Faktor %.4f\n", cal);
}

String json() {
  char b[400];
  snprintf(b, sizeof(b),
    "{\"vbat\":%.2f,\"vraw\":%.2f,\"pin_mv\":%.0f,\"raw\":%d,\"cal\":%.4f,"
    "\"vmin\":%.2f,\"vmax\":%.2f,\"n\":%u,\"info\":\"%s\"}",
    vFilt, vbat, pinMv, rawLast, cal, vMin > 1e8 ? 0 : vMin, vMax, samples, bewertung().c_str());
  return String(b);
}

const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Akku-Test</title>
<style>body{font-family:system-ui,sans-serif;margin:0;background:#f4f5f7;color:#222}
main{max-width:480px;margin:auto;padding:14px}.c{background:#fff;border-radius:12px;padding:14px;margin-bottom:12px;box-shadow:0 1px 3px #0002}
.big{font-size:3.2rem;font-weight:700;text-align:center}.info{text-align:center;color:#555}
table{width:100%;border-collapse:collapse}td{padding:4px 2px;border-bottom:1px solid #eee}td:last-child{text-align:right;font-variant-numeric:tabular-nums}
input{font-size:1.1rem;width:7em;padding:6px}button{font-size:1rem;padding:8px 14px;border:0;border-radius:8px;background:#1971c2;color:#fff}
.g{background:#868e96}</style></head><body><main>
<h2>Akku-Messung GPIO 34</h2>
<div class="c"><div class="big" id="v">–</div><div class="info" id="i">verbinde…</div></div>
<div class="c"><table>
<tr><td>Spannung am Pin</td><td id="p">–</td></tr>
<tr><td>ADC-Rohwert (0–4095)</td><td id="r">–</td></tr>
<tr><td>Akku ungefiltert</td><td id="u">–</td></tr>
<tr><td>Minimum / Maximum</td><td id="m">–</td></tr>
<tr><td>Kalibrierfaktor</td><td id="k">–</td></tr>
<tr><td>Messungen</td><td id="n">–</td></tr></table></div>
<div class="c"><b>Kalibrieren</b><p>Akkuspannung mit dem Multimeter messen und eintragen:</p>
<input id="cv" type="number" step="0.01" placeholder="z. B. 20.85"> V
<button onclick="cal()">Übernehmen</button>
<p><button class="g" onclick="f('reset')">Min/Max zurücksetzen</button>
<button class="g" onclick="f('calreset')">Faktor = 1</button></p></div>
</main><script>
function f(c,v){fetch('/api/cmd?c='+c+(v?'&v='+v:'')).then(u)}
function cal(){const v=document.getElementById('cv').value;if(v)f('cal',v)}
function s(id,t){document.getElementById(id).textContent=t}
function u(){fetch('/api/status').then(r=>r.json()).then(d=>{
s('v',d.vbat.toFixed(2)+' V');s('i',d.info);s('p',(d.pin_mv/1000).toFixed(3)+' V');
s('r',d.raw);s('u',d.vraw.toFixed(2)+' V');s('m',d.vmin.toFixed(2)+' / '+d.vmax.toFixed(2)+' V');
s('k',d.cal.toFixed(4));s('n',d.n)}).catch(()=>s('i','keine Verbindung'))}
setInterval(u,1000);u();
</script></body></html>)HTML";

void handleCmd() {
  String c = server.arg("c");
  if (c == "cal") setCal(server.arg("v").toFloat());
  else if (c == "reset") { vMin = 1e9; vMax = 0; }
  else if (c == "calreset") { cal = 1.0f; prefs.putFloat("cal", cal); vMin = 1e9; vMax = 0; }
  server.send(200, "application/json", json());
}

void setup() {
  Serial.begin(115200);
  delay(200);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN, ADC_11db);   // Messbereich bis ca. 3,1 V
  prefs.begin("akku", false);
  cal = prefs.getFloat("cal", 1.0f);
  if (cal < 0.8f || cal > 1.2f) cal = 1.0f;

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.on("/api/status", [] { server.send(200, "application/json", json()); });
  server.on("/api/cmd", handleCmd);
  server.begin();

  Serial.println("\n=== Akku-Test GPIO 34 ===");
  Serial.printf("WLAN '%s' (Passwort %s) -> http://%s\n", AP_SSID, AP_PASS,
                WiFi.softAPIP().toString().c_str());
  Serial.println("Befehle: cal <Volt>, reset, calreset");
}

void loop() {
  server.handleClient();

  static uint32_t tMess = 0, tPrint = 0;
  if (millis() - tMess >= 100) { tMess = millis(); messen(); }
  if (millis() - tPrint >= 1000) {
    tPrint = millis();
    Serial.printf("Akku %6.2f V | Pin %5.0f mV | raw %4d | cal %.4f | min %.2f max %.2f | %s\n",
                  vFilt, pinMv, rawLast, cal, vMin > 1e8 ? 0 : vMin, vMax, bewertung().c_str());
  }

  if (Serial.available()) {
    String l = Serial.readStringUntil('\n'); l.trim();
    if (l.startsWith("cal ")) setCal(l.substring(4).toFloat());
    else if (l == "reset") { vMin = 1e9; vMax = 0; }
    else if (l == "calreset") { cal = 1.0f; prefs.putFloat("cal", cal); }
  }
}
