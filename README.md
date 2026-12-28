# Bremsdreirad – gibt es eine ideale Bremsfrequenz?

Physik-Versuch: Ein 3D-gedrucktes Dreirad rollt eine Rampe hinunter. Am Rampenende löst ein Hallsensor einen
**gepulsten Bremsvorgang** am Hinterrad aus (bis 20 Hz). Gemessen wird der Bremsweg in Abhängigkeit von der Bremsfrequenz.

Die Bremse: Ein NEMA17 dreht einen Exzenter, der über ein Pleuel mit Federhülse, eine M5-Gewindestange und einen
Gelenkkopf den Hebel eines Scooter-Scheibenbremssattels (110 mm Scheibe) zieht – pro Umdrehung einmal bremsen, einmal lösen.
Die Räder (150 mm) haben ein flaches Felgenbett, auf das ein Streifen Fahrradschlauch geklebt wird.

![Gesamtansicht](hardware/bilder/gesamt.png)

## Inhalt

| Ordner | Was |
|---|---|
| `src/`, `platformio.ini` | Firmware für ESP32 + TMC2209 (PlatformIO), mit WLAN-Bedienung und Akku-Überwachung (`src/akku.h`) |
| `hardware/cad/` | Parametrisches OpenSCAD-Modell (`bremsdreirad.scad`) |
| `hardware/stl/` | Alle Druckteile als STL |
| `hardware/step/` | Gesamte Baugruppe als STEP für Fusion 360 (gezippt) |
| `hardware/README.md` | Druckhinweise, Kaufteile, Parameter zum Anpassen |
| `docs/verkabelung.svg` / `.html` | Verdrahtungsschema mit Verbindungslisten |
| `docs/verkabelung_tmc5160.svg` / `.html` | Variante mit TMC5160T Pro (SPI), 2× Makita 18 V in Reihe und Akku-Messung |
| `docs/materialliste.csv` | Materialliste mit geschätzten Preisen |

## Verkabelung

Es gibt zwei Varianten:

| Variante | Treiber | Versorgung | Schema |
|---|---|---|---|
| **A – Test/Start** | TMC2209 (UART) | max. 24 V (Netzteil oder 6S-LiPo) | [`docs/verkabelung.svg`](docs/verkabelung.svg) · [Liste](docs/verkabelung.html) |
| **B – Versuch** | TMC5160T Pro (SPI) | 2× Makita 18 V in Reihe = 36 V | [`docs/verkabelung_tmc5160.svg`](docs/verkabelung_tmc5160.svg) · [Liste](docs/verkabelung_tmc5160.html) |

Die HTML-Listen herunterladen und im Browser öffnen.

### Variante A: TMC2209 bis 24 V

![Verdrahtungsschema TMC2209](docs/verkabelung.svg)

**Wichtig:**
- Step-down **vorher allein** auf 5,0 V einstellen.
- UART: GPIO 17 **über 1 kΩ** und GPIO 16 direkt an PDN_UART.
- Hallsensoren A3144 an **5 V** (brauchen ≥ 4,5 V), Ausgänge mit 10 kΩ nach **3V3**.
- 100 µF Elko direkt an VM/GND des TMC2209.
- Motor **nie** ab- oder anstecken, solange der Akku dran ist.

### Variante B: TMC5160T Pro mit 2× Makita 18 V (36 V)

![Verdrahtungsschema TMC5160](docs/verkabelung_tmc5160.svg)

Zwei Makita-18-V-Akkus (z. B. 2× 4 Ah) in Reihe ergeben 36 V (42 V voll, ca. 30 V leer) und damit deutlich mehr
Drehmoment bei 20 Hz. Die Akkus liegen in zwei Wannen links und rechts direkt neben der Hinterachse und belasten so das gebremste Rad.

**Unterschiede zu Variante A:**
- **Nur mit TMC5160** – der TMC2209 verträgt nur ca. 28 V und geht an 36 V sofort kaputt.
- SPI statt UART: GPIO 23 → SDI, GPIO 18 → SCK, GPIO 5 → CSN, SDO → GPIO 19. Der 1-kΩ-Widerstand und die Brücken MS1/MS2 nach GND entfallen.
- 10 kΩ von EN nach 3V3 (Motor bleibt beim Starten/Flashen stromlos), CLK an GND.
- Step-down **LM2596HV** (der normale LM2596 verträgt nur 40 V), Elko **63 V**.
- **Sicherung 3 A direkt am Akku**, dann der Hauptschalter – die Akkus liefern bei Kurzschluss über 100 A.
- Akku 1 (−) an Akku 2 (+); Akku 1 (+) ist 36 V, Akku 2 (−) ist GND. Beide Akkus gleich (Kapazität, Ladung), einzeln laden.

> **Firmware-Stand:** Die Firmware steuert den **TMC5160T Pro über SPI** an (Pins in `src/treiber.h`, R_sense 0,075 Ω) und ist auf **1× Makita 18 V + Step-up auf 48 V** eingestellt (`src/akku.h`: Warnung 16,5 V, Sperre unter 15,5 V, frei ab 17 V). Für 2× Makita in Reihe stehen die alten Grenzwerte als Kommentar in `akku.h`. Der TMC2209 wird von der Firmware nicht mehr unterstützt.
> Ohne 48 V an VM antwortet der Treiber nicht über SPI (Status „FEHLER“). Fällt VM aus, zum Beispiel beim Akkuwechsel, schreibt die Firmware die Treibereinstellungen automatisch neu.

#### Akku-Überwachung (optional)

Makita-Akkus schalten ohne Werkzeug bei Unterspannung nicht selbst ab. Wer möchte, misst die Akkuspannung über einen
Spannungsteiler (Akku+ → 120 kΩ → **GPIO 34** → 8,2 kΩ + 100 nF → GND):

- Unter **31 V** stoppen beide Programme den Motor und sperren ihn, erst über **33,5 V** wieder frei.
- Spannung, ungefähre Ladung und Zustand stehen auf der WLAN-Seite.
- Anzeige einmal kalibrieren: Akkuspannung mit dem Multimeter messen und auf der WLAN-Seite eintragen (oder `vcal <Volt>`).
- Ohne Akku (nur USB) wird nichts gesperrt.

**Ohne Spannungsteiler** in `src/akku.h` `MESSUNG = false` setzen – sonst liest der offene Pin zufällige Werte und kann den Motor fälschlich sperren. Die WLAN-Seite zeigt dann „Messung aus“.

**In beiden Fällen:**
- Nach jedem Versuch den **Hauptschalter ausschalten**. Step-down und ESP32 ziehen auch im Leerlauf ca. 70 mA – zwei 4-Ah-Akkus sind sonst nach 2–3 Tagen tiefentladen. Davor schützt auch der Spannungsteiler nicht.
- Akkus nach jedem Versuchstag laden und vor dem Start die Ladeanzeige am Akku prüfen.
- Im Betrieb (ca. 0,3–0,4 A) reichen zwei volle 4-Ah-Akkus für rund 10 Stunden.

## Firmware

In VS Code mit der PlatformIO-Erweiterung öffnen → **Upload** → **Serial Monitor** (115200 Baud).

Es gibt zwei Programme – unten in der PlatformIO-Statusleiste die Umgebung wählen:

| Umgebung | Datei | Wofür |
|---|---|---|
| `env:motortest` | `src/motortest.cpp` | **Zuerst:** nur Motor über WLAN testen, keine Hallsensoren nötig |
| `env:esp32dev` | `src/main.cpp` | Eigentlicher Versuch mit Hallsensoren, Bremslauf und Log |

### Motortest (ohne Sensoren)
WLAN `Bremsdreirad` / `physik123`, dann **http://192.168.4.1**:
- Dauerlauf starten, Frequenz per Schieberegler (auch während der Fahrt), sanft anhalten, NOT-STOP
- ¼ / 1 Umdrehung vor/zurück, Richtung wechseln, Motor bestromt/stromlos
- Motorstrom, SpreadCycle/StealthChop umschalten
- Treiberstatus: UART-Verbindung, Temperatur, Kurzschluss, offene Spule
- **Drehzahltest:** fährt 2 → 20 Hz in 2-Hz-Stufen (je 2 s) – hören, ab wann der Motor stottert
- **Akkuanzeige** (wenn der Spannungsteiler eingebaut ist), Motor-Sperre bei leerem Akku
- **Hallsensor an GPIO 33 (optional):** misst die tatsächliche Drehzahl über den Magneten im Exzenter, zeigt Schritte pro Umdrehung (Schrittverlust) und ein Feld, das bei Magnet grün wird – so lässt sich die Magnet-Orientierung prüfen

Empfehlung für den ersten Start: 800 mA, 2 Hz, Hochlauf 50 Hz/s. Kühlkörper auf den TMC2209!

Hinweis: Im Motortest hängt der Exzenter-Hallsensor an **GPIO 33**, im Hauptprogramm an **GPIO 32** (dort ist GPIO 33 das Rampenende).

### WLAN
Der ESP32 öffnet ein eigenes WLAN – kein Router nötig:
- **Name:** `Bremsdreirad` · **Passwort:** `physik123` (oben in `src/main.cpp` änderbar)
- Verbinden, dann im Browser **http://192.168.4.1** öffnen (Meldung „kein Internet“ ignorieren)
- Live: gemessene Drehzahl am Exzenter, Zustand beider Hallsensoren, Treiberstatus, Akkuspannung
- Knöpfe: STOP, Bremse öffnen, Referenzfahrt, Testlauf, Scharf (Rampe), Feinjustage, „als offen speichern“
- Letzter Bremslauf als Diagramm, Tabelle und CSV-Download

### Erste Inbetriebnahme (auf dem Tisch, Bremse zunächst ausgehängt)
1. Status prüfen → „UART: OK“.
2. Strom auf 800 mA stellen.
3. **Referenzfahrt** → Exzenter dreht langsam bis zum Magneten.
4. Mit ±10 / ±50 den Exzenter in „Bremse ganz offen“ drehen → **als offen speichern**.
5. Frequenz 5 Hz → **Testlauf** → Log ansehen.
6. Frequenz schrittweise bis 20 Hz erhöhen. Rote Zeilen im Log = Schrittverlust.
7. Bremse einhängen, 5–6 wiederholen; Strom bei Bedarf bis 1400 mA (Kühlkörper!).

### Messung
**Scharf (Rampe)** → Dreirad auf die Rampe; der Magnet am Rampenende startet den Bremslauf.
Nach jedem Lauf fährt der Exzenter automatisch neu in die Referenz und auf „offen“.

Alle Befehle gehen auch über den Seriellen Monitor (`help`). Einstellungen bleiben nach dem Ausschalten erhalten.
