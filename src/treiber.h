#pragma once
/*
 * BTT TMC5160T Pro ueber SPI (STEP/DIR bleiben wie bisher an GPIO 25/26, EN an 27)
 *
 *   ESP32            TMC5160T Pro
 *   GPIO 23 (MOSI) -> SDI
 *   GPIO 19 (MISO) <- SDO
 *   GPIO 18 (SCK)  -> SCK
 *   GPIO 5  (CS)   -> CSN
 *   GPIO 25        -> STEP
 *   GPIO 26        -> DIR
 *   GPIO 27        -> EN   (LOW = Treiber an)
 *   3V3            -> VIO
 *   GND            -> GND, CLK -> GND (interner Takt)
 *   VM: 48 V vom Step-up, 470 uF / 63 V direkt am Treiber
 *
 * R_sense auf dem BTT TMC5160T Pro: 0,075 Ohm.
 * Ohne VM (48 V) antwortet der Treiber nicht ueber SPI. Faellt VM aus (Akkuwechsel), verliert er
 * seine Einstellungen - treiberCheck() merkt das und schreibt sie neu.
 */
#include <Arduino.h>
#include <SPI.h>
#include <TMCStepper.h>

constexpr int   PIN_SPI_MOSI = 23;
constexpr int   PIN_SPI_MISO = 19;
constexpr int   PIN_SPI_SCK  = 18;
constexpr int   PIN_SPI_CS   = 5;
constexpr float R_SENSE      = 0.075f;

static TMC5160Stepper driver(PIN_SPI_CS, R_SENSE);   // Hardware-SPI (VSPI)

struct TreiberCfg { uint16_t currentMa; uint16_t microsteps; bool spreadCycle; };
static TreiberCfg treiberCfg{800, 8, true};

// Register (neu) schreiben
static void treiberSchreiben() {
  driver.begin();
  driver.GSTAT(0b111);                 // Reset-/Fehlerflags loeschen
  driver.toff(3);                      // Startwerte aus dem TMC5160-Datenblatt
  driver.blank_time(24);
  driver.hstrt(4);
  driver.hend(1);
  driver.TPOWERDOWN(10);               // ca. 0,2 s nach Stillstand auf Haltestrom
  driver.iholddelay(6);
  driver.microsteps(treiberCfg.microsteps);
  driver.rms_current(treiberCfg.currentMa, 0.5f);  // Haltestrom = 50 %
  driver.pwm_autoscale(true);
  driver.pwm_autograd(true);
  driver.en_pwm_mode(!treiberCfg.spreadCycle);      // false = SpreadCycle (volles Moment bei 20 Hz)
}

static void treiberSetup(uint16_t currentMa, uint16_t microsteps, bool spreadCycle) {
  treiberCfg = {currentMa, microsteps, spreadCycle};
  pinMode(PIN_SPI_CS, OUTPUT);
  digitalWrite(PIN_SPI_CS, HIGH);
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SPI_CS);
  treiberSchreiben();
}

static void treiberStrom(uint16_t mA)  { treiberCfg.currentMa = mA; driver.rms_current(mA, 0.5f); }
static void treiberModus(bool spread)  { treiberCfg.spreadCycle = spread; driver.en_pwm_mode(!spread); }
static bool treiberSpreadCycle()       { return !driver.en_pwm_mode(); }

// true = SPI-Verbindung ok. Hat der Treiber zwischendurch einen Reset gehabt
// (VM weg, z. B. Akkuwechsel), werden die Einstellungen neu geschrieben.
static bool treiberCheck() {
  if (driver.test_connection() != 0) return false;
  if (driver.reset() || driver.uv_cp()) treiberSchreiben();
  return true;
}

static bool treiberKurzschluss() {
  return driver.s2ga() || driver.s2gb();
}
