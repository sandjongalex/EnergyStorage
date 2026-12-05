/*
  TesterPZEMSeul : verifier le PZEM avant d'ajouter RTC et 24C08.
  Requiert PZEM004T_V1 + SoftwareSerial.
  Arduino Uno : D10(RX) <- PZEM TX ; D11(TX) -> PZEM RX.
  Moniteur serie 115200 bauds. PAS de resetEnergy().
  ATTENTION : la partie secteur exige un montage securise et qualifie.
*/
#include <Arduino.h>
#include <SoftwareSerial.h>
#include <PZEM004T_V1.h>

SoftwareSerial liaisonPZEM(10, 11);
PZEM004T_V1 pzem(liaisonPZEM, 0x01);
unsigned long dernier = 0;

void setup() {
  Serial.begin(115200);
  pzem.begin(9600);
  Serial.println(F("=== TEST PZEM V1 ==="));
  Serial.println(F("Aucune remise a zero du compteur d'energie."));
}

void loop() {
  if (millis() - dernier < 2000UL) return;
  dernier = millis();

  if (!pzem.read()) {
    Serial.print(F("ERREUR PZEM : "));
    Serial.println(pzem.getErrorMessage());
    return;
  }

  PZEMData mesures = pzem.getData();
  Serial.println(F("------ MESURES PZEM ------"));
  Serial.print(F("Tension      : ")); Serial.print(mesures.voltage, 1); Serial.println(F(" V"));
  Serial.print(F("Courant      : ")); Serial.print(mesures.current, 3); Serial.println(F(" A"));
  Serial.print(F("Puissance    : ")); Serial.print(mesures.power, 1); Serial.println(F(" W"));
  Serial.print(F("Energie      : ")); Serial.print(mesures.energyWh, 1); Serial.println(F(" Wh"));
  Serial.print(F("Frequence    : ")); Serial.print(mesures.frequency, 1); Serial.println(F(" Hz"));
  Serial.print(F("Facteur PF   : ")); Serial.println(mesures.powerFactor, 2);
  Serial.print(F("Alarme brute : 0x")); Serial.println(mesures.alarm, HEX);
  Serial.println();
}
