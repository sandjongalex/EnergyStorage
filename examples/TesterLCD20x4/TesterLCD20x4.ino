/*
  TesterLCD20x4 : affichage seul, sans PZEM, RTC ni EEPROM.
  Bibliotheque utilisee : LiquidCrystal_I2C.h (init/backlight).
  I2C : SDA=A4 / SCL=A5 sur Arduino Uno.
  Ajuster LCD_ADDR si le module utilise une autre adresse (souvent 0x3F).
*/
#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

const uint8_t LCD_ADDR = 0x27;
LiquidCrystal_I2C lcd(LCD_ADDR, 20, 4);
unsigned long precedent = 0;
unsigned long secondes = 0;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif

  Wire.beginTransmission(LCD_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println(F("LCD absent : verifier SDA/SCL et LCD_ADDR."));
    while (true) delay(1000);
  }

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("TEST LCD I2C 20x4"));
  lcd.setCursor(0, 1);
  lcd.print(F("01234567890123456789"));
  lcd.setCursor(0, 2);
  lcd.print(F("ABCDEFGHIJKLMNOPQRST"));
  lcd.setCursor(0, 3);
  lcd.print(F("Secondes : 0"));
  Serial.println(F("LCD initialise : verifier les 4 lignes."));
}

void loop() {
  if (millis() - precedent < 1000UL) return;
  precedent = millis();
  ++secondes;
  lcd.setCursor(0, 3);
  lcd.print(F("                    "));
  lcd.setCursor(0, 3);
  lcd.print(F("Secondes : "));
  lcd.print(secondes);
  Serial.print(F("Compteur LCD : "));
  Serial.println(secondes);
}
