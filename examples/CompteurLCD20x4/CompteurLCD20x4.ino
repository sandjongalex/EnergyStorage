/*
  EnergyStorage - Exemple compteur intelligent avec LCD I2C 20x4
  Materiel : Arduino Uno/ATmega328P, PZEM-004T compatible avec PZEM004T_V1,
             RTC DS3231, EEPROM 24C08, LCD 20x4 avec interface I2C.

  Bibliotheques : PZEM004T_V1, EnergyStorage, RTClib (Adafruit),
                  LiquidCrystal_I2C, SoftwareSerial et Wire (Arduino AVR).

  L'EEPROM enregistre UNIQUEMENT l'energie et les informations de reprise.
  Le RTC doit etre regle avant l'utilisation. Pas de remise a zero du PZEM.
  Attention : installation du PZEM sur le secteur reservee au personnel qualifie.
*/

#include <Arduino.h>
#include <SoftwareSerial.h>
#include <Wire.h>
#include <RTClib.h>
#include <PZEM004T_V1.h>
#include <EnergyStorage.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>
#include <stdio.h>

const uint8_t LCD_ADDR = 0x27; // Adapter a 0x3F si votre module utilise cette adresse
const uint8_t LCD_COLS = 20;
const uint8_t LCD_ROWS = 4;
const unsigned long SAMPLE_MS = 1000UL;
const unsigned long PAGE_MS = 7000UL;

SoftwareSerial pzemSerial(10, 11);   // Arduino RX <- PZEM TX ; Arduino TX -> PZEM RX
PZEM004T_V1 pzem(pzemSerial, 0x01);
RTC_DS3231 rtc;
EnergyStorage storage(Wire, false); // A2 de la 24C08 sur GND
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS); // LCD I2C 20x4

unsigned long lastSampleMs = 0;
unsigned long lastPageMs = 0;
uint8_t page = 0;
bool pzemValid = false;
bool storageValid = false;
EnergyStorageStatus storageStatus = ES_NOT_READY;

// Nettoie une ligne avant de la reecrire : aucun ancien chiffre ne subsiste.
void blankLine(uint8_t row) {
  lcd.setCursor(0, row);
  lcd.print(F("                    "));
  lcd.setCursor(0, row);
}

void showFatal(const __FlashStringHelper *line1,
               const __FlashStringHelper *line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("ERREUR INIT"));
  lcd.setCursor(0, 1);
  lcd.print(line1);
  lcd.setCursor(0, 2);
  lcd.print(line2);
  while (true) delay(1000);
}

// Affiche exactement 3 decimales sans String ni printf flottant AVR.
void printKwh(uint32_t wh) {
  lcd.print(wh / 1000UL);
  lcd.print('.');
  uint16_t fraction = wh % 1000UL;
  if (fraction < 100) lcd.print('0');
  if (fraction < 10) lcd.print('0');
  lcd.print(fraction);
  lcd.print(F(" kWh"));
}

void drawHeader(const DateTime &now) {
  char header[21];
  snprintf(header, sizeof(header), "%02u/%02u/%02u %02u:%02u:%02u P%u",
           (unsigned)now.day(), (unsigned)now.month(),
           (unsigned)(now.year() % 100), (unsigned)now.hour(),
           (unsigned)now.minute(), (unsigned)now.second(),
           (unsigned)(page + 1));
  blankLine(0);
  lcd.print(header);
}

void drawMeasurements() {
  if (!pzemValid) {
    blankLine(1); lcd.print(F("PZEM INDISPONIBLE"));
    blankLine(2); lcd.print(F("Verifiez liaison RX"));
    blankLine(3); lcd.print(F("TX et alimentation"));
    return;
  }

  blankLine(1);
  lcd.print(F("U:")); lcd.print(pzem.voltage(), 1);
  lcd.print(F("V I:")); lcd.print(pzem.current(), 3);
  lcd.print('A');

  blankLine(2);
  lcd.print(F("P:")); lcd.print(pzem.power(), 1);
  lcd.print(F("W F:")); lcd.print(pzem.frequency(), 1);
  lcd.print(F("Hz"));

  blankLine(3);
  lcd.print(F("PF:")); lcd.print(pzem.powerFactor(), 2);
  lcd.print(F(" AL:"));
  lcd.print(pzem.alarm() == 0xFFFF ? F("ON") : F("OFF"));
}

void drawEnergy() {
  if (!pzemValid || !storageValid) {
    blankLine(1); lcd.print(F("ENERGIE INDISPONIBLE"));
    blankLine(2);
    if (!pzemValid) lcd.print(F("Erreur lecture PZEM"));
    else {
      lcd.print(F("EEPROM / suivi code:"));
      lcd.print((int)storageStatus);
    }
    blankLine(3); lcd.print(F("Voir moniteur serie"));
    return;
  }

  blankLine(1);
  lcd.print(F("Tot:")); printKwh(storage.totalWh());
  blankLine(2);
  lcd.print(F("Jour:")); printKwh(storage.todayWh());
  blankLine(3);
  lcd.print(F("Mois:")); printKwh(storage.monthWh());
}

void refreshScreen(const DateTime &now) {
  drawHeader(now);
  if (page == 0) drawMeasurements();
  else drawEnergy();
}

void setup() {
  Serial.begin(115200);
  Wire.begin();

  // LiquidCrystal_I2C utilise une adresse explicite (0x27 ou 0x3F).
  Wire.beginTransmission(LCD_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println(F("LCD I2C introuvable : verifier adresse et cablage"));
    while (true) delay(1000);
  }
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.print(F("COMPTEUR ELECTRIQUE"));
  lcd.setCursor(0, 1);
  lcd.print(F("Initialisation..."));

  if (!rtc.begin()) {
    Serial.println(F("Erreur : DS3231 introuvable"));
    showFatal(F("RTC DS3231 absent"), F("Controlez SDA/SCL"));
  }
  if (rtc.lostPower() || !rtc.now().isValid()) {
    Serial.println(F("Erreur : regler d'abord la date/heure DS3231"));
    showFatal(F("Heure RTC invalide"), F("Reglez le DS3231"));
  }

  storageStatus = storage.begin();
  if (storageStatus != ES_OK) {
    Serial.print(F("Erreur : EEPROM 24C08, code "));
    Serial.println((int)storageStatus);
    showFatal(F("EEPROM 24C08 absent"), F("Controlez SDA/SCL"));
  }

  pzem.begin(9600);
  lcd.clear();
  Serial.println(F("Compteur pret. 2 ecrans alternes toutes les 7 s."));
  Serial.println(F("EEPROM : sauvegarde de l'energie uniquement."));
}

void loop() {
  unsigned long nowMs = millis();
  if (nowMs - lastSampleMs < SAMPLE_MS) return;
  lastSampleMs = nowMs;

  if (nowMs - lastPageMs >= PAGE_MS) {
    lastPageMs = nowMs;
    page = (uint8_t)(1 - page);
  }

  DateTime now = rtc.now();
  if (!now.isValid()) {
    pzemValid = false;
    storageValid = false;
    lcd.clear();
    lcd.print(F("RTC INVALIDE"));
    Serial.println(F("Date RTC invalide : sauvegarde suspendue"));
    return;
  }

  pzemValid = pzem.read();
  if (pzemValid) {
    float energyWh = pzem.energyWh();
    if (isnan(energyWh) || energyWh < 0.0f || energyWh >= 4294967040.0f) {
      pzemValid = false;
      storageValid = false;
      Serial.println(F("Energie PZEM invalide"));
    } else {
      storageStatus = storage.update(now.year(), now.month(), now.day(),
                                     now.hour(), now.minute(),
                                     (uint32_t)energyWh);
      storageValid = (storageStatus == ES_OK);
      if (!storageValid) {
        Serial.print(F("Erreur EnergyStorage code: "));
        Serial.println((int)storageStatus);
      }
    }
  } else {
    storageValid = false;
    Serial.print(F("Erreur PZEM: "));
    Serial.println(pzem.getErrorMessage());
  }

  refreshScreen(now);

  if (pzemValid && storageValid) {
    Serial.print(F("Energie totale Wh: "));
    Serial.print(storage.totalWh());
    Serial.print(F(" | Aujourd'hui Wh: "));
    Serial.print(storage.todayWh());
    Serial.print(F(" | Mois Wh: "));
    Serial.print(storage.monthWh());
    if (storage.todayPartial()) Serial.print(F(" | Jour partiel"));
    Serial.println();
  }
}
