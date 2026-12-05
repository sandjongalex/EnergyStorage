/*
  ScannerI2C : diagnostic des equipements du compteur intelligent
  Arduino Uno : SDA=A4, SCL=A5.
  Aucun octet de donnees n'est ecrit aux peripheriques.
  Moniteur serie : 115200 bauds.
*/
#include <Arduino.h>
#include <Wire.h>

void scanner() {
  Serial.println(F("\n========== SCAN I2C =========="));
  uint8_t total = 0;
  bool rtc = false, lcd27 = false, lcd3f = false;
  bool memoire[4] = {false,false,false,false};

  for (uint8_t adr = 0x08; adr <= 0x77; ++adr) {
    Wire.beginTransmission(adr);
    uint8_t erreur = Wire.endTransmission();
    if (erreur == 0) {
      Serial.print(F("Peripherique : 0x"));
      if (adr < 16) Serial.print('0');
      Serial.println(adr, HEX);
      ++total;
      if (adr == 0x68) rtc = true;
      if (adr == 0x27) lcd27 = true;
      if (adr == 0x3F) lcd3f = true;
      if (adr >= 0x50 && adr <= 0x53) memoire[adr - 0x50] = true;
    } else if (erreur != 2 && erreur != 3) {
      // Les codes 2/3 signifient une absence d'acquittement.
      // Les autres codes peuvent reveler un probleme de bus.
      Serial.print(F("Erreur bus a 0x"));
      Serial.print(adr, HEX);
      Serial.print(F(" : "));
      Serial.println(erreur);
    }
#if defined(WIRE_HAS_TIMEOUT)
    if (Wire.getWireTimeoutFlag()) {
      Serial.println(F("Timeout I2C detecte"));
      Wire.clearWireTimeoutFlag();
    }
#endif
  }

  Serial.print(F("Adresses detectees : "));
  Serial.println(total);
  Serial.print(F("RTC DS3231 0x68 : "));
  Serial.println(rtc ? F("PRESENT") : F("ABSENT"));

  Serial.print(F("LCD 0x27 / 0x3F : "));
  if (lcd27) Serial.print(F("0x27 "));
  if (lcd3f) Serial.print(F("0x3F "));
  if (!lcd27 && !lcd3f) Serial.print(F("non detecte aux adresses usuelles"));
  Serial.println();

  Serial.print(F("24C08 A2=GND, 0x50..0x53 : "));
  bool quatre = true;
  for (uint8_t i=0; i<4; ++i) {
    if (!memoire[i]) quatre = false;
  }
  Serial.println(quatre ? F("4 reponses detectees") : F("reponses incompletes"));
  Serial.println(F("ATTENTION : 4 reponses ne prouvent pas la reference de la puce."));
  Serial.println(F("A2=VCC : rechercher 0x54..0x57 dans la liste."));
  Serial.println(F("Un module DS3231 peut aussi comporter une EEPROM 24C32."));
  Serial.println(F("================================"));
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif
  Serial.println(F("Scanner I2C - EnergyStorage"));
}

void loop() {
  scanner();
  delay(5000);
}
